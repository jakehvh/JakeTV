#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace jaketv
{
	struct http_response_t
	{
		bool m_ok = false;
		long m_status = 0;
		std::string m_body;
		std::string m_error;
	};

	using http_progress_t = std::function< void( std::uint64_t downloaded, std::uint64_t total ) >;

	http_response_t http_get( const std::string& url, const http_progress_t& progress = { }, long timeout_seconds = 20 );
}
