#include "xtream-codes.hpp"

#include "../http/http.hpp"
#include "../json/json.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <string>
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

	static bool fetch_body( const std::string& url, std::string& body, std::string& error, const transfer_progress_t& progress = { } )
	{
		const http_response_t response = http_get( url, progress );

		if ( !response.m_ok )
		{
			error = response.m_error.empty( ) ? "Request failed" : response.m_error;
			return false;
		}

		if ( response.m_status < 200 || response.m_status >= 300 )
		{
			error = "HTTP " + std::to_string( response.m_status );
			return false;
		}

		body = response.m_body;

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

	bool c_client::login( user_info_t& info, server_info_t& server, std::string& error ) const
	{
		info = user_info_t{ };
		server = server_info_t{ };

		nlohmann::json root{ };
		if ( !request_json( this->m_account, "", root, error ) )
			return false;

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

		nlohmann::json root{ };
		if ( !request_array( this->m_account, extra, root, error, progress ) )
			return false;

		out.clear( );
		for ( const nlohmann::json& item : root )
		{
			if ( !item.is_object( ) )
				continue;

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
				continue;

			out.push_back( stream );
		}

		return true;
	}

	bool c_client::get_vod_streams( std::vector< vod_stream_t >& out, std::string& error, const std::string& category_id ) const
	{
		std::string extra = "action=get_vod_streams";
		if ( !category_id.empty( ) )
			extra += "&category_id=" + url_encode( category_id );

		nlohmann::json root{ };
		if ( !request_array( this->m_account, extra, root, error ) )
			return false;

		out.clear( );
		for ( const nlohmann::json& item : root )
		{
			if ( !item.is_object( ) )
				continue;

			vod_stream_t stream{ };
			stream.m_num = static_cast< int >( json_int( item, "num", 0 ) );
			stream.m_stream_id = static_cast< int >( json_int( item, "stream_id", 0 ) );
			stream.m_name = json_string( item, "name" );
			stream.m_category_id = json_string( item, "category_id" );
			stream.m_icon = json_string( item, "stream_icon" );
			stream.m_container_extension = json_string( item, "container_extension" );
			stream.m_rating = json_string( item, "rating" );
			stream.m_direct_source = json_string( item, "direct_source" );

			if ( stream.m_stream_id == 0 )
				continue;

			out.push_back( stream );
		}

		return true;
	}

	bool c_client::get_series( std::vector< series_t >& out, std::string& error, const std::string& category_id ) const
	{
		std::string extra = "action=get_series";
		if ( !category_id.empty( ) )
			extra += "&category_id=" + url_encode( category_id );

		nlohmann::json root{ };
		if ( !request_array( this->m_account, extra, root, error ) )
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
			series.m_cover = json_string( item, "cover" );
			series.m_plot = json_string( item, "plot" );
			series.m_cast = json_string( item, "cast" );
			series.m_director = json_string( item, "director" );
			series.m_genre = json_string( item, "genre" );
			series.m_release_date = json_string( item, "releaseDate" );
			if ( series.m_release_date.empty( ) )
				series.m_release_date = json_string( item, "release_date" );

			series.m_rating = json_string( item, "rating" );

			if ( series.m_series_id == 0 )
				continue;

			out.push_back( series );
		}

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
