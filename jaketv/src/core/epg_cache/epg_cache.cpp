#include "epg_cache.hpp"

#include "../../utils/dependencies/config/config.hpp"
#include "../../utils/dependencies/json/json.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace jaketv
{
	static constexpr std::int64_t epg_cache_ttl_seconds = 3600;

	static char lower_ascii( char c )
	{
		return c >= 'A' && c <= 'Z' ? static_cast< char >( c - 'A' + 'a' ) : c;
	}

	static std::string profile_key( const xtream::account_t& account )
	{
		if ( account.m_host.empty( ) || account.m_username.empty( ) )
			return std::string( );

		std::string host = account.m_host;
		const std::size_t scheme = host.find( "://" );
		if ( scheme != std::string::npos )
			host.erase( 0, scheme + 3 );

		while ( !host.empty( ) && ( host.back( ) == '/' || host.back( ) == '\\' ) )
			host.pop_back( );

		for ( char& c : host )
			c = lower_ascii( c );

		if ( host.empty( ) )
			return std::string( );

		std::string key = host;
		if ( account.m_port > 0 )
			key += ":" + std::to_string( account.m_port );
		key += "|" + account.m_username;
		return key;
	}

	static bool parse_stream_id( const std::string& text, int& stream_id )
	{
		if ( text.empty( ) )
			return false;

		char* end = nullptr;
		const long long value = std::strtoll( text.c_str( ), &end, 10 );
		if ( end == text.c_str( ) || end == nullptr || *end != '\0' || value <= 0 || value > 2147483647 )
			return false;

		stream_id = static_cast< int >( value );
		return true;
	}

	static bool fresh_timestamp( std::int64_t fetched_at, std::int64_t now )
	{
		if ( fetched_at <= 0 || fetched_at > now )
			return false;

		return now - fetched_at <= epg_cache_ttl_seconds;
	}

	static std::string json_string( const nlohmann::json& object, const char* key )
	{
		const auto it = object.find( key );
		if ( it == object.end( ) || !it->is_string( ) )
			return std::string( );

		return it->get< std::string >( );
	}

	void c_epg_cache::load( )
	{
		if ( this->m_loaded )
			return;

		this->m_loaded = true;
		std::ifstream file( config_file_path( "epg_cache.json" ).c_str( ), std::ios::binary );
		if ( !file.is_open( ) )
			return;

		const std::string body( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >( ) );
		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) || !root.is_object( ) )
			return;

		const auto profiles = root.find( "profiles" );
		if ( profiles == root.end( ) || !profiles->is_object( ) )
			return;

		const std::int64_t now = static_cast< std::int64_t >( std::time( nullptr ) );
		for ( auto profile = profiles->begin( ); profile != profiles->end( ); ++profile )
		{
			if ( !profile.value( ).is_object( ) )
				continue;

			std::map< int, epg_cache_entry_t > entries{ };
			for ( auto stream = profile.value( ).begin( ); stream != profile.value( ).end( ); ++stream )
			{
				int stream_id = 0;
				if ( !parse_stream_id( stream.key( ), stream_id ) || !stream.value( ).is_object( ) )
					continue;

				const auto fetched = stream.value( ).find( "fetched_at" );
				const auto programs = stream.value( ).find( "programs" );
				if ( fetched == stream.value( ).end( ) || !fetched->is_number_integer( ) || programs == stream.value( ).end( ) || !programs->is_array( ) )
					continue;

				const std::int64_t fetched_at = fetched->get< std::int64_t >( );
				if ( !fresh_timestamp( fetched_at, now ) )
					continue;

				epg_cache_entry_t entry{ };
				entry.m_fetched_at = fetched_at;
				for ( const nlohmann::json& item : *programs )
				{
					if ( !item.is_object( ) )
						continue;

					const auto start = item.find( "start" );
					const auto stop = item.find( "stop" );
					if ( start == item.end( ) || !start->is_number_integer( ) || stop == item.end( ) || !stop->is_number_integer( ) )
						continue;

					xtream::epg_program_t program{ };
					program.m_start = start->get< std::int64_t >( );
					program.m_stop = stop->get< std::int64_t >( );
					program.m_title = json_string( item, "title" );
					program.m_description = json_string( item, "description" );
					entry.m_programs.push_back( std::move( program ) );
				}

				entries[ stream_id ] = std::move( entry );
			}

			if ( !entries.empty( ) )
				this->m_profiles[ profile.key( ) ] = std::move( entries );
		}
	}

	bool c_epg_cache::save( ) const
	{
		const std::int64_t now = static_cast< std::int64_t >( std::time( nullptr ) );
		nlohmann::json root = nlohmann::json::object( );
		root[ "profiles" ] = nlohmann::json::object( );

		for ( const auto& [ key, entries ] : this->m_profiles )
		{
			nlohmann::json profile = nlohmann::json::object( );
			for ( const auto& [ stream_id, entry ] : entries )
			{
				if ( !fresh_timestamp( entry.m_fetched_at, now ) )
					continue;

				nlohmann::json programs = nlohmann::json::array( );
				for ( const xtream::epg_program_t& program : entry.m_programs )
				{
					nlohmann::json item = nlohmann::json::object( );
					item[ "start" ] = program.m_start;
					item[ "stop" ] = program.m_stop;
					item[ "title" ] = program.m_title;
					item[ "description" ] = program.m_description;
					programs.push_back( std::move( item ) );
				}

				nlohmann::json item = nlohmann::json::object( );
				item[ "fetched_at" ] = entry.m_fetched_at;
				item[ "programs" ] = std::move( programs );
				profile[ std::to_string( stream_id ) ] = std::move( item );
			}

			if ( !profile.empty( ) )
				root[ "profiles" ][ key ] = std::move( profile );
		}

		const std::string path = config_file_path( "epg_cache.json" );
		ensure_config_parent_directory( path );

		std::ofstream file( path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << root.dump( );
		return file.good( );
	}

	bool c_epg_cache::lookup( const xtream::account_t& account, int stream_id, std::vector< xtream::epg_program_t >& programs )
	{
		this->load( );
		const std::string key = profile_key( account );
		if ( key.empty( ) || stream_id <= 0 )
			return false;

		const auto profile = this->m_profiles.find( key );
		if ( profile == this->m_profiles.end( ) )
			return false;

		const auto it = profile->second.find( stream_id );
		if ( it == profile->second.end( ) )
			return false;

		const std::int64_t now = static_cast< std::int64_t >( std::time( nullptr ) );
		if ( !fresh_timestamp( it->second.m_fetched_at, now ) )
			return false;

		programs = it->second.m_programs;
		return true;
	}

	void c_epg_cache::store( const xtream::account_t& account, int stream_id, const std::vector< xtream::epg_program_t >& programs )
	{
		if ( stream_id <= 0 )
			return;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		epg_cache_entry_t& entry = this->m_profiles[ key ][ stream_id ];
		entry.m_fetched_at = static_cast< std::int64_t >( std::time( nullptr ) );
		entry.m_programs = programs;
		this->m_dirty = true;
	}

	void c_epg_cache::flush( )
	{
		if ( !this->m_loaded || !this->m_dirty )
			return;

		if ( this->save( ) )
			this->m_dirty = false;
	}

	void c_epg_cache::clear( )
	{
		this->m_loaded = true;
		this->m_profiles.clear( );
		this->m_dirty = false;
		std::remove( config_file_path( "epg_cache.json" ).c_str( ) );
	}

	void c_epg_cache::erase_account( const xtream::account_t& account )
	{
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		if ( this->m_profiles.erase( key ) > 0 )
		{
			this->m_dirty = true;
			this->flush( );
		}
	}

	void c_epg_cache::clear_account( const xtream::account_t& account )
	{
		this->erase_account( account );
	}

	void c_epg_cache::remove_account( const xtream::account_t& account )
	{
		this->erase_account( account );
	}
}
