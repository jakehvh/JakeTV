#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace jaketv
{
	struct channel_profile_prefs_t
	{
		std::set< int > m_hidden{ };
		std::vector< int > m_pinned{ };
		std::map< int, std::string > m_groups{ };
	};

	class c_channel_prefs_store
	{
	public:
		const channel_profile_prefs_t& prefs( const xtream::account_t& account );
		bool toggle_hidden( const xtream::account_t& account, int stream_id );
		bool toggle_pinned( const xtream::account_t& account, int stream_id );
		bool move_pinned( const xtream::account_t& account, int stream_id, int delta );
		void set_group( const xtream::account_t& account, int stream_id, const std::string& group );
		void remove_account( const xtream::account_t& account );

	private:
		void load( );
		bool save( ) const;
		static std::string profile_key( const xtream::account_t& account );
		static std::string normalise_group( const std::string& group );
		static bool is_empty( const channel_profile_prefs_t& prefs );

	private:
		bool m_loaded = false;
		std::map< std::string, channel_profile_prefs_t > m_profiles{ };
	};

	inline c_channel_prefs_store channel_prefs_store;
}
