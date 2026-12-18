param(
	[string]$Configuration = "Release",
	[string]$PlatformToolset = "",
	[string]$Notes = "Bug fixes and improvements.",
	[switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent $scriptDir
$versionHeader = Join-Path $root "jaketv\src\version.hpp"
$versionMatch = Select-String -Path $versionHeader -Pattern '#define\s+JAKETV_VERSION_STRING\s+"([^"]+)"' | Select-Object -First 1
if (-not $versionMatch)
{
	throw "Could not read JAKETV_VERSION_STRING from $versionHeader"
}
$version = $versionMatch.Matches[0].Groups[1].Value

$vswhere = $null
if (${env:ProgramFiles(x86)})
{
	$vswhereCandidate = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
	if (Test-Path $vswhereCandidate)
	{
		$vswhere = $vswhereCandidate
	}
}

if (-not $SkipBuild)
{
	$msbuild = $null
	if ($vswhere)
	{
		$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
	}
	if (-not $msbuild -or -not (Test-Path $msbuild))
	{
		$command = Get-Command msbuild.exe -ErrorAction SilentlyContinue
		if ($command)
		{
			$msbuild = $command.Source
		}
	}
	if (-not $msbuild)
	{
		throw "MSBuild not found"
	}

	$project = Join-Path $root "jaketv\jaketv.vcxproj"
	$buildArgs = @($project, "/p:Configuration=$Configuration", "/p:Platform=x64", "/m", "/nologo", "/v:m")
	if ($PlatformToolset -ne "")
	{
		$buildArgs += "/p:PlatformToolset=$PlatformToolset"
	}
	& $msbuild @buildArgs
	if ($LASTEXITCODE -ne 0)
	{
		throw "Build failed with exit code $LASTEXITCODE"
	}
}

$outputDir = Join-Path $root "jaketv\x64\$Configuration"
$exePath = Join-Path $outputDir "jaketv.exe"
if (-not (Test-Path $exePath))
{
	throw "Build output not found: $exePath"
}

$staging = Join-Path $scriptDir "staging"
if (Test-Path $staging)
{
	Remove-Item -Recurse -Force $staging
}
New-Item -ItemType Directory -Path $staging | Out-Null

	Copy-Item $exePath $staging
	Get-ChildItem -Path $outputDir -Filter "*.dll" -File | ForEach-Object {
		Copy-Item $_.FullName $staging
	}

	if ($Configuration -eq "Debug")
	{
		$requiredDlls = @("avcodec-62.dll", "avformat-62.dll", "avutil-60.dll", "libcurl-d.dll", "swresample-6.dll", "swscale-9.dll", "zd.dll")
		$vcpkgBin = Join-Path $root "vcpkg_installed\x64-windows\debug\bin"
	}
	else
	{
		$requiredDlls = @("avcodec-62.dll", "avformat-62.dll", "avutil-60.dll", "libcurl.dll", "swresample-6.dll", "swscale-9.dll", "z.dll")
		$vcpkgBin = Join-Path $root "vcpkg_installed\x64-windows\bin"
	}
	foreach ($dll in $requiredDlls)
	{
		$stagedDll = Join-Path $staging $dll
		if (-not (Test-Path $stagedDll))
		{
			$sourceDll = Join-Path $vcpkgBin $dll
			if (Test-Path $sourceDll)
			{
				Copy-Item $sourceDll $staging
			}
		}
	}
	foreach ($dll in $requiredDlls)
	{
		if (-not (Test-Path (Join-Path $staging $dll)))
		{
			throw "Missing runtime DLL: $dll"
		}
	}

if ($vswhere)
{
	$vsRoot = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
	if ($vsRoot)
	{
		$redistRoot = Join-Path $vsRoot "VC\Redist\MSVC"
		if (Test-Path $redistRoot)
		{
			$crtRuntime = Get-ChildItem -Path $redistRoot -Recurse -File -Filter "vcruntime140.dll" -ErrorAction SilentlyContinue |
				Where-Object { $_.FullName -match '\\x64\\Microsoft\.VC\d+\.CRT\\' } |
				Sort-Object FullName -Descending |
				Select-Object -First 1
			if ($crtRuntime)
			{
				Get-ChildItem -Path $crtRuntime.DirectoryName -Filter "*.dll" -File | ForEach-Object {
					Copy-Item $_.FullName $staging
				}
			}
		}
	}
}

Copy-Item (Join-Path $root "LICENSE") (Join-Path $staging "LICENSE.txt")
Copy-Item (Join-Path $scriptDir "THIRD_PARTY_NOTICES.txt") $staging
$licensesDir = Join-Path $scriptDir "licenses"
if (Test-Path $licensesDir)
{
	Copy-Item $licensesDir (Join-Path $staging "licenses") -Recurse
}

$iscc = $null
$isccCommand = Get-Command iscc.exe -ErrorAction SilentlyContinue
if ($isccCommand)
{
	$iscc = $isccCommand.Source
}
if (-not $iscc)
{
	$isccCandidates = @()
	if (${env:ProgramFiles(x86)})
	{
		$isccCandidates += Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"
	}
	$isccCandidates += Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe"
	$isccCandidates += Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"
	foreach ($candidate in $isccCandidates)
	{
		if ($candidate -and (Test-Path $candidate))
		{
			$iscc = $candidate
			break
		}
	}
}
if (-not $iscc)
{
	throw "Inno Setup 6 (ISCC.exe) not found. Install with: winget install JRSoftware.InnoSetup"
}

$outDir = Join-Path $scriptDir "Output"
if (-not (Test-Path $outDir))
{
	New-Item -ItemType Directory -Path $outDir | Out-Null
}

Push-Location $scriptDir
try
{
	& $iscc "/DMyAppVersion=$version" "/DMyAppSourceDir=staging" "/DMyAppOutputDir=Output" "JakeTV.iss"
	if ($LASTEXITCODE -ne 0)
	{
		throw "Inno Setup failed with exit code $LASTEXITCODE"
	}
}
finally
{
	Pop-Location
}

$installerName = "JakeTV-Setup-$version.exe"
$installerPath = Join-Path $outDir $installerName
if (-not (Test-Path $installerPath))
{
	throw "Installer output not found: $installerPath"
}

$hash = (Get-FileHash -Path $installerPath -Algorithm SHA256).Hash.ToLowerInvariant()
$size = (Get-Item $installerPath).Length
$url = "https://github.com/jakehvh/JakeTV/releases/download/v$version/$installerName"
$manifest = [ordered]@{
	version = $version
	url = $url
	notes = $Notes
	sha256 = $hash
	size = $size
}
$manifestText = $manifest | ConvertTo-Json -Depth 4
$manifestPath = Join-Path $outDir "latest.json"
[System.IO.File]::WriteAllText($manifestPath, $manifestText, (New-Object System.Text.UTF8Encoding($false)))

Write-Host "Installer: $installerPath"
Write-Host "Manifest: $manifestPath"
