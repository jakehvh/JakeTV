#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <map>
#include <string>

namespace jaketv
{
	struct live_profile_state_t
	{
		int m_last_channel = 0;
		bool m_player_open = false;
		std::string m_category_id{ };
		bool m_favorites_only = false;
		bool m_search_programs = false;
		std::string m_search{ };
	};

	class c_live_state_store
	{
	public:
		live_profile_state_t get( const xtream::account_t& account );
		void set_channel( const xtream::account_t& account, int stream_id, bool open );
		void set_filters( const xtream::account_t& account, const std::string& category_id, bool favorites_only, bool search_programs, const std::string& search );
		void remove_account( const xtream::account_t& account );

	private:
		void load( );
		bool save( ) const;
		static std::string profile_key( const xtream::account_t& account );
		static bool is_empty( const live_profile_state_t& state );

	private:
		bool m_loaded = false;
		std::map< std::string, live_profile_state_t > m_profiles{ };
	};

	inline c_live_state_store live_state_store;
}
