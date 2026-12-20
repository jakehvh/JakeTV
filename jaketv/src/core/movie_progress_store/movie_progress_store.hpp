#pragma once

#include "../../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <cstdint>
#include <map>
#include <string>

namespace jaketv
{
	struct movie_progress_t
	{
		double m_position = 0.0;
		double m_duration = 0.0;
		std::int64_t m_updated = 0;
	};

	class c_movie_progress_store
	{
	public:
		movie_progress_t get( const xtream::account_t& account, int movie_id );
		const std::map< int, movie_progress_t >* entries( const xtream::account_t& account );
		std::uint64_t version( ) const;
		void set( const xtream::account_t& account, int movie_id, double position, double duration );
		void remove( const xtream::account_t& account, int movie_id );
		void remove_account( const xtream::account_t& account );

	private:
		void load( );
		bool save( ) const;
		static std::string profile_key( const xtream::account_t& account );

	private:
		bool m_loaded = false;
		std::uint64_t m_version = 1;
		std::map< std::string, std::map< int, movie_progress_t > > m_profiles{ };
	};

	inline c_movie_progress_store movie_progress_store;
}
