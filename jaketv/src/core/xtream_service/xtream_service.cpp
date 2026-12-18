#include "xtream_service.hpp"

#include "../account_store/account_store.hpp"
#include "../../worker/worker.hpp"
#include "../../utils/dependencies/config/config.hpp"

#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace jaketv
{
	static c_config& account_config( )
	{
		static c_config config( "account.json" );
		return config;
	}

	static bool load_account( xtream::account_t& account )
	{
		c_config& config = account_config( );
		if ( !config.load( ) )
			return false;

		account = xtream::account_t{ };
		account.m_host = config.get_string( "host" );
		account.m_username = config.get_string( "username" );
		account.m_password = config.get_string( "password" );
		account.m_scheme = config.get_string( "scheme", "http" );
		account.m_port = config.get_int( "port", 0 );

		if ( account.m_host.empty( ) || account.m_username.empty( ) )
			return false;

		return true;
	}

	static void save_account( const xtream::account_t& account )
	{
		c_config& config = account_config( );
		config.clear( );
		config.set_string( "host", account.m_host );
		config.set_int( "port", account.m_port );
		config.set_string( "username", account.m_username );
		config.set_string( "password", account.m_password );
		config.set_string( "scheme", account.m_scheme );
		config.save( );
	}

	void c_xtream_service::init( )
	{
		xtream::account_t account{ };
		if ( load_account( account ) )
			this->login( account );
	}

	void c_xtream_service::login( const xtream::account_t& account )
	{
		this->m_generation++;
		const int generation = this->m_generation;

		this->m_login_state = e_login_state::login_state_logging_in;
		this->m_account = account;
		this->m_error.clear( );
		this->m_progress = account.m_username.empty( ) ? std::string( "Signing in..." ) : "Signing in as " + account.m_username;
		this->m_live_categories.clear( );
		this->m_live_streams.clear( );
		const std::shared_ptr< transfer_state_t > transfer = std::make_shared< transfer_state_t >( );
		this->m_transfer = transfer;

		worker.submit( [ this, account, generation, transfer ]
		{
			xtream::c_client client( account );
			xtream::user_info_t info{ };
			xtream::server_info_t server{ };
			std::string error{ };
			const bool ok = client.login( info, server, error );

			if ( !ok )
			{
				worker.post( [ this, info, server, account, error, generation ]
				{
					this->on_login( false, info, server, account, std::vector< xtream::category_t >{ }, std::vector< xtream::live_stream_t >{ }, error, generation );
				} );

				return;
			}

			worker.post( [ this, generation ]
			{
				this->on_progress( generation, "Loading channels..." );
			} );

			std::vector< xtream::category_t > categories{ };
			std::vector< xtream::live_stream_t > streams{ };
			std::string categories_error{ };
			std::thread categories_thread( [ account, &categories, &categories_error ]
			{
				xtream::c_client category_client( account );
				category_client.get_live_categories( categories, categories_error );
			} );

			std::string load_error{ };
			const bool streams_ok = client.get_live_streams( streams, load_error, "", [ transfer ]( std::uint64_t downloaded, std::uint64_t total )
			{
				transfer->m_downloaded.store( downloaded, std::memory_order_relaxed );
				transfer->m_total.store( total, std::memory_order_relaxed );
			} );
			categories_thread.join( );

			const std::string result_error = streams_ok ? std::string( ) : load_error;

			worker.post( [ this, streams_ok, info, server, account, categories = std::move( categories ), streams = std::move( streams ), result_error, generation ]( ) mutable
			{
				this->on_login( streams_ok, info, server, account, std::move( categories ), std::move( streams ), result_error, generation );
			} );
		} );
	}

	void c_xtream_service::logout( )
	{
		this->m_generation++;
		this->m_login_state = e_login_state::login_state_logged_out;
		this->m_account = xtream::account_t{ };
		this->m_user_info = xtream::user_info_t{ };
		this->m_server_info = xtream::server_info_t{ };
		this->m_live_categories.clear( );
		this->m_live_streams.clear( );
		this->m_transfer.reset( );
		this->m_error.clear( );
		this->m_progress.clear( );

		c_config& config = account_config( );
		config.remove( );
		config.clear( );
	}

	e_login_state c_xtream_service::login_state( ) const
	{
		return this->m_login_state;
	}

	const xtream::account_t& c_xtream_service::account( ) const
	{
		return this->m_account;
	}

	const xtream::user_info_t& c_xtream_service::user_info( ) const
	{
		return this->m_user_info;
	}

	const xtream::server_info_t& c_xtream_service::server_info( ) const
	{
		return this->m_server_info;
	}

	const std::string& c_xtream_service::error( ) const
	{
		return this->m_error;
	}

	const std::string& c_xtream_service::progress( ) const
	{
		return this->m_progress;
	}

	const std::vector< xtream::category_t >& c_xtream_service::live_categories( ) const
	{
		return this->m_live_categories;
	}

	const std::vector< xtream::live_stream_t >& c_xtream_service::live_streams( ) const
	{
		return this->m_live_streams;
	}

	std::uint64_t c_xtream_service::downloaded( ) const
	{
		return this->m_transfer != nullptr ? this->m_transfer->m_downloaded.load( std::memory_order_relaxed ) : 0;
	}

	std::uint64_t c_xtream_service::total( ) const
	{
		return this->m_transfer != nullptr ? this->m_transfer->m_total.load( std::memory_order_relaxed ) : 0;
	}

	int c_xtream_service::session( ) const
	{
		return this->m_session;
	}

	void c_xtream_service::on_progress( int generation, const std::string& progress )
	{
		if ( generation != this->m_generation )
			return;

		this->m_progress = progress;
	}

	void c_xtream_service::on_login( bool ok, const xtream::user_info_t& info, const xtream::server_info_t& server, const xtream::account_t& account, std::vector< xtream::category_t > categories, std::vector< xtream::live_stream_t > streams, const std::string& error, int generation )
	{
		if ( generation != this->m_generation )
			return;

		this->m_user_info = info;
		this->m_server_info = server;

		if ( !ok )
		{
			this->m_login_state = e_login_state::login_state_failed;
			this->m_error = error;
			this->m_progress.clear( );
			return;
		}

		this->m_live_categories = std::move( categories );
		this->m_live_streams = std::move( streams );
		this->m_login_state = e_login_state::login_state_logged_in;
		this->m_account = account;
		this->m_error.clear( );
		this->m_progress.clear( );
		this->m_session++;
		save_account( account );
		account_store.remember( account );
	}
}
