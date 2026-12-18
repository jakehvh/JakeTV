#pragma once

#include <cstdint>
#include <mutex>
#include <string>

namespace jaketv
{
	enum class e_update_state : int
	{
		update_idle = 0,
		update_checking,
		update_up_to_date,
		update_available,
		update_failed
	};

	struct update_info_t
	{
		std::string m_version{ };
		std::string m_url{ };
		std::string m_notes{ };
		std::string m_sha256{ };
		std::uint64_t m_size = 0;
	};

	class c_updater
	{
	public:
		void check( bool manual );
		bool popup_requested( );
		bool open_download( ) const;
		e_update_state state( ) const;
		update_info_t info( ) const;
		std::string error( ) const;

	private:
		void on_response( const std::string& body, long status, const std::string& request_error );

	private:
		mutable std::mutex m_mutex{ };
		e_update_state m_state = e_update_state::update_idle;
		bool m_manual = false;
		bool m_popup_requested = false;
		update_info_t m_info{ };
		std::string m_error{ };
	};

	inline c_updater updater;
}
