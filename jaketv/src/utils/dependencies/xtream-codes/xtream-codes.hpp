#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace jaketv::xtream
{
	struct account_t
	{
		std::string m_host;
		int m_port = 0;
		std::string m_username;
		std::string m_password;
		std::string m_scheme = "http";
	};

	struct user_info_t
	{
		bool m_authenticated = false;
		std::string m_status;
		std::string m_message;
		std::string m_username;
		std::string m_exp_date;
		int m_max_connections = 0;
		bool m_has_active_connections = false;
		int m_active_connections = 0;
		bool m_is_trial = false;
		std::string m_created_at;
	};

	struct server_info_t
	{
		std::string m_url;
		std::string m_port;
		std::string m_https_port;
		std::string m_server_protocol;
		std::string m_timezone;
		std::int64_t m_timestamp_now = 0;
	};

	struct category_t
	{
		std::string m_id;
		std::string m_name;
		std::string m_parent_id;
	};

	struct live_stream_t
	{
		int m_num = 0;
		int m_stream_id = 0;
		std::string m_name;
		std::string m_category_id;
		std::string m_icon;
		std::string m_epg_channel_id;
		int m_tv_archive = 0;
		int m_tv_archive_duration = 0;
		std::string m_direct_source;
	};

	struct vod_stream_t
	{
		int m_num = 0;
		int m_stream_id = 0;
		std::string m_name;
		std::string m_category_id;
		std::vector< std::string > m_category_ids{ };
		std::string m_icon;
		std::string m_container_extension;
		std::string m_rating;
		std::int64_t m_added = 0;
		double m_rating_value = 0.0;
		std::string m_direct_source;
	};

	struct vod_info_t
	{
		std::string m_plot;
		std::string m_cast;
		std::string m_director;
		std::string m_genre;
		std::string m_release_date;
		std::string m_duration;
		std::string m_rating;
		std::string m_image;
		std::string m_backdrop;
		std::string m_trailer;
	};

	struct series_t
	{
		int m_num = 0;
		int m_series_id = 0;
		std::string m_name;
		std::string m_category_id;
		std::vector< std::string > m_category_ids{ };
		std::string m_cover;
		std::string m_backdrop;
		std::string m_plot;
		std::string m_cast;
		std::string m_director;
		std::string m_genre;
		std::string m_release_date;
		std::string m_rating;
		double m_rating_value = 0.0;
		std::string m_trailer;
	};

	struct episode_t
	{
		int m_id = 0;
		int m_episode_num = 0;
		int m_season = 0;
		std::string m_title;
		std::string m_container_extension;
		std::string m_duration;
		std::string m_rating;
		std::string m_image;
		std::string m_air_date;
	};

	struct season_t
	{
		int m_season = 0;
		std::vector< episode_t > m_episodes{ };
	};

	struct series_info_t
	{
		std::vector< season_t > m_seasons{ };
	};

	struct epg_program_t
	{
		std::int64_t m_start = 0;
		std::int64_t m_stop = 0;
		std::string m_title;
		std::string m_description;
	};

	using transfer_progress_t = std::function< void( std::uint64_t downloaded, std::uint64_t total ) >;

	class c_client
	{
	public:
		c_client( ) = default;
		explicit c_client( account_t account );

		const account_t& account( ) const;
		void set_account( const account_t& account );

		bool login( user_info_t& info, server_info_t& server, std::string& error ) const;
		bool get_account_info( user_info_t& info, server_info_t& server, std::string& error ) const;
		bool get_live_categories( std::vector< category_t >& out, std::string& error ) const;
		bool get_vod_categories( std::vector< category_t >& out, std::string& error ) const;
		bool get_series_categories( std::vector< category_t >& out, std::string& error ) const;
		bool get_live_streams( std::vector< live_stream_t >& out, std::string& error, const std::string& category_id = "", const transfer_progress_t& progress = { } ) const;
		bool get_vod_streams( std::vector< vod_stream_t >& out, std::string& error, const std::string& category_id = "", const transfer_progress_t& progress = { } ) const;
		bool get_vod_info( int vod_id, vod_info_t& out, std::string& error ) const;
		bool get_series( std::vector< series_t >& out, std::string& error, const std::string& category_id = "", const transfer_progress_t& progress = { } ) const;
		bool get_series_info( int series_id, series_info_t& out, std::string& error ) const;
		bool get_short_epg( int stream_id, std::vector< epg_program_t >& out, std::string& error, int limit = 4 ) const;
		bool get_simple_data_table( int stream_id, std::vector< epg_program_t >& out, std::string& error ) const;
		bool get_xmltv( std::string& out, std::string& error ) const;

		std::string live_url( int stream_id, const std::string& extension = "ts" ) const;
		std::string vod_url( int stream_id, const std::string& extension ) const;
		std::string series_url( int stream_id, const std::string& extension ) const;
		std::string playlist_url( const std::string& type = "m3u_plus", const std::string& output = "ts" ) const;
		std::string xmltv_url( ) const;

	private:
		account_t m_account;
	};
}
