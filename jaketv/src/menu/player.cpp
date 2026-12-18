#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "player.hpp"

#include "win95/win95.hpp"
#include "../core/media_player.hpp"
#include "../core/xtream_service.hpp"
#include "../utils/dependencies/d3d11-window/d3d11-window.hpp"
#include "../utils/dependencies/imgui/imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace jaketv::menu::player
{
	using namespace win95;

	enum e_state : std::uint8_t
	{
		state_stopped = 0,
		state_playing = 1,
		state_paused = 2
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
		title_icon_fill = 2
	};

	struct player_state_t
	{
		bool m_open = false;
		e_view_mode m_mode = e_view_mode::view_mini;
		e_view_mode m_fullscreen_return = e_view_mode::view_mini;
		e_state m_state = e_state::state_stopped;
		int m_stream_id = 0;
		std::string m_name{ };
		float m_volume = 0.8f;
		bool m_muted = false;
		bool m_behind_live = false;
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

	static const char* play_button_label( e_state state )
	{
		return state == e_state::state_playing ? "Pause" : "Play";
	}

	static const char* mute_button_label( bool muted )
	{
		return muted ? "Unmute" : "Mute";
	}

	static std::string live_stream_url( int stream_id )
	{
		const xtream::c_client client( xtream_service.account( ) );
		return client.live_url( stream_id );
	}

	static void sync_state( player_state_t& st )
	{
		const e_playback_state engine_state = media_player.state( );
		if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_connecting )
			st.m_state = e_state::state_playing;
		else if ( engine_state == e_playback_state::playback_state_paused )
			st.m_state = e_state::state_paused;
		else
			st.m_state = e_state::state_stopped;
	}

	static bool go_live_visible( const player_state_t& st )
	{
		if ( !st.m_behind_live || st.m_stream_id <= 0 )
			return false;

		const e_playback_state engine_state = media_player.state( );
		return engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused || engine_state == e_playback_state::playback_state_connecting;
	}

	static void apply_control_actions( player_state_t& st, bool play_clicked, bool stop_clicked, bool live_clicked, bool mute_clicked )
	{
		if ( play_clicked )
		{
			const e_playback_state engine_state = media_player.state( );
			if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_connecting )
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
				media_player.open( live_stream_url( st.m_stream_id ) );
				st.m_state = e_state::state_playing;
				st.m_behind_live = false;
			}
		}

		if ( stop_clicked )
		{
			media_player.stop( );
			st.m_state = e_state::state_stopped;
			st.m_behind_live = false;
		}

		if ( live_clicked && st.m_stream_id > 0 )
		{
			media_player.set_volume( st.m_volume );
			media_player.set_muted( st.m_muted );
			media_player.open( live_stream_url( st.m_stream_id ) );
			st.m_state = e_state::state_playing;
			st.m_behind_live = false;
		}

		if ( mute_clicked )
		{
			st.m_muted = !st.m_muted;
			media_player.set_muted( st.m_muted );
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

	static void draw_video_image( ImDrawList* dl, ID3D11ShaderResourceView* view, int width, int height, ImVec2 video_a, ImVec2 video_b )
	{
		const ImVec2 inner_a( video_a.x + 2.0f, video_a.y + 2.0f );
		const ImVec2 inner_b( video_b.x - 2.0f, video_b.y - 2.0f );
		const float inner_w = inner_b.x - inner_a.x;
		const float inner_h = inner_b.y - inner_a.y;
		if ( inner_w <= 0.0f || inner_h <= 0.0f )
			return;

		const float scale_x = inner_w / static_cast< float >( width );
		const float scale_y = inner_h / static_cast< float >( height );
		const float scale = scale_x < scale_y ? scale_x : scale_y;
		const float draw_w = static_cast< float >( width ) * scale;
		const float draw_h = static_cast< float >( height ) * scale;
		const ImVec2 image_a( std::floor( inner_a.x + ( inner_w - draw_w ) * 0.5f ), std::floor( inner_a.y + ( inner_h - draw_h ) * 0.5f ) );
		dl->AddImage( ImTextureRef( static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( view ) ) ), image_a, ImVec2( image_a.x + draw_w, image_a.y + draw_h ) );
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
			draw_video_image( dl, view, width, height, video_a, video_b );
			if ( show_badge )
				draw_badge( dl, video_a, video_b, engine_state == e_playback_state::playback_state_paused, badge_inset, lh );
			return;
		}

		if ( engine_state == e_playback_state::playback_state_error )
		{
			add_centered_text( dl, cx, cy - lh * 0.7f, c_white_text, st.m_name.c_str( ), inner_w );
			const std::string error = media_player.error( );
			add_centered_text( dl, cx, cy + lh * 0.7f, muted_text, error.empty( ) ? "Playback failed" : error.c_str( ), inner_w );
			return;
		}

		if ( st.m_state == e_state::state_stopped )
		{
			add_centered_text( dl, cx, cy - lh * 0.7f, c_white_text, "Stopped", inner_w );
			add_centered_text( dl, cx, cy + lh * 0.7f, muted_text, "Select a channel to start", inner_w );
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
	}

	static void draw_volume_slider( ImDrawList* dl, ImGuiIO& io, player_state_t& st, const char* id, float track_x, float track_w, float btn_y, float btn_h )
	{
		ImGui::PushID( id );
		ImGui::SetCursorScreenPos( ImVec2( track_x, btn_y ) );
		ImGui::InvisibleButton( "##slider", ImVec2( track_w, btn_h ) );
		const bool active = ImGui::IsItemActive( );
		ImGui::PopID( );

		const float grab_w = 10.0f;
		const float usable = track_w - grab_w;
		if ( active && usable > 0.0f )
			st.m_volume = std::clamp( ( io.MousePos.x - track_x - grab_w * 0.5f ) / usable, 0.0f, 1.0f );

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
	}

	void open( const xtream::live_stream_t& stream )
	{
		player_state_t& st = state( );
		if ( st.m_open && st.m_stream_id == stream.m_stream_id )
		{
			if ( st.m_state == e_state::state_stopped || media_player.state( ) == e_playback_state::playback_state_error || media_player.state( ) == e_playback_state::playback_state_idle )
			{
				media_player.set_volume( st.m_volume );
				media_player.set_muted( st.m_muted );
				media_player.open( live_stream_url( stream.m_stream_id ) );
				st.m_state = e_state::state_playing;
				st.m_behind_live = false;
			}
			return;
		}

		st.m_open = true;
		st.m_stream_id = stream.m_stream_id;
		st.m_name = stream.m_name;
		st.m_state = e_state::state_playing;
		st.m_behind_live = false;
		media_player.set_volume( st.m_volume );
		media_player.set_muted( st.m_muted );
		media_player.open( live_stream_url( stream.m_stream_id ) );
	}

	void reset( )
	{
		player_state_t& st = state( );
		if ( st.m_mode == e_view_mode::view_fullscreen )
			window.set_fullscreen( false );

		media_player.stop( );
		st = player_state_t{ };
	}

	bool is_open( )
	{
		return state( ).m_open;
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
			return;
		}

		st.m_fullscreen_return = st.m_mode;
		st.m_mode = e_view_mode::view_fullscreen;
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
			return;
		}

		st.m_mode = st.m_mode == e_view_mode::view_fill ? e_view_mode::view_mini : e_view_mode::view_fill;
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

		char title_buf[ 160 ]{ };
		if ( !st.m_name.empty( ) )
			std::snprintf( title_buf, sizeof( title_buf ), "Player - %s", st.m_name.c_str( ) );
		else
			std::snprintf( title_buf, sizeof( title_buf ), "Player" );

		add_clipped_text( dl, ImVec2( tba.x + 4.0f, std::floor( tba.y + ( title_h - lh ) * 0.5f ) ), c_white_text, title_buf, fill_a.x - ( tba.x + 4.0f ) - 4.0f );
		const bool fill_clicked = title_button( dl, "player_fill", fill_a, fill_b, e_title_icon::title_icon_fill );
		const bool full_clicked = title_button( dl, "player_fullscreen", full_a, full_b, e_title_icon::title_icon_fullscreen );
		const bool close_clicked = title_button( dl, "player_close", close_a, close_b, e_title_icon::title_icon_close );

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
		const float btn_gap = 4.0f;
		const float btn_y = ca.y + ( ( cb.y - ca.y ) - btn_h ) * 0.5f;

		const char* p_label = play_button_label( st.m_state );
		const char* m_label = mute_button_label( st.m_muted );
		const char* live_label = "Go Live";
		const float play_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( p_label ).x ) + 14.0f );
		const float stop_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( "Stop" ).x ) + 14.0f );
		const float mute_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( m_label ).x ) + 14.0f );
		const float live_w = std::max( 50.0f, std::ceil( ImGui::CalcTextSize( live_label ).x ) + 14.0f );
		const bool show_live = go_live_visible( st );

		float x = ca.x;
		ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
		const bool play_clicked = button( p_label, ImVec2( play_w, btn_h ) );
		x += play_w + btn_gap;

		ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
		const bool stop_clicked = button( "Stop", ImVec2( stop_w, btn_h ) );
		x += stop_w + btn_gap;

		bool live_clicked = false;
		if ( show_live )
		{
			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			live_clicked = button( live_label, ImVec2( live_w, btn_h ) );
			x += live_w + btn_gap;
		}

		ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
		const bool mute_clicked = button( m_label, ImVec2( mute_w, btn_h ) );
		x += mute_w + btn_gap;

		apply_control_actions( st, play_clicked, stop_clicked, live_clicked, mute_clicked );

		const char* vol_label = "Vol";
		const float vol_label_w = ImGui::CalcTextSize( vol_label ).x;
		const float track_x = x + vol_label_w + 4.0f;
		const float track_w = cb.x - track_x;
		if ( track_w >= 24.0f )
		{
			dl->AddText( ImVec2( x, std::floor( ca.y + ( ( cb.y - ca.y ) - lh ) * 0.5f ) ), c_text, vol_label );
			draw_volume_slider( dl, io, st, "player_volume", track_x, track_w, btn_y, btn_h );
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
			media_player.stop( );
			st.m_open = false;
		}
		else if ( fill_requested )
		{
			toggle_fill( );
		}
		else if ( full_requested )
		{
			toggle_fullscreen( );
		}
	}

	static void render_surface( player_state_t& st, ImVec2 area_a, ImVec2 area_b, bool fullscreen )
	{
		sync_state( st );
		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImGuiIO& io = ImGui::GetIO( );
		const float lh = ImGui::GetTextLineHeight( );
		const float area_w = area_b.x - area_a.x;
		dl->AddRectFilled( area_a, area_b, ImColor( 0, 0, 0, 255 ) );

		draw_video_content( dl, st, area_a, area_b, 24.0f, lh, false );

		float bar_w = std::clamp( std::floor( area_w * 0.74f ), 420.0f, 760.0f );
		if ( bar_w > area_w - 32.0f )
			bar_w = area_w - 32.0f;

		const ImVec2 bar_a( std::floor( area_a.x + ( area_w - bar_w ) * 0.5f ), std::floor( area_b.y - fullscreen_bar_bottom - fullscreen_bar_h ) );
		const ImVec2 bar_b( bar_a.x + bar_w, bar_a.y + fullscreen_bar_h );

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
			const float btn_y = bar_a.y + ( fullscreen_bar_h - btn_h ) * 0.5f;
			const char* p_label = play_button_label( st.m_state );
			const char* m_label = mute_button_label( st.m_muted );
			const char* exit_label = fullscreen ? "Exit Fullscreen" : "Exit Fill";
			const char* fs_label = "Fullscreen";
			const char* live_label = "Go Live";
			const float play_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( p_label ).x ) + 14.0f );
			const float stop_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( "Stop" ).x ) + 14.0f );
			const float mute_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( m_label ).x ) + 14.0f );
			const float live_w = std::max( 50.0f, std::ceil( ImGui::CalcTextSize( live_label ).x ) + 14.0f );
			const float exit_w = std::max( 80.0f, std::ceil( ImGui::CalcTextSize( exit_label ).x ) + 14.0f );
			const float fs_w = std::max( 80.0f, std::ceil( ImGui::CalcTextSize( fs_label ).x ) + 14.0f );
			const bool show_live = go_live_visible( st );

			float x = bar_a.x + pad;
			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			const bool play_clicked = button( p_label, ImVec2( play_w, btn_h ) );
			x += play_w + btn_gap;

			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			const bool stop_clicked = button( "Stop", ImVec2( stop_w, btn_h ) );
			x += stop_w + btn_gap;

			bool live_clicked = false;
			if ( show_live )
			{
				ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
				live_clicked = button( live_label, ImVec2( live_w, btn_h ) );
				x += live_w + btn_gap;
			}

			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			const bool mute_clicked = button( m_label, ImVec2( mute_w, btn_h ) );
			x += mute_w + btn_gap;

			const float exit_x = bar_b.x - pad - exit_w;
			ImGui::SetCursorScreenPos( ImVec2( exit_x, btn_y ) );
			const bool exit_clicked = button( exit_label, ImVec2( exit_w, btn_h ) );
			float right_x = exit_x;
			bool fs_clicked = false;
			if ( !fullscreen )
			{
				right_x = exit_x - btn_gap - fs_w;
				ImGui::SetCursorScreenPos( ImVec2( right_x, btn_y ) );
				fs_clicked = button( fs_label, ImVec2( fs_w, btn_h ) );
			}

			apply_control_actions( st, play_clicked, stop_clicked, live_clicked, mute_clicked );

			if ( exit_clicked )
				exit_requested = true;
			if ( fs_clicked )
				fullscreen_requested = true;

			const float vol_right = right_x - 10.0f;
			char volume_buf[ 16 ]{ };
			format_volume( st.m_volume, volume_buf, sizeof( volume_buf ) );
			const float volume_w = std::ceil( ImGui::CalcTextSize( volume_buf ).x );
			const float vol_y = std::floor( bar_a.y + ( fullscreen_bar_h - lh ) * 0.5f );
			dl->AddText( ImVec2( vol_right - volume_w, vol_y ), c_text, volume_buf );

			const char* vol_label = "Vol";
			const float vol_label_w = ImGui::CalcTextSize( vol_label ).x;
			const float track_x = x + vol_label_w + 6.0f;
			const float track_w = ( vol_right - volume_w - 8.0f ) - track_x;
			if ( track_w >= 24.0f )
			{
				dl->AddText( ImVec2( x, vol_y ), c_text, vol_label );
				draw_volume_slider( dl, io, st, fullscreen ? "fullscreen_volume" : "fill_volume", track_x, track_w, btn_y, btn_h );
				media_player.set_volume( st.m_volume );
			}
		}
		else if ( fullscreen || inside_area )
		{
			ImGui::SetMouseCursor( ImGuiMouseCursor_None );
		}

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
