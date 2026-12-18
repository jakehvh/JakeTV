#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace jaketv
{
	struct epg_cache_entry_t
	{
		std::int64_t m_fetched_at = 0;
		std::vector< xtream::epg_program_t > m_programs{ };
	};

	class c_epg_cache
	{
	public:
		bool lookup( const xtream::account_t& account, int stream_id, std::vector< xtream::epg_program_t >& programs );
		void store( const xtream::account_t& account, int stream_id, const std::vector< xtream::epg_program_t >& programs );
		void flush( );
		void clear( );
		void clear_account( const xtream::account_t& account );
		void remove_account( const xtream::account_t& account );

	private:
		void load( );
		bool save( ) const;
		void erase_account( const xtream::account_t& account );

	private:
		bool m_loaded = false;
		bool m_dirty = false;
		std::map< std::string, std::map< int, epg_cache_entry_t > > m_profiles{ };
	};

	inline c_epg_cache epg_cache;
}
