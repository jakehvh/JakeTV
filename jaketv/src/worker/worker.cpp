#include "worker.hpp"

#include <utility>

namespace jaketv
{
	c_worker::~c_worker( )
	{
		this->stop( );
	}

	void c_worker::start( std::size_t thread_count )
	{
		std::lock_guard< std::mutex > lock( this->m_mutex );
		if ( this->m_running )
			return;

		const std::size_t count = thread_count > 0 ? thread_count : 1;
		this->m_running = true;
		this->m_stopping = false;
		this->m_threads.reserve( count );
		for ( std::size_t i = 0; i < count; i++ )
			this->m_threads.emplace_back( &c_worker::run, this );
	}

	void c_worker::stop( )
	{
		std::vector< std::thread > threads{ };
		{
			std::lock_guard< std::mutex > lock( this->m_mutex );
			if ( !this->m_running )
				return;

			this->m_stopping = true;
			threads.swap( this->m_threads );
		}

		this->m_condition.notify_all( );
		for ( std::thread& thread : threads )
		{
			if ( thread.joinable( ) )
				thread.join( );
		}

		std::lock_guard< std::mutex > lock( this->m_mutex );
		this->m_running = false;
		this->m_stopping = false;
		this->m_tasks.clear( );
	}

	bool c_worker::running( ) const
	{
		std::lock_guard< std::mutex > lock( this->m_mutex );
		return this->m_running;
	}

	void c_worker::submit( std::function< void( ) > task )
	{
		if ( !task )
			return;

		{
			std::lock_guard< std::mutex > lock( this->m_mutex );
			if ( this->m_stopping )
				return;

			this->m_tasks.push_back( std::move( task ) );
		}

		this->m_condition.notify_one( );
	}

	void c_worker::post( std::function< void( ) > callback )
	{
		if ( !callback )
			return;

		std::lock_guard< std::mutex > lock( this->m_mutex );
		this->m_completions.push_back( std::move( callback ) );
	}

	void c_worker::poll( )
	{
		std::deque< std::function< void( ) > > pending{ };
		{
			std::lock_guard< std::mutex > lock( this->m_mutex );
			pending.swap( this->m_completions );
		}

		for ( std::function< void( ) >& callback : pending )
		{
			if ( callback )
				callback( );
		}
	}

	void c_worker::clear( )
	{
		std::lock_guard< std::mutex > lock( this->m_mutex );
		this->m_tasks.clear( );
		this->m_completions.clear( );
	}

	void c_worker::run( )
	{
		while ( true )
		{
			std::function< void( ) > task{ };
			{
				std::unique_lock< std::mutex > lock( this->m_mutex );
				this->m_condition.wait( lock, [ this ]
				{
					return this->m_stopping || !this->m_tasks.empty( );
				} );

				if ( this->m_stopping )
					break;

				task = std::move( this->m_tasks.front( ) );
				this->m_tasks.pop_front( );
			}

			if ( task )
				task( );
		}
	}
}
