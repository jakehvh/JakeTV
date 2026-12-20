#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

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
		void refresh_account_info( );
		void request_vod_catalog( );
		void request_series_catalog( );

		e_login_state login_state( ) const;
		const xtream::account_t& account( ) const;
		const xtream::user_info_t& user_info( ) const;
		const xtream::server_info_t& server_info( ) const;
		const std::string& error( ) const;
		const std::string& progress( ) const;
		const std::vector< xtream::category_t >& live_categories( ) const;
		const std::vector< xtream::live_stream_t >& live_streams( ) const;
		const std::vector< xtream::category_t >& vod_categories( ) const;
		const std::vector< xtream::vod_stream_t >& vod_streams( ) const;
		const std::vector< xtream::category_t >& series_categories( ) const;
		const std::vector< xtream::series_t >& series( ) const;
		std::uint64_t downloaded( ) const;
		std::uint64_t total( ) const;
		std::uint64_t vod_downloaded( ) const;
		std::uint64_t vod_total( ) const;
		bool vod_loading( ) const;
		bool vod_loaded( ) const;
		const std::string& vod_error( ) const;
		std::uint64_t series_downloaded( ) const;
		std::uint64_t series_total( ) const;
		bool series_loading( ) const;
		bool series_loaded( ) const;
		const std::string& series_error( ) const;
		int session( ) const;
		bool account_info_refreshing( ) const;
		const std::string& account_info_error( ) const;

	private:
		struct transfer_state_t
		{
			std::atomic< std::uint64_t > m_downloaded{ 0 };
			std::atomic< std::uint64_t > m_total{ 0 };
		};

		void on_progress( int generation, const std::string& progress );
		void on_login( bool ok, const xtream::user_info_t& info, const xtream::server_info_t& server, const xtream::account_t& account, std::vector< xtream::category_t > categories, std::vector< xtream::live_stream_t > streams, const std::string& error, int generation );

	private:
		e_login_state m_login_state = e_login_state::login_state_logged_out;
		xtream::account_t m_account{ };
		xtream::user_info_t m_user_info{ };
		xtream::server_info_t m_server_info{ };
		std::vector< xtream::category_t > m_live_categories{ };
		std::vector< xtream::live_stream_t > m_live_streams{ };
		std::vector< xtream::category_t > m_vod_categories{ };
		std::vector< xtream::vod_stream_t > m_vod_streams{ };
		std::vector< xtream::category_t > m_series_categories{ };
		std::vector< xtream::series_t > m_series_streams{ };
		std::shared_ptr< transfer_state_t > m_transfer{ };
		std::shared_ptr< transfer_state_t > m_vod_transfer{ };
		std::shared_ptr< transfer_state_t > m_series_transfer{ };
		std::string m_error;
		std::string m_progress;
		std::string m_vod_error{ };
		std::string m_series_error{ };
		std::string m_account_info_error{ };
		std::atomic< bool > m_account_info_refreshing{ false };
		std::atomic< bool > m_vod_loading{ false };
		std::atomic< bool > m_vod_loaded{ false };
		std::atomic< bool > m_series_loading{ false };
		std::atomic< bool > m_series_loaded{ false };
		int m_generation = 0;
		int m_session = 0;
	};

	inline c_xtream_service xtream_service;
}
