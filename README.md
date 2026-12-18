# JakeTV

A free, open-source Windows IPTV player with a Windows 95-style interface. JakeTV connects to Xtream Codes-compatible providers, loads a searchable TV guide with EPG data, and plays live channels using FFmpeg with WASAPI audio.

## Download

Download the latest Windows setup from the [Releases](https://github.com/jakehvh/JakeTV/releases) page:

- `JakeTV-Setup-<version>.exe`

The installer targets 64-bit Windows 10/11, installs per user under `%LOCALAPPDATA%\Programs\JakeTV`, and does not require administrator rights. It bundles FFmpeg, libcurl, zlib, and the required Visual C++ runtime DLLs. Uninstalling removes the program files while leaving your `%APPDATA%\JakeTV` account profiles and settings in place.

## Using JakeTV

1. Launch JakeTV.
2. Open **File → Account...** and enter your provider's host, port, username, and password, then click **Connect**.
   - You can also use **File → Import Playlist...** with an Xtream `get.php` or `player_api.php` URL.
3. After login, the **Guide** tab lists your live channels. Click a channel in the channel column to open it in the mini player at the bottom-right corner of the guide. Click a program block in the grid to show its details.
4. Use **File → Switch Account...** to manage saved provider profiles.

Account files and settings are stored locally in `%APPDATA%\JakeTV`:

- `account.json` — currently active account
- `accounts.json` — saved account profiles
- `settings.json` — app settings

Credentials are stored as plain JSON on disk, matching the current implementation. Do not share your profile folder if you do not want to expose them.

### Player shortcuts and gestures

- **Single-click mini video** — enter fill-window mode
- **Double-click mini video** — enter fullscreen
- **Esc** — leave fullscreen (to fill) or leave fill (to mini player)
- **Move mouse to bottom center** — show player controls in fill/fullscreen
- **Play/Pause, Stop, Mute, volume slider** — available in the mini player and the hover control bar
- **Go Live** — appears after pause/resume and reconnects to the live stream edge

## Building from Source

### Requirements

- Windows 10/11 x64
- Visual Studio 2022 or newer with the **Desktop development with C++** workload (MSVC v143 or v145 toolset) and Windows SDK
- [vcpkg](https://github.com/microsoft/vcpkg) available at `VCPKG_ROOT`
- Git
- [Inno Setup 6](https://jrsoftware.org/isinfo.php) only for building the installer (`winget install JRSoftware.InnoSetup`)

Dependencies are pinned in `vcpkg.json` and include curl, FFmpeg (avcodec, avformat, swresample, swscale), zlib, and their transitive dependencies. The first build compiles FFmpeg from source through vcpkg and can take several minutes.

### Set up vcpkg

```powershell
git clone https://github.com/microsoft/vcpkg C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
C:\vcpkg\vcpkg.exe integrate install
setx VCPKG_ROOT C:\vcpkg
```

Open a new terminal after setting `VCPKG_ROOT`.

### Build the app

Open `jaketv.slnx` in Visual Studio and build `Release|x64`, or build from the command line:

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\amd64\MSBuild.exe" `
  jaketv\jaketv.vcxproj -p:Configuration=Release -p:Platform=x64 -m
```

The output is `jaketv\x64\Release\jaketv.exe`. Vcpkg deploys the runtime DLLs next to the executable during the build.

### Build the installer

```powershell
powershell -ExecutionPolicy Bypass -File installer\build.ps1 -Notes "What's new in this release"
```

Outputs:

- `installer\Output\JakeTV-Setup-<version>.exe`
- `installer\Output\latest.json` — update manifest containing version, download URL, SHA-256, size, and release notes

The build script checks that all required runtime DLLs are present before compiling the installer. Useful parameters: `-Configuration`, `-PlatformToolset`, `-Notes`, and `-SkipBuild`.

## Updates and Releases

JakeTV checks `https://github.com/jakehvh/JakeTV/releases/latest/download/latest.json` after startup login. The check is silent on failure; **Help → Check for Updates...** reports errors and supports retry. When a newer version is found, the dialog shows the release notes and a **Download** button that opens the installer URL in your browser. Set the `JAKETV_UPDATE_URL` environment variable to override the manifest URL for testing or self-hosted releases.

The repository must be public for unauthenticated update checks and installer downloads to work.

### Publishing a release

1. Update the version in `jaketv/src/version.hpp` (`JAKETV_VERSION_STRING` and numeric version fields) and in `jaketv/resources/app.rc` (`FILEVERSION` / `PRODUCTVERSION`).
2. Commit and push the change.
3. Tag and push:

   ```bash
   git tag v0.2.0
   git push origin v0.2.0
   ```

4. The GitHub Actions workflow in `.github/workflows/release.yml` verifies that the tag matches `version.hpp`, restores the vcpkg packages, builds the Release app and installer, and publishes a GitHub Release containing `JakeTV-Setup-<version>.exe` and `latest.json`.

For a local release build, run `installer\build.ps1` and upload both files from `installer\Output` to the matching GitHub Release.

## Project Structure

```text
jaketv/
  src/
    entry.cpp              App entry point and lifecycle
    version.hpp            Shared version definitions
    app_resource.hpp       Windows resource IDs
    core/                  Accounts, icon cache, media player, updater, Xtream service
    menu/                  Win95 menus/dialogs, guide, player overlay, widgets
    worker/                Background task queue
    utils/                 Config, HTTP/curl, D3D11 window, image/stb_image, Xtream client
  resources/               App icon and Windows version resource script
  jaketv.vcxproj           Visual Studio project
installer/                 Inno Setup script, build script, notices and license texts
.github/workflows/         Tagged release workflow
vcpkg.json                 Pinned dependency manifest
```

### Architecture notes

- The UI thread renders Dear ImGui through D3D11. Network requests, EPG fetches, icon downloads, and update checks run on the background worker queue.
- The guide fetches EPG per visible channel on demand and caches results for the active login session. Channel icons are downloaded and decoded off the UI thread, then uploaded as D3D11 textures on the UI thread.
- `c_player` owns FFmpeg decode/presentation and WASAPI audio threads. It publishes a D3D11 texture that both the mini player and fullscreen views render.
- Player video is currently software decoded; D3D11VA hardware decode is not enabled yet.

## License

JakeTV is released under the [MIT License](LICENSE).

Bundled third-party components and their license texts are listed in [`installer/THIRD_PARTY_NOTICES.txt`](installer/THIRD_PARTY_NOTICES.txt) and `installer/licenses/`. FFmpeg libraries are dynamically linked under LGPL 2.1 or later.
