#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <cstdint>
#include <map>
#include <string>

namespace jaketv
{
	struct series_progress_t
	{
		int m_series_id = 0;
		int m_season = 0;
		int m_episode_num = 0;
		int m_episode_id = 0;
		std::string m_title;
		double m_position = 0.0;
		double m_duration = 0.0;
		std::int64_t m_updated = 0;
	};

	class c_series_progress_store
	{
	public:
		series_progress_t get( const xtream::account_t& account, int series_id );
		const std::map< int, series_progress_t >* entries( const xtream::account_t& account );
		std::uint64_t version( ) const;
		void set( const xtream::account_t& account, int series_id, int season, int episode_num, int episode_id, const std::string& title, double position, double duration );
		void remove_episode( const xtream::account_t& account, int series_id, int episode_id );
		void remove_account( const xtream::account_t& account );

	private:
		void load( );
		bool save( ) const;
		static std::string profile_key( const xtream::account_t& account );

	private:
		bool m_loaded = false;
		std::uint64_t m_version = 1;
		std::map< std::string, std::map< int, series_progress_t > > m_profiles{ };
	};

	inline c_series_progress_store series_progress_store;
}
