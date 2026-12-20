#pragma once

#include "../utils/utils.hpp"

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace jaketv
{
	class c_worker
	{
	public:
		c_worker( ) = default;
		~c_worker( );

		c_worker( const c_worker& ) = delete;
		c_worker& operator=( const c_worker& ) = delete;

		void start( std::size_t thread_count = 1 );
		void stop( );
		bool running( ) const;

		void submit( std::function< void( ) > task );
		void post( std::function< void( ) > callback );
		void poll( );
		void clear( );

	private:
		void run( );

	private:
		std::vector< std::thread > m_threads;
		mutable std::mutex m_mutex;
		std::condition_variable m_condition;
		std::deque< std::function< void( ) > > m_tasks;
		std::deque< std::function< void( ) > > m_completions;
		bool m_running = false;
		bool m_stopping = false;
	};

	inline c_worker worker;
	inline c_worker epg_worker;
	inline c_worker media_worker;
	inline c_worker detail_worker;
	inline c_worker poster_worker;
}
