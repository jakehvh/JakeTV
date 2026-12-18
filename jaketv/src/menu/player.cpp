#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "player.hpp"

#include "menu.hpp"
#include "win95/win95.hpp"
#include "../core/live_state_store/live_state_store.hpp"
#include "../core/media_player/media_player.hpp"
#include "../core/xtream_service/xtream_service.hpp"
#include "../utils/dependencies/d3d11-window/d3d11-window.hpp"
#include "../utils/dependencies/imgui/imgui_internal.h"

#include <algorithm>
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
		title_icon_fill = 2,
		title_icon_options = 3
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
		if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_connecting || engine_state == e_playback_state::playback_state_reconnecting )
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
		return engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused || engine_state == e_playback_state::playback_state_connecting || engine_state == e_playback_state::playback_state_reconnecting;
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
				media_player.set_hardware_decoding( settings.m_hardware_decoding );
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

	static void draw_video_image( ImDrawList* dl, ID3D11ShaderResourceView* view, int width, int height, ImVec2 video_a, ImVec2 video_b, e_aspect_mode aspect )
	{
		const ImVec2 inner_a( video_a.x + 2.0f, video_a.y + 2.0f );
		const ImVec2 inner_b( video_b.x - 2.0f, video_b.y - 2.0f );
		const float inner_w = inner_b.x - inner_a.x;
		const float inner_h = inner_b.y - inner_a.y;
		if ( inner_w <= 0.0f || inner_h <= 0.0f )
			return;

		const ImTextureRef texture( static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( view ) ) );
		if ( aspect == e_aspect_mode::aspect_stretch )
		{
			dl->AddImage( texture, inner_a, inner_b );
			return;
		}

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
			dl->AddImage( texture, image_a, ImVec2( image_a.x + box_w, image_a.y + box_h ) );
			return;
		}

		const float scale_x = inner_w / static_cast< float >( width );
		const float scale_y = inner_h / static_cast< float >( height );
		const float scale = aspect == e_aspect_mode::aspect_fill ? ( scale_x > scale_y ? scale_x : scale_y ) : ( scale_x < scale_y ? scale_x : scale_y );
		const float draw_w = static_cast< float >( width ) * scale;
		const float draw_h = static_cast< float >( height ) * scale;
		const ImVec2 image_a( std::floor( inner_a.x + ( inner_w - draw_w ) * 0.5f ), std::floor( inner_a.y + ( inner_h - draw_h ) * 0.5f ) );
		if ( aspect == e_aspect_mode::aspect_fill )
			dl->PushClipRect( inner_a, inner_b, true );
		dl->AddImage( texture, image_a, ImVec2( image_a.x + draw_w, image_a.y + draw_h ) );
		if ( aspect == e_aspect_mode::aspect_fill )
			dl->PopClipRect( );
	}

	static void draw_subtitle_text( ImDrawList* dl, const std::string& text, ImVec2 video_a, ImVec2 video_b, float lh )
	{
		if ( text.empty( ) )
			return;

		const float max_w = std::max( 60.0f, ( video_b.x - video_a.x ) - 32.0f );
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
					if ( !line.empty( ) && ImGui::CalcTextSize( candidate.c_str( ) ).x > max_w )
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

		const float center_x = ( video_a.x + video_b.x ) * 0.5f;
		float y = video_b.y - 10.0f - static_cast< float >( lines.size( ) ) * lh;
		for ( const std::string& line : lines )
		{
			if ( !line.empty( ) )
			{
				const ImVec2 size = ImGui::CalcTextSize( line.c_str( ) );
				const float x = std::floor( center_x - size.x * 0.5f );
				dl->AddRectFilled( ImVec2( x - 4.0f, y - 2.0f ), ImVec2( x + size.x + 4.0f, y + lh + 2.0f ), ImColor( 0, 0, 0, 170 ) );
				dl->AddText( ImVec2( x, y ), c_white_text, line.c_str( ) );
			}
			y += lh;
		}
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
			draw_video_image( dl, view, width, height, video_a, video_b, st.m_aspect );
			if ( engine_state == e_playback_state::playback_state_reconnecting )
			{
				draw_reconnect_overlay( dl, video_a, video_b, lh );
			}
			else
			{
				if ( show_badge && ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused ) )
					draw_badge( dl, video_a, video_b, engine_state == e_playback_state::playback_state_paused, badge_inset, lh );
				if ( engine_state == e_playback_state::playback_state_playing || engine_state == e_playback_state::playback_state_paused )
					draw_subtitle_text( dl, media_player.subtitle_text( ), video_a, video_b, lh );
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
			add_centered_text( dl, cx, cy + lh * 0.7f, muted_text, "Select a channel to start", inner_w );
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
		if ( st.m_open && st.m_stream_id == stream.m_stream_id )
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
		st.m_stream_id = stream.m_stream_id;
		st.m_name = stream.m_name;
		st.m_state = e_state::state_playing;
		st.m_behind_live = false;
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

	void init( )
	{
		player_state_t& st = state( );
		st.m_volume = std::clamp( settings.m_volume, 0.0f, 1.0f );
		st.m_muted = settings.m_muted;
		media_player.set_volume( st.m_volume );
		media_player.set_muted( st.m_muted );
	}

	void reset( )
	{
		player_state_t& st = state( );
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
			settings.m_player_mode = static_cast< int >( st.m_mode );
			save_settings( );
			return;
		}

		st.m_fullscreen_return = st.m_mode;
		st.m_mode = e_view_mode::view_fullscreen;
		settings.m_player_mode = static_cast< int >( st.m_mode );
		save_settings( );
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
			settings.m_player_mode = static_cast< int >( st.m_mode );
			save_settings( );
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
			media_player.stop( );
			if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in && st.m_stream_id > 0 )
				live_state_store.set_channel( xtream_service.account( ), st.m_stream_id, false );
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
			const char* options_label = "Options";
			const float play_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( p_label ).x ) + 14.0f );
			const float stop_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( "Stop" ).x ) + 14.0f );
			const float mute_w = std::max( 40.0f, std::ceil( ImGui::CalcTextSize( m_label ).x ) + 14.0f );
			const float live_w = std::max( 50.0f, std::ceil( ImGui::CalcTextSize( live_label ).x ) + 14.0f );
			const float options_w = std::max( 60.0f, std::ceil( ImGui::CalcTextSize( options_label ).x ) + 14.0f );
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

			const ImVec2 options_a( x, btn_y );
			ImGui::SetCursorScreenPos( options_a );
			const bool options_clicked = button( options_label, ImVec2( options_w, btn_h ) );
			x += options_w + btn_gap;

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
			const float vol_y = std::floor( bar_a.y + ( fullscreen_bar_h - lh ) * 0.5f );
			dl->AddText( ImVec2( vol_right - volume_w, vol_y ), c_text, volume_buf );

			const char* vol_label = "Vol";
			const float vol_label_w = ImGui::CalcTextSize( vol_label ).x;
			const float track_x = x + vol_label_w + 6.0f;
			const float track_w = ( vol_right - volume_w - 8.0f ) - track_x;
			if ( track_w >= 24.0f )
			{
				dl->AddText( ImVec2( x, vol_y ), c_text, vol_label );
				if ( draw_volume_slider( dl, io, st, fullscreen ? "fullscreen_volume" : "fill_volume", track_x, track_w, btn_y, btn_h ) )
				{
					settings.m_volume = st.m_volume;
					save_settings( );
				}
				media_player.set_volume( st.m_volume );
			}
		}
		else if ( fullscreen || inside_area )
		{
			ImGui::SetMouseCursor( ImGuiMouseCursor_None );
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
