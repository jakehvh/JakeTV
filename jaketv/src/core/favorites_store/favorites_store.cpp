#include "favorites_store.hpp"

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

	std::string c_favorites_store::profile_key( const xtream::account_t& account )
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

	void c_favorites_store::load( )
	{
		if ( this->m_loaded )
			return;

		this->m_loaded = true;
		std::ifstream file( config_file_path( "favorites.json" ).c_str( ), std::ios::binary );
		if ( !file.is_open( ) )
			return;

		const std::string body( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >( ) );
		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) || !root.is_object( ) )
			return;

		const auto profiles = root.find( "profiles" );
		if ( profiles == root.end( ) || !profiles->is_object( ) )
			return;

		const auto parse_ids = [ ]( const nlohmann::json& value ) -> std::set< int >
		{
			std::set< int > ids{ };
			if ( !value.is_array( ) )
				return ids;

			for ( const nlohmann::json& entry : value )
			{
				if ( !entry.is_number_integer( ) )
					continue;

				const std::int64_t stream_id = entry.get< std::int64_t >( );
				if ( stream_id > 0 && stream_id <= 2147483647 )
					ids.insert( static_cast< int >( stream_id ) );
			}

			return ids;
		};

		for ( auto it = profiles->begin( ); it != profiles->end( ); ++it )
		{
			if ( it.value( ).is_array( ) )
			{
				std::set< int > ids = parse_ids( it.value( ) );
				if ( !ids.empty( ) )
					this->m_profiles[ it.key( ) ] = std::move( ids );
				continue;
			}

			if ( !it.value( ).is_object( ) )
				continue;

			const auto live = it.value( ).find( "live" );
			if ( live != it.value( ).end( ) )
			{
				std::set< int > ids = parse_ids( *live );
				if ( !ids.empty( ) )
					this->m_profiles[ it.key( ) ] = std::move( ids );
			}

			const auto movies = it.value( ).find( "movies" );
			if ( movies != it.value( ).end( ) )
			{
				std::set< int > ids = parse_ids( *movies );
				if ( !ids.empty( ) )
					this->m_movie_profiles[ it.key( ) ] = std::move( ids );
			}

			const auto series = it.value( ).find( "series" );
			if ( series != it.value( ).end( ) )
			{
				std::set< int > ids = parse_ids( *series );
				if ( !ids.empty( ) )
					this->m_series_profiles[ it.key( ) ] = std::move( ids );
			}
		}
	}

	bool c_favorites_store::save( ) const
	{
		nlohmann::json root = nlohmann::json::object( );
		root[ "profiles" ] = nlohmann::json::object( );
		std::set< std::string > keys{ };
		for ( const auto& pair : this->m_profiles )
			keys.insert( pair.first );
		for ( const auto& pair : this->m_movie_profiles )
			keys.insert( pair.first );
		for ( const auto& pair : this->m_series_profiles )
			keys.insert( pair.first );

		for ( const std::string& key : keys )
		{
			const auto live_it = this->m_profiles.find( key );
			const auto movie_it = this->m_movie_profiles.find( key );
			const auto series_it = this->m_series_profiles.find( key );
			const bool has_live = live_it != this->m_profiles.end( ) && !live_it->second.empty( );
			const bool has_movies = movie_it != this->m_movie_profiles.end( ) && !movie_it->second.empty( );
			const bool has_series = series_it != this->m_series_profiles.end( ) && !series_it->second.empty( );
			if ( !has_live && !has_movies && !has_series )
				continue;

			if ( !has_movies && !has_series )
			{
				nlohmann::json values = nlohmann::json::array( );
				for ( const int stream_id : live_it->second )
					values.push_back( stream_id );
				root[ "profiles" ][ key ] = std::move( values );
				continue;
			}

			nlohmann::json item = nlohmann::json::object( );
			nlohmann::json live = nlohmann::json::array( );
			if ( has_live )
			{
				for ( const int stream_id : live_it->second )
					live.push_back( stream_id );
			}
			nlohmann::json movies = nlohmann::json::array( );
			if ( has_movies )
			{
				for ( const int stream_id : movie_it->second )
					movies.push_back( stream_id );
			}
			nlohmann::json series = nlohmann::json::array( );
			if ( has_series )
			{
				for ( const int series_id : series_it->second )
					series.push_back( series_id );
			}
			item[ "live" ] = std::move( live );
			item[ "movies" ] = std::move( movies );
			item[ "series" ] = std::move( series );
			root[ "profiles" ][ key ] = std::move( item );
		}

		const std::string path = config_file_path( "favorites.json" );
		ensure_config_parent_directory( path );

		std::ofstream file( path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << root.dump( 2 );
		return file.good( );
	}

	const std::set< int >& c_favorites_store::favorites( const xtream::account_t& account )
	{
		static const std::set< int > empty{ };
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return empty;

		this->load( );
		const auto it = this->m_profiles.find( key );
		if ( it == this->m_profiles.end( ) )
			return empty;

		return it->second;
	}

	const std::set< int >& c_favorites_store::movie_favorites( const xtream::account_t& account )
	{
		static const std::set< int > empty{ };
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return empty;

		this->load( );
		const auto it = this->m_movie_profiles.find( key );
		if ( it == this->m_movie_profiles.end( ) )
			return empty;

		return it->second;
	}

	const std::set< int >& c_favorites_store::series_favorites( const xtream::account_t& account )
	{
		static const std::set< int > empty{ };
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return empty;

		this->load( );
		const auto it = this->m_series_profiles.find( key );
		if ( it == this->m_series_profiles.end( ) )
			return empty;

		return it->second;
	}

	bool c_favorites_store::toggle( const xtream::account_t& account, int stream_id )
	{
		if ( stream_id <= 0 )
			return false;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return false;

		this->load( );
		std::set< int >& ids = this->m_profiles[ key ];
		const auto it = ids.find( stream_id );
		if ( it != ids.end( ) )
		{
			ids.erase( it );
			if ( ids.empty( ) )
				this->m_profiles.erase( key );
			this->save( );
			return false;
		}

		ids.insert( stream_id );
		this->save( );
		return true;
	}

	bool c_favorites_store::toggle_movie( const xtream::account_t& account, int stream_id )
	{
		if ( stream_id <= 0 )
			return false;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return false;

		this->load( );
		std::set< int >& ids = this->m_movie_profiles[ key ];
		const auto it = ids.find( stream_id );
		if ( it != ids.end( ) )
		{
			ids.erase( it );
			if ( ids.empty( ) )
				this->m_movie_profiles.erase( key );
			this->save( );
			return false;
		}

		ids.insert( stream_id );
		this->save( );
		return true;
	}

	bool c_favorites_store::toggle_series( const xtream::account_t& account, int series_id )
	{
		if ( series_id <= 0 )
			return false;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return false;

		this->load( );
		std::set< int >& ids = this->m_series_profiles[ key ];
		const auto it = ids.find( series_id );
		if ( it != ids.end( ) )
		{
			ids.erase( it );
			if ( ids.empty( ) )
				this->m_series_profiles.erase( key );
			this->save( );
			return false;
		}

		ids.insert( series_id );
		this->save( );
		return true;
	}

	void c_favorites_store::remove_account( const xtream::account_t& account )
	{
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		const bool live_removed = this->m_profiles.erase( key ) > 0;
		const bool movie_removed = this->m_movie_profiles.erase( key ) > 0;
		const bool series_removed = this->m_series_profiles.erase( key ) > 0;
		if ( live_removed || movie_removed || series_removed )
			this->save( );
	}
}
