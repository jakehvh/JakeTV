#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "xtream-codes.hpp"

#include "../http/http.hpp"
#include "../json/json.hpp"
#include "../../utils.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace jaketv::xtream
{
	static std::string url_encode( const std::string& value )
	{
		static const char* hex = "0123456789ABCDEF";

		std::string result{ };
		result.reserve( value.size( ) * 3 );

		for ( const unsigned char c : value )
		{
			if ( ( c >= 'A' && c <= 'Z' ) || ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '-' || c == '_' || c == '.' || c == '~' )
				result.push_back( static_cast< char >( c ) );
			else
			{
				result.push_back( '%' );
				result.push_back( hex[ c >> 4 ] );
				result.push_back( hex[ c & 0x0F ] );
			}
		}

		return result;
	}

	static std::string account_base( const account_t& account )
	{
		std::string base = account.m_host;
		const bool has_scheme = base.rfind( "http://", 0 ) == 0 || base.rfind( "https://", 0 ) == 0;

		if ( !has_scheme )
		{
			base = ( account.m_scheme.empty( ) ? std::string( "http" ) : account.m_scheme ) + "://" + account.m_host;
			if ( account.m_port > 0 )
				base += ":" + std::to_string( account.m_port );
		}

		while ( !base.empty( ) && base.back( ) == '/' )
			base.pop_back( );

		return base;
	}

	static std::string api_url( const account_t& account, const std::string& extra )
	{
		std::string url = account_base( account ) + "/player_api.php?username=" + url_encode( account.m_username ) + "&password=" + url_encode( account.m_password );

		if ( !extra.empty( ) )
			url += "&" + extra;

		return url;
	}

	static bool fetch_body( const std::string& url, std::string& body, std::string& error, const transfer_progress_t& progress = { }, long timeout_seconds = 20 )
	{
		LOG( "[xtream] GET %s\n", url.c_str( ) );
		const http_response_t response = http_get( url, progress, timeout_seconds );

		if ( !response.m_ok )
		{
			error = response.m_error.empty( ) ? "Request failed" : response.m_error;
			LOG( "[xtream] request failed: %s\n", error.c_str( ) );
			return false;
		}

		if ( response.m_status < 200 || response.m_status >= 300 )
		{
			error = "HTTP " + std::to_string( response.m_status );
			LOG( "[xtream] HTTP %ld (%zu bytes)\n", response.m_status, response.m_body.size( ) );
			return false;
		}

		body = response.m_body;
		LOG( "[xtream] HTTP %ld (%zu bytes)\n", response.m_status, body.size( ) );

		return true;
	}

	static bool request_json( const account_t& account, const std::string& extra, nlohmann::json& out, std::string& error, const transfer_progress_t& progress = { } )
	{
		std::string body{ };
		if ( !fetch_body( api_url( account, extra ), body, error, progress ) )
			return false;

		out = nlohmann::json::parse( body, nullptr, false );
		if ( out.is_discarded( ) )
		{
			error = "Invalid JSON response";
			return false;
		}

		return true;
	}

	static std::string json_string( const nlohmann::json& object, const char* key, const std::string& fallback = "" )
	{
		if ( !object.is_object( ) )
			return fallback;

		const auto it = object.find( key );
		if ( it == object.end( ) )
			return fallback;

		if ( it->is_string( ) )
			return it->get< std::string >( );
		if ( it->is_number_unsigned( ) )
			return std::to_string( it->get< std::uint64_t >( ) );
		if ( it->is_number_integer( ) )
			return std::to_string( it->get< std::int64_t >( ) );
		if ( it->is_number_float( ) )
			return std::to_string( it->get< double >( ) );
		if ( it->is_boolean( ) )
			return it->get< bool >( ) ? "1" : "0";

		return fallback;
	}

	static std::int64_t json_int( const nlohmann::json& object, const char* key, std::int64_t fallback = 0 )
	{
		if ( !object.is_object( ) )
			return fallback;

		const auto it = object.find( key );
		if ( it == object.end( ) )
			return fallback;

		if ( it->is_number_unsigned( ) )
			return static_cast< std::int64_t >( it->get< std::uint64_t >( ) );
		if ( it->is_number_integer( ) )
			return it->get< std::int64_t >( );
		if ( it->is_number_float( ) )
			return static_cast< std::int64_t >( it->get< double >( ) );
		if ( it->is_boolean( ) )
			return it->get< bool >( ) ? 1 : 0;

		if ( it->is_string( ) )
		{
			const std::string value = it->get< std::string >( );
			char* end = nullptr;
			const long long parsed = std::strtoll( value.c_str( ), &end, 10 );

			if ( end != value.c_str( ) )
				return static_cast< std::int64_t >( parsed );
		}

		return fallback;
	}

	static bool json_bool( const nlohmann::json& object, const char* key )
	{
		if ( !object.is_object( ) )
			return false;

		const auto it = object.find( key );
		if ( it == object.end( ) )
			return false;

		if ( it->is_boolean( ) )
			return it->get< bool >( );
		if ( it->is_number_unsigned( ) )
			return it->get< std::uint64_t >( ) != 0;
		if ( it->is_number_integer( ) )
			return it->get< std::int64_t >( ) != 0;

		if ( it->is_string( ) )
		{
			const std::string value = it->get< std::string >( );
			return value == "1" || value == "true" || value == "True" || value == "TRUE";
		}

		return false;
	}

	static const nlohmann::json* find_object( const nlohmann::json& object, const char* key )
	{
		if ( !object.is_object( ) )
			return nullptr;

		const auto it = object.find( key );
		if ( it == object.end( ) || !it->is_object( ) )
			return nullptr;

		return &*it;
	}

	static int base64_value( char c )
	{
		if ( c >= 'A' && c <= 'Z' )
			return c - 'A';
		if ( c >= 'a' && c <= 'z' )
			return c - 'a' + 26;
		if ( c >= '0' && c <= '9' )
			return c - '0' + 52;
		if ( c == '+' )
			return 62;
		if ( c == '/' )
			return 63;

		return -1;
	}

	static bool is_valid_text( const std::string& text )
	{
		for ( std::size_t i = 0; i < text.size( ); )
		{
			const unsigned char c = static_cast< unsigned char >( text[ i ] );

			if ( c == 0 || c == 0x7F )
				return false;

			if ( c < 0x80 )
			{
				if ( c < 0x20 && c != '\t' && c != '\n' && c != '\r' )
					return false;

				i += 1;
			}
			else if ( ( c & 0xE0 ) == 0xC0 )
			{
				if ( i + 1 >= text.size( ) || ( static_cast< unsigned char >( text[ i + 1 ] ) & 0xC0 ) != 0x80 )
					return false;

				i += 2;
			}
			else if ( ( c & 0xF0 ) == 0xE0 )
			{
				if ( i + 2 >= text.size( ) || ( static_cast< unsigned char >( text[ i + 1 ] ) & 0xC0 ) != 0x80 || ( static_cast< unsigned char >( text[ i + 2 ] ) & 0xC0 ) != 0x80 )
					return false;

				i += 3;
			}
			else if ( ( c & 0xF8 ) == 0xF0 )
			{
				if ( i + 3 >= text.size( ) || ( static_cast< unsigned char >( text[ i + 1 ] ) & 0xC0 ) != 0x80 || ( static_cast< unsigned char >( text[ i + 2 ] ) & 0xC0 ) != 0x80 || ( static_cast< unsigned char >( text[ i + 3 ] ) & 0xC0 ) != 0x80 )
					return false;

				i += 4;
			}
			else
				return false;
		}

		return true;
	}

	static std::string decode_text( const std::string& input )
	{
		if ( input.empty( ) || ( input.size( ) % 4 ) != 0 )
			return input;

		std::string output{ };
		std::uint32_t accumulator = 0;
		int bits = 0;

		for ( const unsigned char c : input )
		{
			if ( c == '\r' || c == '\n' || c == ' ' || c == '\t' )
				continue;

			if ( c == '=' )
				break;

			const int value = base64_value( static_cast< char >( c ) );
			if ( value < 0 )
				return input;

			accumulator = ( accumulator << 6 ) | static_cast< std::uint32_t >( value );
			bits += 6;

			if ( bits >= 8 )
			{
				bits -= 8;
				output.push_back( static_cast< char >( ( accumulator >> bits ) & 0xFF ) );

				if ( bits > 0 )
					accumulator &= ( 1u << bits ) - 1u;
				else
					accumulator = 0;
			}
		}

		if ( output.empty( ) || !is_valid_text( output ) )
			return input;

		return output;
	}

	static std::string json_text( const nlohmann::json& object, const char* key )
	{
		return decode_text( json_string( object, key ) );
	}

	static bool request_array( const account_t& account, const std::string& extra, nlohmann::json& out, std::string& error, const transfer_progress_t& progress = { } )
	{
		if ( !request_json( account, extra, out, error, progress ) )
			return false;

		if ( !out.is_array( ) )
		{
			error = json_string( out, "message" );
			if ( error.empty( ) )
				error = "Unexpected response from server";

			return false;
		}

		return true;
	}

	static bool is_json_space( char c )
	{
		return c == ' ' || c == '\t' || c == '\r' || c == '\n';
	}

	static void append_live_stream( const nlohmann::json& item, std::vector< live_stream_t >& out )
	{
		if ( !item.is_object( ) )
			return;

		live_stream_t stream{ };
		stream.m_num = static_cast< int >( json_int( item, "num", 0 ) );
		stream.m_stream_id = static_cast< int >( json_int( item, "stream_id", 0 ) );
		stream.m_name = json_string( item, "name" );
		stream.m_category_id = json_string( item, "category_id" );
		stream.m_icon = json_string( item, "stream_icon" );
		stream.m_epg_channel_id = json_string( item, "epg_channel_id" );
		stream.m_tv_archive = static_cast< int >( json_int( item, "tv_archive", 0 ) );
		stream.m_tv_archive_duration = static_cast< int >( json_int( item, "tv_archive_duration", 0 ) );
		stream.m_direct_source = json_string( item, "direct_source" );

		if ( stream.m_stream_id == 0 )
			return;

		out.push_back( std::move( stream ) );
	}

	static double parse_number( const std::string& text )
	{
		if ( text.empty( ) )
			return 0.0;

		char* end = nullptr;
		const double value = std::strtod( text.c_str( ), &end );
		if ( end == text.c_str( ) || value < 0.0 )
			return 0.0;

		return value;
	}

	static void append_vod_stream( const nlohmann::json& item, std::vector< vod_stream_t >& out )
	{
		if ( !item.is_object( ) )
			return;

		vod_stream_t stream{ };
		stream.m_num = static_cast< int >( json_int( item, "num", 0 ) );
		stream.m_stream_id = static_cast< int >( json_int( item, "stream_id", 0 ) );
		stream.m_name = json_string( item, "name" );
		stream.m_category_id = json_string( item, "category_id" );
		const auto category_ids = item.find( "category_ids" );
		if ( category_ids != item.end( ) && category_ids->is_array( ) )
		{
			for ( const nlohmann::json& category_entry : *category_ids )
			{
				if ( category_entry.is_string( ) )
				{
					const std::string id = category_entry.get< std::string >( );
					if ( !id.empty( ) )
						stream.m_category_ids.push_back( id );
				}
				else if ( category_entry.is_number_unsigned( ) )
				{
					stream.m_category_ids.push_back( std::to_string( category_entry.get< std::uint64_t >( ) ) );
				}
				else if ( category_entry.is_number_integer( ) )
				{
					stream.m_category_ids.push_back( std::to_string( category_entry.get< std::int64_t >( ) ) );
				}
			}
		}
		if ( !stream.m_category_id.empty( ) && std::find( stream.m_category_ids.begin( ), stream.m_category_ids.end( ), stream.m_category_id ) == stream.m_category_ids.end( ) )
			stream.m_category_ids.push_back( stream.m_category_id );
		stream.m_icon = json_string( item, "stream_icon" );
		stream.m_container_extension = json_string( item, "container_extension" );
		stream.m_rating = json_string( item, "rating" );
		stream.m_added = json_int( item, "added", 0 );
		stream.m_direct_source = json_string( item, "direct_source" );

		double rating_value = parse_number( json_string( item, "rating_5based" ) );
		if ( rating_value <= 0.0 )
			rating_value = parse_number( stream.m_rating );
		stream.m_rating_value = rating_value;

		if ( stream.m_rating.empty( ) && rating_value > 0.0 )
		{
			char rating_buf[ 32 ]{ };
			std::snprintf( rating_buf, sizeof( rating_buf ), "%.1f", rating_value );
			stream.m_rating = rating_buf;
		}

		if ( stream.m_stream_id == 0 )
			return;

		out.push_back( std::move( stream ) );
	}

	static bool split_json_array( const std::string& body, std::vector< std::pair< std::size_t, std::size_t > >& ranges )
	{
		ranges.clear( );
		std::size_t pos = 0;
		while ( pos < body.size( ) && is_json_space( body[ pos ] ) )
			pos++;

		if ( pos >= body.size( ) || body[ pos ] != '[' )
			return false;

		pos++;
		bool closed = false;
		while ( pos < body.size( ) )
		{
			while ( pos < body.size( ) && is_json_space( body[ pos ] ) )
				pos++;

			if ( pos >= body.size( ) )
				return false;

			if ( body[ pos ] == ']' )
			{
				pos++;
				closed = true;
				break;
			}

			if ( body[ pos ] == ',' )
			{
				pos++;
				continue;
			}

			const std::size_t start = pos;
			int depth = 0;
			bool in_string = false;
			bool escaped = false;
			bool done = false;
			while ( pos < body.size( ) )
			{
				const char c = body[ pos ];
				if ( in_string )
				{
					if ( escaped )
						escaped = false;
					else if ( c == '\\' )
						escaped = true;
					else if ( c == '"' )
						in_string = false;
					pos++;
					continue;
				}

				if ( c == '"' )
				{
					in_string = true;
					pos++;
					continue;
				}

				if ( c == '{' || c == '[' )
				{
					depth++;
					pos++;
					continue;
				}

				if ( c == '}' || c == ']' )
				{
					if ( depth == 0 )
						return false;
					depth--;
					pos++;
					if ( depth == 0 )
					{
						done = true;
						break;
					}
					continue;
				}

				if ( c == ',' && depth == 0 )
				{
					done = true;
					break;
				}

				pos++;
			}

			if ( !done || pos <= start )
				return false;

			ranges.emplace_back( start, pos );
			if ( pos < body.size( ) && body[ pos ] == ',' )
				pos++;
		}

		if ( !closed )
			return false;

		while ( pos < body.size( ) && is_json_space( body[ pos ] ) )
			pos++;

		return pos == body.size( );
	}

	static void parse_live_stream_chunk( const std::string& body, std::size_t start, std::size_t end, std::vector< live_stream_t >& out, bool& ok )
	{
		ok = false;
		std::string chunk{ };
		chunk.reserve( end - start + 2 );
		chunk.push_back( '[' );
		chunk.append( body, start, end - start );
		chunk.push_back( ']' );

		const nlohmann::json root = nlohmann::json::parse( chunk, nullptr, false );
		if ( root.is_discarded( ) || !root.is_array( ) )
			return;

		out.reserve( out.size( ) + root.size( ) );
		for ( const nlohmann::json& item : root )
			append_live_stream( item, out );
		ok = true;
	}

	static bool parse_live_streams_json( const std::string& body, std::vector< live_stream_t >& out, std::string& error )
	{
		out.clear( );
		std::vector< std::pair< std::size_t, std::size_t > > ranges{ };
		if ( split_json_array( body, ranges ) )
		{
			if ( ranges.empty( ) )
				return true;

			struct chunk_result_t
			{
				std::vector< live_stream_t > m_streams{ };
				bool m_ok = false;
			};

			const std::size_t thread_count = std::min< std::size_t >( 4, ranges.size( ) );
			std::vector< chunk_result_t > results( thread_count );
			std::vector< std::thread > threads{ };
			threads.reserve( thread_count );
			for ( std::size_t i = 0; i < thread_count; i++ )
			{
				const std::size_t first = ranges.size( ) * i / thread_count;
				const std::size_t last = ranges.size( ) * ( i + 1 ) / thread_count;
				if ( first >= last )
					continue;

				const std::size_t start = ranges[ first ].first;
				const std::size_t end = ranges[ last - 1 ].second;
				threads.emplace_back( [ &body, start, end, &results, i ]
				{
					parse_live_stream_chunk( body, start, end, results[ i ].m_streams, results[ i ].m_ok );
				} );
			}

			for ( std::thread& thread : threads )
				thread.join( );

			for ( const chunk_result_t& result : results )
			{
				if ( !result.m_ok )
				{
					error = "Invalid JSON response";
					return false;
				}
			}

			std::size_t total = 0;
			for ( const chunk_result_t& result : results )
				total += result.m_streams.size( );

			out.reserve( total );
			for ( chunk_result_t& result : results )
				out.insert( out.end( ), std::make_move_iterator( result.m_streams.begin( ) ), std::make_move_iterator( result.m_streams.end( ) ) );

			return true;
		}

		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) )
		{
			error = "Invalid JSON response";
			return false;
		}

		if ( !root.is_array( ) )
		{
			error = json_string( root, "message" );
			if ( error.empty( ) )
				error = "Unexpected response from server";

			return false;
		}

		out.reserve( root.size( ) );
		for ( const nlohmann::json& item : root )
			append_live_stream( item, out );

		return true;
	}

	static void parse_vod_stream_chunk( const std::string& body, std::size_t start, std::size_t end, std::vector< vod_stream_t >& out, bool& ok )
	{
		ok = false;
		std::string chunk{ };
		chunk.reserve( end - start + 2 );
		chunk.push_back( '[' );
		chunk.append( body, start, end - start );
		chunk.push_back( ']' );

		const nlohmann::json root = nlohmann::json::parse( chunk, nullptr, false );
		if ( root.is_discarded( ) || !root.is_array( ) )
			return;

		out.reserve( out.size( ) + root.size( ) );
		for ( const nlohmann::json& item : root )
			append_vod_stream( item, out );
		ok = true;
	}

	static bool parse_vod_streams_json( const std::string& body, std::vector< vod_stream_t >& out, std::string& error )
	{
		out.clear( );
		std::vector< std::pair< std::size_t, std::size_t > > ranges{ };
		if ( split_json_array( body, ranges ) )
		{
			if ( ranges.empty( ) )
				return true;

			struct chunk_result_t
			{
				std::vector< vod_stream_t > m_streams{ };
				bool m_ok = false;
			};

			const std::size_t thread_count = std::min< std::size_t >( 4, ranges.size( ) );
			std::vector< chunk_result_t > results( thread_count );
			std::vector< std::thread > threads{ };
			threads.reserve( thread_count );
			for ( std::size_t i = 0; i < thread_count; i++ )
			{
				const std::size_t first = ranges.size( ) * i / thread_count;
				const std::size_t last = ranges.size( ) * ( i + 1 ) / thread_count;
				if ( first >= last )
					continue;

				const std::size_t start = ranges[ first ].first;
				const std::size_t end = ranges[ last - 1 ].second;
				threads.emplace_back( [ &body, start, end, &results, i ]
				{
					parse_vod_stream_chunk( body, start, end, results[ i ].m_streams, results[ i ].m_ok );
				} );
			}

			for ( std::thread& thread : threads )
				thread.join( );

			for ( const chunk_result_t& result : results )
			{
				if ( !result.m_ok )
				{
					error = "Invalid JSON response";
					return false;
				}
			}

			std::size_t total = 0;
			for ( const chunk_result_t& result : results )
				total += result.m_streams.size( );

			out.reserve( total );
			for ( chunk_result_t& result : results )
				out.insert( out.end( ), std::make_move_iterator( result.m_streams.begin( ) ), std::make_move_iterator( result.m_streams.end( ) ) );

			return true;
		}

		const nlohmann::json root = nlohmann::json::parse( body, nullptr, false );
		if ( root.is_discarded( ) )
		{
			error = "Invalid JSON response";
			return false;
		}

		if ( !root.is_array( ) )
		{
			error = json_string( root, "message" );
			if ( error.empty( ) )
				error = "Unexpected response from server";

			return false;
		}

		out.reserve( root.size( ) );
		for ( const nlohmann::json& item : root )
			append_vod_stream( item, out );

		return true;
	}

	static void deduplicate_vod_streams( std::vector< vod_stream_t >& streams )
	{
		std::vector< vod_stream_t > unique{ };
		unique.reserve( streams.size( ) );
		std::unordered_map< int, std::size_t > index{ };

		for ( vod_stream_t& stream : streams )
		{
			const auto existing = index.find( stream.m_stream_id );
			if ( existing == index.end( ) )
			{
				index[ stream.m_stream_id ] = unique.size( );
				unique.push_back( std::move( stream ) );
				continue;
			}

			vod_stream_t& target = unique[ existing->second ];
			if ( !stream.m_category_id.empty( ) && std::find( target.m_category_ids.begin( ), target.m_category_ids.end( ), stream.m_category_id ) == target.m_category_ids.end( ) )
				target.m_category_ids.push_back( stream.m_category_id );
			for ( const std::string& category_id : stream.m_category_ids )
			{
				if ( !category_id.empty( ) && std::find( target.m_category_ids.begin( ), target.m_category_ids.end( ), category_id ) == target.m_category_ids.end( ) )
					target.m_category_ids.push_back( category_id );
			}
			if ( target.m_icon.empty( ) )
				target.m_icon = stream.m_icon;
			if ( target.m_rating.empty( ) )
				target.m_rating = stream.m_rating;
			if ( target.m_rating_value <= 0.0 )
				target.m_rating_value = stream.m_rating_value;
			if ( target.m_added <= 0 )
				target.m_added = stream.m_added;
			if ( target.m_container_extension.empty( ) )
				target.m_container_extension = stream.m_container_extension;
			if ( target.m_direct_source.empty( ) )
				target.m_direct_source = stream.m_direct_source;
		}

		streams = std::move( unique );
	}

	static bool fetch_categories( const account_t& account, const std::string& action, std::vector< category_t >& out, std::string& error )
	{
		nlohmann::json root{ };
		if ( !request_array( account, "action=" + action, root, error ) )
			return false;

		out.clear( );
		for ( const nlohmann::json& item : root )
		{
			if ( !item.is_object( ) )
				continue;

			category_t category{ };
			category.m_id = json_string( item, "category_id" );
			category.m_name = json_string( item, "category_name" );
			category.m_parent_id = json_string( item, "parent_id" );

			if ( category.m_id.empty( ) && category.m_name.empty( ) )
				continue;

			out.push_back( category );
		}

		return true;
	}

	static bool parse_epg( const nlohmann::json& root, std::vector< epg_program_t >& out, std::string& error )
	{
		const nlohmann::json* listings = nullptr;
		if ( root.is_array( ) )
			listings = &root;
		else if ( root.is_object( ) )
		{
			const auto it = root.find( "epg_listings" );
			if ( it != root.end( ) && it->is_array( ) )
				listings = &*it;
		}

		if ( listings == nullptr )
		{
			error = "Missing EPG listings";
			return false;
		}

		out.clear( );
		for ( const nlohmann::json& item : *listings )
		{
			if ( !item.is_object( ) )
				continue;

			epg_program_t program{ };
			program.m_start = json_int( item, "start_timestamp", 0 );
			program.m_stop = json_int( item, "stop_timestamp", 0 );
			program.m_title = json_text( item, "title" );
			program.m_description = json_text( item, "description" );

			if ( program.m_start <= 0 || program.m_stop <= program.m_start )
				continue;

			out.push_back( program );
		}

		std::sort( out.begin( ), out.end( ), [ ]( const epg_program_t& a, const epg_program_t& b )
		{
			return a.m_start < b.m_start;
		} );

		return true;
	}

	c_client::c_client( account_t account )
		: m_account( std::move( account ) )
	{
	}

	const account_t& c_client::account( ) const
	{
		return this->m_account;
	}

	void c_client::set_account( const account_t& account )
	{
		this->m_account = account;
	}

	static bool parse_account_info_json( const nlohmann::json& root, user_info_t& info, server_info_t& server, std::string& error )
	{
		info = user_info_t{ };
		server = server_info_t{ };

		const nlohmann::json* user = find_object( root, "user_info" );
		if ( user == nullptr )
		{
			error = "Missing user info";
			return false;
		}

		info.m_authenticated = json_bool( *user, "auth" );
		info.m_status = json_string( *user, "status" );
		info.m_message = json_string( *user, "message" );
		info.m_username = json_string( *user, "username" );
		info.m_exp_date = json_string( *user, "exp_date" );
		info.m_max_connections = static_cast< int >( json_int( *user, "max_connections", 0 ) );
		info.m_is_trial = json_bool( *user, "is_trial" );
		info.m_created_at = json_string( *user, "created_at" );

		const char* active_keys[] = { "active_cons", "active_conns", "active_connections", "connections" };
		for ( const char* key : active_keys )
		{
			const auto active = user->find( key );
			if ( active != user->end( ) && !active->is_null( ) )
			{
				info.m_active_connections = static_cast< int >( json_int( *user, key, 0 ) );
				info.m_has_active_connections = true;
				break;
			}
		}

		const nlohmann::json* srv = find_object( root, "server_info" );
		if ( srv != nullptr )
		{
			server.m_url = json_string( *srv, "url" );
			server.m_port = json_string( *srv, "port" );
			server.m_https_port = json_string( *srv, "https_port" );
			server.m_server_protocol = json_string( *srv, "server_protocol" );
			server.m_timezone = json_string( *srv, "timezone" );
			server.m_timestamp_now = json_int( *srv, "timestamp_now", 0 );
		}

		return true;
	}

	bool c_client::login( user_info_t& info, server_info_t& server, std::string& error ) const
	{
		nlohmann::json root{ };
		if ( !request_json( this->m_account, "", root, error ) )
			return false;
		if ( !parse_account_info_json( root, info, server, error ) )
			return false;

		if ( !info.m_authenticated )
		{
			error = info.m_message;
			if ( error.empty( ) )
				error = info.m_status.empty( ) ? "Authentication failed" : info.m_status;

			return false;
		}

		return true;
	}

	bool c_client::get_account_info( user_info_t& info, server_info_t& server, std::string& error ) const
	{
		nlohmann::json root{ };
		if ( !request_json( this->m_account, "", root, error ) )
			return false;
		if ( !parse_account_info_json( root, info, server, error ) )
			return false;

		if ( !info.m_authenticated )
		{
			error = info.m_message;
			if ( error.empty( ) )
				error = info.m_status.empty( ) ? "Authentication failed" : info.m_status;

			return false;
		}

		return true;
	}

	bool c_client::get_live_categories( std::vector< category_t >& out, std::string& error ) const
	{
		return fetch_categories( this->m_account, "get_live_categories", out, error );
	}

	bool c_client::get_vod_categories( std::vector< category_t >& out, std::string& error ) const
	{
		return fetch_categories( this->m_account, "get_vod_categories", out, error );
	}

	bool c_client::get_series_categories( std::vector< category_t >& out, std::string& error ) const
	{
		return fetch_categories( this->m_account, "get_series_categories", out, error );
	}

	bool c_client::get_live_streams( std::vector< live_stream_t >& out, std::string& error, const std::string& category_id, const transfer_progress_t& progress ) const
	{
		std::string extra = "action=get_live_streams";
		if ( !category_id.empty( ) )
			extra += "&category_id=" + url_encode( category_id );

		std::string body{ };
		if ( !fetch_body( api_url( this->m_account, extra ), body, error, progress ) )
			return false;

		return parse_live_streams_json( body, out, error );
	}

	bool c_client::get_vod_streams( std::vector< vod_stream_t >& out, std::string& error, const std::string& category_id, const transfer_progress_t& progress ) const
	{
		std::string extra = "action=get_vod_streams";
		if ( !category_id.empty( ) )
			extra += "&category_id=" + url_encode( category_id );

		std::string body{ };
		if ( !fetch_body( api_url( this->m_account, extra ), body, error, progress, 60 ) )
			return false;

		if ( !parse_vod_streams_json( body, out, error ) )
			return false;

		deduplicate_vod_streams( out );
		return true;
	}

	bool c_client::get_vod_info( int vod_id, vod_info_t& out, std::string& error ) const
	{
		out = vod_info_t{ };
		if ( vod_id <= 0 )
		{
			error = "Invalid movie";
			return false;
		}

		nlohmann::json root{ };
		if ( !request_json( this->m_account, "action=get_vod_info&vod_id=" + std::to_string( vod_id ), root, error ) )
			return false;

		if ( !root.is_object( ) )
		{
			error = "Unexpected response from server";
			return false;
		}

		const nlohmann::json* info = find_object( root, "info" );
		if ( info == nullptr )
			info = &root;

		out.m_plot = json_text( *info, "plot" );
		if ( out.m_plot.empty( ) )
			out.m_plot = json_text( *info, "description" );
		out.m_cast = json_text( *info, "cast" );
		out.m_director = json_text( *info, "director" );
		out.m_genre = json_text( *info, "genre" );
		out.m_release_date = json_string( *info, "releaseDate" );
		if ( out.m_release_date.empty( ) )
			out.m_release_date = json_string( *info, "releasedate" );
		if ( out.m_release_date.empty( ) )
			out.m_release_date = json_string( *info, "release_date" );
		out.m_duration = json_string( *info, "duration" );
		out.m_rating = json_string( *info, "rating" );
		out.m_image = json_string( *info, "movie_image" );
		if ( out.m_image.empty( ) )
			out.m_image = json_string( *info, "cover" );
		out.m_trailer = json_string( *info, "youtube_trailer" );
		out.m_backdrop = json_string( *info, "backdrop" );

		const auto backdrop = info->find( "backdrop_path" );
		if ( backdrop != info->end( ) )
		{
			if ( backdrop->is_string( ) )
				out.m_backdrop = backdrop->get< std::string >( );
			else if ( backdrop->is_array( ) && !backdrop->empty( ) && backdrop->front( ).is_string( ) )
				out.m_backdrop = backdrop->front( ).get< std::string >( );
		}

		return true;
	}

	bool c_client::get_series( std::vector< series_t >& out, std::string& error, const std::string& category_id, const transfer_progress_t& progress ) const
	{
		std::string extra = "action=get_series";
		if ( !category_id.empty( ) )
			extra += "&category_id=" + url_encode( category_id );

		nlohmann::json root{ };
		if ( !request_array( this->m_account, extra, root, error, progress ) )
			return false;

		out.clear( );
		for ( const nlohmann::json& item : root )
		{
			if ( !item.is_object( ) )
				continue;

			series_t series{ };
			series.m_num = static_cast< int >( json_int( item, "num", 0 ) );
			series.m_series_id = static_cast< int >( json_int( item, "series_id", 0 ) );
			series.m_name = json_string( item, "name" );
			series.m_category_id = json_string( item, "category_id" );
			const auto category_ids = item.find( "category_ids" );
			if ( category_ids != item.end( ) && category_ids->is_array( ) )
			{
				for ( const nlohmann::json& category_entry : *category_ids )
				{
					if ( category_entry.is_string( ) )
					{
						const std::string id = category_entry.get< std::string >( );
						if ( !id.empty( ) )
							series.m_category_ids.push_back( id );
					}
					else if ( category_entry.is_number_unsigned( ) )
					{
						series.m_category_ids.push_back( std::to_string( category_entry.get< std::uint64_t >( ) ) );
					}
					else if ( category_entry.is_number_integer( ) )
					{
						series.m_category_ids.push_back( std::to_string( category_entry.get< std::int64_t >( ) ) );
					}
				}
			}
			if ( !series.m_category_id.empty( ) && std::find( series.m_category_ids.begin( ), series.m_category_ids.end( ), series.m_category_id ) == series.m_category_ids.end( ) )
				series.m_category_ids.push_back( series.m_category_id );
			series.m_cover = json_string( item, "cover" );
			series.m_backdrop = json_string( item, "backdrop_path" );
			series.m_plot = json_text( item, "plot" );
			series.m_cast = json_text( item, "cast" );
			series.m_director = json_text( item, "director" );
			series.m_genre = json_text( item, "genre" );
			series.m_release_date = json_string( item, "releaseDate" );
			if ( series.m_release_date.empty( ) )
				series.m_release_date = json_string( item, "release_date" );
			series.m_rating = json_string( item, "rating" );
			series.m_trailer = json_string( item, "youtube_trailer" );

			double rating_value = parse_number( json_string( item, "rating_5based" ) );
			if ( rating_value <= 0.0 )
				rating_value = parse_number( series.m_rating );
			series.m_rating_value = rating_value;
			if ( series.m_rating.empty( ) && rating_value > 0.0 )
			{
				char rating_buf[ 32 ]{ };
				std::snprintf( rating_buf, sizeof( rating_buf ), "%.1f", rating_value );
				series.m_rating = rating_buf;
			}

			if ( series.m_series_id == 0 )
				continue;

			out.push_back( series );
		}

		return true;
	}

	static void append_series_episode( const nlohmann::json& item, int season_number, int fallback_num, std::vector< episode_t >& out )
	{
		if ( !item.is_object( ) )
			return;

		episode_t episode{ };
		episode.m_id = static_cast< int >( json_int( item, "id", json_int( item, "stream_id", 0 ) ) );
		episode.m_episode_num = static_cast< int >( json_int( item, "episode_num", fallback_num ) );
		episode.m_season = static_cast< int >( json_int( item, "season", season_number ) );
		episode.m_container_extension = json_string( item, "container_extension" );
		if ( episode.m_id <= 0 )
			return;

		std::string title = json_string( item, "title" );
		const std::size_t separator = title.rfind( " - " );
		if ( separator != std::string::npos && separator + 3 < title.size( ) )
			title = title.substr( separator + 3 );
		episode.m_title = std::move( title );
		if ( episode.m_episode_num <= 0 )
			episode.m_episode_num = fallback_num;
		if ( episode.m_season <= 0 )
			episode.m_season = season_number;

		const nlohmann::json* info = find_object( item, "info" );
		if ( info != nullptr )
		{
			if ( episode.m_title.empty( ) )
				episode.m_title = json_text( *info, "title" );
			episode.m_duration = json_string( *info, "duration" );
			episode.m_rating = json_string( *info, "rating" );
			episode.m_image = json_string( *info, "movie_image" );
			episode.m_air_date = json_string( *info, "air_date" );
		}

		out.push_back( std::move( episode ) );
	}

	static void append_series_season( int season_number, const nlohmann::json& list, series_info_t& out )
	{
		if ( season_number <= 0 || !list.is_array( ) )
			return;

		season_t season{ };
		season.m_season = season_number;
		int fallback_num = 1;
		for ( const nlohmann::json& item : list )
		{
			append_series_episode( item, season_number, fallback_num, season.m_episodes );
			fallback_num++;
		}

		if ( season.m_episodes.empty( ) )
			return;

		std::stable_sort( season.m_episodes.begin( ), season.m_episodes.end( ), [ ]( const episode_t& a, const episode_t& b )
		{
			if ( a.m_episode_num != b.m_episode_num )
				return a.m_episode_num < b.m_episode_num;
			return a.m_id < b.m_id;
		} );
		out.m_seasons.push_back( std::move( season ) );
	}

	bool c_client::get_series_info( int series_id, series_info_t& out, std::string& error ) const
	{
		out = series_info_t{ };
		if ( series_id <= 0 )
		{
			error = "Invalid series";
			return false;
		}

		nlohmann::json root{ };
		if ( !request_json( this->m_account, "action=get_series_info&series_id=" + std::to_string( series_id ), root, error ) )
			return false;

		if ( !root.is_object( ) )
		{
			error = "Unexpected response from server";
			return false;
		}

		const auto episodes = root.find( "episodes" );
		if ( episodes == root.end( ) || episodes->is_null( ) )
			return true;

		if ( episodes->is_object( ) )
		{
			for ( auto it = episodes->begin( ); it != episodes->end( ); ++it )
			{
				const int season_number = std::atoi( it.key( ).c_str( ) );
				append_series_season( season_number, it.value( ), out );
			}
		}
		else if ( episodes->is_array( ) )
		{
			for ( const nlohmann::json& entry : *episodes )
			{
				if ( !entry.is_object( ) )
					continue;
				const int season_number = static_cast< int >( json_int( entry, "season", 0 ) );
				const auto list = entry.find( "episodes" );
				if ( list != entry.end( ) )
					append_series_season( season_number, *list, out );
				else
				{
					std::vector< episode_t > single{ };
					append_series_episode( entry, season_number, 1, single );
					if ( !single.empty( ) )
					{
						season_t season{ };
						season.m_season = season_number > 0 ? season_number : 1;
						season.m_episodes = std::move( single );
						out.m_seasons.push_back( std::move( season ) );
					}
				}
			}
		}

		std::stable_sort( out.m_seasons.begin( ), out.m_seasons.end( ), [ ]( const season_t& a, const season_t& b )
		{
			return a.m_season < b.m_season;
		} );
		return true;
	}

	bool c_client::get_short_epg( int stream_id, std::vector< epg_program_t >& out, std::string& error, int limit ) const
	{
		const std::string extra = "action=get_short_epg&stream_id=" + std::to_string( stream_id ) + "&limit=" + std::to_string( limit );

		nlohmann::json root{ };
		if ( !request_json( this->m_account, extra, root, error ) )
			return false;

		return parse_epg( root, out, error );
	}

	bool c_client::get_simple_data_table( int stream_id, std::vector< epg_program_t >& out, std::string& error ) const
	{
		const std::string extra = "action=get_simple_data_table&stream_id=" + std::to_string( stream_id );

		nlohmann::json root{ };
		if ( !request_json( this->m_account, extra, root, error ) )
			return false;

		return parse_epg( root, out, error );
	}

	bool c_client::get_xmltv( std::string& out, std::string& error ) const
	{
		return fetch_body( this->xmltv_url( ), out, error );
	}

	std::string c_client::live_url( int stream_id, const std::string& extension ) const
	{
		const std::string ext = extension.empty( ) ? std::string( "ts" ) : extension;

		return account_base( this->m_account ) + "/live/" + url_encode( this->m_account.m_username ) + "/" + url_encode( this->m_account.m_password ) + "/" + std::to_string( stream_id ) + "." + ext;
	}

	std::string c_client::vod_url( int stream_id, const std::string& extension ) const
	{
		const std::string ext = extension.empty( ) ? std::string( "mp4" ) : extension;

		return account_base( this->m_account ) + "/movie/" + url_encode( this->m_account.m_username ) + "/" + url_encode( this->m_account.m_password ) + "/" + std::to_string( stream_id ) + "." + ext;
	}

	std::string c_client::series_url( int stream_id, const std::string& extension ) const
	{
		const std::string ext = extension.empty( ) ? std::string( "mp4" ) : extension;

		return account_base( this->m_account ) + "/series/" + url_encode( this->m_account.m_username ) + "/" + url_encode( this->m_account.m_password ) + "/" + std::to_string( stream_id ) + "." + ext;
	}

	std::string c_client::playlist_url( const std::string& type, const std::string& output ) const
	{
		return account_base( this->m_account ) + "/get.php?username=" + url_encode( this->m_account.m_username ) + "&password=" + url_encode( this->m_account.m_password ) + "&type=" + url_encode( type ) + "&output=" + url_encode( output );
	}

	std::string c_client::xmltv_url( ) const
	{
		return account_base( this->m_account ) + "/xmltv.php?username=" + url_encode( this->m_account.m_username ) + "&password=" + url_encode( this->m_account.m_password );
	}
}
