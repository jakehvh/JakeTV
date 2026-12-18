#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "update_checker.hpp"

#include "../../version.hpp"
#include "../../worker/worker.hpp"
#include "../../utils/dependencies/http/http.hpp"
#include "../../utils/dependencies/json/json.hpp"

#include <windows.h>
#include <shellapi.h>

#include <cctype>
#include <cstddef>
#include <string>

namespace jaketv
{
	static const char* default_manifest_url = "https://github.com/jakehvh/JakeTV/releases/latest/download/latest.json";

	static std::string manifest_url( )
	{
		char buffer[ 1024 ]{ };
		const DWORD length = GetEnvironmentVariableA( "JAKETV_UPDATE_URL", buffer, static_cast< DWORD >( sizeof( buffer ) ) );
		if ( length > 0 && length < sizeof( buffer ) )
			return std::string( buffer, length );

		return default_manifest_url;
	}

	static bool parse_version( const std::string& text, int& major, int& minor, int& patch )
	{
		major = 0;
		minor = 0;
		patch = 0;

		std::size_t i = 0;
		if ( i < text.size( ) && ( text[ i ] == 'v' || text[ i ] == 'V' ) )
			i++;

		int parts[ 3 ]{ 0, 0, 0 };
		int count = 0;
		while ( i < text.size( ) && count < 3 )
		{
			if ( !std::isdigit( static_cast< unsigned char >( text[ i ] ) ) )
				return false;

			int value = 0;
			while ( i < text.size( ) && std::isdigit( static_cast< unsigned char >( text[ i ] ) ) )
			{
				value = value * 10 + ( text[ i ] - '0' );
				if ( value > 999999 )
					return false;
				i++;
			}

			parts[ count ] = value;
			count++;

			if ( i < text.size( ) && text[ i ] == '.' && count < 3 )
			{
				i++;
				continue;
			}

			break;
		}

		if ( count == 0 )
			return false;

		if ( i < text.size( ) && text[ i ] != '-' && text[ i ] != '+' && !std::isspace( static_cast< unsigned char >( text[ i ] ) ) )
			return false;

		major = parts[ 0 ];
		minor = parts[ 1 ];
		patch = parts[ 2 ];
		return true;
	}

	static bool is_newer_version( int remote_major, int remote_minor, int remote_patch, int local_major, int local_minor, int local_patch )
	{
		if ( remote_major != local_major )
			return remote_major > local_major;
		if ( remote_minor != local_minor )
			return remote_minor > local_minor;

		return remote_patch > local_patch;
	}

	static bool is_http_url( const std::string& url )
	{
		return url.rfind( "https://", 0 ) == 0 || url.rfind( "http://", 0 ) == 0;
	}

	void c_updater::check( bool manual )
	{
		{
			std::lock_guard< std::mutex > lock( this->m_mutex );
			if ( this->m_state == e_update_state::update_checking )
			{
				if ( manual )
					this->m_manual = true;
				return;
			}

			this->m_state = e_update_state::update_checking;
			this->m_manual = manual;
			this->m_popup_requested = false;
			this->m_error.clear( );
			this->m_info = update_info_t{ };
		}

		worker.submit( [ this ]
		{
			const std::string url = manifest_url( );
			const http_response_t response = http_get( url );
			worker.post( [ this, response ]
			{
				this->on_response( response.m_body, response.m_status, response.m_ok ? std::string{ } : response.m_error );
			} );
		} );
	}

	void c_updater::on_response( const std::string& body, long status, const std::string& request_error )
	{
		e_update_state result_state = e_update_state::update_failed;
		update_info_t result_info{ };
		std::string result_error{ };

		if ( !request_error.empty( ) )
			result_error = request_error;
		else if ( status != 200 )
			result_error = "HTTP " + std::to_string( status );
		else
		{
			const nlohmann::json document = nlohmann::json::parse( body, nullptr, false );
			if ( document.is_discarded( ) || !document.is_object( ) )
				result_error = "Invalid update manifest";
			else
			{
				const auto version_it = document.find( "version" );
				const auto url_it = document.find( "url" );
				if ( version_it == document.end( ) || !version_it->is_string( ) || url_it == document.end( ) || !url_it->is_string( ) )
					result_error = "Invalid update manifest";
				else
				{
					result_info.m_version = version_it->get< std::string >( );
					result_info.m_url = url_it->get< std::string >( );
					const auto notes_it = document.find( "notes" );
					if ( notes_it != document.end( ) && notes_it->is_string( ) )
						result_info.m_notes = notes_it->get< std::string >( );
					const auto sha_it = document.find( "sha256" );
					if ( sha_it != document.end( ) && sha_it->is_string( ) )
						result_info.m_sha256 = sha_it->get< std::string >( );
					const auto size_it = document.find( "size" );
					if ( size_it != document.end( ) && size_it->is_number_unsigned( ) )
						result_info.m_size = size_it->get< std::uint64_t >( );

					int remote_major = 0;
					int remote_minor = 0;
					int remote_patch = 0;
					int local_major = 0;
					int local_minor = 0;
					int local_patch = 0;
					if ( !is_http_url( result_info.m_url ) )
						result_error = "Invalid update download URL";
					else if ( !parse_version( result_info.m_version, remote_major, remote_minor, remote_patch ) || !parse_version( JAKETV_VERSION_STRING, local_major, local_minor, local_patch ) )
						result_error = "Invalid update version";
					else if ( is_newer_version( remote_major, remote_minor, remote_patch, local_major, local_minor, local_patch ) )
						result_state = e_update_state::update_available;
					else
						result_state = e_update_state::update_up_to_date;
				}
			}
		}

		std::lock_guard< std::mutex > lock( this->m_mutex );
		this->m_state = result_state;
		this->m_info = result_info;
		this->m_error = result_error;
		if ( this->m_manual || result_state == e_update_state::update_available )
			this->m_popup_requested = true;
	}

	bool c_updater::popup_requested( )
	{
		std::lock_guard< std::mutex > lock( this->m_mutex );
		const bool requested = this->m_popup_requested;
		this->m_popup_requested = false;
		return requested;
	}

	bool c_updater::open_download( ) const
	{
		std::string url{ };
		{
			std::lock_guard< std::mutex > lock( this->m_mutex );
			url = this->m_info.m_url;
		}

		if ( !is_http_url( url ) )
			return false;

		const int length = MultiByteToWideChar( CP_UTF8, 0, url.c_str( ), static_cast< int >( url.size( ) ), nullptr, 0 );
		if ( length <= 0 )
			return false;

		std::wstring wide( static_cast< std::size_t >( length ), L'\0' );
		MultiByteToWideChar( CP_UTF8, 0, url.c_str( ), static_cast< int >( url.size( ) ), &wide[ 0 ], length );

		const HINSTANCE result = ShellExecuteW( nullptr, L"open", wide.c_str( ), nullptr, nullptr, SW_SHOWNORMAL );
		return reinterpret_cast< std::intptr_t >( result ) > 32;
	}

	e_update_state c_updater::state( ) const
	{
		std::lock_guard< std::mutex > lock( this->m_mutex );
		return this->m_state;
	}

	update_info_t c_updater::info( ) const
	{
		std::lock_guard< std::mutex > lock( this->m_mutex );
		return this->m_info;
	}

	std::string c_updater::error( ) const
	{
		std::lock_guard< std::mutex > lock( this->m_mutex );
		return this->m_error;
	}
}
