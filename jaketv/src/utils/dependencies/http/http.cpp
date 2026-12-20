#include "http.hpp"
#include "../../../version.hpp"

#include <curl/curl.h>

namespace jaketv
{
		static size_t write_body( char* data, size_t size, size_t count, void* user_data )
		{
			const size_t total = size * count;
			static_cast< std::string* >( user_data )->append( data, total );
			return total;
		}

		static int transfer_progress( void* user_data, curl_off_t dl_total, curl_off_t dl_now, curl_off_t ul_total, curl_off_t ul_now )
		{
			const http_progress_t* progress = static_cast< const http_progress_t* >( user_data );
			if ( progress != nullptr && *progress )
				( *progress )( static_cast< std::uint64_t >( dl_now > 0 ? dl_now : 0 ), static_cast< std::uint64_t >( dl_total > 0 ? dl_total : 0 ) );

			return 0;
		}

		struct curl_handle_t
		{
			CURL* m_handle = nullptr;

			~curl_handle_t( )
			{
				if ( this->m_handle != nullptr )
					curl_easy_cleanup( this->m_handle );
			}
		};

		static CURL* thread_curl( )
		{
			static thread_local curl_handle_t holder;
			if ( holder.m_handle == nullptr )
				holder.m_handle = curl_easy_init( );
			else
				curl_easy_reset( holder.m_handle );
			return holder.m_handle;
		}

		http_response_t http_get( const std::string& url, const http_progress_t& progress, long timeout_seconds )
		{
			http_response_t response{ };

		static const bool initialized = curl_global_init( CURL_GLOBAL_DEFAULT ) == CURLE_OK;
		if ( !initialized )
		{
			response.m_error = "curl_global_init failed";
			return response;
		}

		CURL* curl = thread_curl( );
		if ( curl == nullptr )
		{
			response.m_error = "curl_easy_init failed";
			return response;
		}

		char error_buffer[ CURL_ERROR_SIZE ]{ };
		curl_easy_setopt( curl, CURLOPT_URL, url.c_str( ) );
		curl_easy_setopt( curl, CURLOPT_FOLLOWLOCATION, 1L );
		curl_easy_setopt( curl, CURLOPT_CONNECTTIMEOUT, 10L );
		curl_easy_setopt( curl, CURLOPT_TIMEOUT, timeout_seconds > 0 ? timeout_seconds : 20L );
		curl_easy_setopt( curl, CURLOPT_NOSIGNAL, 1L );
		curl_easy_setopt( curl, CURLOPT_USERAGENT, "JakeTV/" JAKETV_VERSION_STRING );
		curl_easy_setopt( curl, CURLOPT_ACCEPT_ENCODING, "" );
		curl_easy_setopt( curl, CURLOPT_ERRORBUFFER, error_buffer );
		curl_easy_setopt( curl, CURLOPT_WRITEFUNCTION, write_body );
		curl_easy_setopt( curl, CURLOPT_WRITEDATA, &response.m_body );

		if ( progress )
		{
			curl_easy_setopt( curl, CURLOPT_NOPROGRESS, 0L );
			curl_easy_setopt( curl, CURLOPT_XFERINFOFUNCTION, transfer_progress );
			curl_easy_setopt( curl, CURLOPT_XFERINFODATA, &progress );
		}

		const CURLcode result = curl_easy_perform( curl );
		if ( result == CURLE_OK )
		{
			response.m_ok = true;
			curl_easy_getinfo( curl, CURLINFO_RESPONSE_CODE, &response.m_status );
		}
			else
				response.m_error = error_buffer[ 0 ] != '\0' ? error_buffer : curl_easy_strerror( result );

			return response;
		}
}
