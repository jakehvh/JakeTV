#include "config.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace jaketv
{
	std::string config_file_path( const std::string& file_name )
	{
		char appdata[ MAX_PATH ]{ };
		const DWORD length = GetEnvironmentVariableA( "APPDATA", appdata, static_cast< DWORD >( sizeof( appdata ) ) );
		if ( length == 0 || length >= static_cast< DWORD >( sizeof( appdata ) ) )
			return file_name;

		return std::string( appdata, length ) + "\\JakeTV\\" + file_name;
	}

	void ensure_config_parent_directory( const std::string& path )
	{
		const std::size_t slash = path.find_last_of( "\\/" );
		if ( slash == std::string::npos )
			return;

		CreateDirectoryA( path.substr( 0, slash ).c_str( ), nullptr );
	}

	c_config::c_config( const std::string& file_name )
		: m_path( config_file_path( file_name ) ), m_data( nlohmann::json::object( ) )
	{
	}

	const std::string& c_config::path( ) const
	{
		return this->m_path;
	}

	bool c_config::load( )
	{
		std::ifstream file( this->m_path.c_str( ), std::ios::binary );
		if ( !file.is_open( ) )
			return false;

		const std::string body( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >( ) );
		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) || !root.is_object( ) )
			return false;

		this->m_data = root;
		return true;
	}

	bool c_config::save( ) const
	{
		ensure_config_parent_directory( this->m_path );

		std::ofstream file( this->m_path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << this->m_data.dump( 2 );
		return file.good( );
	}

	bool c_config::remove( ) const
	{
		return std::remove( this->m_path.c_str( ) ) == 0;
	}

	void c_config::clear( )
	{
		this->m_data = nlohmann::json::object( );
	}

	std::string c_config::get_string( const std::string& key, const std::string& fallback ) const
	{
		const auto it = this->m_data.find( key );
		if ( it == this->m_data.end( ) || !it->is_string( ) )
			return fallback;

		return it->get< std::string >( );
	}

	int c_config::get_int( const std::string& key, int fallback ) const
	{
		const auto it = this->m_data.find( key );
		if ( it == this->m_data.end( ) || !it->is_number_integer( ) )
			return fallback;

		return static_cast< int >( it->get< std::int64_t >( ) );
	}

	bool c_config::get_bool( const std::string& key, bool fallback ) const
	{
		const auto it = this->m_data.find( key );
		if ( it == this->m_data.end( ) || !it->is_boolean( ) )
			return fallback;

		return it->get< bool >( );
	}

	void c_config::set_string( const std::string& key, const std::string& value )
	{
		this->m_data[ key ] = value;
	}

	void c_config::set_int( const std::string& key, int value )
	{
		this->m_data[ key ] = value;
	}

	void c_config::set_bool( const std::string& key, bool value )
	{
		this->m_data[ key ] = value;
	}
}
