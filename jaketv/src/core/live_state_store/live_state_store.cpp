#include "live_state_store.hpp"

#include "../../utils/dependencies/config/config.hpp"
#include "../../utils/dependencies/json/json.hpp"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace jaketv
{
	static char lower_ascii( char c )
	{
		return c >= 'A' && c <= 'Z' ? static_cast< char >( c - 'A' + 'a' ) : c;
	}

	static std::string json_string( const nlohmann::json& object, const char* key )
	{
		const auto it = object.find( key );
		if ( it == object.end( ) || !it->is_string( ) )
			return std::string( );

		return it->get< std::string >( );
	}

	static bool json_bool( const nlohmann::json& object, const char* key, bool fallback )
	{
		const auto it = object.find( key );
		if ( it == object.end( ) || !it->is_boolean( ) )
			return fallback;

		return it->get< bool >( );
	}

	static int json_int( const nlohmann::json& object, const char* key, int fallback )
	{
		const auto it = object.find( key );
		if ( it == object.end( ) || !it->is_number_integer( ) )
			return fallback;

		const std::int64_t value = it->get< std::int64_t >( );
		if ( value < -2147483647 || value > 2147483647 )
			return fallback;

		return static_cast< int >( value );
	}

	std::string c_live_state_store::profile_key( const xtream::account_t& account )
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

	bool c_live_state_store::is_empty( const live_profile_state_t& state )
	{
		return state.m_last_channel <= 0
			&& !state.m_player_open
			&& state.m_category_id.empty( )
			&& !state.m_favorites_only
			&& !state.m_search_programs
			&& state.m_search.empty( );
	}

	void c_live_state_store::load( )
	{
		if ( this->m_loaded )
			return;

		this->m_loaded = true;
		std::ifstream file( config_file_path( "live_state.json" ).c_str( ), std::ios::binary );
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

			live_profile_state_t state{ };
			state.m_last_channel = json_int( it.value( ), "last_channel", 0 );
			if ( state.m_last_channel < 0 )
				state.m_last_channel = 0;
			state.m_player_open = json_bool( it.value( ), "player_open", false );
			state.m_category_id = json_string( it.value( ), "category_id" );
			state.m_favorites_only = json_bool( it.value( ), "favorites_only", false );
			state.m_search_programs = json_bool( it.value( ), "search_programs", false );
			state.m_search = json_string( it.value( ), "search" );

			if ( !is_empty( state ) )
				this->m_profiles[ it.key( ) ] = std::move( state );
		}
	}

	bool c_live_state_store::save( ) const
	{
		nlohmann::json root = nlohmann::json::object( );
		root[ "profiles" ] = nlohmann::json::object( );

		for ( const auto& [ key, state ] : this->m_profiles )
		{
			if ( is_empty( state ) )
				continue;

			nlohmann::json item = nlohmann::json::object( );
			item[ "last_channel" ] = state.m_last_channel;
			item[ "player_open" ] = state.m_player_open;
			item[ "category_id" ] = state.m_category_id;
			item[ "favorites_only" ] = state.m_favorites_only;
			item[ "search_programs" ] = state.m_search_programs;
			item[ "search" ] = state.m_search;
			root[ "profiles" ][ key ] = std::move( item );
		}

		const std::string path = config_file_path( "live_state.json" );
		ensure_config_parent_directory( path );

		std::ofstream file( path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << root.dump( 2 );
		return file.good( );
	}

	live_profile_state_t c_live_state_store::get( const xtream::account_t& account )
	{
		this->load( );
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return live_profile_state_t{ };

		const auto it = this->m_profiles.find( key );
		if ( it == this->m_profiles.end( ) )
			return live_profile_state_t{ };

		return it->second;
	}

	void c_live_state_store::set_channel( const xtream::account_t& account, int stream_id, bool open )
	{
		if ( stream_id < 0 )
			return;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		const live_profile_state_t empty{ };
		live_profile_state_t state = empty;
		const auto existing = this->m_profiles.find( key );
		if ( existing != this->m_profiles.end( ) )
			state = existing->second;

		if ( state.m_last_channel == stream_id && state.m_player_open == open )
			return;

		state.m_last_channel = stream_id;
		state.m_player_open = open;
		if ( is_empty( state ) )
			this->m_profiles.erase( key );
		else
			this->m_profiles[ key ] = std::move( state );

		this->save( );
	}

	void c_live_state_store::set_filters( const xtream::account_t& account, const std::string& category_id, bool favorites_only, bool search_programs, const std::string& search )
	{
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		const live_profile_state_t empty{ };
		live_profile_state_t state = empty;
		const auto existing = this->m_profiles.find( key );
		if ( existing != this->m_profiles.end( ) )
			state = existing->second;

		if ( state.m_category_id == category_id && state.m_favorites_only == favorites_only && state.m_search_programs == search_programs && state.m_search == search )
			return;

		state.m_category_id = category_id;
		state.m_favorites_only = favorites_only;
		state.m_search_programs = search_programs;
		state.m_search = search;
		if ( is_empty( state ) )
			this->m_profiles.erase( key );
		else
			this->m_profiles[ key ] = std::move( state );

		this->save( );
	}

	void c_live_state_store::remove_account( const xtream::account_t& account )
	{
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		if ( this->m_profiles.erase( key ) > 0 )
			this->save( );
	}
}
