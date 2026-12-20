#include "movie_progress_store.hpp"

#include "../../utils/dependencies/config/config.hpp"
#include "../../utils/dependencies/json/json.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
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

	static double json_double( const nlohmann::json& object, const char* key, double fallback )
	{
		if ( !object.is_object( ) )
			return fallback;

		const auto it = object.find( key );
		if ( it == object.end( ) || it->is_null( ) )
			return fallback;

		if ( it->is_number( ) )
			return it->get< double >( );

		if ( it->is_string( ) )
		{
			const std::string value = it->get< std::string >( );
			if ( value.empty( ) )
				return fallback;

			char* end = nullptr;
			const double parsed = std::strtod( value.c_str( ), &end );
			if ( end != value.c_str( ) && std::isfinite( parsed ) )
				return parsed;
		}

		return fallback;
	}

	std::string c_movie_progress_store::profile_key( const xtream::account_t& account )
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

	void c_movie_progress_store::load( )
	{
		if ( this->m_loaded )
			return;

		this->m_loaded = true;
		std::ifstream file( config_file_path( "movie_progress.json" ).c_str( ), std::ios::binary );
		if ( !file.is_open( ) )
			return;

		const std::string body( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >( ) );
		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) || !root.is_object( ) )
			return;

		const auto profiles = root.find( "profiles" );
		if ( profiles == root.end( ) || !profiles->is_object( ) )
			return;

		for ( auto profile_it = profiles->begin( ); profile_it != profiles->end( ); ++profile_it )
		{
			if ( !profile_it.value( ).is_object( ) )
				continue;

			const auto movies = profile_it.value( ).find( "movies" );
			if ( movies == profile_it.value( ).end( ) || !movies->is_object( ) )
				continue;

			std::map< int, movie_progress_t > entries{ };
			for ( auto movie_it = movies->begin( ); movie_it != movies->end( ); ++movie_it )
			{
				if ( !movie_it.value( ).is_object( ) )
					continue;

				const int movie_id = std::atoi( movie_it.key( ).c_str( ) );
				if ( movie_id <= 0 )
					continue;

				movie_progress_t progress{ };
				progress.m_position = json_double( movie_it.value( ), "position", 0.0 );
				progress.m_duration = json_double( movie_it.value( ), "duration", 0.0 );
				const double updated = json_double( movie_it.value( ), "updated", 0.0 );
				progress.m_updated = std::isfinite( updated ) && updated > 0.0 ? static_cast< std::int64_t >( updated ) : 0;
				if ( !std::isfinite( progress.m_position ) || progress.m_position <= 0.0 )
					continue;
				if ( !std::isfinite( progress.m_duration ) || progress.m_duration < 0.0 )
					progress.m_duration = 0.0;

				entries[ movie_id ] = progress;
			}

			if ( !entries.empty( ) )
				this->m_profiles[ profile_it.key( ) ] = std::move( entries );
		}
	}

	bool c_movie_progress_store::save( ) const
	{
		nlohmann::json root = nlohmann::json::object( );
		root[ "profiles" ] = nlohmann::json::object( );

		for ( const auto& profile_pair : this->m_profiles )
		{
			if ( profile_pair.second.empty( ) )
				continue;

			nlohmann::json item = nlohmann::json::object( );
			nlohmann::json movies = nlohmann::json::object( );
			for ( const auto& movie_pair : profile_pair.second )
			{
				const movie_progress_t& progress = movie_pair.second;
				if ( progress.m_position <= 0.0 )
					continue;

				nlohmann::json entry = nlohmann::json::object( );
				entry[ "position" ] = progress.m_position;
				entry[ "duration" ] = progress.m_duration;
				entry[ "updated" ] = progress.m_updated;
				movies[ std::to_string( movie_pair.first ) ] = std::move( entry );
			}

			if ( movies.empty( ) )
				continue;

			item[ "movies" ] = std::move( movies );
			root[ "profiles" ][ profile_pair.first ] = std::move( item );
		}

		const std::string path = config_file_path( "movie_progress.json" );
		ensure_config_parent_directory( path );

		std::ofstream file( path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << root.dump( 2 );
		return file.good( );
	}

	movie_progress_t c_movie_progress_store::get( const xtream::account_t& account, int movie_id )
	{
		if ( movie_id <= 0 )
			return movie_progress_t{ };

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return movie_progress_t{ };

		this->load( );
		const auto profile_it = this->m_profiles.find( key );
		if ( profile_it == this->m_profiles.end( ) )
			return movie_progress_t{ };

		const auto movie_it = profile_it->second.find( movie_id );
		if ( movie_it == profile_it->second.end( ) )
			return movie_progress_t{ };

		return movie_it->second;
	}

	const std::map< int, movie_progress_t >* c_movie_progress_store::entries( const xtream::account_t& account )
	{
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return nullptr;

		this->load( );
		const auto profile_it = this->m_profiles.find( key );
		if ( profile_it == this->m_profiles.end( ) )
			return nullptr;

		return &profile_it->second;
	}

	std::uint64_t c_movie_progress_store::version( ) const
	{
		return this->m_version;
	}

	void c_movie_progress_store::set( const xtream::account_t& account, int movie_id, double position, double duration )
	{
		if ( movie_id <= 0 )
			return;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		if ( !std::isfinite( position ) || position <= 0.5 )
		{
			this->remove( account, movie_id );
			return;
		}

		if ( !std::isfinite( duration ) || duration < 0.0 )
			duration = 0.0;

		movie_progress_t& progress = this->m_profiles[ key ][ movie_id ];
		progress.m_position = position;
		progress.m_duration = duration;
		progress.m_updated = static_cast< std::int64_t >( std::time( nullptr ) );
		this->m_version++;
		this->save( );
	}

	void c_movie_progress_store::remove( const xtream::account_t& account, int movie_id )
	{
		if ( movie_id <= 0 )
			return;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		const auto profile_it = this->m_profiles.find( key );
		if ( profile_it == this->m_profiles.end( ) )
			return;

		if ( profile_it->second.erase( movie_id ) == 0 )
			return;

		if ( profile_it->second.empty( ) )
			this->m_profiles.erase( profile_it );
		this->m_version++;
		this->save( );
	}

	void c_movie_progress_store::remove_account( const xtream::account_t& account )
	{
		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		if ( this->m_profiles.erase( key ) > 0 )
		{
			this->m_version++;
			this->save( );
		}
	}
}
