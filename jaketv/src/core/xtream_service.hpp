#pragma once

#include "../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace jaketv
{
	enum e_login_state : std::uint8_t
	{
		login_state_logged_out = 0,
		login_state_logging_in = 1,
		login_state_logged_in = 2,
		login_state_failed = 3
	};

	class c_xtream_service
	{
	public:
		void init( );
		void login( const xtream::account_t& account );
		void logout( );

		e_login_state login_state( ) const;
		const xtream::account_t& account( ) const;
		const xtream::user_info_t& user_info( ) const;
		const xtream::server_info_t& server_info( ) const;
		const std::string& error( ) const;
		const std::string& progress( ) const;
		const std::vector< xtream::category_t >& live_categories( ) const;
		const std::vector< xtream::live_stream_t >& live_streams( ) const;
		std::uint64_t downloaded( ) const;
		std::uint64_t total( ) const;
		int session( ) const;

	private:
		struct transfer_state_t
		{
			std::atomic< std::uint64_t > m_downloaded{ 0 };
			std::atomic< std::uint64_t > m_total{ 0 };
		};

		void on_progress( int generation, const std::string& progress );
		void on_login( bool ok, const xtream::user_info_t& info, const xtream::server_info_t& server, const xtream::account_t& account, const std::vector< xtream::category_t >& categories, const std::vector< xtream::live_stream_t >& streams, const std::string& error, int generation );

	private:
		e_login_state m_login_state = e_login_state::login_state_logged_out;
		xtream::account_t m_account{ };
		xtream::user_info_t m_user_info{ };
		xtream::server_info_t m_server_info{ };
		std::vector< xtream::category_t > m_live_categories{ };
		std::vector< xtream::live_stream_t > m_live_streams{ };
		std::shared_ptr< transfer_state_t > m_transfer{ };
		std::string m_error;
		std::string m_progress;
		int m_generation = 0;
		int m_session = 0;
	};

	inline c_xtream_service xtream_service;
}
