#include "account_store.hpp"

#include "../../utils/dependencies/config/config.hpp"
#include "../../utils/dependencies/json/json.hpp"

#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace jaketv
{
	static std::string profile_name( const xtream::account_t& account )
	{
		if ( account.m_username.empty( ) )
			return "Account";

		std::string host = account.m_host;
		if ( !host.empty( ) && host.find( "://" ) == std::string::npos && account.m_port > 0 )
			host += ":" + std::to_string( account.m_port );

		if ( host.empty( ) )
			return account.m_username;

		return account.m_username + " @ " + host;
	}

	static bool same_account( const xtream::account_t& left, const xtream::account_t& right )
	{
		return left.m_host == right.m_host && left.m_port == right.m_port && left.m_username == right.m_username;
	}

	static std::string json_string( const nlohmann::json& object, const char* key )
	{
		const auto it = object.find( key );
		if ( it == object.end( ) || !it->is_string( ) )
			return std::string( );

		return it->get< std::string >( );
	}

	void c_account_store::load( )
	{
		if ( this->m_loaded )
			return;

		this->m_loaded = true;
		std::ifstream file( config_file_path( "accounts.json" ).c_str( ), std::ios::binary );
		if ( !file.is_open( ) )
			return;

		const std::string body( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >( ) );
		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) || !root.is_array( ) )
			return;

		for ( const nlohmann::json& item : root )
		{
			if ( !item.is_object( ) )
				continue;

			xtream::account_t account{ };
			account.m_host = json_string( item, "host" );
			account.m_username = json_string( item, "username" );
			account.m_password = json_string( item, "password" );
			account.m_scheme = json_string( item, "scheme" );
			if ( account.m_scheme.empty( ) )
				account.m_scheme = "http";

			const auto port = item.find( "port" );
			if ( port != item.end( ) && port->is_number_integer( ) )
				account.m_port = static_cast< int >( port->get< std::int64_t >( ) );

			if ( account.m_host.empty( ) || account.m_username.empty( ) )
				continue;

			account_profile_t profile{ };
			profile.m_name = profile_name( account );
			profile.m_account = account;
			this->m_profiles.push_back( std::move( profile ) );
		}
	}

	bool c_account_store::save( ) const
	{
		nlohmann::json root = nlohmann::json::array( );
		for ( const account_profile_t& profile : this->m_profiles )
		{
			nlohmann::json item = nlohmann::json::object( );
			item[ "host" ] = profile.m_account.m_host;
			item[ "port" ] = profile.m_account.m_port;
			item[ "username" ] = profile.m_account.m_username;
			item[ "password" ] = profile.m_account.m_password;
			item[ "scheme" ] = profile.m_account.m_scheme;
			root.push_back( std::move( item ) );
		}

		const std::string path = config_file_path( "accounts.json" );
		ensure_config_parent_directory( path );
		std::ofstream file( path.c_str( ), std::ios::binary | std::ios::trunc );
		if ( !file.is_open( ) )
			return false;

		file << root.dump( 2 );
		return file.good( );
	}

	const std::vector< account_profile_t >& c_account_store::profiles( )
	{
		this->load( );
		return this->m_profiles;
	}

	void c_account_store::remember( const xtream::account_t& account )
	{
		this->load( );
		if ( account.m_host.empty( ) || account.m_username.empty( ) )
			return;

		int match = -1;
		for ( int i = 0; i < static_cast< int >( this->m_profiles.size( ) ); i++ )
		{
			if ( same_account( this->m_profiles[ i ].m_account, account ) )
			{
				match = i;
				break;
			}
		}

		if ( match < 0 )
		{
			account_profile_t profile{ };
			profile.m_name = profile_name( account );
			profile.m_account = account;
			this->m_profiles.push_back( std::move( profile ) );
		}
		else
		{
			this->m_profiles[ match ].m_name = profile_name( account );
			this->m_profiles[ match ].m_account = account;
		}

		this->save( );
	}

	void c_account_store::replace( int index, const xtream::account_t& account )
	{
		this->load( );
		if ( index < 0 || index >= static_cast< int >( this->m_profiles.size( ) ) )
			return;

		this->m_profiles[ index ].m_name = profile_name( account );
		this->m_profiles[ index ].m_account = account;
		this->save( );
	}

	void c_account_store::remove( int index )
	{
		this->load( );
		if ( index < 0 || index >= static_cast< int >( this->m_profiles.size( ) ) )
			return;

		this->m_profiles.erase( this->m_profiles.begin( ) + index );
		this->save( );
	}
}
