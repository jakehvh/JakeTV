#include "series_progress_store.hpp"

#include "../../utils/dependencies/config/config.hpp"
#include "../../utils/dependencies/json/json.hpp"

#include <cmath>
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

	static int json_int( const nlohmann::json& object, const char* key, int fallback )
	{
		if ( !object.is_object( ) )
			return fallback;

		const auto it = object.find( key );
		if ( it == object.end( ) || it->is_null( ) )
			return fallback;

		if ( it->is_number_integer( ) )
			return it->get< int >( );
		if ( it->is_number_unsigned( ) )
			return static_cast< int >( it->get< std::uint64_t >( ) );

		if ( it->is_string( ) )
		{
			const std::string value = it->get< std::string >( );
			if ( value.empty( ) )
				return fallback;

			char* end = nullptr;
			const long parsed = std::strtol( value.c_str( ), &end, 10 );
			if ( end != value.c_str( ) )
				return static_cast< int >( parsed );
		}

		return fallback;
	}

	static std::string json_string( const nlohmann::json& object, const char* key )
	{
		if ( !object.is_object( ) )
			return std::string( );

		const auto it = object.find( key );
		if ( it == object.end( ) || !it->is_string( ) )
			return std::string( );

		return it->get< std::string >( );
	}

	std::string c_series_progress_store::profile_key( const xtream::account_t& account )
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

	void c_series_progress_store::load( )
	{
		if ( this->m_loaded )
			return;

		this->m_loaded = true;
		std::ifstream file( config_file_path( "series_progress.json" ).c_str( ), std::ios::binary );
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

			const auto series_list = profile_it.value( ).find( "series" );
			if ( series_list == profile_it.value( ).end( ) || !series_list->is_object( ) )
				continue;

			std::map< int, series_progress_t > entries{ };
			for ( auto series_it = series_list->begin( ); series_it != series_list->end( ); ++series_it )
			{
				if ( !series_it.value( ).is_object( ) )
					continue;

				const int series_id = std::atoi( series_it.key( ).c_str( ) );
				if ( series_id <= 0 )
					continue;

				series_progress_t progress{ };
				progress.m_series_id = series_id;
				progress.m_season = json_int( series_it.value( ), "season", 0 );
				progress.m_episode_num = json_int( series_it.value( ), "episode_num", 0 );
				progress.m_episode_id = json_int( series_it.value( ), "episode_id", 0 );
				progress.m_title = json_string( series_it.value( ), "title" );
				progress.m_position = json_double( series_it.value( ), "position", 0.0 );
				progress.m_duration = json_double( series_it.value( ), "duration", 0.0 );
				const double updated = json_double( series_it.value( ), "updated", 0.0 );
				progress.m_updated = std::isfinite( updated ) && updated > 0.0 ? static_cast< std::int64_t >( updated ) : 0;
				if ( !std::isfinite( progress.m_position ) || progress.m_position < 0.0 || progress.m_episode_id <= 0 )
					continue;
				if ( !std::isfinite( progress.m_duration ) || progress.m_duration < 0.0 )
					progress.m_duration = 0.0;

				entries[ series_id ] = std::move( progress );
			}

			if ( !entries.empty( ) )
				this->m_profiles[ profile_it.key( ) ] = std::move( entries );
		}
	}

	bool c_series_progress_store::save( ) const
	{
		nlohmann::json root = nlohmann::json::object( );
		root[ "profiles" ] = nlohmann::json::object( );

		for ( const auto& profile_pair : this->m_profiles )
		{
			if ( profile_pair.second.empty( ) )
				continue;

			nlohmann::json item = nlohmann::json::object( );
			nlohmann::json series = nlohmann::json::object( );
			for ( const auto& series_pair : profile_pair.second )
			{
				const series_progress_t& progress = series_pair.second;
				if ( progress.m_position < 0.0 || progress.m_episode_id <= 0 )
					continue;

				nlohmann::json entry = nlohmann::json::object( );
				entry[ "season" ] = progress.m_season;
				entry[ "episode_num" ] = progress.m_episode_num;
				entry[ "episode_id" ] = progress.m_episode_id;
				entry[ "title" ] = progress.m_title;
				entry[ "position" ] = progress.m_position;
				entry[ "duration" ] = progress.m_duration;
				entry[ "updated" ] = progress.m_updated;
				series[ std::to_string( series_pair.first ) ] = std::move( entry );
			}

			if ( series.empty( ) )
				continue;

			item[ "series" ] = std::move( series );
			root[ "profiles" ][ profile_pair.first ] = std::move( item );
		}

		const std::string path = config_file_path( "series_progress.json" );
		ensure_config_parent_directory( path );

		std::ofstream file( path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << root.dump( 2 );
		return file.good( );
	}

	series_progress_t c_series_progress_store::get( const xtream::account_t& account, int series_id )
	{
		if ( series_id <= 0 )
			return series_progress_t{ };

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return series_progress_t{ };

		this->load( );
		const auto profile_it = this->m_profiles.find( key );
		if ( profile_it == this->m_profiles.end( ) )
			return series_progress_t{ };

		const auto series_it = profile_it->second.find( series_id );
		if ( series_it == profile_it->second.end( ) )
			return series_progress_t{ };

		return series_it->second;
	}

	const std::map< int, series_progress_t >* c_series_progress_store::entries( const xtream::account_t& account )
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

	std::uint64_t c_series_progress_store::version( ) const
	{
		return this->m_version;
	}

	void c_series_progress_store::set( const xtream::account_t& account, int series_id, int season, int episode_num, int episode_id, const std::string& title, double position, double duration )
	{
		if ( series_id <= 0 || episode_id <= 0 )
			return;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		if ( !std::isfinite( position ) || position < 0.0 )
		{
			this->remove_episode( account, series_id, episode_id );
			return;
		}

		if ( !std::isfinite( duration ) || duration < 0.0 )
			duration = 0.0;

		series_progress_t& progress = this->m_profiles[ key ][ series_id ];
		progress.m_series_id = series_id;
		progress.m_season = season;
		progress.m_episode_num = episode_num;
		progress.m_episode_id = episode_id;
		progress.m_title = title;
		progress.m_position = position;
		progress.m_duration = duration;
		progress.m_updated = static_cast< std::int64_t >( std::time( nullptr ) );
		this->m_version++;
		this->save( );
	}

	void c_series_progress_store::remove_episode( const xtream::account_t& account, int series_id, int episode_id )
	{
		if ( series_id <= 0 )
			return;

		const std::string key = profile_key( account );
		if ( key.empty( ) )
			return;

		this->load( );
		const auto profile_it = this->m_profiles.find( key );
		if ( profile_it == this->m_profiles.end( ) )
			return;

		const auto series_it = profile_it->second.find( series_id );
		if ( series_it == profile_it->second.end( ) )
			return;
		if ( episode_id > 0 && series_it->second.m_episode_id != episode_id )
			return;

		profile_it->second.erase( series_it );
		if ( profile_it->second.empty( ) )
			this->m_profiles.erase( profile_it );
		this->m_version++;
		this->save( );
	}

	void c_series_progress_store::remove_account( const xtream::account_t& account )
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
