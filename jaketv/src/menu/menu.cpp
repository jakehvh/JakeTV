#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "menu.hpp"
#include "guide.hpp"
#include "movies.hpp"
#include "player.hpp"
#include "series.hpp"
#include "../core/account_store/account_store.hpp"
#include "../core/app_icon/app_icon.hpp"
#include "../core/channel_prefs_store/channel_prefs_store.hpp"
#include "../core/epg_cache/epg_cache.hpp"
#include "../core/favorites_store/favorites_store.hpp"
#include "../core/icon_cache/icon_cache.hpp"
#include "../core/live_state_store/live_state_store.hpp"
#include "../core/media_player/media_player.hpp"
#include "../core/movie_progress_store/movie_progress_store.hpp"
#include "../core/poster_cache/poster_cache.hpp"
#include "../core/update_checker/update_checker.hpp"
#include "win95/win95.hpp"
#include "../core/xtream_service/xtream_service.hpp"
#include "../utils/dependencies/config/config.hpp"
#include "../utils/dependencies/imgui/imgui_internal.h"
#include "../version.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace jaketv::menu
{
	namespace
	{
		enum e_menu_action : int
		{
			action_none = 0,
			action_account,
			action_switch_account,
			action_import_playlist,
			action_log_out,
			action_exit,
			action_copy_stream_url,
			action_find,
			action_theme,
			action_panels,
			action_fullscreen,
			action_play_pause,
			action_stop,
			action_prev_channel,
			action_next_channel,
			action_mute,
			action_tv_guide,
			action_settings,
			action_refresh_playlist,
			action_refresh_epg,
			action_clear_cache,
			action_minimize,
			action_maximize,
			action_close,
			action_always_on_top,
			action_shortcuts,
			action_check_updates,
			action_about,
			action_account_info,
			action_organizer
		};

		win95::menu_entry file_entries[] = {
			{ "Account...", action_account },
			{ "Switch Account...", action_switch_account },
			{ "Account Info...", action_account_info },
			{ "Import Playlist...", action_import_playlist },
			{ nullptr },
			{ "Log Out", action_log_out },
			{ nullptr },
			{ "Exit", action_exit }
		};

		win95::menu_entry edit_entries[] = {
			{ "Copy Stream URL", action_copy_stream_url },
			{ "Find...", action_find }
		};

		win95::menu_entry view_entries[] = {
			{ "Theme", action_theme },
			{ nullptr },
			{ "Organize Channels...", action_organizer },
			{ nullptr },
			{ "Panels", action_panels, true, true, true },
			{ "Fullscreen", action_fullscreen, true, true, false }
		};

		win95::menu_entry playback_entries[] = {
			{ "Play/Pause", action_play_pause },
			{ "Stop", action_stop },
			{ nullptr },
			{ "Previous Channel", action_prev_channel },
			{ "Next Channel", action_next_channel },
			{ nullptr },
			{ "Mute", action_mute, true, true, false },
			{ "TV Guide", action_tv_guide }
		};

		win95::menu_entry tools_entries[] = {
			{ "Settings...", action_settings },
			{ nullptr },
			{ "Refresh Playlist", action_refresh_playlist },
			{ "Refresh EPG", action_refresh_epg },
			{ "Clear Cache", action_clear_cache }
		};

		win95::menu_entry window_entries[] = {
			{ "Minimize", action_minimize },
			{ "Maximize", action_maximize },
			{ "Close", action_close },
			{ nullptr },
			{ "Always on Top", action_always_on_top, true, true, false }
		};

		win95::menu_entry help_entries[] = {
			{ "Keyboard Shortcuts", action_shortcuts },
			{ "Check for Updates...", action_check_updates },
			{ nullptr },
			{ "About JakeTV", action_about }
		};

		win95::menu_definition main_menus[] = {
			{ "File", file_entries, IM_ARRAYSIZE( file_entries ) },
			{ "Edit", edit_entries, IM_ARRAYSIZE( edit_entries ) },
			{ "View", view_entries, IM_ARRAYSIZE( view_entries ) },
			{ "Playback", playback_entries, IM_ARRAYSIZE( playback_entries ) },
			{ "Tools", tools_entries, IM_ARRAYSIZE( tools_entries ) },
			{ "Window", window_entries, IM_ARRAYSIZE( window_entries ) },
			{ "Help", help_entries, IM_ARRAYSIZE( help_entries ) }
		};

		struct account_dialog_t
		{
			bool m_open = false;
			int m_replace_profile = -1;
			char m_host[ 256 ]{ };
			char m_port[ 16 ]{ };
			char m_username[ 128 ]{ };
			char m_password[ 128 ]{ };
		};

		struct accounts_dialog_t
		{
			bool m_open = false;
			int m_selected = -1;
			float m_scroll = 0.0f;
		};

		struct import_dialog_t
		{
			bool m_open = false;
			char m_url[ 512 ]{ };
			std::string m_error{ };
		};

		struct settings_dialog_t
		{
			bool m_open = false;
		};

		struct shortcuts_dialog_t
		{
			bool m_open = false;
		};

		struct about_dialog_t
		{
			bool m_open = false;
		};

		struct update_dialog_t
		{
			bool m_open = false;
		};

		struct organizer_dialog_t
		{
			bool m_open = false;
			char m_search[ 128 ]{ };
			char m_group[ 64 ]{ };
			int m_selected_stream = 0;
			int m_group_stream = 0;
			int m_session = -1;
			bool m_rows_dirty = true;
			float m_scroll = 0.0f;
			std::vector< const xtream::live_stream_t* > m_rows{ };
		};

		struct account_info_dialog_t
		{
			bool m_open = false;
		};

		account_dialog_t account_dialog;
		accounts_dialog_t accounts_dialog;
		import_dialog_t import_dialog;
		settings_dialog_t settings_dialog;
		shortcuts_dialog_t shortcuts_dialog;
		about_dialog_t about_dialog;
		update_dialog_t update_dialog;
		organizer_dialog_t organizer_dialog;
		account_info_dialog_t account_info_dialog;

		void close_all_dialogs( )
		{
			account_dialog.m_open = false;
			accounts_dialog.m_open = false;
			import_dialog.m_open = false;
			settings_dialog.m_open = false;
			shortcuts_dialog.m_open = false;
			about_dialog.m_open = false;
			update_dialog.m_open = false;
			organizer_dialog.m_open = false;
			account_info_dialog.m_open = false;
		}

		int default_port( const std::string& host, const std::string& scheme )
		{
			if ( scheme == "https" || host.rfind( "https://", 0 ) == 0 )
				return 443;

			return 80;
		}

		void open_account_dialog( const xtream::account_t* source_account, int replace_profile )
		{
			close_all_dialogs( );
			account_dialog.m_open = true;
			account_dialog.m_replace_profile = replace_profile;

			const xtream::account_t account = source_account != nullptr ? *source_account : xtream_service.account( );
			const int port = account.m_port > 0 ? account.m_port : default_port( account.m_host, account.m_scheme );
			std::snprintf( account_dialog.m_host, sizeof( account_dialog.m_host ), "%s", account.m_host.c_str( ) );
			std::snprintf( account_dialog.m_port, sizeof( account_dialog.m_port ), "%d", port );
			std::snprintf( account_dialog.m_username, sizeof( account_dialog.m_username ), "%s", account.m_username.c_str( ) );
			std::snprintf( account_dialog.m_password, sizeof( account_dialog.m_password ), "%s", account.m_password.c_str( ) );
		}

		const char* login_failure_hint( )
		{
			const std::string& error = xtream_service.error( );
			const xtream::user_info_t& info = xtream_service.user_info( );

			if ( error.rfind( "HTTP 401", 0 ) == 0 || error.rfind( "HTTP 403", 0 ) == 0 || !info.m_message.empty( ) || !info.m_status.empty( ) )
			{
				if ( info.m_status == "Expired" )
					return "Hint: Check your username and password, or the account may be expired.";

				return "Hint: Wrong username or password?";
			}

			return "Hint: Check the server address and port.";
		}

		ImColor login_status_color( e_login_state state )
		{
			if ( state == e_login_state::login_state_failed )
				return settings.m_theme == e_theme::theme_dark ? ImColor( 255, 110, 110 ) : ImColor( 180, 0, 0 );
			if ( state == e_login_state::login_state_logged_in )
				return settings.m_theme == e_theme::theme_dark ? ImColor( 120, 220, 120 ) : ImColor( 0, 120, 0 );

			return win95::c_text;
		}

		void draw_input_row( const char* label, const char* id, char* buffer, std::size_t size, ImVec2 pos, float width, ImGuiInputTextFlags flags )
		{
			ImDrawList* dl = ImGui::GetWindowDrawList( );
			dl->AddText( pos, win95::c_text, label );

			ImGui::SetCursorScreenPos( ImVec2( pos.x, pos.y + ImGui::GetTextLineHeight( ) + 3.0f ) );
			ImGui::SetNextItemWidth( width );
			ImGui::PushStyleColor( ImGuiCol_FrameBg, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_FrameBgHovered, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_FrameBgActive, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_Text, win95::c_text.Value );
			ImGui::InputText( id, buffer, size, flags );
			ImGui::PopStyleColor( 4 );

			win95::draw_sunken( dl, ImGui::GetItemRectMin( ), ImGui::GetItemRectMax( ) );
		}

		void render_account_dialog( )
		{
			if ( !account_dialog.m_open )
				return;

			const ImVec2 display = ImGui::GetIO( ).DisplaySize;
			const float dlg_w = 380.0f;
			const float lh = ImGui::GetTextLineHeight( );
			const float row_h = lh + 3.0f + 23.0f;
			const float padding = 12.0f;
			const float dlg_h = 28.0f + padding + row_h * 3.0f + 12.0f + 18.0f + 10.0f + 23.0f + padding;
			const ImVec2 dlg_pos( std::floor( ( display.x - dlg_w ) * 0.5f ), std::floor( ( display.y - dlg_h ) * 0.5f ) );

			ImGui::SetNextWindowPos( dlg_pos, ImGuiCond_Always );
			ImGui::SetNextWindowSize( ImVec2( dlg_w, dlg_h ), ImGuiCond_Always );
			ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 0.0f, 0.0f ) );
			ImGui::PushStyleColor( ImGuiCol_WindowBg, win95::c_face.Value );
			ImGui::Begin( "##account_dialog", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const ImVec2 wp = ImGui::GetWindowPos( );
			const ImVec2 ws = ImGui::GetWindowSize( );

			dl->AddRectFilled( wp, ImVec2( wp.x + ws.x, wp.y + ws.y ), win95::c_face );
			win95::draw_raised( dl, wp, ImVec2( wp.x + ws.x, wp.y + ws.y ) );

			const ImVec2 tba( wp.x + 3.0f, wp.y + 3.0f );
			const ImVec2 tbb( wp.x + ws.x - 3.0f, wp.y + 21.0f );
			dl->AddRectFilledMultiColor( tba, tbb, win95::c_navy, win95::c_navy2, win95::c_navy2, win95::c_navy );
			dl->AddText( ImVec2( tba.x + 4.0f, std::floor( tba.y + ( 18.0f - lh ) * 0.5f ) ), win95::c_white_text, "Account" );

			const float left = wp.x + padding;
			const float content_w = ws.x - padding * 2.0f;
			float y = wp.y + 28.0f;

			const float port_w = 64.0f;
			const float host_w = content_w - port_w - 8.0f;
			draw_input_row( "Host", "##host", account_dialog.m_host, sizeof( account_dialog.m_host ), ImVec2( left, y ), host_w, 0 );
			draw_input_row( "Port", "##port", account_dialog.m_port, sizeof( account_dialog.m_port ), ImVec2( left + host_w + 8.0f, y ), port_w, 0 );
			y += row_h + 8.0f;

			draw_input_row( "Username", "##username", account_dialog.m_username, sizeof( account_dialog.m_username ), ImVec2( left, y ), content_w, 0 );
			y += row_h + 8.0f;

			draw_input_row( "Password", "##password", account_dialog.m_password, sizeof( account_dialog.m_password ), ImVec2( left, y ), content_w, ImGuiInputTextFlags_Password );
			y += row_h + 8.0f;

			const e_login_state state = xtream_service.login_state( );
			char status_buf[ 512 ]{ };
			if ( state == e_login_state::login_state_logging_in )
				std::snprintf( status_buf, sizeof( status_buf ), "Connecting..." );
			else if ( state == e_login_state::login_state_logged_in )
			{
				const xtream::user_info_t& info = xtream_service.user_info( );
				std::snprintf( status_buf, sizeof( status_buf ), "Connected - %s (%s)", info.m_username.c_str( ), info.m_status.c_str( ) );
			}
			else if ( state == e_login_state::login_state_failed )
				std::snprintf( status_buf, sizeof( status_buf ), "%s", xtream_service.error( ).c_str( ) );
			else
				std::snprintf( status_buf, sizeof( status_buf ), "Not connected" );

			dl->PushClipRect( ImVec2( left, y ), ImVec2( left + content_w, y + lh + 2.0f ), true );
			dl->AddText( ImVec2( left, y ), login_status_color( state ), status_buf );
			dl->PopClipRect( );

			const float btn_w = 76.0f;
			const float btn_h = 23.0f;
			const float btn_y = wp.y + ws.y - padding - btn_h;
			const float close_x = wp.x + ws.x - padding - btn_w;
			const float connect_x = close_x - 8.0f - btn_w;

			ImGui::SetCursorScreenPos( ImVec2( connect_x, btn_y ) );
			const bool connect_clicked = win95::button( "Connect", ImVec2( btn_w, btn_h ) );
			ImGui::SetCursorScreenPos( ImVec2( close_x, btn_y ) );
			const bool close_clicked = win95::button( "Close", ImVec2( btn_w, btn_h ) );

			if ( connect_clicked && state != e_login_state::login_state_logging_in )
			{
				const std::string host = account_dialog.m_host;
				const int port = std::atoi( account_dialog.m_port );

				xtream::account_t account{ };
				account.m_host = host;
				account.m_scheme = host.rfind( "https://", 0 ) == 0 ? "https" : "http";
				account.m_port = port > 0 ? port : default_port( host, account.m_scheme );
				account.m_username = account_dialog.m_username;
				account.m_password = account_dialog.m_password;
				if ( account_dialog.m_replace_profile >= 0 )
					account_store.replace( account_dialog.m_replace_profile, account );
				account_dialog.m_open = false;
				player::reset( );
				xtream_service.login( account );
			}

			if ( close_clicked )
				account_dialog.m_open = false;

			ImGui::End( );
			ImGui::PopStyleColor( );
			ImGui::PopStyleVar( );
		}

		void render_connect_screen( ImVec2 area_min, ImVec2 area_max )
		{
			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const e_login_state state = xtream_service.login_state( );
			const xtream::account_t& account = xtream_service.account( );
			const float lh = ImGui::GetTextLineHeight( );
			const float panel_w = 460.0f;
			const float panel_h = 176.0f;
			const ImVec2 area_center( ( area_min.x + area_max.x ) * 0.5f, ( area_min.y + area_max.y ) * 0.5f );
			const ImVec2 pa( std::floor( area_center.x - panel_w * 0.5f ), std::floor( area_center.y - panel_h * 0.5f ) );
			const ImVec2 pb( pa.x + panel_w, pa.y + panel_h );

			dl->AddRectFilled( area_min, area_max, win95::c_face );
			dl->AddRectFilled( pa, pb, win95::c_face );
			win95::draw_raised( dl, pa, pb );

			const ImVec2 tba( pa.x + 3.0f, pa.y + 3.0f );
			const ImVec2 tbb( pb.x - 3.0f, pa.y + 21.0f );
			const char* title = state == e_login_state::login_state_failed ? "Connection Failed" : "Connecting";
			dl->AddRectFilledMultiColor( tba, tbb, win95::c_navy, win95::c_navy2, win95::c_navy2, win95::c_navy );
			dl->AddText( ImVec2( tba.x + 4.0f, std::floor( tba.y + ( 18.0f - lh ) * 0.5f ) ), win95::c_white_text, title );

			const float left = pa.x + 18.0f;
			const float inner_w = panel_w - 36.0f;
			float y = pa.y + 36.0f;

			char status_buf[ 512 ]{ };
			if ( state == e_login_state::login_state_failed )
			{
				if ( !account.m_host.empty( ) )
					std::snprintf( status_buf, sizeof( status_buf ), "Could not connect to %s", account.m_host.c_str( ) );
				else
					std::snprintf( status_buf, sizeof( status_buf ), "Connection failed" );
			}
			else
			{
				if ( !account.m_host.empty( ) )
					std::snprintf( status_buf, sizeof( status_buf ), "Connecting to %s...", account.m_host.c_str( ) );
				else
					std::snprintf( status_buf, sizeof( status_buf ), "Connecting..." );
			}

			dl->PushClipRect( ImVec2( left, y ), ImVec2( left + inner_w, y + lh + 2.0f ), true );
			dl->AddText( ImVec2( left, y ), win95::c_text, status_buf );
			dl->PopClipRect( );
			y += lh + 8.0f;

			if ( state == e_login_state::login_state_failed )
			{
				const char* error_text = xtream_service.error( ).c_str( );
				dl->PushClipRect( ImVec2( left, y ), ImVec2( left + inner_w, y + lh + 2.0f ), true );
				dl->AddText( ImVec2( left, y ), login_status_color( state ), error_text );
				dl->PopClipRect( );
				y += lh + 5.0f;

				dl->PushClipRect( ImVec2( left, y ), ImVec2( left + inner_w, y + lh + 2.0f ), true );
				dl->AddText( ImVec2( left, y ), win95::c_disabled, login_failure_hint( ) );
				dl->PopClipRect( );

				const float btn_w = 86.0f;
				const float btn_h = 23.0f;
				const float btn_y = pb.y - 12.0f - btn_h;
				const float account_x = pb.x - 16.0f - btn_w;
				const float retry_x = account_x - 8.0f - btn_w;

				ImGui::SetCursorScreenPos( ImVec2( retry_x, btn_y ) );
				const bool retry_clicked = win95::button( "Retry", ImVec2( btn_w, btn_h ) );
				ImGui::SetCursorScreenPos( ImVec2( account_x, btn_y ) );
				const bool account_clicked = win95::button( "Account...", ImVec2( btn_w, btn_h ) );

				if ( retry_clicked )
				{
					player::reset( );
					xtream_service.login( xtream_service.account( ) );
				}

				if ( account_clicked )
					open_account_dialog( nullptr, -1 );
			}
			else
			{
				const std::uint64_t downloaded = xtream_service.downloaded( );
				const std::uint64_t total = xtream_service.total( );

				std::string detail = xtream_service.progress( );
				if ( detail.empty( ) )
				{
					if ( !account.m_username.empty( ) )
						detail = "Signing in as " + account.m_username;
					else
						detail = "Signing in...";
				}

				if ( total > 0 )
				{
					const int percent = static_cast< int >( ( downloaded * 100 ) / total );
					char progress_buf[ 64 ]{ };
					std::snprintf( progress_buf, sizeof( progress_buf ), " %d%% (%.1f / %.1f MB)", percent, static_cast< double >( downloaded ) / ( 1024.0 * 1024.0 ), static_cast< double >( total ) / ( 1024.0 * 1024.0 ) );
					detail += progress_buf;
				}
				else if ( downloaded > 0 )
				{
					char progress_buf[ 64 ]{ };
					std::snprintf( progress_buf, sizeof( progress_buf ), " %.1f MB", static_cast< double >( downloaded ) / ( 1024.0 * 1024.0 ) );
					detail += progress_buf;
				}

				dl->PushClipRect( ImVec2( left, y ), ImVec2( left + inner_w, y + lh + 2.0f ), true );
				dl->AddText( ImVec2( left, y ), win95::c_disabled, detail.c_str( ) );
				dl->PopClipRect( );
				y += lh + 12.0f;

				const ImVec2 bar_a( left, y );
				const ImVec2 bar_b( left + inner_w, y + 18.0f );
				dl->AddRectFilled( bar_a, bar_b, win95::c_field_bg );
				win95::draw_sunken( dl, bar_a, bar_b );

				const float block_h = 10.0f;
				const double downloaded_mb = static_cast< double >( downloaded ) / ( 1024.0 * 1024.0 );
				const double estimated_total_mb = downloaded_mb + 2.0;
				const float ratio = total > 0 ? std::clamp( static_cast< float >( downloaded ) / static_cast< float >( total ), 0.0f, 1.0f ) : static_cast< float >( estimated_total_mb > 0.0 ? downloaded_mb / estimated_total_mb : 0.0 );
				const float fill_w = std::floor( ( inner_w - 6.0f ) * ratio );
				if ( fill_w > 0.0f )
					win95::px( dl, bar_a.x + 3.0f, bar_a.y + 4.0f, fill_w, block_h, win95::c_select );
			}
		}

		const char* theme_preference_label( e_theme theme )
		{
			if ( theme == e_theme::theme_dark )
				return "Dark";
			if ( theme == e_theme::theme_light )
				return "Light";

			return "System";
		}

		int hex_digit( char c )
		{
			if ( c >= '0' && c <= '9' )
				return c - '0';
			if ( c >= 'a' && c <= 'f' )
				return c - 'a' + 10;
			if ( c >= 'A' && c <= 'F' )
				return c - 'A' + 10;

			return -1;
		}

		bool parse_hex_color( const std::string& text, float col[ 4 ] )
		{
			if ( text.size( ) != 7 || text[ 0 ] != '#' )
				return false;

			int digits[ 6 ]{ };
			for ( int i = 0; i < 6; i++ )
			{
				digits[ i ] = hex_digit( text[ static_cast< std::size_t >( i + 1 ) ] );
				if ( digits[ i ] < 0 )
					return false;
			}

			col[ 0 ] = static_cast< float >( digits[ 0 ] * 16 + digits[ 1 ] ) / 255.0f;
			col[ 1 ] = static_cast< float >( digits[ 2 ] * 16 + digits[ 3 ] ) / 255.0f;
			col[ 2 ] = static_cast< float >( digits[ 4 ] * 16 + digits[ 5 ] ) / 255.0f;
			col[ 3 ] = 1.0f;
			return true;
		}

		std::string format_hex_color( const float col[ 4 ] )
		{
			const int r = static_cast< int >( std::lround( std::clamp( col[ 0 ], 0.0f, 1.0f ) * 255.0f ) );
			const int g = static_cast< int >( std::lround( std::clamp( col[ 1 ], 0.0f, 1.0f ) * 255.0f ) );
			const int b = static_cast< int >( std::lround( std::clamp( col[ 2 ], 0.0f, 1.0f ) * 255.0f ) );
			char buffer[ 8 ]{ };
			std::snprintf( buffer, sizeof( buffer ), "#%02X%02X%02X", r, g, b );
			return std::string( buffer );
		}

		void load_settings( )
		{
			c_config config( "settings.json" );
			if ( !config.load( ) )
				return;

			const int theme = config.get_int( "theme", static_cast< int >( e_theme::theme_system ) );
			if ( theme >= static_cast< int >( e_theme::theme_system ) && theme <= static_cast< int >( e_theme::theme_light ) )
				settings.m_theme_preference = static_cast< e_theme >( theme );

			settings.m_always_on_top = config.get_bool( "always_on_top", false );
			settings.m_show_details = config.get_bool( "show_details", true );
			settings.m_epg_multithreaded = config.get_bool( "epg_multithreaded", true );
			settings.m_vod_multithreaded = config.get_bool( "vod_multithreaded", true );
			settings.m_hardware_decoding = config.get_bool( "hardware_decoding", true );
			settings.m_buffer_mode = std::clamp( config.get_int( "buffer_mode", 1 ), 0, 2 );
			settings.m_channel_sort = std::clamp( config.get_int( "channel_sort", 0 ), 0, 4 );
			settings.m_hide_duplicates = config.get_bool( "hide_duplicates", false );
			settings.m_hide_duplicate_movies = config.get_bool( "hide_duplicate_movies", true );
			settings.m_epg_time_offset_minutes = std::clamp( config.get_int( "epg_time_offset_minutes", 0 ), -720, 840 );
			settings.m_clock_24h = config.get_bool( "clock_24h", false );
			settings.m_volume = static_cast< float >( std::clamp( config.get_int( "volume", 80 ), 0, 100 ) ) / 100.0f;
			settings.m_muted = config.get_bool( "muted", false );
			settings.m_player_mode = std::clamp( config.get_int( "player_mode", 0 ), 0, 2 );
			settings.m_window_width = std::clamp( config.get_int( "window_width", 800 ), 680, 16384 );
			settings.m_window_height = std::clamp( config.get_int( "window_height", 600 ), 460, 16384 );
			parse_hex_color( config.get_string( "accent_color" ), settings.m_accent_col );
			settings.m_theme_dirty = true;
		}

		void cycle_theme_preference( )
		{
			if ( settings.m_theme_preference == e_theme::theme_system )
				settings.m_theme_preference = e_theme::theme_dark;
			else if ( settings.m_theme_preference == e_theme::theme_dark )
				settings.m_theme_preference = e_theme::theme_light;
			else
				settings.m_theme_preference = e_theme::theme_system;

			settings.m_theme_dirty = true;
			save_settings( );
		}

		void open_accounts_dialog( )
		{
			close_all_dialogs( );
			accounts_dialog.m_open = true;
			accounts_dialog.m_scroll = 0.0f;
			const std::vector< account_profile_t >& profiles = account_store.profiles( );
			if ( accounts_dialog.m_selected < 0 || accounts_dialog.m_selected >= static_cast< int >( profiles.size( ) ) )
				accounts_dialog.m_selected = profiles.empty( ) ? -1 : 0;
		}

		void open_import_dialog( )
		{
			close_all_dialogs( );
			import_dialog.m_open = true;
			import_dialog.m_url[ 0 ] = '\0';
			import_dialog.m_error.clear( );
		}

		void open_settings_dialog( )
		{
			close_all_dialogs( );
			settings_dialog.m_open = true;
		}

		void open_organizer_dialog( )
		{
			close_all_dialogs( );
			organizer_dialog.m_open = true;
			organizer_dialog.m_search[ 0 ] = '\0';
			organizer_dialog.m_group[ 0 ] = '\0';
			organizer_dialog.m_group_stream = 0;
			organizer_dialog.m_rows_dirty = true;
			organizer_dialog.m_scroll = 0.0f;
			organizer_dialog.m_session = -1;
			organizer_dialog.m_selected_stream = guide::selected_stream_id( );
		}

		void open_account_info_dialog( )
		{
			close_all_dialogs( );
			account_info_dialog.m_open = true;
			xtream_service.refresh_account_info( );
		}

		void open_shortcuts_dialog( )
		{
			close_all_dialogs( );
			shortcuts_dialog.m_open = true;
		}

		void open_about_dialog( )
		{
			close_all_dialogs( );
			about_dialog.m_open = true;
		}

		void open_update_dialog( )
		{
			close_all_dialogs( );
			update_dialog.m_open = true;
		}

		void begin_dialog( const char* id, const char* title, ImVec2 size, ImVec2& wp, ImVec2& ws )
		{
			const ImVec2 display = ImGui::GetIO( ).DisplaySize;
			ImGui::SetNextWindowPos( ImVec2( std::floor( ( display.x - size.x ) * 0.5f ), std::floor( ( display.y - size.y ) * 0.5f ) ), ImGuiCond_Always );
			ImGui::SetNextWindowSize( size, ImGuiCond_Always );
			ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 0.0f, 0.0f ) );
			ImGui::PushStyleColor( ImGuiCol_WindowBg, win95::c_face.Value );
			ImGui::Begin( id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			wp = ImGui::GetWindowPos( );
			ws = ImGui::GetWindowSize( );
			dl->AddRectFilled( wp, ImVec2( wp.x + ws.x, wp.y + ws.y ), win95::c_face );
			win95::draw_raised( dl, wp, ImVec2( wp.x + ws.x, wp.y + ws.y ) );

			const ImVec2 tba( wp.x + 3.0f, wp.y + 3.0f );
			const ImVec2 tbb( wp.x + ws.x - 3.0f, wp.y + 21.0f );
			dl->AddRectFilledMultiColor( tba, tbb, win95::c_navy, win95::c_navy2, win95::c_navy2, win95::c_navy );
			const float lh = ImGui::GetTextLineHeight( );
			dl->AddText( ImVec2( tba.x + 4.0f, std::floor( tba.y + ( 18.0f - lh ) * 0.5f ) ), win95::c_white_text, title );
		}

		void end_dialog( )
		{
			ImGui::End( );
			ImGui::PopStyleColor( );
			ImGui::PopStyleVar( );
		}

		void render_accounts_dialog( )
		{
			if ( !accounts_dialog.m_open )
				return;

			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##accounts_dialog", "Switch Account", ImVec2( 460.0f, 220.0f ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			ImGuiIO& io = ImGui::GetIO( );
			const float lh = ImGui::GetTextLineHeight( );
			const float padding = 12.0f;
			const float left = wp.x + padding;
			const float content_w = ws.x - padding * 2.0f;
			const float row_h = 22.0f;
			const float list_h = row_h * 6.0f;
			const ImVec2 list_a( left, wp.y + 30.0f );
			const ImVec2 list_b( left + content_w, list_a.y + list_h );

			dl->AddRectFilled( list_a, list_b, win95::c_field_bg );
			win95::draw_sunken( dl, list_a, list_b );

			const std::vector< account_profile_t >& profiles = account_store.profiles( );
			const int count = static_cast< int >( profiles.size( ) );
			if ( accounts_dialog.m_selected >= count )
				accounts_dialog.m_selected = count - 1;
			if ( accounts_dialog.m_selected < 0 && count > 0 )
				accounts_dialog.m_selected = 0;

			const float inner_top = list_a.y + 2.0f;
			const float inner_h = list_h - 4.0f;
			const float content_h = static_cast< float >( count ) * row_h;
			const float max_scroll = std::max( 0.0f, content_h - inner_h );
			if ( ImGui::IsMouseHoveringRect( list_a, list_b, false ) && io.MouseWheel != 0.0f )
				accounts_dialog.m_scroll -= io.MouseWheel * row_h * 2.0f;
			accounts_dialog.m_scroll = std::clamp( accounts_dialog.m_scroll, 0.0f, max_scroll );

			if ( count == 0 )
			{
				const char* empty_text = "No saved accounts";
				const ImVec2 text_size = ImGui::CalcTextSize( empty_text );
				dl->AddText( ImVec2( std::floor( list_a.x + ( content_w - text_size.x ) * 0.5f ), std::floor( list_a.y + ( list_h - text_size.y ) * 0.5f ) ), win95::c_disabled, empty_text );
			}
			else
			{
				dl->PushClipRect( ImVec2( list_a.x + 2.0f, inner_top ), ImVec2( list_b.x - 2.0f, list_b.y - 2.0f ), true );
				const int first = std::max( 0, static_cast< int >( std::floor( accounts_dialog.m_scroll / row_h ) ) );
				const int last = std::min( count - 1, static_cast< int >( std::ceil( ( accounts_dialog.m_scroll + inner_h ) / row_h ) ) );
				for ( int i = first; i <= last; i++ )
				{
					const ImVec2 ra( list_a.x + 2.0f, inner_top + static_cast< float >( i ) * row_h - accounts_dialog.m_scroll );
					const ImVec2 rb( list_b.x - 2.0f, ra.y + row_h );
					ImGui::SetCursorScreenPos( ra );
					ImGui::PushID( i );
					const bool clicked = ImGui::InvisibleButton( "##account", ImVec2( rb.x - ra.x, rb.y - ra.y ) );
					const bool hovered = ImGui::IsItemHovered( );
					ImGui::PopID( );
					if ( clicked )
						accounts_dialog.m_selected = i;

					const bool selected = i == accounts_dialog.m_selected;
					const ImColor bg = selected ? win95::c_select : ( hovered ? win95::c_face : win95::c_field_bg );
					const ImColor fg = selected ? win95::c_select_text : win95::c_text;
					dl->AddRectFilled( ra, rb, bg );
					dl->PushClipRect( ImVec2( ra.x + 2.0f, ra.y ), ImVec2( rb.x - 2.0f, rb.y ), true );
					dl->AddText( ImVec2( ra.x + 6.0f, std::floor( ra.y + ( row_h - lh ) * 0.5f ) ), fg, profiles[ i ].m_name.c_str( ) );
					dl->PopClipRect( );
				}
				dl->PopClipRect( );
			}

			const float btn_h = 23.0f;
			const float btn_gap = 6.0f;
			const float btn_y = wp.y + ws.y - padding - btn_h;
			const float close_w = 76.0f;
			const float close_x = wp.x + ws.x - padding - close_w;

			ImGui::SetCursorScreenPos( ImVec2( close_x, btn_y ) );
			if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
				accounts_dialog.m_open = false;

			float x = left;
			const float connect_w = 68.0f;
			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			if ( win95::button( "Connect", ImVec2( connect_w, btn_h ) ) && accounts_dialog.m_selected >= 0 && accounts_dialog.m_selected < count )
			{
				const xtream::account_t account = profiles[ accounts_dialog.m_selected ].m_account;
				close_all_dialogs( );
				player::reset( );
				xtream_service.login( account );
			}
			x += connect_w + btn_gap;

			const float add_w = 108.0f;
			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			if ( win95::button( "Add Account...", ImVec2( add_w, btn_h ) ) )
			{
				const xtream::account_t empty_account{ };
				open_account_dialog( &empty_account, -1 );
			}
			x += add_w + btn_gap;

			const float edit_w = 58.0f;
			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			if ( win95::button( "Edit...", ImVec2( edit_w, btn_h ) ) && accounts_dialog.m_selected >= 0 && accounts_dialog.m_selected < count )
			{
				const xtream::account_t account = profiles[ accounts_dialog.m_selected ].m_account;
				open_account_dialog( &account, accounts_dialog.m_selected );
			}
			x += edit_w + btn_gap;

			const float remove_w = 68.0f;
			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			if ( win95::button( "Remove", ImVec2( remove_w, btn_h ) ) && accounts_dialog.m_selected >= 0 && accounts_dialog.m_selected < count )
			{
				favorites_store.remove_account( profiles[ accounts_dialog.m_selected ].m_account );
				live_state_store.remove_account( profiles[ accounts_dialog.m_selected ].m_account );
				channel_prefs_store.remove_account( profiles[ accounts_dialog.m_selected ].m_account );
				movie_progress_store.remove_account( profiles[ accounts_dialog.m_selected ].m_account );
				epg_cache.remove_account( profiles[ accounts_dialog.m_selected ].m_account );
				account_store.remove( accounts_dialog.m_selected );
				const int new_count = static_cast< int >( account_store.profiles( ).size( ) );
				if ( accounts_dialog.m_selected >= new_count )
					accounts_dialog.m_selected = new_count - 1;
				accounts_dialog.m_scroll = 0.0f;
			}

			end_dialog( );
		}

		int hex_value( char c )
		{
			if ( c >= '0' && c <= '9' )
				return c - '0';
			if ( c >= 'a' && c <= 'f' )
				return c - 'a' + 10;
			if ( c >= 'A' && c <= 'F' )
				return c - 'A' + 10;

			return -1;
		}

		std::string decode_url_text( const std::string& value )
		{
			std::string result{ };
			result.reserve( value.size( ) );

			for ( std::size_t i = 0; i < value.size( ); i++ )
			{
				const char c = value[ i ];
				if ( c == '+' )
				{
					result.push_back( ' ' );
					continue;
				}
				if ( c == '%' && i + 2 < value.size( ) )
				{
					const int hi = hex_value( value[ i + 1 ] );
					const int lo = hex_value( value[ i + 2 ] );
					if ( hi >= 0 && lo >= 0 )
					{
						result.push_back( static_cast< char >( ( hi << 4 ) | lo ) );
						i += 2;
						continue;
					}
				}
				result.push_back( c );
			}

			return result;
		}

		std::string trim_text( const std::string& value )
		{
			const std::size_t first = value.find_first_not_of( " \t\r\n" );
			if ( first == std::string::npos )
				return std::string( );

			const std::size_t last = value.find_last_not_of( " \t\r\n" );
			return value.substr( first, last - first + 1 );
		}

		bool parse_port_text( const std::string& text, int& port )
		{
			if ( text.empty( ) )
				return false;

			int value = 0;
			for ( const char c : text )
			{
				if ( c < '0' || c > '9' )
					return false;
				value = value * 10 + ( c - '0' );
				if ( value > 65535 )
					return false;
			}

			if ( value <= 0 )
				return false;

			port = value;
			return true;
		}

		bool parse_xtream_playlist_url( const std::string& input, xtream::account_t& account, std::string& error )
		{
			const std::string url = trim_text( input );
			if ( url.empty( ) )
			{
				error = "Enter a playlist URL";
				return false;
			}

			const std::size_t scheme_end = url.find( "://" );
			if ( scheme_end == std::string::npos )
			{
				error = "URL must start with http:// or https://";
				return false;
			}

			const std::string scheme = url.substr( 0, scheme_end );
			if ( scheme != "http" && scheme != "https" )
			{
				error = "URL must start with http:// or https://";
				return false;
			}

			const std::size_t authority_start = scheme_end + 3;
			std::size_t authority_end = url.find_first_of( "/?#", authority_start );
			if ( authority_end == std::string::npos )
				authority_end = url.size( );

			std::string authority = url.substr( authority_start, authority_end - authority_start );
			const std::size_t at = authority.rfind( '@' );
			if ( at != std::string::npos )
				authority = authority.substr( at + 1 );
			if ( authority.empty( ) )
			{
				error = "Missing server address";
				return false;
			}

			std::string host = authority;
			int port = 0;
			if ( authority[ 0 ] == '[' )
			{
				const std::size_t close = authority.find( ']' );
				if ( close == std::string::npos )
				{
					error = "Invalid server address";
					return false;
				}
				host = authority.substr( 0, close + 1 );
				if ( close + 1 < authority.size( ) )
				{
					if ( authority[ close + 1 ] != ':' || !parse_port_text( authority.substr( close + 2 ), port ) )
					{
						error = "Invalid server port";
						return false;
					}
				}
			}
			else
			{
				const std::size_t colon = authority.rfind( ':' );
				if ( colon != std::string::npos )
				{
					const std::string port_text = authority.substr( colon + 1 );
					if ( !port_text.empty( ) && port_text.find_first_not_of( "0123456789" ) == std::string::npos )
					{
						if ( !parse_port_text( port_text, port ) )
						{
							error = "Invalid server port";
							return false;
						}
						host = authority.substr( 0, colon );
					}
				}
			}

			if ( host.empty( ) )
			{
				error = "Missing server address";
				return false;
			}
			if ( port <= 0 )
				port = scheme == "https" ? 443 : 80;

			std::string username{ };
			std::string password{ };
			const std::size_t query_pos = url.find( '?' );
			if ( query_pos != std::string::npos )
			{
				std::string query = url.substr( query_pos + 1 );
				const std::size_t fragment = query.find( '#' );
				if ( fragment != std::string::npos )
					query.resize( fragment );

				std::size_t pos = 0;
				while ( pos < query.size( ) )
				{
					std::size_t next = query.find( '&', pos );
					if ( next == std::string::npos )
						next = query.size( );

					const std::string pair = query.substr( pos, next - pos );
					const std::size_t equals = pair.find( '=' );
					if ( equals != std::string::npos )
					{
						const std::string key = decode_url_text( pair.substr( 0, equals ) );
						const std::string value = decode_url_text( pair.substr( equals + 1 ) );
						if ( key == "username" )
							username = value;
						else if ( key == "password" )
							password = value;
					}

					pos = next + 1;
				}
			}

			if ( username.empty( ) || password.empty( ) )
			{
				error = "URL must include username and password";
				return false;
			}

			account = xtream::account_t{ };
			account.m_host = host;
			account.m_port = port;
			account.m_scheme = scheme;
			account.m_username = username;
			account.m_password = password;
			error.clear( );
			return true;
		}

		void render_import_dialog( )
		{
			if ( !import_dialog.m_open )
				return;

			const float lh = ImGui::GetTextLineHeight( );
			const float padding = 12.0f;
			const float dlg_w = 480.0f;
			const float row_h = lh + 3.0f + 23.0f;
			const float dlg_h = 28.0f + padding + row_h + 8.0f + lh + 6.0f + lh + 12.0f + 23.0f + padding;
			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##import_dialog", "Import Playlist", ImVec2( dlg_w, dlg_h ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const float left = wp.x + padding;
			const float content_w = ws.x - padding * 2.0f;
			float y = wp.y + 30.0f;
			draw_input_row( "Playlist URL", "##import_url", import_dialog.m_url, sizeof( import_dialog.m_url ), ImVec2( left, y ), content_w, 0 );
			y += row_h + 8.0f;

			const ImColor error_color = settings.m_theme == e_theme::theme_dark ? ImColor( 255, 110, 110 ) : ImColor( 180, 0, 0 );
			dl->PushClipRect( ImVec2( left, y ), ImVec2( left + content_w, y + lh + 2.0f ), true );
			if ( !import_dialog.m_error.empty( ) )
				dl->AddText( ImVec2( left, y ), error_color, import_dialog.m_error.c_str( ) );
			else
				dl->AddText( ImVec2( left, y ), win95::c_disabled, "Supports Xtream get.php and player_api.php playlist links" );
			dl->PopClipRect( );
			y += lh + 6.0f;

			dl->PushClipRect( ImVec2( left, y ), ImVec2( left + content_w, y + lh + 2.0f ), true );
			dl->AddText( ImVec2( left, y ), win95::c_disabled, "Example: http://server/get.php?username=user&password=pass" );
			dl->PopClipRect( );

			const float btn_h = 23.0f;
			const float btn_y = wp.y + ws.y - padding - btn_h;
			const float close_w = 76.0f;
			const float close_x = wp.x + ws.x - padding - close_w;
			const float import_w = 86.0f;
			const float import_x = close_x - 8.0f - import_w;

			ImGui::SetCursorScreenPos( ImVec2( import_x, btn_y ) );
			const bool import_clicked = win95::button( "Import", ImVec2( import_w, btn_h ) );
			ImGui::SetCursorScreenPos( ImVec2( close_x, btn_y ) );
			const bool close_clicked = win95::button( "Close", ImVec2( close_w, btn_h ) );

			if ( import_clicked )
			{
				xtream::account_t account{ };
				std::string error{ };
				if ( parse_xtream_playlist_url( import_dialog.m_url, account, error ) )
				{
					import_dialog.m_error.clear( );
					close_all_dialogs( );
					player::reset( );
					xtream_service.login( account );
				}
				else
				{
					import_dialog.m_error = error;
				}
			}

			if ( close_clicked )
				import_dialog.m_open = false;

			end_dialog( );
		}

		const char* buffer_mode_label( int mode )
		{
			if ( mode == 0 )
				return "Low latency";
			if ( mode == 1 )
				return "Balanced";

			return "Stable";
		}

		const char* channel_sort_label( int mode )
		{
			if ( mode == 1 )
				return "Name A-Z";
			if ( mode == 2 )
				return "Name Z-A";
			if ( mode == 3 )
				return "Channel number";
			if ( mode == 4 )
				return "Category";

			return "Default";
		}

		void format_time_offset_minutes( int minutes, char* buffer, std::size_t size )
		{
			const int absolute = minutes < 0 ? -minutes : minutes;
			std::snprintf( buffer, size, "%c%d:%02d", minutes < 0 ? '-' : '+', absolute / 60, absolute % 60 );
		}

		void render_settings_dialog( )
		{
			if ( !settings_dialog.m_open )
				return;

			const float lh = ImGui::GetTextLineHeight( );
			const float padding = 12.0f;
			const float theme_btn_h = 23.0f;
			const float check_h = std::max( 13.0f, lh ) + 4.0f;
			const float dlg_w = 360.0f;
			const float dlg_h = 28.0f + padding + theme_btn_h + 6.0f + lh + 10.0f + check_h + 4.0f + check_h + 4.0f + check_h + 4.0f + check_h + 4.0f + check_h + 4.0f + theme_btn_h + 6.0f + theme_btn_h + 6.0f + check_h + 4.0f + check_h + 4.0f + check_h + 4.0f + theme_btn_h + 6.0f + 16.0f + 23.0f + padding;
			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##settings_dialog", "Settings", ImVec2( dlg_w, dlg_h ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const float left = wp.x + padding;
			const float content_w = ws.x - padding * 2.0f;
			float y = wp.y + 30.0f;

			char theme_buf[ 64 ]{ };
			std::snprintf( theme_buf, sizeof( theme_buf ), "Theme: %s", theme_preference_label( settings.m_theme_preference ) );
			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::button( theme_buf, ImVec2( content_w, theme_btn_h ) ) )
				cycle_theme_preference( );
			y += theme_btn_h + 6.0f;

			dl->AddText( ImVec2( left, y ), win95::c_disabled, "Click to cycle System, Dark, and Light." );
			y += lh + 10.0f;

			dl->AddText( ImVec2( left, std::floor( y + ( check_h - lh ) * 0.5f ) ), win95::c_text, "Accent color" );
			ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - check_h, y ) );
			if ( win95::color_edit( "Accent color", settings.m_accent_col, false, false, false ) )
			{
				settings.m_accent_col[ 3 ] = 1.0f;
				save_settings( );
			}
			y += check_h + 4.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Always on top", &settings.m_always_on_top ) )
			{
				window.set_topmost( settings.m_always_on_top );
				save_settings( );
			}
			y += check_h + 4.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Show guide details", &settings.m_show_details ) )
				save_settings( );
			y += check_h + 4.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Multithreaded EPG loading", &settings.m_epg_multithreaded ) )
				save_settings( );
			y += check_h + 4.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Multithreaded VOD loading", &settings.m_vod_multithreaded ) )
				save_settings( );
			y += check_h + 4.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Hardware decoding (D3D11VA)", &settings.m_hardware_decoding ) )
			{
				media_player.set_hardware_decoding( settings.m_hardware_decoding );
				save_settings( );
			}
			y += check_h + 4.0f;

			char buffer_buf[ 64 ]{ };
			std::snprintf( buffer_buf, sizeof( buffer_buf ), "Buffer mode: %s", buffer_mode_label( settings.m_buffer_mode ) );
			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::button( buffer_buf, ImVec2( content_w, theme_btn_h ) ) )
			{
				settings.m_buffer_mode = ( settings.m_buffer_mode + 1 ) % 3;
				media_player.set_buffer_mode( settings.m_buffer_mode );
				save_settings( );
			}
			y += theme_btn_h + 6.0f;

			char sort_buf[ 64 ]{ };
			std::snprintf( sort_buf, sizeof( sort_buf ), "Channel sort: %s", channel_sort_label( settings.m_channel_sort ) );
			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::button( sort_buf, ImVec2( content_w, theme_btn_h ) ) )
			{
				settings.m_channel_sort = ( settings.m_channel_sort + 1 ) % 5;
				guide::mark_view_dirty( );
				save_settings( );
			}
			y += theme_btn_h + 6.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Hide duplicate channels", &settings.m_hide_duplicates ) )
			{
				guide::mark_view_dirty( );
				save_settings( );
			}
			y += check_h + 4.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Hide duplicate movies", &settings.m_hide_duplicate_movies ) )
			{
				movies::mark_view_dirty( );
				save_settings( );
			}
			y += check_h + 4.0f;

			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			if ( win95::checkbox( "Use 24-hour clock", &settings.m_clock_24h ) )
				save_settings( );
			y += check_h + 4.0f;

			char offset_buf[ 32 ]{ };
			format_time_offset_minutes( settings.m_epg_time_offset_minutes, offset_buf, sizeof( offset_buf ) );
			const float offset_btn_w = 24.0f;
			const float offset_value_w = 64.0f;
			const float plus_x = wp.x + ws.x - padding - offset_btn_w;
			const float minus_x = plus_x - 6.0f - offset_btn_w;
			const float value_x = minus_x - 6.0f - offset_value_w;

			dl->AddText( ImVec2( left, std::floor( y + ( theme_btn_h - lh ) * 0.5f ) ), win95::c_text, "EPG time offset" );
			dl->AddRectFilled( ImVec2( value_x, y ), ImVec2( value_x + offset_value_w, y + theme_btn_h ), win95::c_field_bg );
			win95::draw_sunken( dl, ImVec2( value_x, y ), ImVec2( value_x + offset_value_w, y + theme_btn_h ) );
			const ImVec2 offset_size = ImGui::CalcTextSize( offset_buf );
			dl->AddText( ImVec2( std::floor( value_x + ( offset_value_w - offset_size.x ) * 0.5f ), std::floor( y + ( theme_btn_h - offset_size.y ) * 0.5f ) ), win95::c_text, offset_buf );

			ImGui::SetCursorScreenPos( ImVec2( minus_x, y ) );
			if ( win95::button( "-", ImVec2( offset_btn_w, theme_btn_h ) ) )
			{
				settings.m_epg_time_offset_minutes = std::clamp( settings.m_epg_time_offset_minutes - 30, -720, 840 );
				guide::sync_epg_offset( static_cast< std::int64_t >( settings.m_epg_time_offset_minutes ) * 60 );
				save_settings( );
			}

			ImGui::SetCursorScreenPos( ImVec2( plus_x, y ) );
			if ( win95::button( "+", ImVec2( offset_btn_w, theme_btn_h ) ) )
			{
				settings.m_epg_time_offset_minutes = std::clamp( settings.m_epg_time_offset_minutes + 30, -720, 840 );
				guide::sync_epg_offset( static_cast< std::int64_t >( settings.m_epg_time_offset_minutes ) * 60 );
				save_settings( );
			}
			y += theme_btn_h + 6.0f;

			const float btn_h = 23.0f;
			const float close_w = 76.0f;
			ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, wp.y + ws.y - padding - btn_h ) );
			if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
				settings_dialog.m_open = false;

			end_dialog( );
		}

		void render_shortcuts_dialog( )
		{
			if ( !shortcuts_dialog.m_open )
				return;

			static const char* lines[] = {
				"Guide",
				"Arrow keys - Navigate channels and programs",
				"+ / - - Zoom the timeline",
				"Home - Jump to now",
				"",
				"Player",
				"Esc - Exit fullscreen or fill mode",
				"Double-click video - Toggle fullscreen",
				"Click mini player video - Enter fill mode",
				"I - Toggle diagnostics overlay",
				"",
				"Guide channels",
				"Click channel - Open in player"
			};

			const float lh = ImGui::GetTextLineHeight( );
			const float padding = 12.0f;
			const float line_gap = 3.0f;
			const float dlg_w = 420.0f;
			const float dlg_h = 28.0f + padding + static_cast< float >( IM_ARRAYSIZE( lines ) ) * ( lh + line_gap ) + 12.0f + 23.0f + padding;
			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##shortcuts_dialog", "Keyboard Shortcuts", ImVec2( dlg_w, dlg_h ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const float left = wp.x + padding + 2.0f;
			float y = wp.y + 30.0f;
			for ( const char* line : lines )
			{
				if ( line[ 0 ] != '\0' )
				{
					const bool heading = line[ 0 ] == 'G' || line[ 0 ] == 'P';
					dl->AddText( ImVec2( left, y ), heading ? win95::c_text : win95::c_disabled, line );
				}
				y += lh + line_gap;
			}

			const float btn_h = 23.0f;
			const float close_w = 76.0f;
			ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, wp.y + ws.y - padding - btn_h ) );
			if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
				shortcuts_dialog.m_open = false;

			end_dialog( );
		}

		void add_clipped_text( ImDrawList* dl, ImVec2 pos, ImColor col, const char* text, float max_width )
		{
			if ( text == nullptr || text[ 0 ] == '\0' || max_width <= 0.0f )
				return;

			const float lh = ImGui::GetTextLineHeight( );
			const ImVec2 pos_max( pos.x + max_width, pos.y + lh );
			ImGui::PushStyleColor( ImGuiCol_Text, col.Value );
			ImGui::RenderTextEllipsis( dl, pos, pos_max, pos_max.x, text, nullptr, nullptr );
			ImGui::PopStyleColor( );
		}

		bool text_contains_ci( const std::string& text, const std::string& query )
		{
			if ( query.empty( ) )
				return true;
			if ( query.size( ) > text.size( ) )
				return false;

			for ( std::size_t i = 0; i + query.size( ) <= text.size( ); i++ )
			{
				bool matches = true;
				for ( std::size_t j = 0; j < query.size( ); j++ )
				{
					char left = text[ i + j ];
					char right = query[ j ];
					if ( left >= 'A' && left <= 'Z' )
						left = static_cast< char >( left - 'A' + 'a' );
					if ( right >= 'A' && right <= 'Z' )
						right = static_cast< char >( right - 'A' + 'a' );
					if ( left != right )
					{
						matches = false;
						break;
					}
				}
				if ( matches )
					return true;
			}

			return false;
		}

		void render_organizer_dialog( )
		{
			if ( !organizer_dialog.m_open )
				return;

			if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
			{
				organizer_dialog.m_open = false;
				return;
			}

			const int session = xtream_service.session( );
			if ( organizer_dialog.m_session != session )
			{
				organizer_dialog.m_session = session;
				organizer_dialog.m_rows.clear( );
				organizer_dialog.m_selected_stream = 0;
				organizer_dialog.m_group_stream = 0;
				organizer_dialog.m_group[ 0 ] = '\0';
				organizer_dialog.m_scroll = 0.0f;
				organizer_dialog.m_rows_dirty = true;
			}

			const std::vector< xtream::live_stream_t >& all_streams = xtream_service.live_streams( );
			if ( organizer_dialog.m_rows_dirty )
			{
				organizer_dialog.m_rows.clear( );
				std::string query( organizer_dialog.m_search );
				for ( char& c : query )
				{
					if ( c >= 'A' && c <= 'Z' )
						c = static_cast< char >( c - 'A' + 'a' );
				}

				for ( const xtream::live_stream_t& stream : all_streams )
				{
					if ( !text_contains_ci( stream.m_name, query ) && !text_contains_ci( std::to_string( stream.m_num ), query ) )
						continue;
					organizer_dialog.m_rows.push_back( &stream );
				}
				organizer_dialog.m_rows_dirty = false;
			}

			bool selection_visible = false;
			for ( const xtream::live_stream_t* stream : organizer_dialog.m_rows )
			{
				if ( stream->m_stream_id == organizer_dialog.m_selected_stream )
				{
					selection_visible = true;
					break;
				}
			}
			if ( !selection_visible )
				organizer_dialog.m_selected_stream = organizer_dialog.m_rows.empty( ) ? 0 : organizer_dialog.m_rows.front( )->m_stream_id;

			const xtream::live_stream_t* selected_channel = nullptr;
			for ( const xtream::live_stream_t& stream : all_streams )
			{
				if ( stream.m_stream_id == organizer_dialog.m_selected_stream )
				{
					selected_channel = &stream;
					break;
				}
			}

			const xtream::account_t account = xtream_service.account( );
			const channel_profile_prefs_t& prefs = channel_prefs_store.prefs( account );
			const int selected_id = selected_channel != nullptr ? selected_channel->m_stream_id : 0;

			if ( organizer_dialog.m_group_stream != selected_id )
			{
				organizer_dialog.m_group_stream = selected_id;
				const auto group_it = prefs.m_groups.find( selected_id );
				std::snprintf( organizer_dialog.m_group, sizeof( organizer_dialog.m_group ), "%s", group_it != prefs.m_groups.end( ) ? group_it->second.c_str( ) : "" );
			}

			ImGuiIO& io = ImGui::GetIO( );
			const float lh = ImGui::GetTextLineHeight( );
			const float padding = 12.0f;
			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##organizer_dialog", "Channel Organizer", ImVec2( 540.0f, 428.0f ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const float left = wp.x + padding;
			const float content_w = ws.x - padding * 2.0f;
			float y = wp.y + 30.0f;

			const float search_h = 22.0f;
			const float clear_w = 48.0f;
			const float search_w = content_w - clear_w - 6.0f;
			ImGui::SetCursorScreenPos( ImVec2( left, y ) );
			ImGui::SetNextItemWidth( search_w );
			ImGui::PushStyleColor( ImGuiCol_FrameBg, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_FrameBgHovered, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_FrameBgActive, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_Text, win95::c_text.Value );
			const bool search_changed = ImGui::InputTextWithHint( "##organizer_search", "Search channels...", organizer_dialog.m_search, sizeof( organizer_dialog.m_search ) );
			ImGui::PopStyleColor( 4 );
			win95::draw_sunken( dl, ImGui::GetItemRectMin( ), ImGui::GetItemRectMax( ) );
			if ( search_changed )
			{
				organizer_dialog.m_rows_dirty = true;
				organizer_dialog.m_scroll = 0.0f;
			}

			ImGui::SetCursorScreenPos( ImVec2( left + search_w + 6.0f, y + 0.5f ) );
			if ( win95::button( "Clear##organizer_search_clear", ImVec2( clear_w, 21.0f ) ) )
			{
				organizer_dialog.m_search[ 0 ] = '\0';
				organizer_dialog.m_rows_dirty = true;
				organizer_dialog.m_scroll = 0.0f;
			}
			y += search_h + 8.0f;

			const float list_h = 236.0f;
			const ImVec2 list_a( left, y );
			const ImVec2 list_b( left + content_w, y + list_h );
			dl->AddRectFilled( list_a, list_b, win95::c_field_bg );
			win95::draw_sunken( dl, list_a, list_b );

			const int row_count = static_cast< int >( organizer_dialog.m_rows.size( ) );
			const float row_h = 22.0f;
			const float inner_h = list_h - 4.0f;
			const float content_h = static_cast< float >( row_count ) * row_h;
			const float max_scroll = std::max( 0.0f, content_h - inner_h );
			const float scrollbar_w = max_scroll > 0.0f ? 12.0f : 0.0f;
			if ( ImGui::IsMouseHoveringRect( list_a, list_b, false ) && io.MouseWheel != 0.0f )
				organizer_dialog.m_scroll -= io.MouseWheel * row_h * 3.0f;
			organizer_dialog.m_scroll = std::clamp( organizer_dialog.m_scroll, 0.0f, max_scroll );

			if ( row_count == 0 )
			{
				const char* empty_text = "No channels match your search";
				const ImVec2 text_size = ImGui::CalcTextSize( empty_text );
				dl->AddText( ImVec2( std::floor( list_a.x + ( content_w - text_size.x ) * 0.5f ), std::floor( list_a.y + ( list_h - text_size.y ) * 0.5f ) ), win95::c_disabled, empty_text );
			}
			else
			{
				const float inner_top = list_a.y + 2.0f;
				const ImVec2 clip_a( list_a.x + 2.0f, inner_top );
				const ImVec2 clip_b( list_b.x - 2.0f - scrollbar_w, list_b.y - 2.0f );
				dl->PushClipRect( clip_a, clip_b, true );
				const int first = std::max( 0, static_cast< int >( std::floor( organizer_dialog.m_scroll / row_h ) ) );
				const int last = std::min( row_count - 1, static_cast< int >( std::ceil( ( organizer_dialog.m_scroll + inner_h ) / row_h ) ) );
				for ( int i = first; i <= last; i++ )
				{
					const xtream::live_stream_t& stream = *organizer_dialog.m_rows[ i ];
					const ImVec2 ra( list_a.x + 2.0f, inner_top + static_cast< float >( i ) * row_h - organizer_dialog.m_scroll );
					const ImVec2 rb( clip_b.x, ra.y + row_h );
					const float hit_top = std::max( ra.y, clip_a.y );
					const float hit_bottom = std::min( rb.y, clip_b.y );
					if ( hit_bottom <= hit_top )
						continue;

					ImGui::SetCursorScreenPos( ImVec2( ra.x, hit_top ) );
					ImGui::PushID( stream.m_stream_id );
					const bool clicked = ImGui::InvisibleButton( "##organizer_row", ImVec2( rb.x - ra.x, hit_bottom - hit_top ) );
					const bool hovered = ImGui::IsItemHovered( );
					ImGui::PopID( );
					if ( clicked )
						organizer_dialog.m_selected_stream = stream.m_stream_id;

					const bool selected = stream.m_stream_id == organizer_dialog.m_selected_stream;
					const bool hidden = prefs.m_hidden.find( stream.m_stream_id ) != prefs.m_hidden.end( );
					const bool pinned = std::find( prefs.m_pinned.begin( ), prefs.m_pinned.end( ), stream.m_stream_id ) != prefs.m_pinned.end( );
					const ImColor bg = selected ? win95::c_select : ( hovered ? win95::c_face : win95::c_field_bg );
					const ImColor fg = selected ? win95::c_select_text : ( hidden ? win95::c_disabled : win95::c_text );
					dl->AddRectFilled( ra, rb, bg );
					const float mid_y = std::floor( ra.y + ( row_h - lh ) * 0.5f );
					if ( hidden )
						dl->AddText( ImVec2( ra.x + 4.0f, mid_y ), selected ? win95::c_select_text : win95::c_disabled, "H" );
					if ( pinned )
						dl->AddText( ImVec2( ra.x + 16.0f, mid_y ), selected ? win95::c_select_text : win95::c_select, "P" );

					std::string label( stream.m_name );
					const auto group_it = prefs.m_groups.find( stream.m_stream_id );
					if ( group_it != prefs.m_groups.end( ) )
						label += "  [" + group_it->second + "]";
					add_clipped_text( dl, ImVec2( ra.x + 30.0f, mid_y ), fg, label.c_str( ), ( clip_b.x - 4.0f ) - ( ra.x + 30.0f ) );
				}
				dl->PopClipRect( );

				if ( max_scroll > 0.0f )
				{
					const float track_x = list_b.x - 12.0f;
					const ImVec2 track_a( track_x, list_a.y + 2.0f );
					const ImVec2 track_b( track_x + 8.0f, list_b.y - 2.0f );
					dl->AddRectFilled( track_a, track_b, win95::c_face );
					win95::draw_sunken( dl, track_a, track_b );
					const float ratio = inner_h / content_h;
					const float thumb_h = std::max( 14.0f, inner_h * ratio );
					const float thumb_y = list_a.y + 2.0f + ( inner_h - thumb_h ) * ( organizer_dialog.m_scroll / max_scroll );
					const ImVec2 thumb_a( track_x + 1.0f, thumb_y );
					const ImVec2 thumb_b( track_x + 7.0f, thumb_y + thumb_h );
					dl->AddRectFilled( thumb_a, thumb_b, win95::c_light );
					win95::draw_raised( dl, thumb_a, thumb_b );
				}
			}
			y = list_b.y + 10.0f;

			const float btn_h = 23.0f;
			const float gap = 6.0f;
			float x = left;
			const bool hidden = selected_id > 0 && prefs.m_hidden.find( selected_id ) != prefs.m_hidden.end( );
			const bool pinned = selected_id > 0 && std::find( prefs.m_pinned.begin( ), prefs.m_pinned.end( ), selected_id ) != prefs.m_pinned.end( );

			ImGui::SetCursorScreenPos( ImVec2( x, y ) );
			if ( win95::button( hidden ? "Unhide" : "Hide", ImVec2( 70.0f, btn_h ) ) && selected_id > 0 )
			{
				channel_prefs_store.toggle_hidden( account, selected_id );
				guide::refresh_organization( );
			}
			x += 70.0f + gap;

			ImGui::SetCursorScreenPos( ImVec2( x, y ) );
			if ( win95::button( pinned ? "Unpin" : "Pin", ImVec2( 70.0f, btn_h ) ) && selected_id > 0 )
			{
				channel_prefs_store.toggle_pinned( account, selected_id );
				guide::refresh_organization( );
			}
			x += 70.0f + gap;

			ImGui::SetCursorScreenPos( ImVec2( x, y ) );
			if ( win95::button( "Up", ImVec2( 44.0f, btn_h ) ) && pinned )
			{
				channel_prefs_store.move_pinned( account, selected_id, -1 );
				guide::refresh_organization( );
			}
			x += 44.0f + gap;

			ImGui::SetCursorScreenPos( ImVec2( x, y ) );
			if ( win95::button( "Down", ImVec2( 54.0f, btn_h ) ) && pinned )
			{
				channel_prefs_store.move_pinned( account, selected_id, 1 );
				guide::refresh_organization( );
			}
			y += btn_h + 8.0f;

			const float group_label_w = ImGui::CalcTextSize( "Group" ).x;
			const float group_field_x = left + group_label_w + 8.0f;
			const float set_w = 46.0f;
			const float clear_group_w = 56.0f;
			const float group_field_w = content_w - group_label_w - 8.0f - 6.0f - set_w - 6.0f - clear_group_w;
			dl->AddText( ImVec2( left, std::floor( y + ( btn_h - lh ) * 0.5f ) ), win95::c_text, "Group" );
			ImGui::SetCursorScreenPos( ImVec2( group_field_x, y ) );
			ImGui::SetNextItemWidth( group_field_w );
			ImGui::PushStyleColor( ImGuiCol_FrameBg, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_FrameBgHovered, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_FrameBgActive, win95::c_field_bg.Value );
			ImGui::PushStyleColor( ImGuiCol_Text, win95::c_text.Value );
			ImGui::InputTextWithHint( "##organizer_group", "Custom group", organizer_dialog.m_group, sizeof( organizer_dialog.m_group ) );
			ImGui::PopStyleColor( 4 );
			win95::draw_sunken( dl, ImGui::GetItemRectMin( ), ImGui::GetItemRectMax( ) );

			ImGui::SetCursorScreenPos( ImVec2( group_field_x + group_field_w + 6.0f, y ) );
			if ( win95::button( "Set", ImVec2( set_w, btn_h ) ) && selected_id > 0 )
			{
				channel_prefs_store.set_group( account, selected_id, organizer_dialog.m_group );
				organizer_dialog.m_group_stream = 0;
				guide::refresh_organization( );
			}

			ImGui::SetCursorScreenPos( ImVec2( group_field_x + group_field_w + 6.0f + set_w + 6.0f, y ) );
			if ( win95::button( "Clear##organizer_group_clear", ImVec2( clear_group_w, btn_h ) ) && selected_id > 0 )
			{
				channel_prefs_store.set_group( account, selected_id, std::string( ) );
				organizer_dialog.m_group[ 0 ] = '\0';
				organizer_dialog.m_group_stream = 0;
				guide::refresh_organization( );
			}

			const float close_w = 76.0f;
			ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, wp.y + ws.y - padding - btn_h ) );
			if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
				organizer_dialog.m_open = false;

			end_dialog( );
		}

		void format_clock_text( std::int64_t seconds, char* buffer, std::size_t size )
		{
			const std::time_t value = static_cast< std::time_t >( seconds );
			std::tm tm{ };
			localtime_s( &tm, &value );
			if ( settings.m_clock_24h )
				std::snprintf( buffer, size, "%02d:%02d", tm.tm_hour, tm.tm_min );
			else
			{
				int hour = tm.tm_hour % 12;
				if ( hour == 0 )
					hour = 12;
				std::snprintf( buffer, size, "%d:%02d %s", hour, tm.tm_min, tm.tm_hour >= 12 ? "PM" : "AM" );
			}
		}

		std::string format_date_time_text( std::int64_t seconds )
		{
			const std::time_t value = static_cast< std::time_t >( seconds );
			std::tm tm{ };
			localtime_s( &tm, &value );
			char time_buf[ 32 ]{ };
			format_clock_text( seconds, time_buf, sizeof( time_buf ) );
			char buffer[ 64 ]{ };
			std::snprintf( buffer, sizeof( buffer ), "%04d-%02d-%02d %s", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, time_buf );
			return std::string( buffer );
		}

		std::string format_expiry_text( const std::string& exp_date )
		{
			if ( exp_date.empty( ) )
				return std::string( "Unknown" );
			if ( exp_date == "0" || exp_date == "null" )
				return std::string( "Unlimited" );

			char* end = nullptr;
			const long long timestamp = std::strtoll( exp_date.c_str( ), &end, 10 );
			if ( end == exp_date.c_str( ) || timestamp <= 0 )
				return exp_date;

			std::string result = format_date_time_text( static_cast< std::int64_t >( timestamp ) );
			if ( timestamp < static_cast< long long >( std::time( nullptr ) ) )
				result += " (expired)";
			return result;
		}

		void render_account_info_dialog( )
		{
			if ( !account_info_dialog.m_open )
				return;

			if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
			{
				account_info_dialog.m_open = false;
				return;
			}

			const float lh = ImGui::GetTextLineHeight( );
			const float padding = 12.0f;
			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##account_info_dialog", "Account & Server Info", ImVec2( 480.0f, 340.0f ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const float left = wp.x + padding;
			const float content_w = ws.x - padding * 2.0f;
			float y = wp.y + 30.0f;
			const xtream::account_t& account = xtream_service.account( );
			const xtream::user_info_t& info = xtream_service.user_info( );
			const xtream::server_info_t& server = xtream_service.server_info( );
			const float label_w = 142.0f;

			const auto row = [ & ]( const char* label, const std::string& value, ImColor color )
			{
				dl->AddText( ImVec2( left, y ), win95::c_disabled, label );
				add_clipped_text( dl, ImVec2( left + label_w, y ), color, value.c_str( ), content_w - label_w );
				y += lh + 4.0f;
			};

			std::string status = info.m_status.empty( ) ? std::string( "Unknown" ) : info.m_status;
			if ( info.m_is_trial )
				status += " (Trial)";

			row( "Connection", "Connected", win95::c_text );
			row( "Account status", status, win95::c_text );
			row( "Username", info.m_username.empty( ) ? account.m_username : info.m_username, win95::c_text );
			row( "Expires", format_expiry_text( info.m_exp_date ), win95::c_text );
			row( "Max connections", info.m_max_connections > 0 ? std::to_string( info.m_max_connections ) : std::string( "Unknown" ), win95::c_text );
			row( "Active connections", info.m_has_active_connections ? std::to_string( info.m_active_connections ) : std::string( "Unknown" ), win95::c_text );

			std::string server_text = account.m_host;
			if ( account.m_port > 0 )
				server_text += ":" + std::to_string( account.m_port );
			row( "Server", server_text, win95::c_text );
			row( "Protocol", server.m_server_protocol.empty( ) ? ( account.m_scheme.empty( ) ? std::string( "Unknown" ) : account.m_scheme ) : server.m_server_protocol, win95::c_text );
			row( "Timezone", server.m_timezone.empty( ) ? std::string( "Unknown" ) : server.m_timezone, win95::c_text );
			row( "Server time", server.m_timestamp_now > 0 ? format_date_time_text( server.m_timestamp_now ) : std::string( "Unknown" ), win95::c_text );

			if ( xtream_service.account_info_refreshing( ) )
				dl->AddText( ImVec2( left, y + 4.0f ), win95::c_disabled, "Refreshing account info..." );
			else if ( !xtream_service.account_info_error( ).empty( ) )
				add_clipped_text( dl, ImVec2( left, y + 4.0f ), ImColor( 220, 90, 90, 255 ), xtream_service.account_info_error( ).c_str( ), content_w );

			const float btn_h = 23.0f;
			const float close_w = 76.0f;
			const float refresh_w = 76.0f;
			const float btn_y = wp.y + ws.y - padding - btn_h;
			ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, btn_y ) );
			if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
				account_info_dialog.m_open = false;
			ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w - 8.0f - refresh_w, btn_y ) );
			if ( win95::button( "Refresh", ImVec2( refresh_w, btn_h ) ) )
				xtream_service.refresh_account_info( );

			end_dialog( );
		}

		void render_update_dialog( )
		{
			if ( !update_dialog.m_open )
				return;

			const e_update_state state = updater.state( );
			const update_info_t info = updater.info( );
			const std::string error = updater.error( );
			const char* title = state == e_update_state::update_available ? "Update Available" : "Check for Updates";
			const float padding = 12.0f;
			const float lh = ImGui::GetTextLineHeight( );
			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##update_dialog", title, ImVec2( 420.0f, 270.0f ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const float left = wp.x + padding;
			const float content_w = ws.x - padding * 2.0f;
			const float btn_h = 23.0f;
			const float btn_y = wp.y + ws.y - padding - btn_h;
			float y = wp.y + 38.0f;

			if ( state == e_update_state::update_checking )
			{
				const char* message = "Checking for updates...";
				const ImVec2 message_size = ImGui::CalcTextSize( message );
				dl->AddText( ImVec2( std::floor( wp.x + ( ws.x - message_size.x ) * 0.5f ), std::floor( wp.y + ( ws.y - message_size.y ) * 0.5f ) ), win95::c_text, message );

				const float close_w = 76.0f;
				ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, btn_y ) );
				if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
					update_dialog.m_open = false;
			}
			else if ( state == e_update_state::update_available )
			{
				dl->AddText( ImVec2( left, y ), win95::c_text, "A new version of JakeTV is available." );
				y += lh + 6.0f;

				char current_buf[ 128 ]{ };
				std::snprintf( current_buf, sizeof( current_buf ), "Installed version: %s", JAKETV_VERSION_STRING );
				dl->AddText( ImVec2( left, y ), win95::c_text, current_buf );
				y += lh + 2.0f;

				char latest_buf[ 128 ]{ };
				std::snprintf( latest_buf, sizeof( latest_buf ), "New version: %s", info.m_version.c_str( ) );
				dl->AddText( ImVec2( left, y ), win95::c_text, latest_buf );
				y += lh + 8.0f;

				const float notes_b_y = btn_y - 10.0f;
				if ( notes_b_y - y >= lh + 8.0f )
				{
					const ImVec2 box_a( left, y );
					const ImVec2 box_b( left + content_w, notes_b_y );
					dl->AddRectFilled( box_a, box_b, win95::c_field_bg );
					win95::draw_sunken( dl, box_a, box_b );
					dl->PushClipRect( ImVec2( box_a.x + 4.0f, box_a.y + 4.0f ), ImVec2( box_b.x - 4.0f, box_b.y - 4.0f ), true );

					const std::string notes_text = info.m_notes.empty( ) ? "See the release page for details." : info.m_notes;
					float line_y = box_a.y + 6.0f;
					std::size_t start = 0;
					while ( start <= notes_text.size( ) )
					{
						const std::size_t end = notes_text.find( '\n', start );
						const std::string raw_line = notes_text.substr( start, end == std::string::npos ? std::string::npos : end - start );
						if ( line_y + lh > box_b.y - 2.0f )
							break;

						if ( !raw_line.empty( ) && raw_line.back( ) == '\r' )
						{
							const std::string display = raw_line.substr( 0, raw_line.size( ) - 1 );
							add_clipped_text( dl, ImVec2( box_a.x + 6.0f, line_y ), win95::c_text, display.c_str( ), content_w - 12.0f );
						}
						else if ( !raw_line.empty( ) )
							add_clipped_text( dl, ImVec2( box_a.x + 6.0f, line_y ), win95::c_text, raw_line.c_str( ), content_w - 12.0f );

						line_y += lh + 2.0f;
						if ( end == std::string::npos )
							break;
						start = end + 1;
					}

					dl->PopClipRect( );
				}

				const float download_w = 92.0f;
				const float later_w = 76.0f;
				ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - later_w, btn_y ) );
				if ( win95::button( "Later", ImVec2( later_w, btn_h ) ) )
					update_dialog.m_open = false;

				ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - later_w - 8.0f - download_w, btn_y ) );
				if ( win95::button( "Download", ImVec2( download_w, btn_h ) ) )
				{
					if ( updater.open_download( ) )
						update_dialog.m_open = false;
				}
			}
			else if ( state == e_update_state::update_up_to_date )
			{
				dl->AddText( ImVec2( left, y ), win95::c_text, "JakeTV is up to date." );
				y += lh + 4.0f;

				char version_buf[ 128 ]{ };
				std::snprintf( version_buf, sizeof( version_buf ), "Installed version: %s", JAKETV_VERSION_STRING );
				dl->AddText( ImVec2( left, y ), win95::c_disabled, version_buf );

				const float close_w = 76.0f;
				ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, btn_y ) );
				if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
					update_dialog.m_open = false;
			}
			else if ( state == e_update_state::update_failed )
			{
				dl->AddText( ImVec2( left, y ), win95::c_text, "Could not check for updates." );
				y += lh + 6.0f;
				add_clipped_text( dl, ImVec2( left, y ), win95::c_disabled, error.c_str( ), content_w );

				const float retry_w = 76.0f;
				const float close_w = 76.0f;
				ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, btn_y ) );
				if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
					update_dialog.m_open = false;

				ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w - 8.0f - retry_w, btn_y ) );
				if ( win95::button( "Retry", ImVec2( retry_w, btn_h ) ) )
					updater.check( true );
			}
			else
			{
				dl->AddText( ImVec2( left, y ), win95::c_text, "No update information available." );

				const float close_w = 76.0f;
				ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, btn_y ) );
				if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
					update_dialog.m_open = false;
			}

			end_dialog( );
		}

		void render_about_dialog( )
		{
			if ( !about_dialog.m_open )
				return;

			const float lh = ImGui::GetTextLineHeight( );
			const float padding = 12.0f;
			const float dlg_w = 380.0f;
			const float dlg_h = 250.0f;
			ImVec2 wp{ };
			ImVec2 ws{ };
			begin_dialog( "##about_dialog", "About JakeTV", ImVec2( dlg_w, dlg_h ), wp, ws );

			ImDrawList* dl = ImGui::GetWindowDrawList( );
			const float left = wp.x + padding;
			float text_x = left;
			const app_icon_view_t icon = get_app_icon( );
			if ( icon.m_texture != 0 && icon.m_width > 0 && icon.m_height > 0 )
			{
				const float icon_box = 32.0f;
				const float scale_x = icon_box / static_cast< float >( icon.m_width );
				const float scale_y = icon_box / static_cast< float >( icon.m_height );
				const float scale = scale_x < scale_y ? scale_x : scale_y;
				const float icon_w = static_cast< float >( icon.m_width ) * scale;
				const float icon_h = static_cast< float >( icon.m_height ) * scale;
				const ImVec2 icon_a( std::floor( left + ( icon_box - icon_w ) * 0.5f ), std::floor( wp.y + 34.0f + ( icon_box - icon_h ) * 0.5f ) );
				dl->AddImage( ImTextureRef( icon.m_texture ), icon_a, ImVec2( icon_a.x + icon_w, icon_a.y + icon_h ) );
				text_x += icon_box + 10.0f;
			}

			dl->AddText( ImVec2( text_x, wp.y + 34.0f ), win95::c_text, "JakeTV" );
			dl->AddText( ImVec2( text_x, wp.y + 34.0f + lh + 4.0f ), win95::c_disabled, "Version " JAKETV_VERSION_STRING );

			static const char* lines[] = {
				"IPTV player for Windows"
			};

			float y = wp.y + 82.0f;
			for ( const char* line : lines )
			{
				dl->AddText( ImVec2( left + 4.0f, y ), win95::c_text, line );
				y += lh + 4.0f;
			}

			const float btn_h = 23.0f;
			const float close_w = 76.0f;
			ImGui::SetCursorScreenPos( ImVec2( wp.x + ws.x - padding - close_w, wp.y + ws.y - padding - btn_h ) );
			if ( win95::button( "Close", ImVec2( close_w, btn_h ) ) )
				about_dialog.m_open = false;

			end_dialog( );
		}

		win95::menu_entry* find_menu_entry( win95::menu_entry* entries, std::size_t count, int id )
		{
			for ( std::size_t i = 0; i < count; i++ )
			{
				if ( entries[ i ].label != nullptr && entries[ i ].id == id )
					return &entries[ i ];
			}

			return nullptr;
		}

		void set_menu_enabled( win95::menu_entry* entries, std::size_t count, int id, bool enabled )
		{
			win95::menu_entry* entry = find_menu_entry( entries, count, id );
			if ( entry != nullptr )
				entry->enabled = enabled;
		}

		void set_menu_checked( win95::menu_entry* entries, std::size_t count, int id, bool checked )
		{
			win95::menu_entry* entry = find_menu_entry( entries, count, id );
			if ( entry != nullptr )
				entry->checked = checked;
		}

		void update_menu_states( e_login_state login_state )
		{
			static char theme_label[ 64 ]{ };
			const bool logged_in = login_state == e_login_state::login_state_logged_in;
			const bool has_streams = logged_in && !xtream_service.live_streams( ).empty( );
			const bool player_open = player::is_open( );
			const int selected_stream = guide::selected_stream_id( );
			const bool has_selection = logged_in && selected_stream > 0;
			const bool can_copy_url = ( player_open && player::current_stream_id( ) > 0 ) || has_selection;
			const bool can_play = player_open || has_selection || has_streams;

			set_menu_enabled( file_entries, IM_ARRAYSIZE( file_entries ), action_log_out, logged_in );
			set_menu_enabled( file_entries, IM_ARRAYSIZE( file_entries ), action_account_info, logged_in );
			set_menu_enabled( edit_entries, IM_ARRAYSIZE( edit_entries ), action_copy_stream_url, can_copy_url );
			set_menu_enabled( edit_entries, IM_ARRAYSIZE( edit_entries ), action_find, logged_in );
			set_menu_enabled( view_entries, IM_ARRAYSIZE( view_entries ), action_organizer, logged_in );

			std::snprintf( theme_label, sizeof( theme_label ), "Theme: %s", theme_preference_label( settings.m_theme_preference ) );
			win95::menu_entry* theme_entry = find_menu_entry( view_entries, IM_ARRAYSIZE( view_entries ), action_theme );
			if ( theme_entry != nullptr )
				theme_entry->label = theme_label;
			set_menu_enabled( view_entries, IM_ARRAYSIZE( view_entries ), action_panels, logged_in );
			set_menu_checked( view_entries, IM_ARRAYSIZE( view_entries ), action_panels, settings.m_show_details );
			set_menu_enabled( view_entries, IM_ARRAYSIZE( view_entries ), action_fullscreen, player_open );
			set_menu_checked( view_entries, IM_ARRAYSIZE( view_entries ), action_fullscreen, player::is_fullscreen( ) );

			set_menu_enabled( playback_entries, IM_ARRAYSIZE( playback_entries ), action_play_pause, can_play );
			set_menu_enabled( playback_entries, IM_ARRAYSIZE( playback_entries ), action_stop, player_open );
			set_menu_enabled( playback_entries, IM_ARRAYSIZE( playback_entries ), action_prev_channel, has_streams );
			set_menu_enabled( playback_entries, IM_ARRAYSIZE( playback_entries ), action_next_channel, has_streams );
			set_menu_enabled( playback_entries, IM_ARRAYSIZE( playback_entries ), action_mute, player_open );
			set_menu_checked( playback_entries, IM_ARRAYSIZE( playback_entries ), action_mute, player::is_muted( ) );
			set_menu_enabled( playback_entries, IM_ARRAYSIZE( playback_entries ), action_tv_guide, logged_in );

			set_menu_enabled( tools_entries, IM_ARRAYSIZE( tools_entries ), action_refresh_playlist, logged_in );
			set_menu_enabled( tools_entries, IM_ARRAYSIZE( tools_entries ), action_refresh_epg, logged_in );
			set_menu_enabled( tools_entries, IM_ARRAYSIZE( tools_entries ), action_clear_cache, logged_in );

			win95::menu_entry* maximize_entry = find_menu_entry( window_entries, IM_ARRAYSIZE( window_entries ), action_maximize );
			if ( maximize_entry != nullptr )
				maximize_entry->label = window.is_maximized( ) ? "Restore" : "Maximize";
			set_menu_checked( window_entries, IM_ARRAYSIZE( window_entries ), action_always_on_top, settings.m_always_on_top );
		}

		const xtream::live_stream_t* find_stream_by_id( int stream_id )
		{
			if ( stream_id <= 0 )
				return nullptr;

			const std::vector< xtream::live_stream_t >& streams = xtream_service.live_streams( );
			for ( const xtream::live_stream_t& stream : streams )
			{
				if ( stream.m_stream_id == stream_id )
					return &stream;
			}

			return nullptr;
		}

		void change_channel( int delta )
		{
			const std::vector< xtream::live_stream_t >& streams = xtream_service.live_streams( );
			if ( streams.empty( ) )
				return;

			int current_id = player::current_stream_id( );
			if ( current_id <= 0 )
				current_id = guide::selected_stream_id( );

			const int next_id = guide::step_channel( current_id, delta );
			const xtream::live_stream_t* next_stream = find_stream_by_id( next_id );
			if ( next_stream == nullptr )
				return;

			settings.m_tab = 0;
			guide::select_stream( next_id );
			player::open( *next_stream );
		}

		void handle_action( int action )
		{
			if ( action == action_account )
			{
				open_account_dialog( nullptr, -1 );
				return;
			}

			if ( action == action_switch_account )
			{
				open_accounts_dialog( );
				return;
			}

			if ( action == action_import_playlist )
			{
				open_import_dialog( );
				return;
			}

			if ( action == action_log_out )
			{
				epg_cache.flush( );
				player::reset( );
				movies::reset( );
				series::reset( );
				organizer_dialog.m_open = false;
				account_info_dialog.m_open = false;
				xtream_service.logout( );
				return;
			}

			if ( action == action_exit )
			{
				window.close( );
				return;
			}

			if ( action == action_copy_stream_url )
			{
				std::string url{ };
				if ( player::is_open( ) )
					url = player::current_stream_url( );
				if ( url.empty( ) && settings.m_tab == 1 )
					url = movies::selected_url( );
				if ( url.empty( ) && settings.m_tab == 2 )
					url = series::selected_url( );
				if ( url.empty( ) )
				{
					const int stream_id = guide::selected_stream_id( );
					if ( stream_id > 0 )
					{
						const xtream::c_client client( xtream_service.account( ) );
						url = client.live_url( stream_id );
					}
				}
				if ( !url.empty( ) )
					ImGui::SetClipboardText( url.c_str( ) );
				return;
			}

			if ( action == action_find )
			{
				if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
				{
					settings.m_tab = 0;
					guide::focus_search( );
				}
				return;
			}

			if ( action == action_theme )
			{
				cycle_theme_preference( );
				return;
			}

			if ( action == action_panels )
			{
				if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
				{
					settings.m_show_details = !settings.m_show_details;
					save_settings( );
				}
				return;
			}

			if ( action == action_fullscreen )
			{
				if ( player::is_open( ) )
					player::toggle_fullscreen( );
				return;
			}

			if ( action == action_play_pause )
			{
				if ( player::is_open( ) )
				{
					if ( !player::is_vod( ) )
						settings.m_tab = 0;
					player::toggle_playback( );
					return;
				}

				settings.m_tab = 0;

				const xtream::live_stream_t* stream = find_stream_by_id( guide::selected_stream_id( ) );
				if ( stream == nullptr && !xtream_service.live_streams( ).empty( ) )
					stream = &xtream_service.live_streams( ).front( );
				if ( stream != nullptr )
					player::open( *stream );
				return;
			}

			if ( action == action_stop )
			{
				player::stop_playback( );
				return;
			}

			if ( action == action_prev_channel )
			{
				change_channel( -1 );
				return;
			}

			if ( action == action_next_channel )
			{
				change_channel( 1 );
				return;
			}

			if ( action == action_mute )
			{
				player::toggle_mute( );
				return;
			}

			if ( action == action_tv_guide )
			{
				settings.m_tab = 0;
				return;
			}

			if ( action == action_settings )
			{
				open_settings_dialog( );
				return;
			}

			if ( action == action_organizer )
			{
				open_organizer_dialog( );
				return;
			}

			if ( action == action_account_info )
			{
				open_account_info_dialog( );
				return;
			}

			if ( action == action_refresh_playlist )
			{
				const xtream::account_t account = xtream_service.account( );
				player::reset( );
				movies::reset( );
				series::reset( );
				xtream_service.login( account );
				return;
			}

			if ( action == action_refresh_epg )
			{
				guide::refresh_epg( );
				return;
			}

			if ( action == action_clear_cache )
			{
				epg_cache.clear( );
				clear_icons( );
				clear_posters( );
				series::reset( );
				guide::refresh_epg( );
				return;
			}

			if ( action == action_minimize )
			{
				window.minimize( );
				return;
			}

			if ( action == action_maximize )
			{
				window.toggle_maximize( );
				return;
			}

			if ( action == action_close )
			{
				window.close( );
				return;
			}

			if ( action == action_always_on_top )
			{
				settings.m_always_on_top = !settings.m_always_on_top;
				window.set_topmost( settings.m_always_on_top );
				save_settings( );
				return;
			}

			if ( action == action_shortcuts )
			{
				open_shortcuts_dialog( );
				return;
			}

			if ( action == action_check_updates )
			{
				open_update_dialog( );
				updater.check( true );
				return;
			}

			if ( action == action_about )
			{
				open_about_dialog( );
				return;
			}
		}
	}

	void save_settings( )
	{
		c_config config( "settings.json" );
		config.clear( );
		config.set_int( "theme", static_cast< int >( settings.m_theme_preference ) );
		config.set_bool( "always_on_top", settings.m_always_on_top );
		config.set_bool( "show_details", settings.m_show_details );
		config.set_bool( "epg_multithreaded", settings.m_epg_multithreaded );
		config.set_bool( "vod_multithreaded", settings.m_vod_multithreaded );
		config.set_bool( "hardware_decoding", settings.m_hardware_decoding );
		config.set_int( "buffer_mode", std::clamp( settings.m_buffer_mode, 0, 2 ) );
		config.set_int( "channel_sort", std::clamp( settings.m_channel_sort, 0, 4 ) );
		config.set_bool( "hide_duplicates", settings.m_hide_duplicates );
		config.set_bool( "hide_duplicate_movies", settings.m_hide_duplicate_movies );
		config.set_int( "epg_time_offset_minutes", std::clamp( settings.m_epg_time_offset_minutes, -720, 840 ) );
		config.set_bool( "clock_24h", settings.m_clock_24h );
		config.set_int( "volume", static_cast< int >( std::lround( std::clamp( settings.m_volume, 0.0f, 1.0f ) * 100.0f ) ) );
		config.set_bool( "muted", settings.m_muted );
		config.set_int( "player_mode", std::clamp( settings.m_player_mode, 0, 2 ) );
		config.set_int( "window_width", std::clamp( settings.m_window_width, 680, 16384 ) );
		config.set_int( "window_height", std::clamp( settings.m_window_height, 460, 16384 ) );
		config.set_string( "accent_color", format_hex_color( settings.m_accent_col ) );
		config.save( );
	}

	void load_window_size( int& width, int& height )
	{
		width = 800;
		height = 600;

		c_config config( "settings.json" );
		if ( !config.load( ) )
			return;

		width = std::clamp( config.get_int( "window_width", width ), 680, 16384 );
		height = std::clamp( config.get_int( "window_height", height ), 460, 16384 );
	}

	void save_window_size( )
	{
		UINT width = 0;
		UINT height = 0;
		window.normal_size( width, height );
		if ( width == 0 || height == 0 )
			return;

		const int clamped_width = std::clamp( static_cast< int >( width ), 680, 16384 );
		const int clamped_height = std::clamp( static_cast< int >( height ), 460, 16384 );
		if ( settings.m_window_width == clamped_width && settings.m_window_height == clamped_height )
			return;

		settings.m_window_width = clamped_width;
		settings.m_window_height = clamped_height;
		save_settings( );
	}

	void init( )
	{
		load_settings( );
		window.set_topmost( settings.m_always_on_top );
		media_player.set_hardware_decoding( settings.m_hardware_decoding );
		media_player.set_buffer_mode( settings.m_buffer_mode );
		guide::sync_epg_offset( static_cast< std::int64_t >( settings.m_epg_time_offset_minutes ) * 60 );
		player::init( );
	}

	void render( )
	{
		if ( settings.m_theme_dirty )
		{
			const bool dark = settings.m_theme_preference == e_theme::theme_system
				? utils::is_system_in_dark_mode( )
				: settings.m_theme_preference == e_theme::theme_dark;
			settings.m_theme = dark ? e_theme::theme_dark : e_theme::theme_light;
			settings.m_theme_dirty = false;
		}

		win95::apply_theme( settings.m_theme == e_theme::theme_dark ? 1 : 0, settings.m_accent_col );
		win95::apply_style( );

		ImGui::SetNextWindowPos( ImVec2( 0.0f, 0.0f ), ImGuiCond_Always );
		ImGui::SetNextWindowSize( ImGui::GetIO( ).DisplaySize, ImGuiCond_Always );

		ImGui::Begin( "JakeTV", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse );

		media_player.update( );
		player::update( );

		if ( player::is_fullscreen( ) )
		{
			player::render_fullscreen( ImGui::GetIO( ).DisplaySize );
			ImGui::End( );
			return;
		}

		win95::window_layout wl = win95::draw_chrome( "JakeTV", window.is_maximized( ) );

		const e_login_state login_state = xtream_service.login_state( );
		const bool show_connect = login_state == e_login_state::login_state_logging_in || login_state == e_login_state::login_state_failed;
		win95::menu_bar_layout ml{ };

		if ( player::is_fill( ) )
		{
			player::render_fill( wl.content_min, wl.content_max );
		}
		else if ( show_connect )
		{
			render_connect_screen( wl.content_min, wl.content_max );
		}
		else
		{
			update_menu_states( login_state );
			ml = win95::menu_bar( main_menus, IM_ARRAYSIZE( main_menus ), wl.content_min, wl.content_max, &settings.m_open_menu );

			ImGui::SetCursorScreenPos( ml.content_min );

			const char* tab_names[] = { "Guide", "Movies", "Series" };
			const ImVec2 tabs_size( ml.content_max.x - ml.content_min.x, ml.content_max.y - ml.content_min.y );
			const int previous_tab = settings.m_tab;
			win95::tab_layout tl = win95::tabs_and_page( tab_names, IM_ARRAYSIZE( tab_names ), &settings.m_tab, tabs_size );
			if ( previous_tab != settings.m_tab )
			{
				if ( previous_tab == 0 )
					guide::stop_epg_queue( );
				if ( player::is_open( ) )
					player::close( );
			}

			ImGui::SetCursorScreenPos( tl.content_min );
			ImGui::BeginChild( "##page_content", ImVec2( tl.content_max.x - tl.content_min.x, tl.content_max.y - tl.content_min.y ), ImGuiChildFlags_None );

			const float avail_w = ImGui::GetContentRegionAvail( ).x;
			const float avail_h = ImGui::GetContentRegionAvail( ).y;

			if ( login_state == e_login_state::login_state_logged_out )
			{
				const char* message = "Not connected - File > Account...";
				const ImVec2 message_size = ImGui::CalcTextSize( message );
				const ImVec2 content_min = ImGui::GetCursorScreenPos( );
				const ImVec2 message_pos( std::floor( content_min.x + ( avail_w - message_size.x ) * 0.5f ), std::floor( content_min.y + ( avail_h - message_size.y ) * 0.5f ) );

				ImGui::GetWindowDrawList( )->AddText( message_pos, login_status_color( login_state ), message );
			}
			else
			{
				const float col_w = std::floor( ( avail_w - ImGui::GetStyle( ).ItemSpacing.x ) * 0.5f );
				const ImVec2 panel_size( col_w, avail_h );

				switch ( settings.m_tab )
				{
					case 0:
					{
						guide::render( ImVec2( avail_w, avail_h ) );
						break;
					}

					case 1:
					{
						movies::render( ImVec2( avail_w, avail_h ) );
						break;
					}

					case 2:
					{
						series::render( ImVec2( avail_w, avail_h ) );
						break;
					}
				}
			}

			ImGui::EndChild( );
		}

		ImGui::End( );

		if ( ml.activated_menu >= 0 && ml.activated_menu < static_cast< int >( IM_ARRAYSIZE( main_menus ) ) && ml.activated_item >= 0 )
		{
			const win95::menu_definition& def = main_menus[ ml.activated_menu ];
			if ( ml.activated_item < def.entry_count && def.entries[ ml.activated_item ].label != nullptr && def.entries[ ml.activated_item ].enabled )
				handle_action( def.entries[ ml.activated_item ].id );
		}

		render_account_dialog( );
		render_accounts_dialog( );
		render_import_dialog( );
		render_settings_dialog( );
		render_organizer_dialog( );
		render_account_info_dialog( );
		render_shortcuts_dialog( );
		render_about_dialog( );

		if ( updater.popup_requested( ) && !update_dialog.m_open )
		{
			close_all_dialogs( );
			update_dialog.m_open = true;
		}

		render_update_dialog( );

		if ( wl.close_clicked )
			window.close( );

		if ( wl.minimize_clicked )
			window.minimize( );

		if ( wl.maximize_clicked )
			window.toggle_maximize( );

		if ( wl.drag_started )
			window.begin_drag( );

		if ( wl.resize_started )
			window.begin_resize( );

		if ( window.is_resizing( ) )
		{
			settings.m_window_resizing = true;
			ImGui::SetMouseCursor( ImGuiMouseCursor_ResizeNWSE );
		}
		else if ( settings.m_window_resizing )
		{
			settings.m_window_resizing = false;
			save_window_size( );
		}
	}
}
