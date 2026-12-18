#pragma once

#include <windows.h>
#include <iostream>

#include "dependencies/d3d11-window/d3d11-window.hpp"
#include "dependencies/json/json.hpp"

#ifdef _DEBUG
#define LOG(...) printf(__VA_ARGS__)
#else
#define LOG(...)
#endif

namespace jaketv::utils
{
	inline void throw_error( const char* fmt, ... )
	{
		MessageBoxA( nullptr, "d", "JakeTV: Error!", MB_ICONERROR | MB_OK );
	}

	inline bool is_system_in_dark_mode( )
	{
		DWORD light_theme = 1;
		DWORD size = sizeof( light_theme );
		HKEY reg_key = nullptr;
		bool dark = false;

		if ( RegOpenKeyExW( HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &reg_key ) == ERROR_SUCCESS )
		{
			if ( RegQueryValueExW( reg_key, L"AppsUseLightTheme", nullptr, nullptr, reinterpret_cast< LPBYTE >( &light_theme ), &size ) == ERROR_SUCCESS )
				dark = ( light_theme == 0 );

			RegCloseKey( reg_key );
		}

		return dark;
	}
}