#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <map>
#include <set>
#include <string>

namespace jaketv
{
	class c_favorites_store
	{
	public:
		const std::set< int >& favorites( const xtream::account_t& account );
		bool toggle( const xtream::account_t& account, int stream_id );
		void remove_account( const xtream::account_t& account );

	private:
		void load( );
		bool save( ) const;
		static std::string profile_key( const xtream::account_t& account );

	private:
		bool m_loaded = false;
		std::map< std::string, std::set< int > > m_profiles{ };
	};

	inline c_favorites_store favorites_store;
}
