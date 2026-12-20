#include "channel_prefs_store.hpp"

#include "../../utils/dependencies/config/config.hpp"
#include "../../utils/dependencies/json/json.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace jaketv
{
	static char lower_ascii_char( char c )
	{
		return c >= 'A' && c <= 'Z' ? static_cast< char >( c - 'A' + 'a' ) : c;
	}

	std::string c_channel_prefs_store::profile_key( const xtream::account_t& account )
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
			c = lower_ascii_char( c );

		if ( host.empty( ) )
			return std::string( );

		std::string key = host;
		if ( account.m_port > 0 )
			key += ":" + std::to_string( account.m_port );
		key += "|" + account.m_username;
		return key;
	}

	std::string c_channel_prefs_store::normalise_group( const std::string& group )
	{
		std::size_t first = 0;
		while ( first < group.size( ) && ( group[ first ] == ' ' || group[ first ] == '\t' || group[ first ] == '\r' || group[ first ] == '\n' ) )
			first++;

		std::size_t last = group.size( );
		while ( last > first && ( group[ last - 1 ] == ' ' || group[ last - 1 ] == '\t' || group[ last - 1 ] == '\r' || group[ last - 1 ] == '\n' ) )
			last--;

		std::string result{ };
		result.reserve( last - first );
		bool pending_space = false;
		for ( std::size_t i = first; i < last; i++ )
		{
			const char c = group[ i ];
			if ( c == ' ' || c == '\t' || c == '\r' || c == '\n' )
			{
				pending_space = !result.empty( );
				continue;
			}

			if ( pending_space )
			{
				result.push_back( ' ' );
				pending_space = false;
			}

			if ( result.size( ) < 32 )
				result.push_back( c );
		}

		return result;
	}

	bool c_channel_prefs_store::is_empty( const channel_profile_prefs_t& prefs )
	{
		return prefs.m_hidden.empty( ) && prefs.m_pinned.empty( ) && prefs.m_groups.empty( );
	}

	void c_channel_prefs_store::load( )
	{
		if ( this->m_loaded )
			return;

		this->m_loaded = true;
		std::ifstream file( config_file_path( "channel_prefs.json" ).c_str( ), std::ios::binary );
		if ( !file.is_open( ) )
			return;

		const std::string body( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >( ) );
		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) || !root.is_object( ) )
			return;

		const auto profiles = root.find( "profiles" );
		if ( profiles == root.end( ) || !profiles->is_object( ) )
			return;

		for ( auto it = profiles->begin( ); it != profiles->end( ); ++it )
		{
			if ( !it.value( ).is_object( ) )
				continue;

			channel_profile_prefs_t prefs{ };
			const nlohmann::json& value = it.value( );

			const auto hidden = value.find( "hidden" );
			if ( hidden != value.end( ) && hidden->is_array( ) )
			{
				for ( const nlohmann::json& entry : *hidden )
				{
					if ( !entry.is_number_integer( ) )
						continue;
					const std::int64_t stream_id = entry.get< std::int64_t >( );
					if ( stream_id > 0 && stream_id <= 2147483647 )
						prefs.m_hidden.insert( static_cast< int >( stream_id ) );
				}
			}

			const auto pinned = value.find( "pinned" );
			if ( pinned != value.end( ) && pinned->is_array( ) )
			{
				for ( const nlohmann::json& entry : *pinned )
				{
					if ( !entry.is_number_integer( ) )
						continue;
					const std::int64_t stream_id = entry.get< std::int64_t >( );
					if ( stream_id <= 0 || stream_id > 2147483647 )
						continue;
					const int id = static_cast< int >( stream_id );
					if ( std::find( prefs.m_pinned.begin( ), prefs.m_pinned.end( ), id ) == prefs.m_pinned.end( ) )
						prefs.m_pinned.push_back( id );
				}
			}

			const auto groups = value.find( "groups" );
			if ( groups != value.end( ) && groups->is_object( ) )
			{
				for ( auto group_it = groups->begin( ); group_it != groups->end( ); ++group_it )
				{
					if ( !group_it.value( ).is_string( ) )
						continue;
					const int stream_id = std::atoi( group_it.key( ).c_str( ) );
					if ( stream_id <= 0 )
						continue;
					const std::string group = normalise_group( group_it.value( ).get< std::string >( ) );
					if ( !group.empty( ) )
						prefs.m_groups[ stream_id ] = group;
				}
			}

			if ( !is_empty( prefs ) )
				this->m_profiles[ it.key( ) ] = std::move( prefs );
		}
	}

	bool c_channel_prefs_store::save( ) const
	{
		nlohmann::json root = nlohmann::json::object( );
		root[ "profiles" ] = nlohmann::json::object( );

		for ( const auto& [ key, prefs ] : this->m_profiles )
		{
			if ( is_empty( prefs ) )
				continue;

			nlohmann::json value = nlohmann::json::object( );
			nlohmann::json hidden = nlohmann::json::array( );
			for ( const int stream_id : prefs.m_hidden )
				hidden.push_back( stream_id );
			value[ "hidden" ] = std::move( hidden );

			nlohmann::json pinned = nlohmann::json::array( );
			for ( const int stream_id : prefs.m_pinned )
				pinned.push_back( stream_id );
			value[ "pinned" ] = std::move( pinned );

			nlohmann::json groups = nlohmann::json::object( );
			for ( const auto& [ stream_id, group ] : prefs.m_groups )
			{
				if ( !group.empty( ) )
					groups[ std::to_string( stream_id ) ] = group;
			}
			value[ "groups" ] = std::move( groups );

			root[ "profiles" ][ key ] = std::move( value );
		}

		const std::string path = config_file_path( "channel_prefs.json" );
		ensure_config_parent_directory( path );

		std::ofstream file( path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << root.dump( 2 );
		return file.good( );
	}

	const channel_profile_prefs_t& c_channel_prefs_store::prefs( const xtream::account_t& account )
	{
		static const channel_profile_prefs_t empty{ };
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return empty;

		this->load( );
		const auto it = this->m_profiles.find( key );
		if ( it == this->m_profiles.end( ) )
			return empty;

		return it->second;
	}

	bool c_channel_prefs_store::toggle_hidden( const xtream::account_t& account, int stream_id )
	{
		if ( stream_id <= 0 )
			return false;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return false;

		this->load( );
		channel_profile_prefs_t& prefs = this->m_profiles[ key ];
		const auto it = prefs.m_hidden.find( stream_id );
		bool hidden = false;
		if ( it != prefs.m_hidden.end( ) )
		{
			prefs.m_hidden.erase( it );
		}
		else
		{
			prefs.m_hidden.insert( stream_id );
			hidden = true;
		}

		this->save( );
		return hidden;
	}

	bool c_channel_prefs_store::toggle_pinned( const xtream::account_t& account, int stream_id )
	{
		if ( stream_id <= 0 )
			return false;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return false;

		this->load( );
		channel_profile_prefs_t& prefs = this->m_profiles[ key ];
		const auto it = std::find( prefs.m_pinned.begin( ), prefs.m_pinned.end( ), stream_id );
		bool pinned = false;
		if ( it != prefs.m_pinned.end( ) )
			prefs.m_pinned.erase( it );
		else
		{
			prefs.m_pinned.push_back( stream_id );
			pinned = true;
		}

		this->save( );
		return pinned;
	}

	bool c_channel_prefs_store::move_pinned( const xtream::account_t& account, int stream_id, int delta )
	{
		if ( stream_id <= 0 || delta == 0 )
			return false;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return false;

		this->load( );
		const auto profile_it = this->m_profiles.find( key );
		if ( profile_it == this->m_profiles.end( ) )
			return false;

		std::vector< int >& pinned = profile_it->second.m_pinned;
		const auto it = std::find( pinned.begin( ), pinned.end( ), stream_id );
		if ( it == pinned.end( ) )
			return false;

		const int index = static_cast< int >( std::distance( pinned.begin( ), it ) );
		const int target = index + delta;
		if ( target < 0 || target >= static_cast< int >( pinned.size( ) ) )
			return false;

		std::swap( pinned[ index ], pinned[ target ] );
		this->save( );
		return true;
	}

	void c_channel_prefs_store::set_group( const xtream::account_t& account, int stream_id, const std::string& group )
	{
		if ( stream_id <= 0 )
			return;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		channel_profile_prefs_t& prefs = this->m_profiles[ key ];
		const std::string value = normalise_group( group );
		if ( value.empty( ) )
			prefs.m_groups.erase( stream_id );
		else
			prefs.m_groups[ stream_id ] = value;

		this->save( );
	}

	void c_channel_prefs_store::remove_account( const xtream::account_t& account )
	{
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		if ( this->m_profiles.erase( key ) > 0 )
			this->save( );
	}
}
