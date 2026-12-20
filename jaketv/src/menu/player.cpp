#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "player.hpp"

#include "menu.hpp"
#include "win95/win95.hpp"
#include "../core/live_state_store/live_state_store.hpp"
#include "../core/media_player/media_player.hpp"
#include "../core/movie_progress_store/movie_progress_store.hpp"
#include "../core/series_progress_store/series_progress_store.hpp"
#include "../core/xtream_service/xtream_service.hpp"
#include "../utils/dependencies/d3d11-window/d3d11-window.hpp"
#include "../utils/dependencies/imgui/imgui_internal.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace jaketv::menu::player
{
	using namespace win95;

	enum e_state : std::uint8_t
	{
		state_stopped = 0,
		state_playing = 1,
		state_paused = 2,
		state_ended = 3
	};

	enum e_view_mode : std::uint8_t
	{
		view_mini = 0,
		view_fill = 1,
		view_fullscreen = 2
	};

	enum e_title_icon : std::uint8_t
	{
		title_icon_close = 0,
		title_icon_fullscreen = 1,
		title_icon_fill = 2,
		title_icon_options = 3
	};

	enum e_ctrl_icon : std::uint8_t
	{
		ctrl_icon_play = 0,
		ctrl_icon_pause = 1,
		ctrl_icon_stop = 2,
		ctrl_icon_skip_back = 3,
		ctrl_icon_skip_forward = 4,
		ctrl_icon_go_live = 5,
		ctrl_icon_volume = 6,
		ctrl_icon_muted = 7,
		ctrl_icon_options = 8,
		ctrl_icon_fullscreen = 9,
		ctrl_icon_restore = 10,
		ctrl_icon_exit = 11
	};

	enum e_aspect_mode : std::uint8_t
	{
		aspect_fit = 0,
		aspect_fill = 1,
		aspect_stretch = 2,
		aspect_4_3 = 3,
		aspect_16_9 = 4
	};

	struct player_state_t
	{
		bool m_open = false;
		e_view_mode m_mode = e_view_mode::view_mini;
		e_view_mode m_fullscreen_return = e_view_mode::view_mini;
		e_state m_state = e_state::state_stopped;
		int m_stream_id = 0;
		std::string m_name{ };
		bool m_vod = false;
		bool m_series = false;
		int m_series_id = 0;
		int m_episode_season = 0;
		int m_episode_num = 0;
		std::string m_episode_title{ };
		int m_next_season = 0;
		int m_next_episode_num = 0;
		int m_next_episode_id = 0;
		std::string m_next_episode_title{ };
		std::string m_extension{ };
		double m_seek_preview = 0.0;
		bool m_seeking = false;
		double m_last_progress_save = -1.0;
		int m_last_engine_state = 0;
		float m_volume = 0.8f;
		bool m_muted = false;
		bool m_behind_live = false;
		e_aspect_mode m_aspect = e_aspect_mode::aspect_fit;
		bool m_show_stats = false;
		ImVec2 m_options_anchor{ };
	};

	static const float margin = 10.0f;
	static const float frame = 3.0f;
	static const float title_h = 18.0f;
	static const float row_gap = 2.0f;
	static const float controls_h = 26.0f;
	static const float chrome_h = frame + title_h + row_gap + row_gap + controls_h + frame;
	static const float min_video_h = 48.0f;
	static const float fullscreen_bar_h = 44.0f;
	static const float fullscreen_bar_bottom = 24.0f;
	static const float fullscreen_trigger_h = 130.0f;

	static player_state_t& state( )
	{
		static player_state_t st;
		return st;
	}

	static void add_clipped_text( ImDrawList* dl, ImVec2 pos, ImColor col, const char* text, float max_width )
	{
		if ( text == nullptr || text[ 0 ] == '\0' || max_width <= 0.0f )
			return;

		const float lh = ImGui::GetTextLineHeight( );
		const ImVec2 pos_max( pos.x + max_width, pos.y + lh );
		ImGui::PushStyleColor( ImGuiCol_Text, col.Value );
		ImGui::RenderTextEllipsis( dl, pos, pos_max, pos_max.x, text, nullptr, nullptr );
		ImGui::PopStyleColor( );
	}

	static void add_centered_text( ImDrawList* dl, float center_x, float center_y, ImColor col, const char* text, float max_width )
	{
		if ( text == nullptr || text[ 0 ] == '\0' || max_width <= 0.0f )
			return;

		const float lh = ImGui::GetTextLineHeight( );
		const float text_w = ImGui::CalcTextSize( text ).x;
		const float width = text_w < max_width ? text_w : max_width;
		const ImVec2 pos( std::floor( center_x - width * 0.5f ), std::floor( center_y - lh * 0.5f ) );
		const ImVec2 pos_max( pos.x + width, pos.y + lh );
		ImGui::PushStyleColor( ImGuiCol_Text, col.Value );
		ImGui::RenderTextEllipsis( dl, pos, pos_max, pos_max.x, text, nullptr, nullptr );
		ImGui::PopStyleColor( );
	}

	static void format_volume( float volume, char* buffer, std::size_t size )
	{
		const int percent = static_cast< int >( std::lround( volume * 100.0f ) );
		std::snprintf( buffer, size, "%d%%", percent );
	}

	static e_ctrl_icon play_button_icon( e_state state )
	{
		if ( state == e_state::state_playing )
			return e_ctrl_icon::ctrl_icon_pause;
		return e_ctrl_icon::ctrl_icon_play;
	}

	static e_ctrl_icon mute_button_icon( bool muted )
	{
		return muted ? e_ctrl_icon::ctrl_icon_muted : e_ctrl_icon::ctrl_icon_volume;
	}

	static std::string live_stream_url( int stream_id )
	{
		const xtream::c_client client( xtream_service.account( ) );
		return client.live_url( stream_id );
	}

	static std::string vod_stream_url( int stream_id, const std::string& extension )
	{
		const xtream::c_client client( xtream_service.account( ) );
		return client.vod_url( stream_id, extension );
	}

	static std::string series_stream_url( int stream_id, const std::string& extension )
	{
		const xtream::c_client client( xtream_service.account( ) );
		return client.series_url( stream_id, extension );
	}

	static std::string vod_media_url( const player_state_t& st, int stream_id, const std::string& extension )
	{
		return st.m_series ? series_stream_url( stream_id, extension ) : vod_stream_url( stream_id, extension );
	}

	static void format_playback_time( double seconds, char* buffer, std::size_t size )
	{
		if ( !( seconds >= 0.0 ) )
			seconds = 0.0;

		const int total = static_cast< int >( seconds );
		const int hours = total / 3600;
		const int minutes = ( total % 3600 ) / 60;
		const int secs = total % 60;
		if ( hours > 0 )
			std::snprintf( buffer, size, "%d:%02d:%02d", hours, minutes, secs );
		else
			std::snprintf( buffer, size, "%02d:%02d", minutes, secs );
	}

	static void flush_vod_progress( player_state_t& st )
	{
		if ( !st.m_vod || !st.m_open || st.m_stream_id <= 0 )
			return;
		if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
			return;

		const xtream::account_t account = xtream_service.account( );
		const e_playback_state engine_state = media_player.state( );
		if ( engine_state == e_playback_state::playback_state_ended )
		{
			movie_progress_store.remove( account, st.m_stream_id );
			if ( st.m_series && st.m_series_id > 0 )
			{
				if ( st.m_next_episode_id > 0 )
					series_progress_store.set( account, st.m_series_id, st.m_next_season, st.m_next_episode_num, st.m_next_episode_id, st.m_next_episode_title, 0.0, 0.0 );
				else
					series_progress_store.remove_episode( account, st.m_series_id, st.m_stream_id );
			}
			st.m_last_progress_save = ImGui::GetTime( );
			return;
		}

		if ( engine_state != e_playback_state::playback_state_playing && engine_state != e_playback_state::playback_state_paused && engine_state != e_playback_state::playback_state_connecting && engine_state != e_playback_state::playback_state_reconnecting )
			return;

		const double position = media_player.position_seconds( );
		const double duration = media_player.duration_seconds( );
		if ( position > 0.5 && ( duration <= 0.0 || position < duration - 1.0 ) )
		{
			movie_progress_store.set( account, st.m_stream_id, position, duration );
			if ( st.m_series && st.m_series_id > 0 )
				series_progress_store.set( account, st.m_series_id, st.m_episode_season, st.m_episode_num, st.m_stream_id, st.m_episode_title, position, duration );
		}
		else if ( duration > 0.0 && position >= duration - 1.0 )
		{
			movie_progress_store.remove( account, st.m_stream_id );
			if ( st.m_series && st.m_series_id > 0 )
				series_progress_store.remove_episode( account, st.m_series_id, st.m_stream_id );
		}
		st.m_last_progress_save = ImGui::GetTime( );
	}

	static void sync_state( player_state_t& st )
	{
		const e_playback_state engine_state = media_player.state( );
		if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_connecting || engine_state == e_playback_state::playback_state_reconnecting )
			st.m_state = e_state::state_playing;
		else if ( engine_state == e_playback_state::playback_state_paused )
			st.m_state = e_state::state_paused;
		else if ( engine_state == e_playback_state::playback_state_ended )
			st.m_state = e_state::state_ended;
		else
			st.m_state = e_state::state_stopped;
	}

	static bool go_live_visible( const player_state_t& st )
	{
		if ( st.m_vod || !st.m_behind_live || st.m_stream_id <= 0 )
			return false;

		const e_playback_state engine_state = media_player.state( );
		return engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused || engine_state == e_playback_state::playback_state_connecting || engine_state == e_playback_state::playback_state_reconnecting;
	}

	static void apply_control_actions( player_state_t& st, bool play_clicked, bool stop_clicked, bool live_clicked, bool mute_clicked )
	{
		if ( play_clicked )
		{
			const e_playback_state engine_state = media_player.state( );
			if ( st.m_vod )
			{
				if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_connecting || engine_state == e_playback_state::playback_state_reconnecting )
				{
					media_player.pause( );
					st.m_state = e_state::state_paused;
					flush_vod_progress( st );
				}
				else if ( engine_state == e_playback_state::playback_state_paused )
				{
					media_player.resume( );
					st.m_state = e_state::state_playing;
				}
				else if ( st.m_stream_id > 0 )
				{
					media_player.set_volume( st.m_volume );
					media_player.set_muted( st.m_muted );
					media_player.set_hardware_decoding( settings.m_hardware_decoding );
					media_player.open_vod( vod_media_url( st, st.m_stream_id, st.m_extension ), 0.0 );
					st.m_state = e_state::state_playing;
					st.m_seeking = false;
					st.m_seek_preview = 0.0;
					st.m_last_progress_save = -1.0;
				}
			}
			else if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_connecting )
			{
				media_player.pause( );
				st.m_state = e_state::state_paused;
				st.m_behind_live = true;
			}
			else if ( engine_state == e_playback_state::playback_state_paused )
			{
				media_player.resume( );
				st.m_state = e_state::state_playing;
			}
			else if ( st.m_stream_id > 0 )
			{
				media_player.set_volume( st.m_volume );
				media_player.set_muted( st.m_muted );
				media_player.set_hardware_decoding( settings.m_hardware_decoding );
				media_player.open( live_stream_url( st.m_stream_id ) );
				st.m_state = e_state::state_playing;
				st.m_behind_live = false;
			}
		}

		if ( stop_clicked )
		{
			if ( st.m_vod )
				flush_vod_progress( st );
			media_player.stop( );
			st.m_state = e_state::state_stopped;
			st.m_behind_live = false;
			st.m_seeking = false;
		}

		if ( live_clicked && !st.m_vod && st.m_stream_id > 0 )
		{
			media_player.set_volume( st.m_volume );
			media_player.set_muted( st.m_muted );
			media_player.set_hardware_decoding( settings.m_hardware_decoding );
			media_player.open( live_stream_url( st.m_stream_id ) );
			st.m_state = e_state::state_playing;
			st.m_behind_live = false;
		}

		if ( mute_clicked )
		{
			st.m_muted = !st.m_muted;
			media_player.set_muted( st.m_muted );
			settings.m_muted = st.m_muted;
			save_settings( );
		}
	}

	static bool compute_rect( ImVec2 area_min, ImVec2 area_max, ImVec2& rect_min, ImVec2& rect_max )
	{
		const float avail_w = ( area_max.x - area_min.x ) - margin * 2.0f;
		const float avail_h = ( area_max.y - area_min.y ) - margin * 2.0f;
		if ( avail_w < 160.0f || avail_h < chrome_h + min_video_h )
			return false;

		float panel_w = std::clamp( std::floor( avail_w * 0.42f ), 240.0f, 360.0f );
		if ( panel_w > avail_w )
			panel_w = std::floor( avail_w );

		float video_h = std::floor( ( panel_w - frame * 2.0f ) * 9.0f / 16.0f );
		if ( chrome_h + video_h > avail_h )
		{
			video_h = std::floor( avail_h - chrome_h );
			panel_w = std::floor( video_h * 16.0f / 9.0f ) + frame * 2.0f;
		}

		const float panel_h = chrome_h + video_h;
		rect_max = ImVec2( std::floor( area_max.x - margin ), std::floor( area_max.y - margin ) );
		rect_min = ImVec2( rect_max.x - panel_w, rect_max.y - panel_h );
		return true;
	}

	static void draw_ctrl_icon( ImDrawList* dl, ImVec2 a, ImVec2 b, e_ctrl_icon icon )
	{
		const float cx = std::floor( ( a.x + b.x ) * 0.5f );
		const float cy = std::floor( ( a.y + b.y ) * 0.5f );
		const float x0 = cx - 7.0f;
		const float y0 = cy - 7.0f;

		if ( icon == e_ctrl_icon::ctrl_icon_play )
		{
			static const int widths[ 12 ] = { 3, 4, 5, 6, 7, 8, 8, 7, 6, 5, 4, 3 };
			for ( int i = 0; i < 12; i++ )
				px( dl, x0 + 3.0f, y0 + 1.0f + static_cast< float >( i ), static_cast< float >( widths[ i ] ), 1.0f, c_text );
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_pause )
		{
			px( dl, x0 + 3.0f, y0 + 1.0f, 3.0f, 12.0f, c_text );
			px( dl, x0 + 8.0f, y0 + 1.0f, 3.0f, 12.0f, c_text );
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_stop )
		{
			px( dl, x0 + 3.0f, y0 + 3.0f, 8.0f, 8.0f, c_text );
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_skip_back || icon == e_ctrl_icon::ctrl_icon_skip_forward )
		{
			static const int widths[ 8 ] = { 1, 2, 3, 4, 4, 3, 2, 1 };
			const bool back = icon == e_ctrl_icon::ctrl_icon_skip_back;
			for ( int i = 0; i < 8; i++ )
			{
				const float w = static_cast< float >( widths[ i ] );
				const float y = y0 + 3.0f + static_cast< float >( i );
				if ( back )
				{
					px( dl, x0 + 6.0f - w, y, w, 1.0f, c_text );
					px( dl, x0 + 12.0f - w, y, w, 1.0f, c_text );
				}
				else
				{
					px( dl, x0 + 2.0f, y, w, 1.0f, c_text );
					px( dl, x0 + 8.0f, y, w, 1.0f, c_text );
				}
			}
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_go_live )
		{
			static const char* rows[ 10 ] =
			{
				"...kkkk...",
				"..krrrrk..",
				".krrrrrrk.",
				".krrrrrrk.",
				"krrrrrrrrk",
				"krrrrrrrrk",
				".krrrrrrk.",
				".krrrrrrk.",
				"..krrrrk..",
				"...kkkk..."
			};
			for ( int row = 0; row < 10; row++ )
			{
				for ( int col = 0; col < 10; col++ )
				{
					const char cell = rows[ row ][ col ];
					if ( cell == '.' )
						continue;
					px( dl, x0 + 2.0f + static_cast< float >( col ), y0 + 2.0f + static_cast< float >( row ), 1.0f, 1.0f, cell == 'r' ? ImColor( 190, 32, 32, 255 ) : c_text );
				}
			}
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_volume || icon == e_ctrl_icon::ctrl_icon_muted )
		{
			px( dl, x0 + 2.0f, y0 + 5.0f, 2.0f, 4.0f, c_text );
			px( dl, x0 + 4.0f, y0 + 4.0f, 1.0f, 6.0f, c_text );
			px( dl, x0 + 5.0f, y0 + 3.0f, 1.0f, 8.0f, c_text );
			px( dl, x0 + 6.0f, y0 + 2.0f, 1.0f, 10.0f, c_text );
			if ( icon == e_ctrl_icon::ctrl_icon_muted )
			{
				px( dl, x0 + 8.0f, y0 + 5.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 9.0f, y0 + 6.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 10.0f, y0 + 7.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 11.0f, y0 + 8.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 11.0f, y0 + 5.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 10.0f, y0 + 6.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 9.0f, y0 + 7.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 8.0f, y0 + 8.0f, 1.0f, 1.0f, c_text );
			}
			else
			{
				px( dl, x0 + 8.0f, y0 + 5.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 9.0f, y0 + 6.0f, 1.0f, 2.0f, c_text );
				px( dl, x0 + 8.0f, y0 + 8.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 10.0f, y0 + 3.0f, 1.0f, 1.0f, c_text );
				px( dl, x0 + 11.0f, y0 + 4.0f, 1.0f, 6.0f, c_text );
				px( dl, x0 + 10.0f, y0 + 10.0f, 1.0f, 1.0f, c_text );
			}
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_options )
		{
			px( dl, x0 + 2.0f, y0 + 3.0f, 10.0f, 2.0f, c_text );
			px( dl, x0 + 8.0f, y0 + 2.0f, 4.0f, 4.0f, c_text );
			px( dl, x0 + 2.0f, y0 + 9.0f, 10.0f, 2.0f, c_text );
			px( dl, x0 + 3.0f, y0 + 8.0f, 4.0f, 4.0f, c_text );
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_fullscreen )
		{
			px( dl, x0 + 2.0f, y0 + 2.0f, 4.0f, 2.0f, c_text );
			px( dl, x0 + 2.0f, y0 + 2.0f, 2.0f, 4.0f, c_text );
			px( dl, x0 + 8.0f, y0 + 2.0f, 4.0f, 2.0f, c_text );
			px( dl, x0 + 10.0f, y0 + 2.0f, 2.0f, 4.0f, c_text );
			px( dl, x0 + 2.0f, y0 + 10.0f, 4.0f, 2.0f, c_text );
			px( dl, x0 + 2.0f, y0 + 8.0f, 2.0f, 4.0f, c_text );
			px( dl, x0 + 8.0f, y0 + 10.0f, 4.0f, 2.0f, c_text );
			px( dl, x0 + 10.0f, y0 + 8.0f, 2.0f, 4.0f, c_text );
			return;
		}

		if ( icon == e_ctrl_icon::ctrl_icon_restore )
		{
			px( dl, x0 + 2.0f, y0 + 2.0f, 7.0f, 1.0f, c_text );
			px( dl, x0 + 2.0f, y0 + 8.0f, 7.0f, 1.0f, c_text );
			px( dl, x0 + 2.0f, y0 + 2.0f, 1.0f, 7.0f, c_text );
			px( dl, x0 + 8.0f, y0 + 2.0f, 1.0f, 7.0f, c_text );
			px( dl, x0 + 4.0f, y0 + 4.0f, 8.0f, 8.0f, c_face );
			px( dl, x0 + 4.0f, y0 + 4.0f, 8.0f, 1.0f, c_text );
			px( dl, x0 + 4.0f, y0 + 11.0f, 8.0f, 1.0f, c_text );
			px( dl, x0 + 4.0f, y0 + 4.0f, 1.0f, 8.0f, c_text );
			px( dl, x0 + 11.0f, y0 + 4.0f, 1.0f, 8.0f, c_text );
			return;
		}

		px( dl, x0 + 10.0f, y0 + 2.0f, 2.0f, 10.0f, c_text );
		px( dl, x0 + 7.0f, y0 + 2.0f, 3.0f, 1.0f, c_text );
		px( dl, x0 + 7.0f, y0 + 11.0f, 3.0f, 1.0f, c_text );
		px( dl, x0 + 6.0f, y0 + 6.0f, 4.0f, 2.0f, c_text );
		static const int arrow[ 10 ] = { 1, 2, 3, 4, 5, 5, 4, 3, 2, 1 };
		for ( int i = 0; i < 10; i++ )
		{
			const float w = static_cast< float >( arrow[ i ] );
			px( dl, x0 + 7.0f - w, y0 + 2.0f + static_cast< float >( i ), w, 1.0f, c_text );
		}
	}

	static bool icon_button( ImDrawList* dl, const char* id, ImVec2 a, ImVec2 b, e_ctrl_icon icon )
	{
		ImGui::SetCursorScreenPos( a );
		ImGui::PushID( id );
		const bool clicked = ImGui::InvisibleButton( "##b", ImVec2( b.x - a.x, b.y - a.y ) );
		const bool held = ImGui::IsItemActive( );
		const bool hovered = ImGui::IsItemHovered( );
		ImGui::PopID( );

		dl->AddRectFilled( a, b, c_face );
		const bool pressed = held && hovered;
		if ( pressed )
			draw_sunken( dl, a, b );
		else
			draw_raised( dl, a, b );

		if ( pressed )
			draw_ctrl_icon( dl, ImVec2( a.x + 1.0f, a.y + 1.0f ), ImVec2( b.x + 1.0f, b.y + 1.0f ), icon );
		else
			draw_ctrl_icon( dl, a, b, icon );
		return clicked;
	}

	static bool title_button( ImDrawList* dl, const char* id, ImVec2 a, ImVec2 b, e_title_icon icon )
	{
		ImGui::SetCursorScreenPos( a );
		ImGui::PushID( id );
		const bool clicked = ImGui::InvisibleButton( "##b", ImVec2( b.x - a.x, b.y - a.y ) );
		const bool held = ImGui::IsItemActive( );
		const bool hovered = ImGui::IsItemHovered( );
		ImGui::PopID( );

		dl->AddRectFilled( a, b, c_face );
		const bool pressed = held && hovered;
		if ( pressed )
			draw_sunken( dl, a, b );
		else
			draw_raised( dl, a, b );

		const float ox = pressed ? 1.0f : 0.0f;
		const float oy = pressed ? 1.0f : 0.0f;
		const float x = a.x + 4.0f + ox;
		const float y = a.y + 3.0f + oy;

		if ( icon == e_title_icon::title_icon_fullscreen )
		{
			px( dl, x, y, 8.0f, 2.0f, c_text );
			px( dl, x, y, 1.0f, 8.0f, c_text );
			px( dl, x + 7.0f, y, 1.0f, 8.0f, c_text );
			px( dl, x, y + 7.0f, 8.0f, 1.0f, c_text );
			return clicked;
		}

		if ( icon == e_title_icon::title_icon_fill )
		{
			px( dl, x, y, 8.0f, 1.0f, c_text );
			px( dl, x, y + 7.0f, 8.0f, 1.0f, c_text );
			px( dl, x, y, 1.0f, 8.0f, c_text );
			px( dl, x + 7.0f, y, 1.0f, 8.0f, c_text );
			px( dl, x + 2.0f, y + 3.0f, 4.0f, 3.0f, c_text );
			return clicked;
		}

		if ( icon == e_title_icon::title_icon_options )
		{
			px( dl, x, y + 3.0f, 2.0f, 2.0f, c_text );
			px( dl, x + 3.0f, y + 3.0f, 2.0f, 2.0f, c_text );
			px( dl, x + 6.0f, y + 3.0f, 2.0f, 2.0f, c_text );
			return clicked;
		}

		const float ix = 4.0f + ox;
		const float iy = 3.0f + oy;
		dl->AddLine( ImVec2( a.x + ix, a.y + iy ), ImVec2( b.x - ix, b.y - iy ), c_text, 1.4f );
		dl->AddLine( ImVec2( b.x - ix, a.y + iy ), ImVec2( a.x + ix, b.y - iy ), c_text, 1.4f );
		return clicked;
	}

	static void draw_badge( ImDrawList* dl, ImVec2 video_a, ImVec2 video_b, bool paused, float inset, float lh )
	{
		const char* badge = paused ? "PAUSED" : "LIVE";
		const ImVec2 badge_ts = ImGui::CalcTextSize( badge );
		const float badge_w = badge_ts.x + 8.0f;
		const float badge_h = lh + 4.0f;
		const ImVec2 badge_a( video_b.x - inset - badge_w, video_a.y + inset );
		const ImVec2 badge_b( badge_a.x + badge_w, badge_a.y + badge_h );
		dl->AddRectFilled( badge_a, badge_b, paused ? ImColor( 224, 180, 48, 255 ) : ImColor( 190, 32, 32, 255 ) );
		dl->AddText( ImVec2( std::floor( badge_a.x + 4.0f ), std::floor( badge_a.y + ( badge_h - lh ) * 0.5f ) ), paused ? ImColor( 0, 0, 0, 255 ) : c_white_text, badge );
	}

	static const char* aspect_label( e_aspect_mode mode )
	{
		switch ( mode )
		{
			case e_aspect_mode::aspect_fill:
				return "Fill";
			case e_aspect_mode::aspect_stretch:
				return "Stretch";
			case e_aspect_mode::aspect_4_3:
				return "4:3";
			case e_aspect_mode::aspect_16_9:
				return "16:9";
			default:
				return "Fit";
		}
	}

	struct video_frame_rect_t
	{
		ImVec2 m_image_a{ };
		ImVec2 m_image_b{ };
		ImVec2 m_view_a{ };
		ImVec2 m_view_b{ };
		bool m_clipped = false;
	};

	static video_frame_rect_t video_frame_rect( int width, int height, ImVec2 video_a, ImVec2 video_b, e_aspect_mode aspect )
	{
		const ImVec2 inner_a( video_a.x + 2.0f, video_a.y + 2.0f );
		const ImVec2 inner_b( video_b.x - 2.0f, video_b.y - 2.0f );
		video_frame_rect_t rect{ };
		rect.m_image_a = inner_a;
		rect.m_image_b = inner_b;
		rect.m_view_a = inner_a;
		rect.m_view_b = inner_b;

		const float inner_w = inner_b.x - inner_a.x;
		const float inner_h = inner_b.y - inner_a.y;
		if ( inner_w <= 0.0f || inner_h <= 0.0f )
		{
			rect.m_view_b = inner_a;
			return rect;
		}

		if ( aspect == e_aspect_mode::aspect_stretch )
			return rect;

		if ( aspect == e_aspect_mode::aspect_4_3 || aspect == e_aspect_mode::aspect_16_9 )
		{
			const float target = aspect == e_aspect_mode::aspect_16_9 ? 16.0f / 9.0f : 4.0f / 3.0f;
			float box_w = inner_w;
			float box_h = inner_w / target;
			if ( box_h > inner_h )
			{
				box_h = inner_h;
				box_w = inner_h * target;
			}

			const ImVec2 image_a( std::floor( inner_a.x + ( inner_w - box_w ) * 0.5f ), std::floor( inner_a.y + ( inner_h - box_h ) * 0.5f ) );
			rect.m_image_a = image_a;
			rect.m_image_b = ImVec2( image_a.x + box_w, image_a.y + box_h );
			rect.m_view_a = rect.m_image_a;
			rect.m_view_b = rect.m_image_b;
			return rect;
		}

		if ( width <= 0 || height <= 0 )
			return rect;

		const float scale_x = inner_w / static_cast< float >( width );
		const float scale_y = inner_h / static_cast< float >( height );
		const float scale = aspect == e_aspect_mode::aspect_fill ? ( scale_x > scale_y ? scale_x : scale_y ) : ( scale_x < scale_y ? scale_x : scale_y );
		const float draw_w = static_cast< float >( width ) * scale;
		const float draw_h = static_cast< float >( height ) * scale;
		const ImVec2 image_a( std::floor( inner_a.x + ( inner_w - draw_w ) * 0.5f ), std::floor( inner_a.y + ( inner_h - draw_h ) * 0.5f ) );
		rect.m_image_a = image_a;
		rect.m_image_b = ImVec2( image_a.x + draw_w, image_a.y + draw_h );
		if ( aspect == e_aspect_mode::aspect_fill )
		{
			rect.m_view_a = ImVec2( std::max( rect.m_image_a.x, inner_a.x ), std::max( rect.m_image_a.y, inner_a.y ) );
			rect.m_view_b = ImVec2( std::min( rect.m_image_b.x, inner_b.x ), std::min( rect.m_image_b.y, inner_b.y ) );
			rect.m_clipped = true;
		}
		else
		{
			rect.m_view_a = rect.m_image_a;
			rect.m_view_b = rect.m_image_b;
		}
		return rect;
	}

	static void draw_video_image( ImDrawList* dl, ID3D11ShaderResourceView* view, const video_frame_rect_t& rect )
	{
		if ( rect.m_view_b.x <= rect.m_view_a.x || rect.m_view_b.y <= rect.m_view_a.y )
			return;

		const ImTextureRef texture( static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( view ) ) );
		if ( rect.m_clipped )
			dl->PushClipRect( rect.m_view_a, rect.m_view_b, true );
		dl->AddImage( texture, rect.m_image_a, rect.m_image_b );
		if ( rect.m_clipped )
			dl->PopClipRect( );
	}

	static void draw_subtitle_text( ImDrawList* dl, const std::string& text, ImVec2 video_a, ImVec2 video_b )
	{
		if ( text.empty( ) )
			return;

		const float view_w = video_b.x - video_a.x;
		const float view_h = video_b.y - video_a.y;
		if ( view_w <= 0.0f || view_h <= 0.0f )
			return;

		ImFont* font = ImGui::GetFont( );
		const float font_size = std::max( 16.0f, std::floor( view_h * 0.05f ) );
		const float margin_x = std::max( 16.0f, view_w * 0.05f );
		const float max_w = std::max( 60.0f, view_w - margin_x * 2.0f );
		std::vector< std::string > lines{ };
		std::size_t start = 0;
		while ( start <= text.size( ) )
		{
			std::size_t end = text.find( '\n', start );
			if ( end == std::string::npos )
				end = text.size( );
			const std::string source = text.substr( start, end - start );
			std::string line{ };
			std::size_t pos = 0;
			while ( pos < source.size( ) )
			{
				while ( pos < source.size( ) && source[ pos ] == ' ' )
					pos++;
				std::size_t space = source.find( ' ', pos );
				if ( space == std::string::npos )
					space = source.size( );
				const std::string word = source.substr( pos, space - pos );
				if ( !word.empty( ) )
				{
					const std::string candidate = line.empty( ) ? word : line + " " + word;
					if ( !line.empty( ) && font->CalcTextSizeA( font_size, FLT_MAX, 0.0f, candidate.c_str( ) ).x > max_w )
					{
						lines.push_back( line );
						line = word;
					}
					else
					{
						line = candidate;
					}
				}
				pos = space;
			}
			if ( !line.empty( ) )
				lines.push_back( line );
			if ( end == text.size( ) )
				break;
			start = end + 1;
		}

		if ( lines.empty( ) )
			return;
		if ( lines.size( ) > 4 )
			lines.erase( lines.begin( ), lines.begin( ) + static_cast< std::ptrdiff_t >( lines.size( ) - 4 ) );

		const float outline = std::max( 1.0f, std::floor( font_size * 0.05f ) );
		const ImColor outline_color( 0, 0, 0, 255 );
		const float center_x = ( video_a.x + video_b.x ) * 0.5f;
		const float bottom_margin = std::max( 10.0f, view_h * 0.04f );
		float y = video_b.y - bottom_margin - static_cast< float >( lines.size( ) ) * font_size;
		dl->PushClipRect( video_a, video_b, true );
		for ( const std::string& line : lines )
		{
			if ( !line.empty( ) )
			{
				const float text_w = font->CalcTextSizeA( font_size, FLT_MAX, 0.0f, line.c_str( ) ).x;
				const ImVec2 pos( std::floor( center_x - text_w * 0.5f ), std::floor( y ) );
				for ( float dy = -outline; dy <= outline; dy += outline )
				{
					for ( float dx = -outline; dx <= outline; dx += outline )
					{
						if ( dx == 0.0f && dy == 0.0f )
							continue;
						dl->AddText( font, font_size, ImVec2( pos.x + dx, pos.y + dy ), outline_color, line.c_str( ) );
					}
				}
				dl->AddText( font, font_size, pos, c_white_text, line.c_str( ) );
			}
			y += font_size;
		}
		dl->PopClipRect( );
	}

	static void draw_stats_overlay( ImDrawList* dl, ImVec2 video_a, ImVec2 video_b, float lh )
	{
		const player_stats_t stats = media_player.stats( );
		char lines[ 5 ][ 128 ]{ };
		int count = 0;
		std::snprintf( lines[ count++ ], sizeof( lines[ 0 ] ), "Decoder: %s", stats.m_hardware_active ? "D3D11VA" : "Software" );
		std::snprintf( lines[ count++ ], sizeof( lines[ 0 ] ), "%dx%d @ %.1f fps", stats.m_width, stats.m_height, stats.m_fps );
		std::snprintf( lines[ count++ ], sizeof( lines[ 0 ] ), "Bitrate: %.2f Mbps", static_cast< double >( stats.m_bitrate_bps ) / 1000000.0 );
		std::snprintf( lines[ count++ ], sizeof( lines[ 0 ] ), "Queue: %d f / %.2fs", static_cast< int >( stats.m_queue_frames ), stats.m_queue_seconds );
		std::snprintf( lines[ count++ ], sizeof( lines[ 0 ] ), "Drop %llu  Under %llu  Rec %d",
			static_cast< unsigned long long >( stats.m_frames_dropped ),
			static_cast< unsigned long long >( stats.m_audio_underruns ),
			stats.m_reconnects );

		float text_w = 0.0f;
		for ( int i = 0; i < count; i++ )
			text_w = std::max( text_w, ImGui::CalcTextSize( lines[ i ] ).x );

		const float pad = 6.0f;
		const ImVec2 panel_a( video_a.x + 8.0f, video_a.y + 8.0f );
		const ImVec2 panel_b( panel_a.x + text_w + pad * 2.0f, panel_a.y + static_cast< float >( count ) * lh + pad * 2.0f - 2.0f );
		if ( panel_b.x > video_b.x - 4.0f || panel_b.y > video_b.y - 4.0f )
			return;

		dl->PushClipRect( video_a, video_b, true );
		dl->AddRectFilled( panel_a, panel_b, ImColor( 0, 0, 0, 185 ) );
		dl->AddRect( panel_a, panel_b, ImColor( 255, 255, 255, 70 ), 0.0f, 0, 1.0f );
		for ( int i = 0; i < count; i++ )
			dl->AddText( ImVec2( panel_a.x + pad, panel_a.y + pad + static_cast< float >( i ) * lh ), c_white_text, lines[ i ] );
		dl->PopClipRect( );
	}

	static void draw_reconnect_overlay( ImDrawList* dl, ImVec2 video_a, ImVec2 video_b, float lh )
	{
		const char* title = "Reconnecting...";
		const std::string error = media_player.error( );
		const float max_w = std::max( 60.0f, ( video_b.x - video_a.x ) - 24.0f );
		const float title_w = ImGui::CalcTextSize( title ).x;
		const float error_w = error.empty( ) ? 0.0f : ImGui::CalcTextSize( error.c_str( ) ).x;
		const float box_w = std::min( max_w, std::max( title_w, std::min( error_w, max_w - 16.0f ) ) + 24.0f );
		const float box_h = ( error.empty( ) ? lh : lh * 2.0f ) + 12.0f;
		const float cx = ( video_a.x + video_b.x ) * 0.5f;
		const ImVec2 box_a( std::floor( cx - box_w * 0.5f ), video_b.y - box_h - 10.0f );
		const ImVec2 box_b( box_a.x + box_w, box_a.y + box_h );
		dl->AddRectFilled( box_a, box_b, ImColor( 0, 0, 0, 190 ) );
		dl->AddRect( box_a, box_b, ImColor( 255, 255, 255, 70 ), 0.0f, 0, 1.0f );
		add_centered_text( dl, cx, box_a.y + 6.0f + lh * 0.5f, c_white_text, title, box_w - 12.0f );
		if ( !error.empty( ) )
			add_centered_text( dl, cx, box_a.y + 6.0f + lh * 1.5f, ImColor( 170, 170, 170, 255 ), error.c_str( ), box_w - 12.0f );
	}

	static void draw_ended_overlay( ImDrawList* dl, ImVec2 video_a, ImVec2 video_b, float lh )
	{
		const char* text = "Finished";
		const ImVec2 text_size = ImGui::CalcTextSize( text );
		const float box_w = text_size.x + 24.0f;
		const float box_h = lh + 12.0f;
		const float cx = ( video_a.x + video_b.x ) * 0.5f;
		const float cy = ( video_a.y + video_b.y ) * 0.5f;
		const ImVec2 a( std::floor( cx - box_w * 0.5f ), std::floor( cy - box_h * 0.5f ) );
		const ImVec2 b( a.x + box_w, a.y + box_h );
		dl->AddRectFilled( a, b, ImColor( 0, 0, 0, 180 ) );
		dl->AddRect( a, b, ImColor( 255, 255, 255, 70 ), 0.0f, 0, 1.0f );
		dl->AddText( ImVec2( std::floor( a.x + ( box_w - text_size.x ) * 0.5f ), std::floor( a.y + ( box_h - lh ) * 0.5f ) ), c_white_text, text );
	}

	static void draw_video_content( ImDrawList* dl, const player_state_t& st, ImVec2 video_a, ImVec2 video_b, float badge_inset, float lh, bool show_badge )
	{
		const e_playback_state engine_state = media_player.state( );
		const float cx = ( video_a.x + video_b.x ) * 0.5f;
		const float cy = ( video_a.y + video_b.y ) * 0.5f;
		const float inner_w = ( video_b.x - video_a.x ) - 16.0f;
		const ImColor muted_text( 160, 160, 160, 255 );
		ID3D11ShaderResourceView* view = media_player.video_view( );
		const int width = media_player.video_width( );
		const int height = media_player.video_height( );

		if ( view != nullptr && width > 0 && height > 0 && engine_state != e_playback_state::playback_state_error )
		{
			const video_frame_rect_t frame = video_frame_rect( width, height, video_a, video_b, st.m_aspect );
			draw_video_image( dl, view, frame );
			if ( engine_state == e_playback_state::playback_state_reconnecting )
			{
				draw_reconnect_overlay( dl, video_a, video_b, lh );
			}
			else
			{
				if ( show_badge && ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused ) )
					draw_badge( dl, video_a, video_b, engine_state == e_playback_state::playback_state_paused, badge_inset, lh );
				if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused )
					draw_subtitle_text( dl, media_player.subtitle_text( ), frame.m_view_a, frame.m_view_b );
				if ( engine_state == e_playback_state::playback_state_ended )
					draw_ended_overlay( dl, video_a, video_b, lh );
			}
			if ( st.m_show_stats )
				draw_stats_overlay( dl, video_a, video_b, lh );
			return;
		}

		if ( engine_state == e_playback_state::playback_state_error )
		{
			add_centered_text( dl, cx, cy - lh * 0.7f, c_white_text, st.m_name.c_str( ), inner_w );
			const std::string error = media_player.error( );
			add_centered_text( dl, cx, cy + lh * 0.7f, muted_text, error.empty( ) ? "Playback failed" : error.c_str( ), inner_w );
			if ( st.m_show_stats )
				draw_stats_overlay( dl, video_a, video_b, lh );
			return;
		}

		if ( st.m_state == e_state::state_stopped )
		{
			add_centered_text( dl, cx, cy - lh * 0.7f, c_white_text, "Stopped", inner_w );
			add_centered_text( dl, cx, cy + lh * 0.7f, muted_text, st.m_vod ? "Press Play to start" : "Select a channel to start", inner_w );
			return;
		}

		if ( engine_state == e_playback_state::playback_state_ended )
		{
			add_centered_text( dl, cx, cy - lh * 0.7f, c_white_text, st.m_name.c_str( ), inner_w );
			draw_ended_overlay( dl, video_a, video_b, lh );
			if ( st.m_show_stats )
				draw_stats_overlay( dl, video_a, video_b, lh );
			return;
		}

		if ( engine_state == e_playback_state::playback_state_reconnecting )
		{
			add_centered_text( dl, cx, cy - lh * 0.7f, c_white_text, st.m_name.c_str( ), inner_w );
			add_centered_text( dl, cx, cy + lh * 0.7f, muted_text, "Reconnecting...", inner_w );
			if ( st.m_show_stats )
				draw_stats_overlay( dl, video_a, video_b, lh );
			return;
		}

		add_centered_text( dl, cx, cy - lh * 0.7f, c_white_text, st.m_name.c_str( ), inner_w );
		const char* status = "Starting stream...";
		if ( engine_state == e_playback_state::playback_state_connecting )
			status = "Connecting...";
		else if ( engine_state == e_playback_state::playback_state_paused )
			status = "Paused";
		add_centered_text( dl, cx, cy + lh * 0.7f, muted_text, status, inner_w );
		if ( show_badge && ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused ) )
			draw_badge( dl, video_a, video_b, engine_state == e_playback_state::playback_state_paused, badge_inset, lh );
		if ( st.m_show_stats )
			draw_stats_overlay( dl, video_a, video_b, lh );
	}

	static bool draw_volume_slider( ImDrawList* dl, ImGuiIO& io, player_state_t& st, const char* id, float track_x, float track_w, float btn_y, float btn_h )
	{
		ImGui::PushID( id );
		ImGui::SetCursorScreenPos( ImVec2( track_x, btn_y ) );
		ImGui::InvisibleButton( "##slider", ImVec2( track_w, btn_h ) );
		const bool active = ImGui::IsItemActive( );
		ImGui::PopID( );

		bool changed = false;
		const float grab_w = 10.0f;
		const float usable = track_w - grab_w;
		if ( active && usable > 0.0f )
		{
			const float volume = std::clamp( ( io.MousePos.x - track_x - grab_w * 0.5f ) / usable, 0.0f, 1.0f );
			if ( volume != st.m_volume )
			{
				st.m_volume = volume;
				changed = true;
			}
		}

		const float mid_y = btn_y + btn_h * 0.5f;
		const ImVec2 ta( track_x, std::floor( mid_y - 3.0f ) );
		const ImVec2 tb( track_x + track_w, ta.y + 6.0f );
		dl->AddRectFilled( ta, tb, c_face );
		draw_sunken( dl, ta, tb );

		const float grab_x = std::floor( track_x + st.m_volume * usable );
		const float fill_w = std::max( 0.0f, grab_x + grab_w * 0.5f - ( ta.x + 2.0f ) );
		if ( fill_w > 0.0f )
			px( dl, ta.x + 2.0f, ta.y + 2.0f, fill_w, 2.0f, st.m_muted ? c_disabled : c_select );

		const ImVec2 ga( grab_x, std::floor( mid_y - 8.0f ) );
		const ImVec2 gb( grab_x + grab_w, ga.y + 16.0f );
		dl->AddRectFilled( ga, gb, c_face );
		draw_raised( dl, ga, gb );
		return changed;
	}

	static void open_options_popup( player_state_t& st, ImVec2 anchor )
	{
		st.m_options_anchor = anchor;
		ImGui::OpenPopup( "##player_options" );
	}

	static bool option_row( ImDrawList* dl, const char* id, const char* label, bool selected, float width, float lh )
	{
		const float row_h = lh + 4.0f;
		const ImVec2 pos = ImGui::GetCursorScreenPos( );
		ImGui::PushID( id );
		const bool hit = ImGui::InvisibleButton( "##row", ImVec2( width, row_h ) );
		const bool hovered = ImGui::IsItemHovered( );
		ImGui::PopID( );

		dl->AddRectFilled( pos, ImVec2( pos.x + width, pos.y + row_h ), hovered ? c_select : c_face );
		if ( selected && !hovered )
		{
			const float mid_y = pos.y + row_h * 0.5f;
			dl->AddLine( ImVec2( pos.x + 4.0f, mid_y ), ImVec2( pos.x + 7.0f, mid_y + 3.0f ), c_text, 1.4f );
			dl->AddLine( ImVec2( pos.x + 7.0f, mid_y + 3.0f ), ImVec2( pos.x + 12.0f, mid_y - 3.0f ), c_text, 1.4f );
		}
		add_clipped_text( dl, ImVec2( pos.x + 16.0f, std::floor( pos.y + ( row_h - lh ) * 0.5f ) ), hovered ? c_select_text : c_text, label, width - 20.0f );
		return hit;
	}

	static void option_header( ImDrawList* dl, const char* text, float width, float lh )
	{
		const float row_h = lh + 4.0f;
		const ImVec2 pos = ImGui::GetCursorScreenPos( );
		dl->AddText( ImVec2( pos.x + 6.0f, std::floor( pos.y + ( row_h - lh ) * 0.5f ) ), c_disabled, text );
		ImGui::Dummy( ImVec2( width, row_h ) );
	}

	static void option_separator( ImDrawList* dl, float width )
	{
		const ImVec2 pos = ImGui::GetCursorScreenPos( );
		dl->AddLine( ImVec2( pos.x + 4.0f, pos.y + 3.0f ), ImVec2( pos.x + width - 4.0f, pos.y + 3.0f ), c_shadow, 1.0f );
		ImGui::Dummy( ImVec2( width, 7.0f ) );
	}

	static void render_options_popup( player_state_t& st, float lh )
	{
		const std::vector< media_track_t > audio = media_player.audio_tracks( );
		const std::vector< media_track_t > subtitles = media_player.subtitle_tracks( );
		const int active_audio = media_player.current_audio_track( );
		const int active_subtitle = media_player.current_subtitle_track( );
		const float menu_w = 280.0f;
		const float content_w = menu_w - 8.0f;
		const float row_h = lh + 4.0f;
		const int rows = 12 + std::max< int >( 1, static_cast< int >( audio.size( ) ) ) + std::max< int >( 1, static_cast< int >( subtitles.size( ) ) );
		const float est_h = static_cast< float >( rows ) * row_h + 18.0f;
		const ImGuiIO& io = ImGui::GetIO( );
		const float x = std::clamp( st.m_options_anchor.x, 4.0f, std::max( 4.0f, io.DisplaySize.x - menu_w - 4.0f ) );
		float y = st.m_options_anchor.y + 24.0f;
		if ( y + est_h > io.DisplaySize.y - 4.0f )
			y = std::max( 4.0f, st.m_options_anchor.y - est_h - 4.0f );

		ImGui::SetNextWindowPos( ImVec2( x, y ), ImGuiCond_Always );
		ImGui::SetNextWindowSize( ImVec2( menu_w, 0.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 4.0f, 4.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 0.0f, 0.0f ) );
		ImGui::PushStyleColor( ImGuiCol_PopupBg, c_face.Value );
		if ( ImGui::BeginPopup( "##player_options" ) )
		{
			ImDrawList* pdl = ImGui::GetWindowDrawList( );
			const ImVec2 pp = ImGui::GetWindowPos( );
			const ImVec2 ps = ImGui::GetWindowSize( );
			pdl->AddRect( pp, ImVec2( pp.x + ps.x, pp.y + ps.y ), c_black, 0.0f, 0, 1.0f );

			bool close_popup = false;
			option_header( pdl, "Aspect ratio", content_w, lh );
			const e_aspect_mode aspect_modes[] = { e_aspect_mode::aspect_fit, e_aspect_mode::aspect_fill, e_aspect_mode::aspect_stretch, e_aspect_mode::aspect_4_3, e_aspect_mode::aspect_16_9 };
			const char* aspect_ids[] = { "aspect_fit", "aspect_fill", "aspect_stretch", "aspect_4_3", "aspect_16_9" };
			for ( int i = 0; i < 5; i++ )
			{
				if ( option_row( pdl, aspect_ids[ i ], aspect_label( aspect_modes[ i ] ), st.m_aspect == aspect_modes[ i ], content_w, lh ) )
				{
					st.m_aspect = aspect_modes[ i ];
					close_popup = true;
				}
			}

			option_separator( pdl, content_w );
			option_header( pdl, "Audio track", content_w, lh );
			if ( audio.empty( ) )
			{
				option_header( pdl, "No audio tracks", content_w, lh );
			}
			else
			{
				for ( const media_track_t& track : audio )
				{
					char id_buf[ 32 ]{ };
					std::snprintf( id_buf, sizeof( id_buf ), "audio_%d", track.m_stream_index );
					if ( option_row( pdl, id_buf, track.m_label.c_str( ), track.m_stream_index == active_audio, content_w, lh ) )
					{
						media_player.select_audio_track( track.m_stream_index );
						close_popup = true;
					}
				}
			}

			option_separator( pdl, content_w );
			option_header( pdl, "Subtitles", content_w, lh );
			if ( option_row( pdl, "sub_off", "Off", active_subtitle < 0, content_w, lh ) )
			{
				media_player.select_subtitle_track( -1 );
				close_popup = true;
			}
			if ( subtitles.empty( ) )
			{
				option_header( pdl, "No subtitle tracks", content_w, lh );
			}
			else
			{
				for ( const media_track_t& track : subtitles )
				{
					char id_buf[ 32 ]{ };
					std::snprintf( id_buf, sizeof( id_buf ), "sub_%d", track.m_stream_index );
					if ( option_row( pdl, id_buf, track.m_label.c_str( ), track.m_stream_index == active_subtitle, content_w, lh ) )
					{
						media_player.select_subtitle_track( track.m_stream_index );
						close_popup = true;
					}
				}
			}

			option_separator( pdl, content_w );
			if ( option_row( pdl, "diag_toggle", st.m_show_stats ? "Diagnostics: On" : "Diagnostics: Off", st.m_show_stats, content_w, lh ) )
			{
				st.m_show_stats = !st.m_show_stats;
				close_popup = true;
			}

			if ( close_popup )
				ImGui::CloseCurrentPopup( );

			ImGui::EndPopup( );
		}
		ImGui::PopStyleColor( );
		ImGui::PopStyleVar( 2 );
	}

	void open( const xtream::live_stream_t& stream )
	{
		player_state_t& st = state( );
		const bool was_vod = st.m_vod;
		if ( was_vod )
			flush_vod_progress( st );

		if ( st.m_open && !was_vod && !st.m_vod && st.m_stream_id == stream.m_stream_id )
		{
			if ( st.m_state == e_state::state_stopped || media_player.state( ) == e_playback_state::playback_state_error || media_player.state( ) == e_playback_state::playback_state_idle )
			{
				if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
					live_state_store.set_channel( xtream_service.account( ), stream.m_stream_id, true );
				media_player.set_volume( st.m_volume );
				media_player.set_muted( st.m_muted );
				media_player.set_hardware_decoding( settings.m_hardware_decoding );
				media_player.open( live_stream_url( stream.m_stream_id ) );
				st.m_state = e_state::state_playing;
				st.m_behind_live = false;
			}
			return;
		}

		st.m_open = true;
		st.m_vod = false;
		st.m_extension.clear( );
		st.m_stream_id = stream.m_stream_id;
		st.m_name = stream.m_name;
		st.m_state = e_state::state_playing;
		st.m_behind_live = false;
		st.m_seeking = false;
		st.m_seek_preview = 0.0;
		st.m_last_progress_save = -1.0;
		if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
			live_state_store.set_channel( xtream_service.account( ), stream.m_stream_id, true );

		const e_view_mode saved_mode = static_cast< e_view_mode >( std::clamp( settings.m_player_mode, 0, 2 ) );
		if ( st.m_mode != saved_mode )
		{
			if ( st.m_mode == e_view_mode::view_fullscreen )
				window.set_fullscreen( false );
			st.m_mode = saved_mode;
			if ( st.m_mode == e_view_mode::view_fullscreen )
			{
				st.m_fullscreen_return = e_view_mode::view_mini;
				window.set_fullscreen( true );
			}
		}

		media_player.set_volume( st.m_volume );
		media_player.set_muted( st.m_muted );
		media_player.set_hardware_decoding( settings.m_hardware_decoding );
		media_player.open( live_stream_url( stream.m_stream_id ) );
	}

	static void open_vod_media( int stream_id, const std::string& name, const std::string& extension, bool series, double start_seconds )
	{
		player_state_t& st = state( );
		flush_vod_progress( st );
		const double start = start_seconds > 0.0 ? start_seconds : 0.0;
		st.m_open = true;
		st.m_vod = true;
		st.m_series = series;
		st.m_series_id = 0;
		st.m_episode_season = 0;
		st.m_episode_num = 0;
		st.m_episode_title.clear( );
		st.m_next_season = 0;
		st.m_next_episode_num = 0;
		st.m_next_episode_id = 0;
		st.m_next_episode_title.clear( );
		st.m_stream_id = stream_id;
		st.m_name = name;
		st.m_extension = extension.empty( ) ? std::string( "mp4" ) : extension;
		st.m_state = e_state::state_playing;
		st.m_behind_live = false;
		st.m_seeking = false;
		st.m_seek_preview = start;
		st.m_last_progress_save = -1.0;
		st.m_last_engine_state = static_cast< int >( e_playback_state::playback_state_connecting );
		const e_view_mode saved_mode = static_cast< e_view_mode >( std::clamp( settings.m_player_mode, 0, 2 ) );
		if ( st.m_mode == e_view_mode::view_fullscreen )
			window.set_fullscreen( false );
		st.m_mode = saved_mode;
		if ( st.m_mode == e_view_mode::view_fullscreen )
		{
			st.m_fullscreen_return = e_view_mode::view_mini;
			window.set_fullscreen( true );
		}
		else
			st.m_fullscreen_return = saved_mode;

		media_player.set_volume( st.m_volume );
		media_player.set_muted( st.m_muted );
		media_player.set_hardware_decoding( settings.m_hardware_decoding );
		media_player.open_vod( vod_media_url( st, st.m_stream_id, st.m_extension ), start );
	}

	void open_vod( const xtream::vod_stream_t& stream, double start_seconds )
	{
		open_vod_media( stream.m_stream_id, stream.m_name, stream.m_container_extension, false, start_seconds );
	}

	void open_episode( const xtream::series_t& series, const xtream::episode_t& episode, const xtream::episode_t* next_episode, double start_seconds )
	{
		char episode_tag[ 32 ]{ };
		std::snprintf( episode_tag, sizeof( episode_tag ), "S%02dE%02d", episode.m_season, episode.m_episode_num );
		std::string name = series.m_name + " - " + episode_tag;
		if ( !episode.m_title.empty( ) )
			name += " - " + episode.m_title;
		open_vod_media( episode.m_id, name, episode.m_container_extension, true, start_seconds );
		player_state_t& st = state( );
		st.m_series_id = series.m_series_id;
		st.m_episode_season = episode.m_season;
		st.m_episode_num = episode.m_episode_num;
		st.m_episode_title = episode.m_title;
		if ( next_episode != nullptr )
		{
			st.m_next_season = next_episode->m_season;
			st.m_next_episode_num = next_episode->m_episode_num;
			st.m_next_episode_id = next_episode->m_id;
			st.m_next_episode_title = next_episode->m_title;
		}
	}

	void init( )
	{
		player_state_t& st = state( );
		st.m_volume = std::clamp( settings.m_volume, 0.0f, 1.0f );
		st.m_muted = settings.m_muted;
		media_player.set_volume( st.m_volume );
		media_player.set_muted( st.m_muted );
	}

	void update( )
	{
		player_state_t& st = state( );
		if ( !st.m_open || !st.m_vod )
			return;

		const e_playback_state engine_state = media_player.state( );
		if ( engine_state == e_playback_state::playback_state_ended )
		{
			if ( st.m_last_engine_state != static_cast< int >( engine_state ) )
				flush_vod_progress( st );
		}
		else if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused || engine_state == e_playback_state::playback_state_connecting )
		{
			const double now = ImGui::GetTime( );
			if ( st.m_last_progress_save < 0.0 || now - st.m_last_progress_save >= 2.0 )
				flush_vod_progress( st );
		}

		st.m_last_engine_state = static_cast< int >( engine_state );
	}

	void close( )
	{
		player_state_t& st = state( );
		if ( !st.m_open )
			return;

		const bool vod = st.m_vod;
		const int stream_id = st.m_stream_id;
		reset( );
		if ( !vod && stream_id > 0 && xtream_service.login_state( ) == e_login_state::login_state_logged_in )
			live_state_store.set_channel( xtream_service.account( ), stream_id, false );
	}

	void reset( )
	{
		player_state_t& st = state( );
		flush_vod_progress( st );
		const float volume = st.m_volume;
		const bool muted = st.m_muted;
		if ( st.m_mode == e_view_mode::view_fullscreen )
			window.set_fullscreen( false );

		media_player.stop( );
		st = player_state_t{ };
		st.m_volume = volume;
		st.m_muted = muted;
		media_player.set_volume( st.m_volume );
		media_player.set_muted( st.m_muted );
	}

	void flush_progress( )
	{
		flush_vod_progress( state( ) );
	}

	bool is_open( )
	{
		return state( ).m_open;
	}

	bool is_vod( )
	{
		return state( ).m_vod;
	}

	bool is_muted( )
	{
		return state( ).m_muted;
	}

	int current_stream_id( )
	{
		const player_state_t& st = state( );
		return st.m_open ? st.m_stream_id : 0;
	}

	std::string current_stream_url( )
	{
		const player_state_t& st = state( );
		if ( !st.m_open || st.m_stream_id <= 0 )
			return std::string( );

		if ( st.m_vod )
			return vod_media_url( st, st.m_stream_id, st.m_extension );

		return live_stream_url( st.m_stream_id );
	}

	void toggle_playback( )
	{
		player_state_t& st = state( );
		if ( !st.m_open || st.m_stream_id <= 0 )
			return;

		apply_control_actions( st, true, false, false, false );
	}

	void stop_playback( )
	{
		player_state_t& st = state( );
		if ( !st.m_open )
			return;

		apply_control_actions( st, false, true, false, false );
	}

	void toggle_mute( )
	{
		player_state_t& st = state( );
		if ( !st.m_open )
			return;

		apply_control_actions( st, false, false, false, true );
	}

	bool is_fullscreen( )
	{
		return state( ).m_mode == e_view_mode::view_fullscreen;
	}

	bool is_fill( )
	{
		return state( ).m_mode == e_view_mode::view_fill;
	}

	void toggle_fullscreen( )
	{
		player_state_t& st = state( );
		if ( !st.m_open )
			return;

		if ( st.m_mode == e_view_mode::view_fullscreen )
		{
			window.set_fullscreen( false );
			st.m_mode = st.m_fullscreen_return;
			if ( !st.m_vod )
			{
				settings.m_player_mode = static_cast< int >( st.m_mode );
				save_settings( );
			}
			return;
		}

		st.m_fullscreen_return = st.m_mode;
		st.m_mode = e_view_mode::view_fullscreen;
		if ( !st.m_vod )
		{
			settings.m_player_mode = static_cast< int >( st.m_mode );
			save_settings( );
		}
		window.set_fullscreen( true );
	}

	void toggle_fill( )
	{
		player_state_t& st = state( );
		if ( !st.m_open )
			return;

		if ( st.m_mode == e_view_mode::view_fullscreen )
		{
			window.set_fullscreen( false );
			st.m_mode = e_view_mode::view_fill;
			if ( !st.m_vod )
			{
				settings.m_player_mode = static_cast< int >( st.m_mode );
				save_settings( );
			}
			return;
		}

		if ( st.m_vod )
		{
			if ( st.m_mode == e_view_mode::view_fill )
			{
				flush_vod_progress( st );
				media_player.stop( );
				st.m_open = false;
				st.m_vod = false;
				st.m_stream_id = 0;
				st.m_name.clear( );
				st.m_extension.clear( );
				st.m_state = e_state::state_stopped;
				st.m_mode = e_view_mode::view_mini;
				st.m_fullscreen_return = e_view_mode::view_mini;
				st.m_seeking = false;
				st.m_seek_preview = 0.0;
				st.m_last_progress_save = -1.0;
			}
			else
			{
				st.m_mode = e_view_mode::view_fill;
				st.m_fullscreen_return = e_view_mode::view_fill;
			}
			return;
		}

		st.m_mode = st.m_mode == e_view_mode::view_fill ? e_view_mode::view_mini : e_view_mode::view_fill;
		settings.m_player_mode = static_cast< int >( st.m_mode );
		save_settings( );
	}

	bool overlay_rect( ImVec2 area_min, ImVec2 area_max, ImVec2& rect_min, ImVec2& rect_max )
	{
		const player_state_t& st = state( );
		if ( !st.m_open || st.m_mode != e_view_mode::view_mini )
			return false;

		return compute_rect( area_min, area_max, rect_min, rect_max );
	}

	void render_overlay( ImVec2 area_min, ImVec2 area_max )
	{
		player_state_t& st = state( );
		if ( !st.m_open || st.m_mode != e_view_mode::view_mini )
			return;

		sync_state( st );
		ImVec2 a{ };
		ImVec2 b{ };
		if ( !compute_rect( area_min, area_max, a, b ) )
			return;

		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImGuiIO& io = ImGui::GetIO( );
		const float lh = ImGui::GetTextLineHeight( );
		if ( !io.WantTextInput && ImGui::IsKeyPressed( ImGuiKey_I ) )
			st.m_show_stats = !st.m_show_stats;

		dl->AddRectFilled( a, b, c_face );
		draw_raised( dl, a, b );

		const ImVec2 tba( a.x + frame, a.y + frame );
		const ImVec2 tbb( b.x - frame, tba.y + title_h );
		dl->AddRectFilledMultiColor( tba, tbb, c_navy, c_navy2, c_navy2, c_navy );

		const float title_btn_w = 16.0f;
		const float title_btn_h = 14.0f;
		const ImVec2 close_a( tbb.x - 2.0f - title_btn_w, tba.y + 2.0f );
		const ImVec2 close_b( close_a.x + title_btn_w, close_a.y + title_btn_h );
		const ImVec2 full_b( close_a.x - 2.0f, close_b.y );
		const ImVec2 full_a( full_b.x - title_btn_w, full_b.y - title_btn_h );
		const ImVec2 fill_b( full_a.x - 2.0f, full_a.y + title_btn_h );
		const ImVec2 fill_a( fill_b.x - title_btn_w, fill_b.y - title_btn_h );
		const ImVec2 options_b( fill_a.x - 2.0f, fill_a.y + title_btn_h );
		const ImVec2 options_a( options_b.x - title_btn_w, options_b.y - title_btn_h );

		char title_buf[ 160 ]{ };
		if ( !st.m_name.empty( ) )
			std::snprintf( title_buf, sizeof( title_buf ), "Player - %s", st.m_name.c_str( ) );
		else
			std::snprintf( title_buf, sizeof( title_buf ), "Player" );

		add_clipped_text( dl, ImVec2( tba.x + 4.0f, std::floor( tba.y + ( title_h - lh ) * 0.5f ) ), c_white_text, title_buf, options_a.x - ( tba.x + 4.0f ) - 4.0f );
		const bool options_clicked = title_button( dl, "player_options", options_a, options_b, e_title_icon::title_icon_options );
		const bool fill_clicked = title_button( dl, "player_fill", fill_a, fill_b, e_title_icon::title_icon_fill );
		const bool full_clicked = title_button( dl, "player_fullscreen", full_a, full_b, e_title_icon::title_icon_fullscreen );
		const bool close_clicked = title_button( dl, "player_close", close_a, close_b, e_title_icon::title_icon_close );
		if ( options_clicked )
			open_options_popup( st, options_a );

		const float video_h = ( b.y - a.y ) - chrome_h;
		const ImVec2 video_a( a.x + frame, tbb.y + row_gap );
		const ImVec2 video_b( b.x - frame, video_a.y + video_h );
		dl->AddRectFilled( video_a, video_b, ImColor( 0, 0, 0, 255 ) );
		draw_sunken( dl, video_a, video_b );
		draw_video_content( dl, st, video_a, video_b, 8.0f, lh, true );

		char volume_buf[ 16 ]{ };
		format_volume( st.m_volume, volume_buf, sizeof( volume_buf ) );
		const ImVec2 volume_size = ImGui::CalcTextSize( volume_buf );
		dl->AddText( ImVec2( std::floor( video_b.x - 8.0f - volume_size.x ), std::floor( video_b.y - 8.0f - volume_size.y ) ), c_white_text, volume_buf );

		const ImVec2 ca( a.x + frame, video_b.y + row_gap );
		const ImVec2 cb( b.x - frame, b.y - frame );
		const float btn_h = 22.0f;
		const float btn_w = 24.0f;
		const float btn_gap = 3.0f;
		const float btn_y = ca.y + ( ( cb.y - ca.y ) - btn_h ) * 0.5f;
		const bool show_live = go_live_visible( st );

		float x = ca.x;
		const bool play_clicked = icon_button( dl, "player_play", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), play_button_icon( st.m_state ) );
		x += btn_w + btn_gap;

		const bool stop_clicked = icon_button( dl, "player_stop", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_stop );
		x += btn_w + btn_gap;

		bool live_clicked = false;
		if ( show_live )
		{
			live_clicked = icon_button( dl, "player_live", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_go_live );
			x += btn_w + btn_gap;
		}

		const bool mute_clicked = icon_button( dl, "player_mute", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), mute_button_icon( st.m_muted ) );
		x += btn_w + btn_gap;

		apply_control_actions( st, play_clicked, stop_clicked, live_clicked, mute_clicked );

		const float track_x = x + 3.0f;
		const float track_w = cb.x - track_x;
		if ( track_w >= 24.0f )
		{
			if ( draw_volume_slider( dl, io, st, "player_volume", track_x, track_w, btn_y, btn_h ) )
			{
				settings.m_volume = st.m_volume;
				save_settings( );
			}
			media_player.set_volume( st.m_volume );
		}

		bool fill_requested = fill_clicked;
		bool full_requested = full_clicked;
		if ( ImGui::IsWindowHovered( ) && ImGui::IsMouseHoveringRect( video_a, video_b, false ) )
		{
			if ( ImGui::IsMouseDoubleClicked( 0 ) )
				full_requested = true;
			else if ( ImGui::IsMouseClicked( 0 ) )
				fill_requested = true;
		}

		if ( close_clicked )
		{
			close( );
		}
		else if ( fill_requested )
		{
			toggle_fill( );
		}
		else if ( full_requested )
		{
			toggle_fullscreen( );
		}

		render_options_popup( st, lh );
	}

	static void render_surface( player_state_t& st, ImVec2 area_a, ImVec2 area_b, bool fullscreen )
	{
		sync_state( st );
		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImGuiIO& io = ImGui::GetIO( );
		const float lh = ImGui::GetTextLineHeight( );
		if ( !io.WantTextInput && ImGui::IsKeyPressed( ImGuiKey_I ) )
			st.m_show_stats = !st.m_show_stats;
		const float area_w = area_b.x - area_a.x;
		dl->AddRectFilled( area_a, area_b, ImColor( 0, 0, 0, 255 ) );

		draw_video_content( dl, st, area_a, area_b, 24.0f, lh, false );

		float bar_w = std::clamp( std::floor( area_w * 0.74f ), 420.0f, 760.0f );
		if ( bar_w > area_w - 32.0f )
			bar_w = area_w - 32.0f;

		const float bar_h = st.m_vod ? 68.0f : fullscreen_bar_h;
		const ImVec2 bar_a( std::floor( area_a.x + ( area_w - bar_w ) * 0.5f ), std::floor( area_b.y - fullscreen_bar_bottom - bar_h ) );
		const ImVec2 bar_b( bar_a.x + bar_w, bar_a.y + bar_h );

		const float trigger_w = std::min( area_w, std::max( bar_w + 120.0f, area_w * 0.6f ) );
		const ImVec2 trigger_a( area_a.x + ( area_w - trigger_w ) * 0.5f, area_b.y - fullscreen_trigger_h );
		const ImVec2 trigger_b( area_a.x + ( area_w + trigger_w ) * 0.5f, area_b.y );
		const ImVec2 mouse = io.MousePos;
		const bool in_trigger = mouse.x >= trigger_a.x && mouse.x <= trigger_b.x && mouse.y >= trigger_a.y && mouse.y <= trigger_b.y;
		const bool controls_visible = in_trigger || ImGui::IsAnyItemActive( );
		const bool over_bar = mouse.x >= bar_a.x && mouse.x <= bar_b.x && mouse.y >= bar_a.y && mouse.y <= bar_b.y;
		const bool inside_area = mouse.x >= area_a.x && mouse.x <= area_b.x && mouse.y >= area_a.y && mouse.y <= area_b.y;

		bool exit_requested = ImGui::IsKeyPressed( ImGuiKey_Escape );
		bool fullscreen_requested = false;
		if ( ImGui::IsMouseDoubleClicked( 0 ) && !over_bar && inside_area )
		{
			if ( fullscreen )
				exit_requested = true;
			else
				fullscreen_requested = true;
		}

		if ( controls_visible )
		{
			ImGui::SetMouseCursor( ImGuiMouseCursor_Arrow );
			dl->AddRectFilled( bar_a, bar_b, c_face );
			draw_raised( dl, bar_a, bar_b );

			const float pad = 10.0f;
			const float btn_h = 26.0f;
			const float btn_gap = 4.0f;
			const float btn_y = bar_a.y + ( st.m_vod ? 34.0f : ( fullscreen_bar_h - btn_h ) * 0.5f );
			if ( st.m_vod )
			{
				const double duration = media_player.duration_seconds( );
				double position = st.m_seeking ? st.m_seek_preview : media_player.position_seconds( );
				if ( duration > 0.0 )
					position = std::clamp( position, 0.0, duration );
				else if ( position < 0.0 )
					position = 0.0;

				char cur_buf[ 32 ]{ };
				char dur_buf[ 32 ]{ };
				format_playback_time( position, cur_buf, sizeof( cur_buf ) );
				if ( duration > 0.0 )
					format_playback_time( duration, dur_buf, sizeof( dur_buf ) );
				else
					std::snprintf( dur_buf, sizeof( dur_buf ), "--:--" );

				const float time_col_w = 52.0f;
				const float track_x = bar_a.x + pad + time_col_w + 8.0f;
				const float track_right = bar_b.x - pad - time_col_w - 8.0f;
				const float track_w = std::max( 0.0f, track_right - track_x );
				const float track_h = 8.0f;
				const float track_y = std::floor( bar_a.y + 11.0f );
				const ImVec2 ta( track_x, track_y );
				const ImVec2 tb( track_x + track_w, track_y + track_h );

				if ( track_w > 0.0f )
				{
					dl->AddRectFilled( ta, tb, c_field_bg );
					draw_sunken( dl, ta, tb );

					ImGui::SetCursorScreenPos( ImVec2( track_x, track_y - 4.0f ) );
					ImGui::PushID( fullscreen ? "##fullscreen_vod_seek" : "##fill_vod_seek" );
					ImGui::InvisibleButton( "##track", ImVec2( track_w, track_h + 8.0f ) );
					const bool active = ImGui::IsItemActive( );
					const bool deactivated = ImGui::IsItemDeactivated( );
					ImGui::PopID( );

					if ( ( active || deactivated ) && duration > 0.0 )
					{
						const float ratio = std::clamp( ( io.MousePos.x - track_x ) / track_w, 0.0f, 1.0f );
						st.m_seek_preview = static_cast< double >( ratio ) * duration;
					}
					if ( active )
						st.m_seeking = true;

					if ( deactivated )
					{
						const bool had_seeking = st.m_seeking;
						const double target = st.m_seek_preview;
						st.m_seeking = false;
						if ( had_seeking && duration > 0.0 )
						{
							media_player.seek( target );
							sync_state( st );
						}
					}

					position = st.m_seeking ? st.m_seek_preview : media_player.position_seconds( );
					if ( duration > 0.0 )
						position = std::clamp( position, 0.0, duration );
					else if ( position < 0.0 )
						position = 0.0;
					format_playback_time( position, cur_buf, sizeof( cur_buf ) );

					const float ratio = duration > 0.0 ? static_cast< float >( std::clamp( position / duration, 0.0, 1.0 ) ) : 0.0f;
					if ( ratio > 0.0f && track_w > 4.0f )
						px( dl, ta.x + 2.0f, ta.y + 2.0f, ( track_w - 4.0f ) * ratio, track_h - 4.0f, c_select );

					const float thumb_w = 10.0f;
					const float thumb_x = std::floor( ta.x + ratio * ( track_w - thumb_w ) );
					const ImVec2 ga( thumb_x, std::floor( ta.y - 4.0f ) );
					const ImVec2 gb( thumb_x + thumb_w, ga.y + track_h + 8.0f );
					dl->AddRectFilled( ga, gb, c_face );
					draw_raised( dl, ga, gb );
				}

				const float time_y = std::floor( bar_a.y + 15.0f - lh * 0.5f );
				dl->AddText( ImVec2( bar_a.x + pad, time_y ), c_text, cur_buf );
				const float dur_w = ImGui::CalcTextSize( dur_buf ).x;
				dl->AddText( ImVec2( std::floor( bar_b.x - pad - dur_w ), time_y ), c_text, dur_buf );
			}

			const float btn_w = btn_h + 2.0f;
			const bool show_live = go_live_visible( st );

			float x = bar_a.x + pad;
			const bool play_clicked = icon_button( dl, "player_play", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), play_button_icon( st.m_state ) );
			x += btn_w + btn_gap;

			bool skip_back_clicked = false;
			bool skip_forward_clicked = false;
			if ( st.m_vod )
			{
				skip_back_clicked = icon_button( dl, "player_skip_back", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_skip_back );
				x += btn_w + btn_gap;
			}

			const bool stop_clicked = icon_button( dl, "player_stop", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_stop );
			x += btn_w + btn_gap;

			if ( st.m_vod )
			{
				skip_forward_clicked = icon_button( dl, "player_skip_forward", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_skip_forward );
				x += btn_w + btn_gap;
			}

			bool live_clicked = false;
			if ( show_live )
			{
				live_clicked = icon_button( dl, "player_live", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_go_live );
				x += btn_w + btn_gap;
			}

			const bool mute_clicked = icon_button( dl, "player_mute", ImVec2( x, btn_y ), ImVec2( x + btn_w, btn_y + btn_h ), mute_button_icon( st.m_muted ) );
			x += btn_w + btn_gap;

			const ImVec2 options_a( x, btn_y );
			const bool options_clicked = icon_button( dl, "player_options", options_a, ImVec2( x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_options );
			x += btn_w + btn_gap;

			const float exit_x = bar_b.x - pad - btn_w;
			const bool exit_clicked = icon_button( dl, fullscreen ? "player_restore" : "player_exit", ImVec2( exit_x, btn_y ), ImVec2( exit_x + btn_w, btn_y + btn_h ), fullscreen ? e_ctrl_icon::ctrl_icon_restore : e_ctrl_icon::ctrl_icon_exit );
			float right_x = exit_x;
			bool fs_clicked = false;
			if ( !fullscreen )
			{
				right_x = exit_x - btn_gap - btn_w;
				fs_clicked = icon_button( dl, "player_fullscreen", ImVec2( right_x, btn_y ), ImVec2( right_x + btn_w, btn_y + btn_h ), e_ctrl_icon::ctrl_icon_fullscreen );
			}

			apply_control_actions( st, play_clicked, stop_clicked, live_clicked, mute_clicked );
			if ( st.m_vod && !stop_clicked && ( skip_back_clicked || skip_forward_clicked ) )
			{
				const double duration = media_player.duration_seconds( );
				double target = media_player.position_seconds( ) + ( skip_forward_clicked ? 10.0 : -10.0 );
				if ( target < 0.0 )
					target = 0.0;
				if ( duration > 0.0 && target > duration )
					target = duration;
				st.m_seeking = false;
				media_player.seek( target );
				sync_state( st );
			}
			if ( options_clicked )
				open_options_popup( st, options_a );

			if ( exit_clicked )
				exit_requested = true;
			if ( fs_clicked )
				fullscreen_requested = true;

			const float vol_right = right_x - 10.0f;
			char volume_buf[ 16 ]{ };
			format_volume( st.m_volume, volume_buf, sizeof( volume_buf ) );
			const float volume_w = std::ceil( ImGui::CalcTextSize( volume_buf ).x );
			const float vol_y = std::floor( btn_y + ( btn_h - lh ) * 0.5f );
			dl->AddText( ImVec2( vol_right - volume_w, vol_y ), c_text, volume_buf );

			const float track_x = x + 2.0f;
			const float track_w = ( vol_right - volume_w - 8.0f ) - track_x;
			if ( track_w >= 24.0f )
			{
				if ( draw_volume_slider( dl, io, st, fullscreen ? "fullscreen_volume" : "fill_volume", track_x, track_w, btn_y, btn_h ) )
				{
					settings.m_volume = st.m_volume;
					save_settings( );
				}
				media_player.set_volume( st.m_volume );
			}
		}

		render_options_popup( st, lh );

		if ( exit_requested )
		{
			if ( fullscreen )
				toggle_fullscreen( );
			else
				toggle_fill( );
			return;
		}

		if ( fullscreen_requested )
			toggle_fullscreen( );
	}

	void render_fill( ImVec2 area_min, ImVec2 area_max )
	{
		player_state_t& st = state( );
		if ( !st.m_open || st.m_mode != e_view_mode::view_fill )
			return;

		render_surface( st, area_min, area_max, false );
	}

	void render_fullscreen( ImVec2 display_size )
	{
		player_state_t& st = state( );
		if ( !st.m_open || st.m_mode != e_view_mode::view_fullscreen )
			return;

		const ImVec2 origin = ImGui::GetWindowPos( );
		render_surface( st, origin, ImVec2( origin.x + display_size.x, origin.y + display_size.y ), true );
	}
}
