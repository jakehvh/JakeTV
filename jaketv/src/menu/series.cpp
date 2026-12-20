#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "series.hpp"

#include "menu.hpp"
#include "player.hpp"
#include "win95/win95.hpp"
#include "../core/favorites_store/favorites_store.hpp"
#include "../core/movie_progress_store/movie_progress_store.hpp"
#include "../core/poster_cache/poster_cache.hpp"
#include "../core/series_progress_store/series_progress_store.hpp"
#include "../core/xtream_service/xtream_service.hpp"
#include "../worker/worker.hpp"
#include "../utils/dependencies/imgui/imgui_internal.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace jaketv::menu::series
{
	using namespace win95;

	static const float toolbar_h = 26.0f;
	static const float gap = 6.0f;
	static const float padding = 10.0f;
	static const float scrollbar_size = 16.0f;
	static const float card_gap = 10.0f;
	static const float row_gap = 12.0f;
	static const float min_card_w = 112.0f;
	static const float max_card_w = 150.0f;
	static const float detail_request_delay_seconds = 0.4f;
	static std::atomic< int > detail_epoch{ 0 };

	static const int sort_modes = 4;
	static const char* const sort_labels[ sort_modes ] = { "Name A-Z", "Name Z-A", "Rating", "Category" };

	enum e_detail_state : std::uint8_t
	{
		detail_state_loading = 1,
		detail_state_ready = 2,
		detail_state_failed = 3
	};

	struct detail_entry_t
	{
		int m_state = 0;
		bool m_requested = false;
		xtream::series_info_t m_info{ };
		std::string m_error{ };
	};

	struct series_state_t
	{
		int m_session = -1;
		int m_catalog_id = -1;
		bool m_catalog_requested = false;
		char m_search[ 128 ]{ };
		std::string m_category_id{ };
		int m_sort = 0;
		bool m_favorites_only = false;
		bool m_continue_only = false;
		std::uint64_t m_progress_version = 0;
		bool m_view_dirty = true;
		std::vector< const xtream::series_t* > m_view{ };
		int m_selected_id = 0;
		int m_selected_season = 0;
		int m_selected_episode_id = 0;
		int m_detail_wait_id = 0;
		float m_detail_wait_seconds = detail_request_delay_seconds;
		float m_search_idle_seconds = detail_request_delay_seconds;
		float m_last_poster_scroll_y = 0.0f;
		float m_scroll_y = 0.0f;
		float m_category_scroll_y = 0.0f;
		float m_season_scroll_y = 0.0f;
		float m_episode_scroll_y = 0.0f;
		bool m_scroll_to_selection = false;
		std::unordered_set< int > m_favorites{ };
		std::unordered_map< int, detail_entry_t > m_details{ };
	};

	static series_state_t& state( )
	{
		static series_state_t st;
		return st;
	}

	static int& detail_generation( )
	{
		static int generation = 1;
		return generation;
	}

	static char lower_ascii( char c )
	{
		return c >= 'A' && c <= 'Z' ? static_cast< char >( c - 'A' + 'a' ) : c;
	}

	static int compare_text( const std::string& a, const std::string& b )
	{
		const std::size_t count = std::min( a.size( ), b.size( ) );
		for ( std::size_t i = 0; i < count; i++ )
		{
			const char ca = lower_ascii( a[ i ] );
			const char cb = lower_ascii( b[ i ] );
			if ( ca != cb )
				return ca < cb ? -1 : 1;
		}

		if ( a.size( ) == b.size( ) )
			return 0;
		return a.size( ) < b.size( ) ? -1 : 1;
	}

	static bool contains_query( const std::string& text, const std::string& query )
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
				if ( lower_ascii( text[ i + j ] ) != query[ j ] )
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

	static ImVec2 center_of( ImVec2 a, ImVec2 b )
	{
		return ImVec2( ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f );
	}

	static void draw_scroll_arrow( ImDrawList* dl, ImVec2 center, int direction, ImColor col )
	{
		const int cx = static_cast< int >( std::floor( center.x ) );
		const int cy = static_cast< int >( std::floor( center.y ) );

		for ( int i = 0; i < 4; i++ )
		{
			const int span = i * 2 + 1;
			if ( direction == 0 )
				px( dl, static_cast< float >( cx - i ), static_cast< float >( cy - 3 + i ), static_cast< float >( span ), 1.0f, col );
			else if ( direction == 1 )
				px( dl, static_cast< float >( cx - 3 + i ), static_cast< float >( cy - i ), 1.0f, static_cast< float >( span ), col );
			else if ( direction == 2 )
				px( dl, static_cast< float >( cx - ( 3 - i ) ), static_cast< float >( cy - 3 + i ), static_cast< float >( 7 - i * 2 ), 1.0f, col );
			else
				px( dl, static_cast< float >( cx - 3 + i ), static_cast< float >( cy - ( 3 - i ) ), 1.0f, static_cast< float >( 7 - i * 2 ), col );
		}
	}

	static void draw_scrollbar( ImDrawList* dl, bool vertical, ImVec2 a, ImVec2 b, float* value, float max_value, float view_size, float content_size, float step_size, const char* id )
	{
		dl->AddRectFilled( a, b, c_face );
		draw_sunken( dl, a, b );

		ImVec2 dec_a;
		ImVec2 dec_b;
		ImVec2 inc_a;
		ImVec2 inc_b;
		ImVec2 track_a;
		ImVec2 track_b;

		if ( vertical )
		{
			dec_a = ImVec2( a.x + 1.0f, a.y + 1.0f );
			dec_b = ImVec2( a.x + scrollbar_size - 1.0f, a.y + scrollbar_size );
			inc_a = ImVec2( a.x + 1.0f, b.y - scrollbar_size );
			inc_b = ImVec2( b.x - 1.0f, b.y - 1.0f );
			track_a = ImVec2( a.x, a.y + scrollbar_size );
			track_b = ImVec2( b.x, b.y - scrollbar_size );
		}
		else
		{
			dec_a = ImVec2( a.x + 1.0f, a.y + 1.0f );
			dec_b = ImVec2( a.x + scrollbar_size, a.y + scrollbar_size - 1.0f );
			inc_a = ImVec2( b.x - scrollbar_size, a.y + 1.0f );
			inc_b = ImVec2( b.x - 1.0f, b.y - 1.0f );
			track_a = ImVec2( a.x + scrollbar_size, a.y );
			track_b = ImVec2( b.x - scrollbar_size, b.y );
		}

		ImGui::PushID( id );

		ImGui::SetCursorScreenPos( dec_a );
		const bool dec_clicked = ImGui::InvisibleButton( "##dec", ImVec2( dec_b.x - dec_a.x, dec_b.y - dec_a.y ) );
		const bool dec_pressed = ImGui::IsItemActive( );
		dl->AddRectFilled( dec_a, dec_b, c_face );
		if ( dec_pressed )
			draw_sunken( dl, dec_a, dec_b );
		else
			draw_raised( dl, dec_a, dec_b );
		draw_scroll_arrow( dl, center_of( dec_a, dec_b ), vertical ? 0 : 1, max_value > 0.0f ? c_text : c_disabled );
		if ( dec_clicked )
			*value -= step_size;

		ImGui::SetCursorScreenPos( inc_a );
		const bool inc_clicked = ImGui::InvisibleButton( "##inc", ImVec2( inc_b.x - inc_a.x, inc_b.y - inc_a.y ) );
		const bool inc_pressed = ImGui::IsItemActive( );
		dl->AddRectFilled( inc_a, inc_b, c_face );
		if ( inc_pressed )
			draw_sunken( dl, inc_a, inc_b );
		else
			draw_raised( dl, inc_a, inc_b );
		draw_scroll_arrow( dl, center_of( inc_a, inc_b ), vertical ? 2 : 3, max_value > 0.0f ? c_text : c_disabled );
		if ( inc_clicked )
			*value += step_size;

		ImGui::SetCursorScreenPos( track_a );
		ImGui::SetNextItemAllowOverlap( );
		const bool track_clicked = ImGui::InvisibleButton( "##track", ImVec2( track_b.x - track_a.x, track_b.y - track_a.y ) );

		const float track_len = vertical ? ( track_b.y - track_a.y ) : ( track_b.x - track_a.x );
		const float ratio = content_size > view_size ? view_size / content_size : 1.0f;
		float thumb_len = track_len * ratio;
		if ( thumb_len < scrollbar_size )
			thumb_len = scrollbar_size;
		if ( thumb_len > track_len )
			thumb_len = track_len;

		const float thumb_offset = max_value > 0.0f ? ( track_len - thumb_len ) * ( *value / max_value ) : 0.0f;
		const ImVec2 thumb_a = vertical ? ImVec2( track_a.x, track_a.y + thumb_offset ) : ImVec2( track_a.x + thumb_offset, track_a.y );
		const ImVec2 thumb_b = vertical ? ImVec2( track_b.x, thumb_a.y + thumb_len ) : ImVec2( thumb_a.x + thumb_len, track_b.y );

		ImGui::SetCursorScreenPos( thumb_a );
		ImGui::InvisibleButton( "##thumb", ImVec2( thumb_b.x - thumb_a.x, thumb_b.y - thumb_a.y ) );
		const bool thumb_active = ImGui::IsItemActive( );

		if ( thumb_active && max_value > 0.0f )
		{
			const ImVec2 delta = ImGui::GetIO( ).MouseDelta;
			const float move = vertical ? delta.y : delta.x;
			const float usable = track_len - thumb_len;
			if ( usable > 0.0f )
				*value += move * ( max_value / usable );
		}

		if ( track_clicked && max_value > 0.0f )
		{
			const ImVec2 mouse = ImGui::GetIO( ).MousePos;
			const float click_pos = vertical ? mouse.y : mouse.x;
			const float thumb_pos = vertical ? thumb_a.y : thumb_a.x;
			const float thumb_end = vertical ? thumb_b.y : thumb_b.x;
			if ( click_pos < thumb_pos )
				*value -= view_size;
			else if ( click_pos > thumb_end )
				*value += view_size;
		}

		*value = std::clamp( *value, 0.0f, max_value );

		dl->AddRectFilled( thumb_a, thumb_b, c_face );
		draw_raised( dl, thumb_a, thumb_b );

		ImGui::PopID( );
	}

	static std::vector< std::string > wrap_lines( const std::string& text, float max_width, int max_lines )
	{
		std::vector< std::string > lines{ };
		if ( text.empty( ) || max_width <= 0.0f || max_lines <= 0 )
			return lines;

		std::size_t pos = 0;
		std::string current{ };
		while ( pos < text.size( ) && static_cast< int >( lines.size( ) ) < max_lines )
		{
			const char c = text[ pos ];
			if ( c == '\r' )
			{
				pos++;
				continue;
			}
			if ( c == '\n' )
			{
				lines.push_back( current );
				current.clear( );
				pos++;
				continue;
			}
			if ( c == ' ' || c == '\t' )
			{
				pos++;
				continue;
			}

			std::size_t end = pos;
			while ( end < text.size( ) && text[ end ] != ' ' && text[ end ] != '\t' && text[ end ] != '\n' && text[ end ] != '\r' )
				end++;
			const std::string word = text.substr( pos, end - pos );
			pos = end;

			const std::string candidate = current.empty( ) ? word : current + " " + word;
			if ( ImGui::CalcTextSize( candidate.c_str( ) ).x <= max_width )
			{
				current = candidate;
				continue;
			}

			if ( !current.empty( ) )
			{
				lines.push_back( current );
				current.clear( );
				if ( static_cast< int >( lines.size( ) ) >= max_lines )
					break;
			}

			if ( ImGui::CalcTextSize( word.c_str( ) ).x <= max_width )
			{
				current = word;
				continue;
			}

			std::string remaining = word;
			while ( !remaining.empty( ) && static_cast< int >( lines.size( ) ) < max_lines )
			{
				std::size_t take = remaining.size( );
				while ( take > 1 && ImGui::CalcTextSize( remaining.substr( 0, take ).c_str( ) ).x > max_width )
					take--;
				if ( take >= remaining.size( ) )
				{
					current = remaining;
					remaining.clear( );
				}
				else
				{
					lines.push_back( remaining.substr( 0, take ) );
					remaining.erase( 0, take );
				}
			}
		}

		if ( !current.empty( ) && static_cast< int >( lines.size( ) ) < max_lines )
			lines.push_back( current );
		return lines;
	}

	static std::string category_name( const std::string& category_id )
	{
		for ( const xtream::category_t& category : xtream_service.series_categories( ) )
		{
			if ( category.m_id == category_id )
				return category.m_name.empty( ) ? category.m_id : category.m_name;
		}
		return category_id;
	}

	static bool is_favorite( const series_state_t& st, int series_id )
	{
		return st.m_favorites.find( series_id ) != st.m_favorites.end( );
	}

	static void toggle_series_favorite( series_state_t& st, int series_id )
	{
		const bool now_favorite = favorites_store.toggle_series( xtream_service.account( ), series_id );
		if ( now_favorite )
			st.m_favorites.insert( series_id );
		else
			st.m_favorites.erase( series_id );
		if ( st.m_favorites_only )
			st.m_view_dirty = true;
	}

	static bool series_star_hovered( ImVec2 mouse, ImVec2 center )
	{
		return mouse.x >= center.x - 11.0f && mouse.x <= center.x + 11.0f && mouse.y >= center.y - 11.0f && mouse.y <= center.y + 11.0f;
	}

	static bool series_in_category( const xtream::series_t& series, const std::string& category_id )
	{
		if ( series.m_category_id == category_id )
			return true;
		return std::find( series.m_category_ids.begin( ), series.m_category_ids.end( ), category_id ) != series.m_category_ids.end( );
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

	static void draw_poster( ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& url, const std::string& title )
	{
		dl->AddRectFilled( a, b, c_field_bg );
		draw_sunken( dl, a, b );

		const ImVec2 inner_a( a.x + 2.0f, a.y + 2.0f );
		const ImVec2 inner_b( b.x - 2.0f, b.y - 2.0f );
		const float inner_w = inner_b.x - inner_a.x;
		const float inner_h = inner_b.y - inner_a.y;
		if ( inner_w <= 0.0f || inner_h <= 0.0f )
			return;

		const poster_view_t poster = get_poster( url );
		if ( poster.m_texture != 0 && poster.m_width > 0 && poster.m_height > 0 )
		{
			const float scale_x = inner_w / static_cast< float >( poster.m_width );
			const float scale_y = inner_h / static_cast< float >( poster.m_height );
			const float scale = scale_x < scale_y ? scale_x : scale_y;
			const float draw_w = static_cast< float >( poster.m_width ) * scale;
			const float draw_h = static_cast< float >( poster.m_height ) * scale;
			const ImVec2 image_a( inner_a.x + ( inner_w - draw_w ) * 0.5f, inner_a.y + ( inner_h - draw_h ) * 0.5f );
			dl->AddImage( ImTextureRef( poster.m_texture ), image_a, ImVec2( image_a.x + draw_w, image_a.y + draw_h ) );
			return;
		}

		const char initial[ 2 ] = { title.empty( ) ? '?' : title[ 0 ], '\0' };
		const ImVec2 size = ImGui::CalcTextSize( initial );
		dl->AddText( ImVec2( std::floor( inner_a.x + ( inner_w - size.x ) * 0.5f ), std::floor( inner_a.y + ( inner_h - size.y ) * 0.5f ) ), c_disabled, initial );
	}

	static void sync_session( )
	{
		series_state_t& st = state( );
		const int session = xtream_service.session( );
		if ( st.m_session == session )
			return;

		st = series_state_t{ };
		st.m_session = session;
		detail_generation( )++;
		detail_epoch.fetch_add( 1 );
		clear_posters( );

		if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
		{
			const std::set< int >& favorites = favorites_store.series_favorites( xtream_service.account( ) );
			st.m_favorites.insert( favorites.begin( ), favorites.end( ) );
		}
	}

	static void rebuild_view( series_state_t& st )
	{
		std::string query( st.m_search );
		for ( char& c : query )
			c = lower_ascii( c );

		std::unordered_map< std::string, std::string > category_names{ };
		if ( st.m_sort == 3 )
		{
			for ( const xtream::category_t& category : xtream_service.series_categories( ) )
				category_names[ category.m_id ] = category.m_name.empty( ) ? category.m_id : category.m_name;
		}

		const std::map< int, series_progress_t >* progress_entries = st.m_continue_only ? series_progress_store.entries( xtream_service.account( ) ) : nullptr;
		st.m_view.clear( );
		for ( const xtream::series_t& series : xtream_service.series( ) )
		{
			if ( !st.m_category_id.empty( ) && !series_in_category( series, st.m_category_id ) )
				continue;
			if ( st.m_favorites_only && !is_favorite( st, series.m_series_id ) )
				continue;
			if ( st.m_continue_only && ( progress_entries == nullptr || progress_entries->find( series.m_series_id ) == progress_entries->end( ) ) )
				continue;
			if ( !contains_query( series.m_name, query ) )
				continue;
			st.m_view.push_back( &series );
		}

		std::stable_sort( st.m_view.begin( ), st.m_view.end( ), [ & ]( const xtream::series_t* a, const xtream::series_t* b )
		{
			if ( st.m_continue_only )
			{
				std::int64_t updated_a = 0;
				std::int64_t updated_b = 0;
				if ( progress_entries != nullptr )
				{
					const auto it_a = progress_entries->find( a->m_series_id );
					if ( it_a != progress_entries->end( ) )
						updated_a = it_a->second.m_updated;
					const auto it_b = progress_entries->find( b->m_series_id );
					if ( it_b != progress_entries->end( ) )
						updated_b = it_b->second.m_updated;
				}
				if ( updated_a != updated_b )
					return updated_a > updated_b;
				return compare_text( a->m_name, b->m_name ) < 0;
			}
			if ( st.m_sort == 1 )
				return compare_text( a->m_name, b->m_name ) > 0;
			if ( st.m_sort == 2 )
			{
				if ( a->m_rating_value != b->m_rating_value )
					return a->m_rating_value > b->m_rating_value;
				return compare_text( a->m_name, b->m_name ) < 0;
			}
			if ( st.m_sort == 3 )
			{
				const auto name_a = category_names.find( a->m_category_id );
				const auto name_b = category_names.find( b->m_category_id );
				const std::string& cat_a = name_a != category_names.end( ) ? name_a->second : a->m_category_id;
				const std::string& cat_b = name_b != category_names.end( ) ? name_b->second : b->m_category_id;
				const int category_cmp = compare_text( cat_a, cat_b );
				if ( category_cmp != 0 )
					return category_cmp < 0;
				return compare_text( a->m_name, b->m_name ) < 0;
			}
			return compare_text( a->m_name, b->m_name ) < 0;
		} );

		bool found = false;
		if ( st.m_selected_id > 0 )
		{
			for ( const xtream::series_t* series : st.m_view )
			{
				if ( series->m_series_id == st.m_selected_id )
				{
					found = true;
					break;
				}
			}
		}

		if ( !found )
		{
			st.m_selected_id = st.m_view.empty( ) ? 0 : st.m_view.front( )->m_series_id;
			st.m_selected_season = 0;
			st.m_selected_episode_id = 0;
		}
		st.m_view_dirty = false;
	}

	static detail_entry_t* find_detail( series_state_t& st, int series_id )
	{
		const auto it = st.m_details.find( series_id );
		return it != st.m_details.end( ) ? &it->second : nullptr;
	}

	static const xtream::season_t* find_season( const detail_entry_t* detail, int season_number )
	{
		if ( detail == nullptr || detail->m_state != detail_state_ready )
			return nullptr;
		for ( const xtream::season_t& season : detail->m_info.m_seasons )
		{
			if ( season.m_season == season_number )
				return &season;
		}
		return nullptr;
	}

	static const xtream::episode_t* find_episode( const xtream::season_t* season, int episode_id )
	{
		if ( season == nullptr )
			return nullptr;
		for ( const xtream::episode_t& episode : season->m_episodes )
		{
			if ( episode.m_id == episode_id )
				return &episode;
		}
		return nullptr;
	}

	static void select_default_episode( series_state_t& st, const detail_entry_t* detail )
	{
		if ( detail == nullptr || detail->m_state != detail_state_ready || detail->m_info.m_seasons.empty( ) )
		{
			st.m_selected_season = 0;
			st.m_selected_episode_id = 0;
			return;
		}

		const xtream::season_t* season = find_season( detail, st.m_selected_season );
		if ( season == nullptr )
		{
			st.m_selected_season = detail->m_info.m_seasons.front( ).m_season;
			season = &detail->m_info.m_seasons.front( );
		}

		if ( find_episode( season, st.m_selected_episode_id ) == nullptr )
			st.m_selected_episode_id = season->m_episodes.empty( ) ? 0 : season->m_episodes.front( ).m_id;
	}

	static void on_detail_loaded( int series_id, int generation, bool ok, xtream::series_info_t info, std::string error )
	{
		if ( generation != detail_generation( ) )
			return;

		series_state_t& st = state( );
		const auto it = st.m_details.find( series_id );
		if ( it == st.m_details.end( ) || it->second.m_state != detail_state_loading )
			return;

		if ( ok )
		{
			it->second.m_info = std::move( info );
			it->second.m_state = detail_state_ready;
			if ( st.m_selected_id == series_id )
				select_default_episode( st, &it->second );
		}
		else
		{
			it->second.m_error = std::move( error );
			it->second.m_state = detail_state_failed;
		}
	}

	static void ensure_detail_entry( series_state_t& st, int series_id )
	{
		if ( st.m_details.find( series_id ) != st.m_details.end( ) )
			return;

		detail_entry_t entry{ };
		entry.m_state = detail_state_loading;
		st.m_details.emplace( series_id, std::move( entry ) );
	}

	static void request_detail( series_state_t& st, int series_id )
	{
		if ( series_id <= 0 )
			return;

		ensure_detail_entry( st, series_id );
		const auto it = st.m_details.find( series_id );
		if ( it == st.m_details.end( ) || it->second.m_state != detail_state_loading || it->second.m_requested )
			return;

		it->second.m_requested = true;
		const int generation = detail_generation( );
		const int epoch = detail_epoch.load( );
		const xtream::account_t account = xtream_service.account( );
		detail_worker.submit( [ series_id, generation, epoch, account ]
		{
			if ( detail_epoch.load( ) != epoch )
				return;

			xtream::c_client client( account );
			xtream::series_info_t info{ };
			std::string error{ };
			const bool ok = client.get_series_info( series_id, info, error );
			worker.post( [ series_id, generation, ok, info = std::move( info ), error ]( ) mutable
			{
				on_detail_loaded( series_id, generation, ok, std::move( info ), error );
			} );
		} );
	}

	static bool has_resume_progress( int episode_id, movie_progress_t& out )
	{
		out = movie_progress_t{ };
		if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
			return false;

		out = movie_progress_store.get( xtream_service.account( ), episode_id );
		if ( out.m_position <= 5.0 )
			return false;
		if ( out.m_duration > 0.0 && out.m_position >= out.m_duration - 5.0 )
			return false;
		return true;
	}

	static const xtream::episode_t* find_next_episode( const xtream::series_info_t* info, const xtream::episode_t& current )
	{
		if ( info == nullptr )
			return nullptr;

		bool found = false;
		for ( const xtream::season_t& season : info->m_seasons )
		{
			for ( const xtream::episode_t& episode : season.m_episodes )
			{
				if ( found )
					return &episode;
				if ( episode.m_id == current.m_id && episode.m_season == current.m_season )
					found = true;
			}
		}
		return nullptr;
	}

	static void play_episode( const xtream::series_t& series, const xtream::series_info_t* info, const xtream::episode_t& episode, bool allow_resume )
	{
		double start = 0.0;
		if ( allow_resume )
		{
			movie_progress_t progress{ };
			if ( has_resume_progress( episode.m_id, progress ) )
				start = progress.m_position;
		}
		player::open_episode( series, episode, find_next_episode( info, episode ), start );
	}

	static bool category_combo( const char* id, ImVec2 pos, float width, float height, const std::vector< xtream::category_t >& categories, std::string& selected_id, float& scroll_y )
	{
		const char* preview = selected_id.empty( ) ? "All categories" : selected_id.c_str( );
		if ( !selected_id.empty( ) )
		{
			for ( const xtream::category_t& category : categories )
			{
				if ( category.m_id == selected_id )
				{
					preview = category.m_name.empty( ) ? category.m_id.c_str( ) : category.m_name.c_str( );
					break;
				}
			}
		}

		const float lh = ImGui::GetTextLineHeight( );
		ImGui::SetCursorScreenPos( pos );
		ImGui::PushID( id );
		ImGui::SetNextItemAllowOverlap( );
		const bool clicked = ImGui::InvisibleButton( "##category", ImVec2( width, height ) );
		ImGui::PopID( );
		if ( clicked )
		{
			scroll_y = 0.0f;
			ImGui::OpenPopup( id );
		}

		ImDrawList* dl = ImGui::GetWindowDrawList( );
		const ImVec2 a = pos;
		const ImVec2 b( pos.x + width, pos.y + height );
		dl->AddRectFilled( a, b, c_field_bg );
		draw_sunken( dl, a, b );
		add_clipped_text( dl, ImVec2( a.x + 4.0f, std::floor( a.y + ( height - lh ) * 0.5f ) ), c_text, preview, width - 26.0f );

		const ImVec2 aa( b.x - 20.0f, a.y + 2.0f );
		const ImVec2 ab( b.x - 2.0f, b.y - 2.0f );
		dl->AddRectFilled( aa, ab, c_face );
		draw_raised( dl, aa, ab );
		const float acx = std::floor( ( aa.x + ab.x ) * 0.5f );
		const float acy = std::floor( ( aa.y + ab.y ) * 0.5f );
		px( dl, acx - 3.0f, acy - 1.0f, 7.0f, 1.0f, c_text );
		px( dl, acx - 2.0f, acy, 5.0f, 1.0f, c_text );
		px( dl, acx - 1.0f, acy + 1.0f, 3.0f, 1.0f, c_text );
		px( dl, acx, acy + 2.0f, 1.0f, 1.0f, c_text );

		const float item_h = lh + 4.0f;
		const int item_count = static_cast< int >( categories.size( ) ) + 1;
		const float total_h = static_cast< float >( item_count ) * item_h;
		const float list_h = static_cast< float >( std::min( item_count, 16 ) ) * item_h;
		const float max_scroll = std::max( 0.0f, total_h - list_h );
		const bool need_scroll = max_scroll > 0.0f;

		bool changed = false;
		ImGui::SetNextWindowPos( ImVec2( a.x, b.y ) );
		ImGui::SetNextWindowSize( ImVec2( width, list_h + 2.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 1.0f, 1.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 0.0f, 0.0f ) );
		ImGui::PushStyleColor( ImGuiCol_PopupBg, c_field_bg.Value );
		if ( ImGui::BeginPopup( id ) )
		{
			ImGui::Dummy( ImVec2( width - 2.0f, list_h ) );
			ImDrawList* pdl = ImGui::GetWindowDrawList( );
			const ImVec2 pp = ImGui::GetWindowPos( );
			const ImVec2 popup_b( pp.x + width, pp.y + list_h + 2.0f );
			pdl->AddRect( pp, popup_b, c_black, 0.0f, 0, 1.0f );

			const ImVec2 content_a( pp.x + 1.0f, pp.y + 1.0f );
			const ImVec2 content_b( pp.x + width - 1.0f, pp.y + list_h + 1.0f );
			const float view_w = content_b.x - content_a.x;
			const float list_w = view_w - ( need_scroll ? scrollbar_size : 0.0f );
			const ImVec2 list_a = content_a;
			const ImVec2 list_b( content_a.x + list_w, content_b.y );
			const ImVec2 mouse = ImGui::GetIO( ).MousePos;

			if ( ImGui::IsWindowHovered( ) && ImGui::IsMouseHoveringRect( content_a, content_b, false ) )
				scroll_y -= ImGui::GetIO( ).MouseWheel * item_h * 3.0f;
			scroll_y = std::clamp( scroll_y, 0.0f, max_scroll );

			if ( need_scroll )
			{
				float scroll_value = scroll_y;
				draw_scrollbar( pdl, true, ImVec2( content_b.x - scrollbar_size, content_a.y ), content_b, &scroll_value, max_scroll, list_h, total_h, item_h, "##series_category_scroll" );
				scroll_y = std::clamp( scroll_value, 0.0f, max_scroll );
			}

			const int first = std::max( 0, static_cast< int >( std::floor( scroll_y / item_h ) ) );
			const int last = std::min( item_count - 1, static_cast< int >( std::ceil( ( scroll_y + list_h ) / item_h ) ) );
			int hovered_index = -1;
			pdl->PushClipRect( list_a, list_b, true );
			for ( int i = first; i <= last; i++ )
			{
				const char* label = "All categories";
				bool selected = selected_id.empty( );
				if ( i > 0 )
				{
					const xtream::category_t& category = categories[ i - 1 ];
					label = category.m_name.empty( ) ? category.m_id.c_str( ) : category.m_name.c_str( );
					selected = !selected_id.empty( ) && category.m_id == selected_id;
				}

				const float ry = list_a.y + static_cast< float >( i ) * item_h - scroll_y;
				const ImVec2 row_a( list_a.x, ry );
				const ImVec2 row_b( list_b.x, ry + item_h );
				const bool hovered = mouse.x >= row_a.x && mouse.x <= row_b.x && mouse.y >= row_a.y && mouse.y <= row_b.y && mouse.y >= list_a.y && mouse.y <= list_b.y;
				if ( hovered )
					hovered_index = i;

				const ImColor bg = hovered ? c_select : ( selected ? c_face : c_field_bg );
				const ImColor fg = hovered ? c_select_text : c_text;
				pdl->AddRectFilled( row_a, row_b, bg );
				if ( selected && !hovered )
					px( pdl, row_a.x + 2.0f, row_a.y + 2.0f, 2.0f, item_h - 4.0f, c_select );
				add_clipped_text( pdl, ImVec2( row_a.x + 8.0f, std::floor( row_a.y + ( item_h - lh ) * 0.5f ) ), fg, label, list_w - 12.0f );
			}
			pdl->PopClipRect( );

			const bool list_hovered = ImGui::IsWindowHovered( ) && mouse.x >= list_a.x && mouse.x <= list_b.x && mouse.y >= list_a.y && mouse.y <= list_b.y;
			if ( list_hovered && hovered_index >= 0 && ImGui::IsMouseClicked( 0 ) )
			{
				if ( hovered_index == 0 )
					selected_id.clear( );
				else
					selected_id = categories[ hovered_index - 1 ].m_id;
				scroll_y = 0.0f;
				changed = true;
				ImGui::CloseCurrentPopup( );
			}

			ImGui::EndPopup( );
		}
		ImGui::PopStyleColor( );
		ImGui::PopStyleVar( 2 );
		return changed;
	}

	static bool sort_combo( ImVec2 pos, float width, float height, int& selected )
	{
		const char* id = "##series_sort";
		const float lh = ImGui::GetTextLineHeight( );
		ImGui::SetCursorScreenPos( pos );
		ImGui::PushID( "##series_sort_button" );
		ImGui::SetNextItemAllowOverlap( );
		const bool clicked = ImGui::InvisibleButton( "##sort", ImVec2( width, height ) );
		ImGui::PopID( );
		if ( clicked )
			ImGui::OpenPopup( id );

		ImDrawList* dl = ImGui::GetWindowDrawList( );
		const ImVec2 a = pos;
		const ImVec2 b( pos.x + width, pos.y + height );
		dl->AddRectFilled( a, b, c_field_bg );
		draw_sunken( dl, a, b );
		add_clipped_text( dl, ImVec2( a.x + 4.0f, std::floor( a.y + ( height - lh ) * 0.5f ) ), c_text, sort_labels[ std::clamp( selected, 0, sort_modes - 1 ) ], width - 26.0f );

		const ImVec2 aa( b.x - 20.0f, a.y + 2.0f );
		const ImVec2 ab( b.x - 2.0f, b.y - 2.0f );
		dl->AddRectFilled( aa, ab, c_face );
		draw_raised( dl, aa, ab );
		const float acx = std::floor( ( aa.x + ab.x ) * 0.5f );
		const float acy = std::floor( ( aa.y + ab.y ) * 0.5f );
		px( dl, acx - 3.0f, acy - 1.0f, 7.0f, 1.0f, c_text );
		px( dl, acx - 2.0f, acy, 5.0f, 1.0f, c_text );
		px( dl, acx - 1.0f, acy + 1.0f, 3.0f, 1.0f, c_text );
		px( dl, acx, acy + 2.0f, 1.0f, 1.0f, c_text );

		const float item_h = lh + 4.0f;
		const float list_h = static_cast< float >( sort_modes ) * item_h;
		bool changed = false;
		ImGui::SetNextWindowPos( ImVec2( a.x, b.y ) );
		ImGui::SetNextWindowSize( ImVec2( width, list_h + 2.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 1.0f, 1.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 0.0f, 0.0f ) );
		ImGui::PushStyleColor( ImGuiCol_PopupBg, c_field_bg.Value );
		if ( ImGui::BeginPopup( id ) )
		{
			ImGui::Dummy( ImVec2( width - 2.0f, list_h ) );
			ImDrawList* pdl = ImGui::GetWindowDrawList( );
			const ImVec2 pp = ImGui::GetWindowPos( );
			const ImVec2 popup_b( pp.x + width, pp.y + list_h + 2.0f );
			pdl->AddRect( pp, popup_b, c_black, 0.0f, 0, 1.0f );
			const ImVec2 list_a( pp.x + 1.0f, pp.y + 1.0f );
			const ImVec2 list_b( pp.x + width - 1.0f, pp.y + list_h + 1.0f );
			const ImVec2 mouse = ImGui::GetIO( ).MousePos;
			int hovered_index = -1;
			pdl->PushClipRect( list_a, list_b, true );
			for ( int i = 0; i < sort_modes; i++ )
			{
				const float ry = list_a.y + static_cast< float >( i ) * item_h;
				const ImVec2 row_a( list_a.x, ry );
				const ImVec2 row_b( list_b.x, ry + item_h );
				const bool hovered = mouse.x >= row_a.x && mouse.x <= row_b.x && mouse.y >= row_a.y && mouse.y <= row_b.y;
				if ( hovered )
					hovered_index = i;
				const bool is_selected = i == selected;
				const ImColor bg = hovered ? c_select : ( is_selected ? c_face : c_field_bg );
				const ImColor fg = hovered ? c_select_text : c_text;
				pdl->AddRectFilled( row_a, row_b, bg );
				if ( is_selected && !hovered )
					px( pdl, row_a.x + 2.0f, row_a.y + 2.0f, 2.0f, item_h - 4.0f, c_select );
				add_clipped_text( pdl, ImVec2( row_a.x + 8.0f, std::floor( row_a.y + ( item_h - lh ) * 0.5f ) ), fg, sort_labels[ i ], width - 12.0f );
			}
			pdl->PopClipRect( );

			if ( ImGui::IsWindowHovered( ) && hovered_index >= 0 && ImGui::IsMouseClicked( 0 ) )
			{
				selected = hovered_index;
				changed = true;
				ImGui::CloseCurrentPopup( );
			}
			ImGui::EndPopup( );
		}
		ImGui::PopStyleColor( );
		ImGui::PopStyleVar( 2 );
		return changed;
	}

	static bool season_combo( ImVec2 pos, float width, float height, const std::vector< xtream::season_t >& seasons, int& selected_season, float& scroll_y )
	{
		const char* id = "##series_season";
		const float lh = ImGui::GetTextLineHeight( );
		ImGui::SetCursorScreenPos( pos );
		ImGui::PushID( id );
		ImGui::SetNextItemAllowOverlap( );
		const bool clicked = ImGui::InvisibleButton( "##season", ImVec2( width, height ) );
		ImGui::PopID( );
		if ( clicked )
		{
			scroll_y = 0.0f;
			ImGui::OpenPopup( id );
		}

		ImDrawList* dl = ImGui::GetWindowDrawList( );
		const ImVec2 a = pos;
		const ImVec2 b( pos.x + width, pos.y + height );
		dl->AddRectFilled( a, b, c_field_bg );
		draw_sunken( dl, a, b );
		char preview[ 64 ]{ };
		if ( seasons.empty( ) )
			std::snprintf( preview, sizeof( preview ), "No seasons" );
		else
		{
			int selected_index = 0;
			for ( int i = 0; i < static_cast< int >( seasons.size( ) ); i++ )
			{
				if ( seasons[ i ].m_season == selected_season )
				{
					selected_index = i;
					break;
				}
			}
			std::snprintf( preview, sizeof( preview ), "Season %d (%d episodes)", seasons[ selected_index ].m_season, static_cast< int >( seasons[ selected_index ].m_episodes.size( ) ) );
		}
		add_clipped_text( dl, ImVec2( a.x + 4.0f, std::floor( a.y + ( height - lh ) * 0.5f ) ), c_text, preview, width - 26.0f );

		const ImVec2 aa( b.x - 20.0f, a.y + 2.0f );
		const ImVec2 ab( b.x - 2.0f, b.y - 2.0f );
		dl->AddRectFilled( aa, ab, c_face );
		draw_raised( dl, aa, ab );
		const float acx = std::floor( ( aa.x + ab.x ) * 0.5f );
		const float acy = std::floor( ( aa.y + ab.y ) * 0.5f );
		px( dl, acx - 3.0f, acy - 1.0f, 7.0f, 1.0f, c_text );
		px( dl, acx - 2.0f, acy, 5.0f, 1.0f, c_text );
		px( dl, acx - 1.0f, acy + 1.0f, 3.0f, 1.0f, c_text );
		px( dl, acx, acy + 2.0f, 1.0f, 1.0f, c_text );

		const float item_h = lh + 4.0f;
		const int item_count = static_cast< int >( seasons.size( ) );
		const float total_h = static_cast< float >( item_count ) * item_h;
		const float list_h = static_cast< float >( std::min( item_count, 12 ) ) * item_h;
		const float max_scroll = std::max( 0.0f, total_h - list_h );
		const bool need_scroll = max_scroll > 0.0f;
		bool changed = false;
		if ( item_count <= 0 )
			return false;

		ImGui::SetNextWindowPos( ImVec2( a.x, b.y ) );
		ImGui::SetNextWindowSize( ImVec2( width, list_h + 2.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 1.0f, 1.0f ) );
		ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 0.0f, 0.0f ) );
		ImGui::PushStyleColor( ImGuiCol_PopupBg, c_field_bg.Value );
		if ( ImGui::BeginPopup( id ) )
		{
			ImGui::Dummy( ImVec2( width - 2.0f, list_h ) );
			ImDrawList* pdl = ImGui::GetWindowDrawList( );
			const ImVec2 pp = ImGui::GetWindowPos( );
			const ImVec2 popup_b( pp.x + width, pp.y + list_h + 2.0f );
			pdl->AddRect( pp, popup_b, c_black, 0.0f, 0, 1.0f );
			const ImVec2 content_a( pp.x + 1.0f, pp.y + 1.0f );
			const ImVec2 content_b( pp.x + width - 1.0f, pp.y + list_h + 1.0f );
			const float list_w = ( content_b.x - content_a.x ) - ( need_scroll ? scrollbar_size : 0.0f );
			const ImVec2 list_a = content_a;
			const ImVec2 list_b( content_a.x + list_w, content_b.y );
			const ImVec2 mouse = ImGui::GetIO( ).MousePos;

			if ( ImGui::IsWindowHovered( ) && ImGui::IsMouseHoveringRect( content_a, content_b, false ) )
				scroll_y -= ImGui::GetIO( ).MouseWheel * item_h * 3.0f;
			scroll_y = std::clamp( scroll_y, 0.0f, max_scroll );

			if ( need_scroll )
			{
				float scroll_value = scroll_y;
				draw_scrollbar( pdl, true, ImVec2( content_b.x - scrollbar_size, content_a.y ), content_b, &scroll_value, max_scroll, list_h, total_h, item_h, "##series_season_scroll" );
				scroll_y = std::clamp( scroll_value, 0.0f, max_scroll );
			}

			const int first = std::max( 0, static_cast< int >( std::floor( scroll_y / item_h ) ) );
			const int last = std::min( item_count - 1, static_cast< int >( std::ceil( ( scroll_y + list_h ) / item_h ) ) );
			int hovered_index = -1;
			pdl->PushClipRect( list_a, list_b, true );
			for ( int i = first; i <= last; i++ )
			{
				char label[ 64 ]{ };
				std::snprintf( label, sizeof( label ), "Season %d (%d episodes)", seasons[ i ].m_season, static_cast< int >( seasons[ i ].m_episodes.size( ) ) );
				const float ry = list_a.y + static_cast< float >( i ) * item_h - scroll_y;
				const ImVec2 row_a( list_a.x, ry );
				const ImVec2 row_b( list_b.x, ry + item_h );
				const bool hovered = mouse.x >= row_a.x && mouse.x <= row_b.x && mouse.y >= row_a.y && mouse.y <= row_b.y && mouse.y >= list_a.y && mouse.y <= list_b.y;
				if ( hovered )
					hovered_index = i;
				const bool selected = seasons[ i ].m_season == selected_season;
				const ImColor bg = hovered ? c_select : ( selected ? c_face : c_field_bg );
				const ImColor fg = hovered ? c_select_text : c_text;
				pdl->AddRectFilled( row_a, row_b, bg );
				if ( selected && !hovered )
					px( pdl, row_a.x + 2.0f, row_a.y + 2.0f, 2.0f, item_h - 4.0f, c_select );
				add_clipped_text( pdl, ImVec2( row_a.x + 8.0f, std::floor( row_a.y + ( item_h - lh ) * 0.5f ) ), fg, label, list_w - 12.0f );
			}
			pdl->PopClipRect( );

			const bool list_hovered = ImGui::IsWindowHovered( ) && mouse.x >= list_a.x && mouse.x <= list_b.x && mouse.y >= list_a.y && mouse.y <= list_b.y;
			if ( list_hovered && hovered_index >= 0 && ImGui::IsMouseClicked( 0 ) )
			{
				selected_season = seasons[ hovered_index ].m_season;
				scroll_y = 0.0f;
				changed = true;
				ImGui::CloseCurrentPopup( );
			}
			ImGui::EndPopup( );
		}
		ImGui::PopStyleColor( );
		ImGui::PopStyleVar( 2 );
		return changed;
	}

	static void render_grid( series_state_t& st, const detail_entry_t* selected_detail, ImVec2 grid_a, ImVec2 grid_b, float lh, bool window_hovered, bool popup_open, bool mouse_over_player )
	{
		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImGuiIO& io = ImGui::GetIO( );
		dl->AddRectFilled( grid_a, grid_b, c_field_bg );
		draw_sunken( dl, grid_a, grid_b );

		const ImVec2 bar_a( grid_b.x - scrollbar_size, grid_a.y + 2.0f );
		const ImVec2 bar_b( grid_b.x - 2.0f, grid_b.y - 2.0f );
		const ImVec2 clip_a( grid_a.x + 2.0f + padding, grid_a.y + 2.0f + padding );
		const ImVec2 clip_b( bar_a.x - 4.0f, grid_b.y - 2.0f - padding );
		const float view_w = std::max( 1.0f, clip_b.x - clip_a.x );
		const float view_h = std::max( 1.0f, clip_b.y - clip_a.y );

		const int count = static_cast< int >( st.m_view.size( ) );
		int cols = std::max( 1, static_cast< int >( std::ceil( view_w / ( max_card_w + card_gap ) ) ) );
		const int max_cols = std::max( 1, static_cast< int >( std::floor( ( view_w + card_gap ) / ( min_card_w + card_gap ) ) ) );
		cols = std::min( cols, max_cols );
		const float card_w = ( view_w - card_gap * static_cast< float >( cols - 1 ) ) / static_cast< float >( cols );
		const float cards_w = static_cast< float >( cols ) * card_w + card_gap * static_cast< float >( cols - 1 );
		const float start_x = clip_a.x + std::floor( ( view_w - cards_w ) * 0.5f );
		const float poster_h = std::floor( card_w * 1.4f );
		const float title_y_offset = poster_h + 4.0f;
		const float meta_y_offset = title_y_offset + lh;
		const float card_content_h = meta_y_offset + lh + 2.0f;
		const float row_h = card_content_h + row_gap;
		const int rows = count > 0 ? ( count + cols - 1 ) / cols : 0;
		const float content_h = rows > 0 ? static_cast< float >( rows ) * row_h - row_gap : 0.0f;
		const float max_scroll = std::max( 0.0f, content_h - view_h );
		const ImVec2 mouse = io.MousePos;
		const bool nav_allowed = !popup_open && !io.WantTextInput;

		if ( window_hovered && !popup_open && !mouse_over_player && mouse.x >= grid_a.x && mouse.x <= grid_b.x && mouse.y >= grid_a.y && mouse.y <= grid_b.y )
			st.m_scroll_y -= io.MouseWheel * row_h * 2.0f;
		st.m_scroll_y = std::clamp( st.m_scroll_y, 0.0f, max_scroll );

		if ( rows > 0 && max_scroll > 0.0f )
		{
			float scroll_value = st.m_scroll_y;
			draw_scrollbar( dl, true, bar_a, bar_b, &scroll_value, max_scroll, view_h, content_h, row_h, "##series_vscroll" );
			st.m_scroll_y = std::clamp( scroll_value, 0.0f, max_scroll );
		}

		if ( nav_allowed && count > 0 )
		{
			int index = -1;
			for ( int i = 0; i < count; i++ )
			{
				if ( st.m_view[ i ]->m_series_id == st.m_selected_id )
				{
					index = i;
					break;
				}
			}

			const bool left = ImGui::IsKeyPressed( ImGuiKey_LeftArrow );
			const bool right = ImGui::IsKeyPressed( ImGuiKey_RightArrow );
			const bool up = ImGui::IsKeyPressed( ImGuiKey_UpArrow );
			const bool down = ImGui::IsKeyPressed( ImGuiKey_DownArrow );
			if ( left || right || up || down )
			{
				if ( index < 0 )
					index = 0;
				else if ( left && index % cols > 0 )
					index--;
				else if ( right && index % cols + 1 < cols && index + 1 < count )
					index++;
				else if ( up && index >= cols )
					index -= cols;
				else if ( down && index + cols < count )
					index += cols;

				st.m_selected_id = st.m_view[ index ]->m_series_id;
				st.m_scroll_to_selection = true;
			}

			if ( ( ImGui::IsKeyPressed( ImGuiKey_Enter ) || ImGui::IsKeyPressed( ImGuiKey_KeypadEnter ) ) && index >= 0 && index < count )
			{
				const xtream::series_t& series = *st.m_view[ index ];
				const xtream::series_info_t* info = selected_detail != nullptr && selected_detail->m_state == detail_state_ready ? &selected_detail->m_info : nullptr;
				const xtream::season_t* season = find_season( selected_detail, st.m_selected_season );
				const xtream::episode_t* episode = find_episode( season, st.m_selected_episode_id );
				if ( episode != nullptr )
					play_episode( series, info, *episode, true );
			}
		}

		if ( st.m_scroll_to_selection )
		{
			int index = -1;
			for ( int i = 0; i < count; i++ )
			{
				if ( st.m_view[ i ]->m_series_id == st.m_selected_id )
				{
					index = i;
					break;
				}
			}
			if ( index >= 0 )
			{
				const int row = index / cols;
				const float row_top = static_cast< float >( row ) * row_h;
				if ( row_top < st.m_scroll_y )
					st.m_scroll_y = row_top;
				else if ( row_top + card_content_h > st.m_scroll_y + view_h )
					st.m_scroll_y = row_top + card_content_h - view_h;
				st.m_scroll_y = std::clamp( st.m_scroll_y, 0.0f, max_scroll );
			}
			st.m_scroll_to_selection = false;
		}

		const bool grid_hovered = window_hovered && !popup_open && !mouse_over_player && mouse.x >= clip_a.x && mouse.x <= clip_b.x && mouse.y >= clip_a.y && mouse.y <= clip_b.y;
		int hovered_card = -1;
		ImVec2 hovered_star_center{ };
		bool hovered_star = false;
		if ( grid_hovered && count > 0 )
		{
			const float local_y = mouse.y - clip_a.y + st.m_scroll_y;
			const float local_x = mouse.x - start_x;
			const int row = static_cast< int >( std::floor( local_y / row_h ) );
			const int col = static_cast< int >( std::floor( local_x / ( card_w + card_gap ) ) );
			if ( row >= 0 && col >= 0 && col < cols )
			{
				const float card_x = static_cast< float >( col ) * ( card_w + card_gap );
				const float card_y = static_cast< float >( row ) * row_h;
				if ( local_x >= card_x && local_x <= card_x + card_w && local_y >= card_y && local_y <= card_y + card_content_h )
				{
					const int index = row * cols + col;
					if ( index >= 0 && index < count )
					{
						hovered_card = index;
						const ImVec2 card_a( start_x + card_x, clip_a.y + card_y - st.m_scroll_y );
						hovered_star_center = ImVec2( card_a.x + card_w - 15.0f, card_a.y + 15.0f );
						hovered_star = series_star_hovered( mouse, hovered_star_center );
					}
				}
			}
		}

		if ( hovered_card >= 0 )
		{
			const xtream::series_t* series = st.m_view[ hovered_card ];
			if ( hovered_star && ImGui::IsMouseClicked( 0 ) )
			{
				toggle_series_favorite( st, series->m_series_id );
			}
			else if ( ImGui::IsMouseDoubleClicked( 0 ) )
			{
				st.m_selected_id = series->m_series_id;
				st.m_selected_season = 0;
				st.m_selected_episode_id = 0;
			}
			else if ( ImGui::IsMouseClicked( 0 ) )
			{
				st.m_selected_id = series->m_series_id;
			}
		}

		const int first_row = std::max( 0, static_cast< int >( std::floor( st.m_scroll_y / row_h ) ) );
		const int last_row = std::min( rows - 1, static_cast< int >( std::ceil( ( st.m_scroll_y + view_h ) / row_h ) ) );
		dl->PushClipRect( clip_a, clip_b, true );
		for ( int row = first_row; row <= last_row; row++ )
		{
			for ( int col = 0; col < cols; col++ )
			{
				const int index = row * cols + col;
				if ( index >= count )
					break;

				const xtream::series_t& series = *st.m_view[ index ];
				const ImVec2 card_a( start_x + static_cast< float >( col ) * ( card_w + card_gap ), clip_a.y + static_cast< float >( row ) * row_h - st.m_scroll_y );
				const ImVec2 card_b( card_a.x + card_w, card_a.y + card_content_h );
				const bool selected = series.m_series_id == st.m_selected_id;
				const bool hovered = index == hovered_card;

				if ( selected )
					dl->AddRectFilled( card_a, card_b, c_face );

				draw_poster( dl, card_a, ImVec2( card_a.x + card_w, card_a.y + poster_h ), series.m_cover, series.m_name );
				add_clipped_text( dl, ImVec2( card_a.x + 2.0f, card_a.y + title_y_offset ), c_text, series.m_name.c_str( ), card_w - 4.0f );

				std::string meta{ };
				if ( st.m_continue_only )
				{
					const std::map< int, series_progress_t >* progress_entries = series_progress_store.entries( xtream_service.account( ) );
					if ( progress_entries != nullptr )
					{
						const auto progress_it = progress_entries->find( series.m_series_id );
						if ( progress_it != progress_entries->end( ) )
						{
							char episode_tag[ 32 ]{ };
							std::snprintf( episode_tag, sizeof( episode_tag ), "S%02dE%02d", progress_it->second.m_season, progress_it->second.m_episode_num );
							meta = episode_tag;
						}
					}
				}
				if ( meta.empty( ) && !series.m_rating.empty( ) && series.m_rating != "0" )
					meta = "Rating " + series.m_rating;
				if ( !meta.empty( ) )
					add_clipped_text( dl, ImVec2( card_a.x + 2.0f, card_a.y + meta_y_offset ), c_disabled, meta.c_str( ), card_w - 4.0f );

				if ( selected )
					dl->AddRect( ImVec2( card_a.x - 1.0f, card_a.y - 1.0f ), ImVec2( card_b.x + 1.0f, card_b.y + 1.0f ), c_select, 0.0f, 0, 2.0f );
				else if ( hovered )
					dl->AddRect( card_a, card_b, c_disabled, 0.0f, 0, 1.0f );

				const bool favorite = is_favorite( st, series.m_series_id );
				if ( favorite || hovered || selected )
				{
					const ImVec2 star_center( card_a.x + card_w - 15.0f, card_a.y + 15.0f );
					const bool star_hover = hovered && hovered_star;
					draw_star( dl, star_center, c_select, favorite || star_hover ? c_text : c_disabled, favorite );
				}
			}
		}
		dl->PopClipRect( );

		if ( count == 0 )
		{
			const char* message = "No series available";
			if ( !xtream_service.series( ).empty( ) )
			{
				if ( st.m_favorites_only && st.m_favorites.empty( ) )
					message = "No favorite series - click Favorite to add one";
				else if ( st.m_favorites_only && st.m_search[ 0 ] != '\0' )
					message = "No favorite series match your search";
				else if ( st.m_continue_only && st.m_search[ 0 ] != '\0' )
					message = "No series in progress match your search";
				else if ( st.m_continue_only )
					message = "No series in progress";
				else if ( st.m_search[ 0 ] != '\0' )
					message = "No series match your search";
				else if ( !st.m_category_id.empty( ) )
					message = "No series in this category";
				else if ( st.m_favorites_only )
					message = "No favorite series";
			}

			const ImVec2 message_size = ImGui::CalcTextSize( message );
			dl->AddText( ImVec2( std::floor( clip_a.x + ( view_w - message_size.x ) * 0.5f ), std::floor( clip_a.y + ( view_h - message_size.y ) * 0.5f ) ), c_disabled, message );
		}
	}

	static void render_details( series_state_t& st, const xtream::series_t* series, detail_entry_t* detail, ImVec2 panel_a, ImVec2 panel_b, float lh, bool popup_open )
	{
		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImGuiIO& io = ImGui::GetIO( );
		dl->AddRectFilled( panel_a, panel_b, c_face );
		draw_sunken( dl, panel_a, panel_b );

		const float content_w = panel_b.x - panel_a.x - padding * 2.0f;
		if ( series == nullptr )
		{
			const char* message = "Select a series to view details";
			const ImVec2 message_size = ImGui::CalcTextSize( message );
			dl->AddText( ImVec2( std::floor( panel_a.x + ( ( panel_b.x - panel_a.x ) - message_size.x ) * 0.5f ), std::floor( panel_a.y + ( ( panel_b.y - panel_a.y ) - message_size.y ) * 0.5f ) ), c_disabled, message );
			return;
		}

		const float poster_w = std::clamp( std::floor( content_w * 0.30f ), 64.0f, 96.0f );
		const float poster_h = std::floor( poster_w * 1.5f );
		const ImVec2 poster_a( panel_a.x + padding, panel_a.y + padding );
		const ImVec2 poster_b( poster_a.x + poster_w, poster_a.y + poster_h );
		draw_poster( dl, poster_a, poster_b, series->m_cover, series->m_name );

		const float right_x = poster_b.x + 10.0f;
		const float right_w = ( panel_b.x - padding ) - right_x;
		float y = poster_a.y;
		if ( right_w > 24.0f )
		{
			const std::vector< std::string > title_lines = wrap_lines( series->m_name, right_w, 2 );
			for ( const std::string& line : title_lines )
			{
				add_clipped_text( dl, ImVec2( right_x, y ), c_text, line.c_str( ), right_w );
				y += lh + 1.0f;
			}

			if ( !series->m_release_date.empty( ) )
			{
				const std::vector< std::string > date_lines = wrap_lines( series->m_release_date, right_w, 2 );
				for ( const std::string& line : date_lines )
				{
					add_clipped_text( dl, ImVec2( right_x, y ), c_disabled, line.c_str( ), right_w );
					y += lh + 1.0f;
				}
			}

			if ( !series->m_rating.empty( ) && series->m_rating != "0" )
			{
				const std::string rating_line = "Rating " + series->m_rating;
				add_clipped_text( dl, ImVec2( right_x, y ), c_disabled, rating_line.c_str( ), right_w );
				y += lh + 1.0f;
			}

			const std::string category = category_name( !st.m_category_id.empty( ) ? st.m_category_id : series->m_category_id );
			if ( !category.empty( ) )
			{
				const std::string category_line = "Category: " + category;
				add_clipped_text( dl, ImVec2( right_x, y ), c_disabled, category_line.c_str( ), right_w );
				y += lh + 1.0f;
			}
		}

		const float header_bottom = std::max( poster_b.y, y );
		const float divider_y = header_bottom + 8.0f;
		px( dl, panel_a.x + padding, divider_y, content_w, 1.0f, c_shadow );

		const float checkbox_h = std::max( 13.0f, lh ) + 4.0f;
		const float btn_h = 23.0f;
		const float btn_y = panel_b.y - padding - btn_h;
		const float favorite_y = btn_y - 8.0f - checkbox_h;
		const float content_bottom = favorite_y - 8.0f;
		y = divider_y + 8.0f;

		if ( !series->m_plot.empty( ) && y + lh + 2.0f < content_bottom )
		{
			dl->AddText( ImVec2( panel_a.x + padding, y ), c_text, "Plot" );
			y += lh + 2.0f;
			const int max_lines = std::min( 4, std::max( 0, static_cast< int >( std::floor( ( content_bottom - y ) / ( lh + 1.0f ) ) ) ) );
			const std::vector< std::string > plot_lines = wrap_lines( series->m_plot, content_w, max_lines );
			for ( const std::string& line : plot_lines )
			{
				if ( y + lh > content_bottom )
					break;
				add_clipped_text( dl, ImVec2( panel_a.x + padding, y ), c_text, line.c_str( ), content_w );
				y += lh + 1.0f;
			}
			y += 4.0f;
		}
		else if ( y + lh < content_bottom )
		{
			dl->AddText( ImVec2( panel_a.x + padding, y ), c_disabled, "No description available" );
			y += lh + 5.0f;
		}

		if ( y + lh < content_bottom && !series->m_genre.empty( ) )
		{
			const std::string genre_line = "Genre: " + series->m_genre;
			add_clipped_text( dl, ImVec2( panel_a.x + padding, y ), c_disabled, genre_line.c_str( ), content_w );
			y += lh + 1.0f;
		}
		if ( y + lh < content_bottom && !series->m_director.empty( ) )
		{
			const std::string director_line = "Director: " + series->m_director;
			add_clipped_text( dl, ImVec2( panel_a.x + padding, y ), c_disabled, director_line.c_str( ), content_w );
			y += lh + 1.0f;
		}
		if ( y + lh < content_bottom && !series->m_cast.empty( ) )
		{
			const std::string cast_line = "Cast: " + series->m_cast;
			add_clipped_text( dl, ImVec2( panel_a.x + padding, y ), c_disabled, cast_line.c_str( ), content_w );
			y += lh + 1.0f;
		}

		y += 2.0f;
		const int detail_state = detail != nullptr ? detail->m_state : 0;
		const bool episodes_ready = detail != nullptr && detail->m_state == detail_state_ready;
		if ( episodes_ready )
		{
			if ( season_combo( ImVec2( panel_a.x + padding, y ), content_w, btn_h, detail->m_info.m_seasons, st.m_selected_season, st.m_season_scroll_y ) )
			{
				st.m_selected_episode_id = 0;
				st.m_episode_scroll_y = 0.0f;
				select_default_episode( st, detail );
			}
			y += btn_h + 5.0f;
		}

		const ImVec2 list_a( panel_a.x + padding, y );
		const ImVec2 list_b( panel_b.x - padding, content_bottom );
		const float list_w = list_b.x - list_a.x;
		const float list_h = list_b.y - list_a.y;
		if ( list_h > 8.0f && list_w > 8.0f )
		{
			if ( detail_state == detail_state_failed )
			{
				dl->AddText( ImVec2( list_a.x, list_a.y ), c_disabled, "Episodes unavailable" );
				if ( detail != nullptr && !detail->m_error.empty( ) )
					add_clipped_text( dl, ImVec2( list_a.x, list_a.y + lh + 2.0f ), c_disabled, detail->m_error.c_str( ), list_w );
			}
			else if ( !episodes_ready )
			{
				dl->AddText( ImVec2( list_a.x, list_a.y ), c_disabled, "Loading episodes..." );
			}
			else
			{
				const xtream::season_t* season = find_season( detail, st.m_selected_season );
				if ( season == nullptr || season->m_episodes.empty( ) )
				{
					dl->AddText( ImVec2( list_a.x, list_a.y ), c_disabled, "No episodes available" );
				}
				else
				{
					dl->AddRectFilled( list_a, list_b, c_field_bg );
					draw_sunken( dl, list_a, list_b );
					const ImVec2 inner_a( list_a.x + 2.0f, list_a.y + 2.0f );
					const ImVec2 inner_b( list_b.x - 2.0f, list_b.y - 2.0f );
					const float episode_row_h = lh + 8.0f;
					const int episode_count = static_cast< int >( season->m_episodes.size( ) );
					const float total_h = static_cast< float >( episode_count ) * episode_row_h;
					const float inner_h = inner_b.y - inner_a.y;
					const float max_scroll = std::max( 0.0f, total_h - inner_h );
					const bool need_scroll = max_scroll > 0.0f;
					const float list_w_eff = ( inner_b.x - inner_a.x ) - ( need_scroll ? scrollbar_size : 0.0f );
					const ImVec2 clip_ep_a = inner_a;
					const ImVec2 clip_ep_b( inner_a.x + list_w_eff, inner_b.y );
					const ImVec2 mouse = io.MousePos;
					const bool list_hovered = !popup_open && mouse.x >= clip_ep_a.x && mouse.x <= clip_ep_b.x && mouse.y >= clip_ep_a.y && mouse.y <= clip_ep_b.y;

					if ( list_hovered )
						st.m_episode_scroll_y -= io.MouseWheel * episode_row_h * 3.0f;
					st.m_episode_scroll_y = std::clamp( st.m_episode_scroll_y, 0.0f, max_scroll );
					if ( need_scroll )
					{
						float scroll_value = st.m_episode_scroll_y;
						draw_scrollbar( dl, true, ImVec2( inner_b.x - scrollbar_size, inner_a.y ), inner_b, &scroll_value, max_scroll, inner_h, total_h, episode_row_h, "##series_episode_scroll" );
						st.m_episode_scroll_y = std::clamp( scroll_value, 0.0f, max_scroll );
					}

					const int first = std::max( 0, static_cast< int >( std::floor( st.m_episode_scroll_y / episode_row_h ) ) );
					const int last = std::min( episode_count - 1, static_cast< int >( std::ceil( ( st.m_episode_scroll_y + inner_h ) / episode_row_h ) ) );
					dl->PushClipRect( clip_ep_a, clip_ep_b, true );
					for ( int i = first; i <= last; i++ )
					{
						const xtream::episode_t& episode = season->m_episodes[ i ];
						const float row_y = clip_ep_a.y + static_cast< float >( i ) * episode_row_h - st.m_episode_scroll_y;
						const ImVec2 row_a( clip_ep_a.x, row_y );
						const ImVec2 row_b( clip_ep_b.x, row_y + episode_row_h );
						const bool hovered = list_hovered && mouse.x >= row_a.x && mouse.x <= row_b.x && mouse.y >= row_a.y && mouse.y <= row_b.y;
						const bool selected = episode.m_id == st.m_selected_episode_id;
						const ImColor bg = hovered ? c_select : ( selected ? c_face : c_field_bg );
						const ImColor fg = hovered ? c_select_text : c_text;
						dl->AddRectFilled( row_a, row_b, bg );
						if ( selected && !hovered )
							px( dl, row_a.x, row_a.y + 1.0f, 2.0f, episode_row_h - 2.0f, c_select );

						char prefix[ 16 ]{ };
						std::snprintf( prefix, sizeof( prefix ), "E%02d", episode.m_episode_num );
						const std::string label = episode.m_title.empty( ) ? std::string( prefix ) : std::string( prefix ) + "  " + episode.m_title;
						const float duration_w = episode.m_duration.empty( ) ? 0.0f : ImGui::CalcTextSize( episode.m_duration.c_str( ) ).x + 8.0f;
						add_clipped_text( dl, ImVec2( row_a.x + 6.0f, std::floor( row_a.y + ( episode_row_h - lh ) * 0.5f ) ), fg, label.c_str( ), ( row_b.x - row_a.x ) - 12.0f - duration_w );
						if ( !episode.m_duration.empty( ) )
						{
							const float dy = std::floor( row_a.y + ( episode_row_h - lh ) * 0.5f );
							dl->AddText( ImVec2( row_b.x - duration_w, dy ), fg, episode.m_duration.c_str( ) );
						}

						movie_progress_t progress{ };
						if ( has_resume_progress( episode.m_id, progress ) && progress.m_duration > 0.0 )
						{
							const float ratio = static_cast< float >( std::clamp( progress.m_position / progress.m_duration, 0.0, 1.0 ) );
							const float bar_w = ( row_b.x - row_a.x - 12.0f ) * ratio;
							if ( bar_w > 0.0f )
								px( dl, row_a.x + 6.0f, row_b.y - 3.0f, bar_w, 2.0f, c_select );
						}

						if ( list_hovered && hovered && ImGui::IsMouseClicked( 0 ) )
						{
							st.m_selected_episode_id = episode.m_id;
							if ( ImGui::IsMouseDoubleClicked( 0 ) )
								play_episode( *series, &detail->m_info, episode, true );
						}
					}
					dl->PopClipRect( );
				}
			}
		}

		const bool favorite = is_favorite( st, series->m_series_id );
		bool favorite_value = favorite;
		const char* favorite_label = "Favorite##series_detail_favorite";
		const float favorite_w = 13.0f + 6.0f + ImGui::CalcTextSize( "Favorite" ).x + 8.0f;
		ImGui::SetCursorScreenPos( ImVec2( panel_a.x + padding, favorite_y ) );
		if ( checkbox( favorite_label, &favorite_value, favorite_w ) )
			toggle_series_favorite( st, series->m_series_id );

		const xtream::season_t* selected_season = find_season( detail, st.m_selected_season );
		const xtream::episode_t* selected_episode = find_episode( selected_season, st.m_selected_episode_id );
		if ( selected_episode != nullptr )
		{
			const float play_w = 84.0f;
			float x = panel_a.x + padding;
			ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
			if ( button( "Play##series_play", ImVec2( play_w, btn_h ) ) )
				play_episode( *series, &detail->m_info, *selected_episode, false );
			x += play_w + gap;

			movie_progress_t progress{ };
			if ( has_resume_progress( selected_episode->m_id, progress ) )
			{
				char time_buf[ 32 ]{ };
				format_playback_time( progress.m_position, time_buf, sizeof( time_buf ) );
				const std::string visible = std::string( "Resume " ) + time_buf;
				const std::string label = visible + "##series_resume";
				const float resume_w = std::max( 90.0f, std::ceil( ImGui::CalcTextSize( visible.c_str( ) ).x ) + 14.0f );
				ImGui::SetCursorScreenPos( ImVec2( x, btn_y ) );
				if ( button( label.c_str( ), ImVec2( resume_w, btn_h ) ) )
					play_episode( *series, &detail->m_info, *selected_episode, true );
			}
		}
	}

	static void render_loading( ImDrawList* dl, ImVec2 area_min, ImVec2 area_max, float lh )
	{
		const bool loading = xtream_service.series_loading( );
		const std::string error = xtream_service.series_error( );
		const float center_x = ( area_min.x + area_max.x ) * 0.5f;
		const float center_y = ( area_min.y + area_max.y ) * 0.5f;

		if ( !loading && !error.empty( ) )
		{
			const char* title = "Could not load series";
			const ImVec2 title_size = ImGui::CalcTextSize( title );
			const ImColor error_color = settings.m_theme == e_theme::theme_dark ? ImColor( 255, 110, 110 ) : ImColor( 180, 0, 0 );
			dl->AddText( ImVec2( std::floor( center_x - title_size.x * 0.5f ), std::floor( center_y - lh * 1.5f ) ), c_text, title );
			add_clipped_text( dl, ImVec2( area_min.x + 24.0f, std::floor( center_y - lh * 0.3f ) ), error_color, error.c_str( ), area_max.x - area_min.x - 48.0f );

			const float btn_w = 84.0f;
			ImGui::SetCursorScreenPos( ImVec2( std::floor( center_x - btn_w * 0.5f ), std::floor( center_y + lh * 1.2f ) ) );
			if ( button( "Retry##series_retry", ImVec2( btn_w, 23.0f ) ) )
				xtream_service.request_series_catalog( );
			return;
		}

		const char* title = "Loading series...";
		const ImVec2 title_size = ImGui::CalcTextSize( title );
		dl->AddText( ImVec2( std::floor( center_x - title_size.x * 0.5f ), std::floor( center_y - lh * 1.4f ) ), c_text, title );

		const std::uint64_t downloaded = xtream_service.series_downloaded( );
		const std::uint64_t total = xtream_service.series_total( );
		const float bar_w = std::min( 280.0f, std::max( 120.0f, ( area_max.x - area_min.x ) - 80.0f ) );
		const ImVec2 bar_a( std::floor( center_x - bar_w * 0.5f ), std::floor( center_y + 2.0f ) );
		const ImVec2 bar_b( bar_a.x + bar_w, bar_a.y + 18.0f );
		dl->AddRectFilled( bar_a, bar_b, c_field_bg );
		draw_sunken( dl, bar_a, bar_b );

		const double downloaded_mb = static_cast< double >( downloaded ) / ( 1024.0 * 1024.0 );
		const double estimated_total_mb = downloaded_mb + 12.0;
		const float ratio = total > 0 ? std::clamp( static_cast< float >( downloaded ) / static_cast< float >( total ), 0.0f, 1.0f ) : static_cast< float >( estimated_total_mb > 0.0 ? downloaded_mb / estimated_total_mb : 0.0 );
		const float fill_w = std::floor( ( bar_w - 6.0f ) * ratio );
		if ( fill_w > 0.0f )
			px( dl, bar_a.x + 3.0f, bar_a.y + 4.0f, fill_w, 10.0f, c_select );

		if ( total > 0 )
		{
			char detail[ 64 ]{ };
			std::snprintf( detail, sizeof( detail ), "%d%% (%.1f / %.1f MB)", static_cast< int >( ratio * 100.0f ), downloaded_mb, static_cast< double >( total ) / ( 1024.0 * 1024.0 ) );
			const ImVec2 detail_size = ImGui::CalcTextSize( detail );
			dl->AddText( ImVec2( std::floor( center_x - detail_size.x * 0.5f ), std::floor( bar_b.y + 6.0f ) ), c_disabled, detail );
		}
		else if ( downloaded > 0 )
		{
			char detail[ 64 ]{ };
			std::snprintf( detail, sizeof( detail ), "%.1f MB", downloaded_mb );
			const ImVec2 detail_size = ImGui::CalcTextSize( detail );
			dl->AddText( ImVec2( std::floor( center_x - detail_size.x * 0.5f ), std::floor( bar_b.y + 6.0f ) ), c_disabled, detail );
		}
	}

	void render( ImVec2 size )
	{
		sync_session( );
		series_state_t& st = state( );
		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImGuiIO& io = ImGui::GetIO( );
		const float lh = ImGui::GetTextLineHeight( );
		const ImVec2 area_min = ImGui::GetCursorScreenPos( );
		const ImVec2 area_max( area_min.x + size.x, area_min.y + size.y );
		st.m_search_idle_seconds = std::min( detail_request_delay_seconds, st.m_search_idle_seconds + io.DeltaTime );

		if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
			return;

		if ( !xtream_service.series_loaded( ) )
		{
			if ( !xtream_service.series_loading( ) && !st.m_catalog_requested )
			{
				st.m_catalog_requested = true;
				xtream_service.request_series_catalog( );
			}
			render_loading( dl, area_min, area_max, lh );
			return;
		}

		const int catalog_size = static_cast< int >( xtream_service.series( ).size( ) );
		if ( st.m_catalog_id != catalog_size )
		{
			st.m_catalog_id = catalog_size;
			st.m_view_dirty = true;
		}

		const float y = area_min.y + 2.0f;
		const float item_h = 22.0f;
		const float favorites_w = 13.0f + 6.0f + ImGui::CalcTextSize( "Favorites only" ).x + 8.0f;
		const float continue_w = 13.0f + 6.0f + ImGui::CalcTextSize( "Continue watching" ).x + 8.0f;
		const float count_w = std::max( 108.0f, std::ceil( ImGui::CalcTextSize( "00000 of 00000 series" ).x ) + 2.0f );
		const float toolbar_avail = std::max( 200.0f, size.x - count_w - gap );
		const float fixed_w = favorites_w + continue_w + gap * 4.0f;
		const float controls_avail = std::max( 240.0f, toolbar_avail - fixed_w );
		const float search_w = std::clamp( std::floor( controls_avail * 0.40f ), 110.0f, 210.0f );
		const float category_w = std::clamp( std::floor( controls_avail * 0.32f ), 100.0f, 180.0f );
		const float sort_w = std::clamp( std::floor( controls_avail * 0.28f ), 90.0f, 150.0f );

		const float search_x = area_min.x;
		const float category_x = search_x + search_w + gap;
		const float sort_x = category_x + category_w + gap;
		const float continue_x = sort_x + sort_w + gap;
		const float favorites_x = continue_x + continue_w + gap;

		ImGui::SetCursorScreenPos( ImVec2( search_x, y ) );
		ImGui::SetNextItemWidth( search_w );
		ImGui::PushStyleColor( ImGuiCol_FrameBg, c_field_bg.Value );
		ImGui::PushStyleColor( ImGuiCol_FrameBgHovered, c_field_bg.Value );
		ImGui::PushStyleColor( ImGuiCol_FrameBgActive, c_field_bg.Value );
		ImGui::PushStyleColor( ImGuiCol_Text, c_text.Value );
		const bool search_changed = ImGui::InputTextWithHint( "##series_search", "Search series...", st.m_search, sizeof( st.m_search ) );
		ImGui::PopStyleColor( 4 );
		draw_sunken( dl, ImGui::GetItemRectMin( ), ImGui::GetItemRectMax( ) );
		if ( search_changed )
		{
			st.m_view_dirty = true;
			st.m_scroll_y = 0.0f;
			st.m_search_idle_seconds = 0.0f;
			st.m_detail_wait_seconds = 0.0f;
			detail_epoch.fetch_add( 1 );
			for ( auto it = st.m_details.begin( ); it != st.m_details.end( ); )
			{
				if ( it->second.m_state == detail_state_loading )
					it = st.m_details.erase( it );
				else
					++it;
			}
		}

		if ( category_combo( "##series_category", ImVec2( category_x, y ), category_w, item_h, xtream_service.series_categories( ), st.m_category_id, st.m_category_scroll_y ) )
		{
			st.m_view_dirty = true;
			st.m_scroll_y = 0.0f;
		}

		if ( sort_combo( ImVec2( sort_x, y ), sort_w, item_h, st.m_sort ) )
		{
			st.m_view_dirty = true;
			st.m_scroll_y = 0.0f;
		}

		bool continue_only = st.m_continue_only;
		ImGui::SetCursorScreenPos( ImVec2( continue_x, y ) );
		if ( checkbox( "Continue watching##series_continue", &continue_only, continue_w ) )
		{
			st.m_continue_only = continue_only;
			st.m_view_dirty = true;
			st.m_scroll_y = 0.0f;
		}

		bool favorites_only = st.m_favorites_only;
		ImGui::SetCursorScreenPos( ImVec2( favorites_x, y ) );
		if ( checkbox( "Favorites only##series_favorites", &favorites_only, favorites_w ) )
		{
			st.m_favorites_only = favorites_only;
			st.m_view_dirty = true;
			st.m_scroll_y = 0.0f;
		}

		const std::uint64_t progress_version = series_progress_store.version( );
		if ( st.m_continue_only && st.m_progress_version != progress_version )
			st.m_view_dirty = true;
		st.m_progress_version = progress_version;

		const bool view_rebuilt = st.m_view_dirty;
		if ( st.m_view_dirty )
		{
			rebuild_view( st );
			if ( st.m_scroll_y > 0.0f && st.m_selected_id <= 0 )
				st.m_scroll_y = 0.0f;
		}

		if ( view_rebuilt || search_changed || std::fabs( st.m_scroll_y - st.m_last_poster_scroll_y ) > 0.5f )
		{
			cancel_pending_posters( );
			st.m_last_poster_scroll_y = st.m_scroll_y;
		}

		char count_buf[ 64 ]{ };
		if ( static_cast< int >( st.m_view.size( ) ) != catalog_size )
			std::snprintf( count_buf, sizeof( count_buf ), "%d of %d series", static_cast< int >( st.m_view.size( ) ), catalog_size );
		else if ( catalog_size == 1 )
			std::snprintf( count_buf, sizeof( count_buf ), "1 series" );
		else
			std::snprintf( count_buf, sizeof( count_buf ), "%d series", catalog_size );
		const float count_size = ImGui::CalcTextSize( count_buf ).x;
		add_clipped_text( dl, ImVec2( std::floor( area_max.x - count_size ), std::floor( y + ( item_h - lh ) * 0.5f ) ), c_disabled, count_buf, count_w );

		const float content_y = area_min.y + toolbar_h + 8.0f;
		const bool show_details = settings.m_show_details && size.x >= 560.0f;
		const float details_w = show_details ? std::clamp( std::floor( size.x * 0.32f ), 220.0f, 300.0f ) : 0.0f;
		const float grid_w = show_details ? ( size.x - details_w - gap ) : size.x;

		const ImVec2 grid_a( area_min.x, content_y );
		const ImVec2 grid_b( area_min.x + grid_w, area_max.y );
		const ImVec2 details_a( grid_b.x + gap, content_y );
		const ImVec2 details_b( area_max.x, area_max.y );

		const bool popup_open = ImGui::IsPopupOpen( nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel );
		const bool window_hovered = ImGui::IsWindowHovered( );

		const xtream::series_t* selected = nullptr;
		for ( const xtream::series_t* series : st.m_view )
		{
			if ( series->m_series_id == st.m_selected_id )
			{
				selected = series;
				break;
			}
		}

		if ( show_details && selected != nullptr )
		{
			if ( st.m_detail_wait_id != selected->m_series_id )
			{
				st.m_detail_wait_id = selected->m_series_id;
				st.m_detail_wait_seconds = 0.0f;
				st.m_selected_season = 0;
				st.m_selected_episode_id = 0;
				const series_progress_t progress = series_progress_store.get( xtream_service.account( ), selected->m_series_id );
				if ( progress.m_episode_id > 0 )
				{
					st.m_selected_season = progress.m_season;
					st.m_selected_episode_id = progress.m_episode_id;
				}
				st.m_season_scroll_y = 0.0f;
				st.m_episode_scroll_y = 0.0f;
				detail_epoch.fetch_add( 1 );
				for ( auto it = st.m_details.begin( ); it != st.m_details.end( ); )
				{
					if ( it->second.m_state == detail_state_loading )
						it = st.m_details.erase( it );
					else
						++it;
				}
				ensure_detail_entry( st, selected->m_series_id );
			}

			detail_entry_t* detail = find_detail( st, selected->m_series_id );
			if ( detail == nullptr )
			{
				ensure_detail_entry( st, selected->m_series_id );
				detail = find_detail( st, selected->m_series_id );
			}
			if ( detail != nullptr && detail->m_state == detail_state_loading && !detail->m_requested )
			{
				st.m_detail_wait_seconds += io.DeltaTime;
				if ( st.m_detail_wait_seconds >= detail_request_delay_seconds && st.m_search_idle_seconds >= detail_request_delay_seconds )
					request_detail( st, selected->m_series_id );
			}
			if ( detail != nullptr && detail->m_state == detail_state_ready )
				select_default_episode( st, detail );
		}

		detail_entry_t* selected_detail = selected != nullptr ? find_detail( st, selected->m_series_id ) : nullptr;
		ImVec2 player_min{ };
		ImVec2 player_max{ };
		const bool player_open = player::overlay_rect( grid_a, grid_b, player_min, player_max );
		const bool mouse_over_player = player_open && io.MousePos.x >= player_min.x && io.MousePos.x <= player_max.x && io.MousePos.y >= player_min.y && io.MousePos.y <= player_max.y;
		render_grid( st, selected_detail, grid_a, grid_b, lh, window_hovered, popup_open, mouse_over_player );

		if ( show_details )
			render_details( st, selected, selected_detail, details_a, details_b, lh, popup_open );

		player::render_overlay( grid_a, grid_b );
	}

	void reset( )
	{
		series_state_t& st = state( );
		st = series_state_t{ };
		detail_generation( )++;
		detail_epoch.fetch_add( 1 );
		clear_posters( );
	}

	void mark_view_dirty( )
	{
		state( ).m_view_dirty = true;
	}

	int selected_series_id( )
	{
		return state( ).m_selected_id;
	}

	std::string selected_url( )
	{
		const series_state_t& st = state( );
		if ( st.m_selected_id <= 0 )
			return std::string( );

		const xtream::series_t* series = nullptr;
		for ( const xtream::series_t& item : xtream_service.series( ) )
		{
			if ( item.m_series_id == st.m_selected_id )
			{
				series = &item;
				break;
			}
		}
		if ( series == nullptr )
			return std::string( );

		const auto it = st.m_details.find( st.m_selected_id );
		if ( it == st.m_details.end( ) || it->second.m_state != detail_state_ready )
			return std::string( );
		const xtream::season_t* season = find_season( &it->second, st.m_selected_season );
		const xtream::episode_t* episode = find_episode( season, st.m_selected_episode_id );
		if ( episode == nullptr )
			return std::string( );

		const xtream::c_client client( xtream_service.account( ) );
		const std::string extension = episode->m_container_extension.empty( ) ? std::string( "mp4" ) : episode->m_container_extension;
		return client.series_url( episode->m_id, extension );
	}
}
