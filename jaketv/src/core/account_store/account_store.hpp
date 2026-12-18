#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <string>
#include <vector>

namespace jaketv
{
	struct account_profile_t
	{
		std::string m_name{ };
		xtream::account_t m_account{ };
	};

	class c_account_store
	{
	public:
		const std::vector< account_profile_t >& profiles( );
		void remember( const xtream::account_t& account );
		void replace( int index, const xtream::account_t& account );
		void remove( int index );

	private:
		void load( );
		bool save( ) const;

	private:
		bool m_loaded = false;
		std::vector< account_profile_t > m_profiles{ };
	};

	inline c_account_store account_store;
}
