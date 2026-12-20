#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "guide.hpp"

#include "menu.hpp"
#include "player.hpp"
#include "win95/win95.hpp"
#include "../core/channel_prefs_store/channel_prefs_store.hpp"
#include "../core/epg_cache/epg_cache.hpp"
#include "../core/favorites_store/favorites_store.hpp"
#include "../core/icon_cache/icon_cache.hpp"
#include "../core/live_state_store/live_state_store.hpp"
#include "../core/xtream_service/xtream_service.hpp"
#include "../worker/worker.hpp"
#include "../utils/dependencies/imgui/imgui_internal.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace jaketv::menu::guide
{
	using namespace win95;

	namespace
	{
		const float toolbar_h = 26.0f;
		const float ruler_h = 24.0f;
		const float row_h = 42.0f;
		const float channel_col_w = 230.0f;
		const float scrollbar_size = 16.0f;
		const float details_h = 68.0f;
		const float gap = 4.0f;
		const float zoom_steps[] = { 1.0f, 1.5f, 2.0f, 3.0f };
		std::atomic< int > epg_epoch{ 0 };

		struct epg_channel_t
		{
			int m_state = 0;
			std::vector< xtream::epg_program_t > m_programs{ };
		};

		struct program_result_t
		{
			const xtream::live_stream_t* m_stream = nullptr;
			int m_program = -1;
			std::int64_t m_start = 0;
			std::int64_t m_stop = 0;
		};

		struct guide_state_t
		{
			bool m_view_initialized = false;
			bool m_view_dirty = true;
			float m_scroll_y = 0.0f;
			double m_view_start = 0.0;
			int m_zoom = 2;
			int m_selected_channel = -1;
			int m_selected_program = -1;
			int m_session = -1;
			std::int64_t m_epg_min = 0;
			std::int64_t m_epg_max = 0;
			int m_epg_generation = 0;
			int m_epg_pending = 0;
			float m_epg_scroll_idle = 0.0f;
			float m_last_scroll_y = 0.0f;
			double m_last_scroll_view_start = 0.0;
			bool m_focus_search = false;
			bool m_scroll_to_selection = false;
			bool m_favorites_only = false;
			std::string m_category_id{ };
			float m_category_scroll_y = 0.0f;
			bool m_search_programs = false;
			bool m_program_search_requested = false;
			bool m_program_search_dirty = true;
			bool m_program_results_truncated = false;
			float m_program_scroll_y = 0.0f;
			char m_search[ 128 ]{ };
			std::unordered_set< int > m_favorites{ };
			std::unordered_set< int > m_hidden{ };
			std::unordered_set< int > m_pinned{ };
			std::vector< int > m_pinned_order{ };
			std::unordered_map< int, std::string > m_channel_groups{ };
			std::vector< xtream::category_t > m_filter_categories{ };
			std::int64_t m_epg_offset_seconds = 0;
			std::vector< const xtream::live_stream_t* > m_view{ };
			std::vector< program_result_t > m_program_results{ };
			std::unordered_map< int, epg_channel_t > m_epg{ };
		};

		guide_state_t& state( )
		{
			static guide_state_t st;
			return st;
		}

		char lower_ascii( char c )
		{
			return c >= 'A' && c <= 'Z' ? static_cast< char >( c - 'A' + 'a' ) : c;
		}

		bool is_favorite( const guide_state_t& st, int stream_id )
		{
			return st.m_favorites.find( stream_id ) != st.m_favorites.end( );
		}

		std::string normalize_channel_name( const std::string& text )
		{
			std::string result{ };
			result.reserve( text.size( ) );
			bool pending_space = false;
			for ( const char c : text )
			{
				if ( c == ' ' || c == '\t' || c == '\r' || c == '\n' )
				{
					pending_space = !result.empty( );
					continue;
				}

				if ( pending_space )
				{
					result.push_back( ' ' );
					pending_space = false;
				}

				result.push_back( lower_ascii( c ) );
			}

			return result;
		}

		std::string lowercase_text( const std::string& text )
		{
			std::string result = text;
			for ( char& c : result )
				c = lower_ascii( c );
			return result;
		}

		bool category_filter_matches( const guide_state_t& st, const xtream::live_stream_t& stream )
		{
			if ( st.m_category_id.empty( ) )
				return true;

			if ( st.m_category_id.rfind( "group:", 0 ) == 0 )
			{
				const std::string group = st.m_category_id.substr( 6 );
				const auto it = st.m_channel_groups.find( stream.m_stream_id );
				return it != st.m_channel_groups.end( ) && it->second == group;
			}

			return stream.m_category_id == st.m_category_id;
		}

		void collect_candidate_streams( const guide_state_t& st, const std::vector< xtream::live_stream_t >& all_streams, std::vector< const xtream::live_stream_t* >& out )
		{
			out.clear( );
			std::unordered_set< std::string > seen_names{ };

			for ( const xtream::live_stream_t& stream : all_streams )
			{
				if ( st.m_hidden.find( stream.m_stream_id ) != st.m_hidden.end( ) )
					continue;

				if ( settings.m_hide_duplicates && !stream.m_name.empty( ) )
				{
					const std::string key = normalize_channel_name( stream.m_name );
					if ( !key.empty( ) && !seen_names.insert( key ).second )
						continue;
				}

				if ( st.m_favorites_only && !is_favorite( st, stream.m_stream_id ) )
					continue;
				if ( !category_filter_matches( st, stream ) )
					continue;

				out.push_back( &stream );
			}
		}

		void rebuild_filter_categories( guide_state_t& st )
		{
			st.m_filter_categories = xtream_service.live_categories( );

			std::vector< std::string > groups{ };
			groups.reserve( st.m_channel_groups.size( ) );
			for ( const auto& [ stream_id, group ] : st.m_channel_groups )
			{
				if ( !group.empty( ) && std::find( groups.begin( ), groups.end( ), group ) == groups.end( ) )
					groups.push_back( group );
			}
			std::sort( groups.begin( ), groups.end( ) );
			for ( const std::string& group : groups )
			{
				xtream::category_t category{ };
				category.m_id = "group:" + group;
				category.m_name = "Group: " + group;
				st.m_filter_categories.push_back( category );
			}
		}

		void sort_view( guide_state_t& st )
		{
			if ( st.m_view.size( ) < 2 && st.m_pinned_order.empty( ) )
				return;

			std::unordered_map< int, int > pinned_rank{ };
			for ( int i = 0; i < static_cast< int >( st.m_pinned_order.size( ) ); i++ )
				pinned_rank[ st.m_pinned_order[ i ] ] = i;

			std::unordered_map< std::string, std::string > category_names{ };
			if ( settings.m_channel_sort == 4 )
			{
				for ( const xtream::category_t& category : xtream_service.live_categories( ) )
					category_names[ category.m_id ] = category.m_name;
			}

			const auto compare_text = [ ]( const std::string& a, const std::string& b )
			{
				const std::size_t count = std::min( a.size( ), b.size( ) );
				for ( std::size_t i = 0; i < count; i++ )
				{
					const char ca = lower_ascii( a[ i ] );
					const char cb = lower_ascii( b[ i ] );
					if ( ca != cb )
						return ca < cb;
				}
				return a.size( ) < b.size( );
			};

			std::stable_sort( st.m_view.begin( ), st.m_view.end( ), [ & ]( const xtream::live_stream_t* a, const xtream::live_stream_t* b )
			{
				const auto pin_a = pinned_rank.find( a->m_stream_id );
				const auto pin_b = pinned_rank.find( b->m_stream_id );
				const bool a_pinned = pin_a != pinned_rank.end( );
				const bool b_pinned = pin_b != pinned_rank.end( );
				if ( a_pinned != b_pinned )
					return a_pinned;
				if ( a_pinned )
					return pin_a->second < pin_b->second;

				if ( settings.m_channel_sort == 1 || settings.m_channel_sort == 2 )
				{
					if ( compare_text( a->m_name, b->m_name ) )
						return settings.m_channel_sort == 1;
					if ( compare_text( b->m_name, a->m_name ) )
						return settings.m_channel_sort == 2;
					return false;
				}

				if ( settings.m_channel_sort == 3 )
				{
					const int num_a = a->m_num > 0 ? a->m_num : 2147483647;
					const int num_b = b->m_num > 0 ? b->m_num : 2147483647;
					if ( num_a != num_b )
						return num_a < num_b;
					return a->m_stream_id < b->m_stream_id;
				}

				if ( settings.m_channel_sort == 4 )
				{
					const auto name_a = category_names.find( a->m_category_id );
					const auto name_b = category_names.find( b->m_category_id );
					const std::string& cat_a = name_a != category_names.end( ) ? name_a->second : a->m_category_id;
					const std::string& cat_b = name_b != category_names.end( ) ? name_b->second : b->m_category_id;
					if ( compare_text( cat_a, cat_b ) )
						return true;
					if ( compare_text( cat_b, cat_a ) )
						return false;
					return compare_text( a->m_name, b->m_name );
				}

				return false;
			} );
		}

		bool contains_query( const std::string& text, const std::string& query )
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

		void rebuild_view( guide_state_t& st, const std::vector< xtream::live_stream_t >& all_streams )
		{
			std::vector< const xtream::live_stream_t* > candidates{ };
			collect_candidate_streams( st, all_streams, candidates );

			std::string query( st.m_search );
			for ( char& c : query )
				c = lower_ascii( c );

			st.m_view.clear( );
			for ( const xtream::live_stream_t* stream : candidates )
			{
				if ( !query.empty( ) && !contains_query( stream->m_name, query ) && !contains_query( std::to_string( stream->m_num ), query ) )
					continue;

				st.m_view.push_back( stream );
			}

			sort_view( st );
			st.m_view_dirty = false;
		}

		bool toggle_favorite( guide_state_t& st, const std::vector< xtream::live_stream_t >& all_streams, int stream_id )
		{
			if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
				return false;

			const bool favorite = favorites_store.toggle( xtream_service.account( ), stream_id );
			if ( favorite )
				st.m_favorites.insert( stream_id );
			else
				st.m_favorites.erase( stream_id );

			if ( st.m_favorites_only && !favorite )
			{
				rebuild_view( st, all_streams );
				st.m_selected_channel = -1;
				st.m_selected_program = -1;
				st.m_scroll_y = 0.0f;
			}

			return favorite;
		}

		void save_filters( const guide_state_t& st )
		{
			if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
				return;

			live_state_store.set_filters( xtream_service.account( ), st.m_category_id, st.m_favorites_only, st.m_search_programs, st.m_search );
		}

		ImVec2 favorite_star_center( ImVec2 channel_b, float ry )
		{
			return ImVec2( channel_b.x - 14.0f, ry + row_h * 0.5f );
		}

		bool favorite_star_hovered( ImVec2 mouse, ImVec2 center )
		{
			return mouse.x >= center.x - 11.0f && mouse.x <= center.x + 11.0f && mouse.y >= center.y - 11.0f && mouse.y <= center.y + 11.0f;
		}

		epg_channel_t* find_epg( guide_state_t& st, int stream_id )
		{
			const auto it = st.m_epg.find( stream_id );
			if ( it == st.m_epg.end( ) )
				return nullptr;

			return &it->second;
		}

		const std::vector< xtream::epg_program_t >& programs_for( guide_state_t& st, int stream_id )
		{
			static const std::vector< xtream::epg_program_t > empty{ };
			epg_channel_t* channel = find_epg( st, stream_id );
			if ( channel == nullptr )
				return empty;

			return channel->m_programs;
		}

		void rebuild_program_results( guide_state_t& st, const std::vector< xtream::live_stream_t >& all_streams, double now_sec )
		{
			st.m_program_search_dirty = false;
			st.m_program_results.clear( );
			st.m_program_results_truncated = false;
			if ( st.m_search[ 0 ] == '\0' )
				return;

			std::string query( st.m_search );
			for ( char& c : query )
				c = lower_ascii( c );

			std::vector< const xtream::live_stream_t* > candidates{ };
			collect_candidate_streams( st, all_streams, candidates );

			for ( const xtream::live_stream_t* stream : candidates )
			{
				const auto it = st.m_epg.find( stream->m_stream_id );
				if ( it == st.m_epg.end( ) || it->second.m_state != 2 )
					continue;

				const std::vector< xtream::epg_program_t >& programs = it->second.m_programs;
				for ( int pi = 0; pi < static_cast< int >( programs.size( ) ); pi++ )
				{
					const xtream::epg_program_t& program = programs[ pi ];
					if ( !contains_query( program.m_title, query ) && !contains_query( program.m_description, query ) )
						continue;

					program_result_t result{ };
					result.m_stream = stream;
					result.m_program = pi;
					result.m_start = program.m_start;
					result.m_stop = program.m_stop;
					st.m_program_results.push_back( result );
				}
			}

			const auto rank = [ now_sec ]( const program_result_t& result )
			{
				if ( result.m_start <= now_sec && now_sec < result.m_stop )
					return 0;
				return result.m_start > now_sec ? 1 : 2;
			};

			std::sort( st.m_program_results.begin( ), st.m_program_results.end( ), [ &rank ]( const program_result_t& a, const program_result_t& b )
			{
				const int ra = rank( a );
				const int rb = rank( b );
				if ( ra != rb )
					return ra < rb;
				if ( ra == 2 )
				{
					if ( a.m_stop != b.m_stop )
						return a.m_stop > b.m_stop;
				}
				else if ( a.m_start != b.m_start )
				{
					return a.m_start < b.m_start;
				}

				if ( a.m_stream->m_stream_id != b.m_stream->m_stream_id )
					return a.m_stream->m_stream_id < b.m_stream->m_stream_id;
				return a.m_program < b.m_program;
			} );

			const std::size_t limit = 500;
			if ( st.m_program_results.size( ) > limit )
			{
				st.m_program_results.resize( limit );
				st.m_program_results_truncated = true;
			}
		}

		void jump_to_program( guide_state_t& st, const std::vector< xtream::live_stream_t >& all_streams, const program_result_t& result, double now_sec )
		{
			if ( result.m_stream == nullptr )
				return;

			const int stream_id = result.m_stream->m_stream_id;
			st.m_search[ 0 ] = '\0';
			st.m_search_programs = false;
			st.m_program_search_requested = false;
			st.m_program_search_dirty = true;
			st.m_program_results.clear( );
			st.m_program_scroll_y = 0.0f;

			if ( st.m_favorites_only && !is_favorite( st, stream_id ) )
				st.m_favorites_only = false;
			rebuild_view( st, all_streams );
			save_filters( st );

			int row = -1;
			for ( int i = 0; i < static_cast< int >( st.m_view.size( ) ); i++ )
			{
				if ( st.m_view[ i ]->m_stream_id == stream_id )
				{
					row = i;
					break;
				}
			}
			if ( row < 0 )
				return;

			st.m_selected_channel = row;
			st.m_selected_program = result.m_program;
			st.m_scroll_to_selection = true;

			if ( result.m_start <= now_sec && now_sec < result.m_stop )
				player::open( *result.m_stream );
		}

		void add_epg_range( guide_state_t& st, const std::vector< xtream::epg_program_t >& programs )
		{
			for ( const xtream::epg_program_t& program : programs )
			{
				if ( st.m_epg_min == 0 || program.m_start < st.m_epg_min )
					st.m_epg_min = program.m_start;
				if ( program.m_stop > st.m_epg_max )
					st.m_epg_max = program.m_stop;
			}
		}

		void apply_epg_offset( std::vector< xtream::epg_program_t >& programs, std::int64_t offset_seconds )
		{
			if ( offset_seconds == 0 )
				return;

			for ( xtream::epg_program_t& program : programs )
			{
				program.m_start += offset_seconds;
				program.m_stop += offset_seconds;
			}
		}

		void on_epg_loaded( int session, int generation, int stream_id, bool ok, const std::vector< xtream::epg_program_t >& programs )
		{
			guide_state_t& st = state( );
			if ( session != st.m_session || generation != st.m_epg_generation )
				return;

			if ( st.m_epg_pending > 0 )
				st.m_epg_pending--;

			const auto it = st.m_epg.find( stream_id );
			if ( it != st.m_epg.end( ) )
			{
				epg_channel_t& entry = it->second;
				entry.m_state = ok ? 2 : 3;
				entry.m_programs = programs;
				st.m_program_search_dirty = true;

				if ( ok )
				{
					epg_cache.store( xtream_service.account( ), stream_id, programs );
					apply_epg_offset( entry.m_programs, st.m_epg_offset_seconds );
					add_epg_range( st, entry.m_programs );
				}
			}

			if ( st.m_epg_pending == 0 )
				epg_cache.flush( );
		}

		void request_epg( const xtream::live_stream_t& stream )
		{
			guide_state_t& st = state( );
			const auto it = st.m_epg.find( stream.m_stream_id );
			if ( it != st.m_epg.end( ) && it->second.m_state != 0 )
				return;

			epg_channel_t& entry = st.m_epg[ stream.m_stream_id ];
			entry.m_state = 1;

			const xtream::account_t account = xtream_service.account( );
			std::vector< xtream::epg_program_t > cached{ };
			if ( epg_cache.lookup( account, stream.m_stream_id, cached ) )
			{
				entry.m_state = 2;
				apply_epg_offset( cached, st.m_epg_offset_seconds );
				entry.m_programs = std::move( cached );
				st.m_program_search_dirty = true;
				add_epg_range( st, entry.m_programs );
				return;
			}

			st.m_epg_pending++;
			const int session = st.m_session;
			const int generation = st.m_epg_generation;
			const int stream_id = stream.m_stream_id;

			c_worker& queue = settings.m_epg_multithreaded ? epg_worker : worker;
			const int epoch = epg_epoch.load( );
			queue.submit( [ account, session, generation, stream_id, epoch ]
			{
				if ( epg_epoch.load( ) != epoch )
					return;

				xtream::c_client client( account );
				std::vector< xtream::epg_program_t > programs{ };
				std::string error{ };
				const bool ok = client.get_simple_data_table( stream_id, programs, error );

				worker.post( [ session, generation, stream_id, ok, programs ]
				{
					on_epg_loaded( session, generation, stream_id, ok, programs );
				} );
			} );
		}

		void format_time( std::int64_t seconds, char* buffer, std::size_t size )
		{
			const std::time_t t = static_cast< std::time_t >( seconds );
			std::tm tm{ };
			localtime_s( &tm, &t );

			if ( settings.m_clock_24h )
			{
				std::snprintf( buffer, size, "%02d:%02d", tm.tm_hour, tm.tm_min );
				return;
			}

			int hour = tm.tm_hour % 12;
			if ( hour == 0 )
				hour = 12;

			std::snprintf( buffer, size, "%d:%02d %s", hour, tm.tm_min, tm.tm_hour >= 12 ? "PM" : "AM" );
		}

		void format_time_range( std::int64_t start, std::int64_t stop, char* buffer, std::size_t size )
		{
			char start_buf[ 32 ]{ };
			char stop_buf[ 32 ]{ };
			format_time( start, start_buf, sizeof( start_buf ) );
			format_time( stop, stop_buf, sizeof( stop_buf ) );
			std::snprintf( buffer, size, "%s - %s", start_buf, stop_buf );
		}

		void format_date( std::int64_t seconds, char* buffer, std::size_t size )
		{
			static const char* weekdays[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
			static const char* months[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
			const std::time_t t = static_cast< std::time_t >( seconds );
			std::tm tm{ };
			localtime_s( &tm, &t );
			std::snprintf( buffer, size, "%s, %s %d", weekdays[ tm.tm_wday ], months[ tm.tm_mon ], tm.tm_mday );
		}

		void format_ruler_label( std::int64_t seconds, char* buffer, std::size_t size )
		{
			static const char* short_weekdays[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
			const std::time_t t = static_cast< std::time_t >( seconds );
			std::tm tm{ };
			localtime_s( &tm, &t );
			if ( tm.tm_hour == 0 && tm.tm_min == 0 )
				std::snprintf( buffer, size, "%s %d", short_weekdays[ tm.tm_wday ], tm.tm_mday );
			else
				format_time( seconds, buffer, size );
		}

		ImColor mix_color( ImColor a, ImColor b, float t )
		{
			return ImColor(
				a.Value.x + ( b.Value.x - a.Value.x ) * t,
				a.Value.y + ( b.Value.y - a.Value.y ) * t,
				a.Value.z + ( b.Value.z - a.Value.z ) * t,
				1.0f );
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

		int find_program_at( const std::vector< xtream::epg_program_t >& programs, double t )
		{
			int lo = 0;
			int hi = static_cast< int >( programs.size( ) ) - 1;

			while ( lo <= hi )
			{
				const int mid = ( lo + hi ) / 2;
				if ( t < static_cast< double >( programs[ mid ].m_start ) )
					hi = mid - 1;
				else if ( t >= static_cast< double >( programs[ mid ].m_stop ) )
					lo = mid + 1;
				else
					return mid;
			}

			return -1;
		}

		int find_program_near( const std::vector< xtream::epg_program_t >& programs, double t )
		{
			const int at = find_program_at( programs, t );
			if ( at >= 0 )
				return at;

			for ( int i = 0; i < static_cast< int >( programs.size( ) ); i++ )
			{
				if ( static_cast< double >( programs[ i ].m_start ) >= t )
					return i;
			}

			return programs.empty( ) ? -1 : static_cast< int >( programs.size( ) ) - 1;
		}

		ImVec2 center_of( ImVec2 a, ImVec2 b )
		{
			return ImVec2( ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f );
		}

		void draw_scroll_arrow( ImDrawList* dl, ImVec2 center, int direction, ImColor col )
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

		void draw_scrollbar( ImDrawList* dl, bool vertical, ImVec2 a, ImVec2 b, float* value, float max_value, float view_size, float content_size, float step_size, const char* id )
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

		void render_program_results( guide_state_t& st, const std::vector< xtream::live_stream_t >& all_streams, ImDrawList* dl, ImVec2 panel_a, ImVec2 panel_b, double now_sec, float lh )
		{
			dl->AddRectFilled( panel_a, panel_b, c_field_bg );
			draw_sunken( dl, panel_a, panel_b );

			const ImVec2 view_a( panel_a.x + 1.0f, panel_a.y + 1.0f );
			const ImVec2 view_b( panel_b.x - scrollbar_size - 1.0f, panel_b.y - 1.0f );
			const float view_w = view_b.x - view_a.x;
			const float view_h = view_b.y - view_a.y;
			const float content_h = static_cast< float >( st.m_program_results.size( ) ) * row_h;
			const float max_scroll = std::max( 0.0f, content_h - view_h );
			const bool window_hovered = ImGui::IsWindowHovered( );
			const ImVec2 mouse = ImGui::GetIO( ).MousePos;

			ImVec2 player_min{ };
			ImVec2 player_max{ };
			const bool player_open = player::overlay_rect( panel_a, panel_b, player_min, player_max );
			const bool mouse_over_player = player_open && mouse.x >= player_min.x && mouse.x <= player_max.x && mouse.y >= player_min.y && mouse.y <= player_max.y;

			if ( window_hovered && !mouse_over_player && ImGui::IsMouseHoveringRect( view_a, view_b, false ) )
				st.m_program_scroll_y -= ImGui::GetIO( ).MouseWheel * row_h * 3.0f;
			st.m_program_scroll_y = std::clamp( st.m_program_scroll_y, 0.0f, max_scroll );

			float scroll_value = st.m_program_scroll_y;
			draw_scrollbar( dl, true, ImVec2( panel_b.x - scrollbar_size, panel_a.y + 1.0f ), ImVec2( panel_b.x - 1.0f, panel_b.y - 1.0f ), &scroll_value, max_scroll, view_h, content_h, row_h, "##program_vscroll" );
			st.m_program_scroll_y = std::clamp( scroll_value, 0.0f, max_scroll );

			dl->PushClipRect( view_a, view_b, true );
			if ( st.m_program_results.empty( ) )
			{
				bool epg_pending = false;
				for ( const xtream::live_stream_t& stream : all_streams )
				{
					const auto it = st.m_epg.find( stream.m_stream_id );
					if ( it == st.m_epg.end( ) || it->second.m_state < 2 )
					{
						epg_pending = true;
						break;
					}
				}

				const char* message = epg_pending ? "Searching guide..." : "No programs match your search";
				const ImVec2 message_size = ImGui::CalcTextSize( message );
				dl->AddText( ImVec2( std::floor( view_a.x + ( view_w - message_size.x ) * 0.5f ), std::floor( view_a.y + ( view_h - message_size.y ) * 0.5f ) ), c_disabled, message );
			}
			else
			{
				const int first = std::max( 0, static_cast< int >( std::floor( st.m_program_scroll_y / row_h ) ) );
				const int last = std::min( static_cast< int >( st.m_program_results.size( ) ) - 1, static_cast< int >( std::ceil( ( st.m_program_scroll_y + view_h ) / row_h ) ) );
				for ( int row = first; row <= last; row++ )
				{
					const program_result_t& result = st.m_program_results[ row ];
					const std::vector< xtream::epg_program_t >& programs = programs_for( st, result.m_stream->m_stream_id );
					if ( result.m_program < 0 || result.m_program >= static_cast< int >( programs.size( ) ) )
						continue;

					const xtream::epg_program_t& program = programs[ result.m_program ];
					const float ry = view_a.y + static_cast< float >( row ) * row_h - st.m_program_scroll_y;
					const ImVec2 row_a( view_a.x, ry );
					const ImVec2 row_b( view_b.x, ry + row_h );
					if ( row > 0 )
						px( dl, view_a.x + 4.0f, std::floor( ry ), view_w - 8.0f, 1.0f, mix_color( c_field_bg, c_text, 0.18f ) );

					const bool hovered = window_hovered && !mouse_over_player && ImGui::IsMouseHoveringRect( row_a, row_b, false );
					if ( hovered )
					{
						dl->AddRectFilled( row_a, row_b, c_face );
						px( dl, row_a.x + 2.0f, ry + 2.0f, 3.0f, row_h - 4.0f, c_select );
					}

					const bool live = program.m_start <= now_sec && now_sec < program.m_stop;
					const char* live_text = "LIVE";
					const float live_w = live ? ImGui::CalcTextSize( live_text ).x + 10.0f : 0.0f;
					const float text_x = view_a.x + 9.0f;
					const float text_w = ( view_b.x - 7.0f - ( live ? live_w + 6.0f : 0.0f ) ) - text_x;
					add_clipped_text( dl, ImVec2( text_x, ry + 3.0f ), c_text, program.m_title.c_str( ), text_w );

					char range_buf[ 64 ]{ };
					format_time_range( program.m_start, program.m_stop, range_buf, sizeof( range_buf ) );
					char meta_buf[ 256 ]{ };
					std::snprintf( meta_buf, sizeof( meta_buf ), "%s  -  %s", result.m_stream->m_name.c_str( ), range_buf );
					add_clipped_text( dl, ImVec2( text_x, ry + 3.0f + lh + 1.0f ), c_disabled, meta_buf, text_w );

					if ( live )
					{
						const ImVec2 badge_a( view_b.x - live_w - 6.0f, ry + 4.0f );
						const ImVec2 badge_b( view_b.x - 6.0f, ry + 4.0f + lh + 2.0f );
						dl->AddRectFilled( badge_a, badge_b, c_select );
						dl->AddText( ImVec2( std::floor( badge_a.x + 5.0f ), std::floor( badge_a.y + 1.0f ) ), c_select_text, live_text );
					}
				}
			}
			dl->PopClipRect( );

			const bool left_click = window_hovered && !mouse_over_player && ImGui::IsMouseClicked( 0 );
			bool jumped = false;
			program_result_t clicked_result{ };
			if ( left_click && !st.m_program_results.empty( ) && ImGui::IsMouseHoveringRect( view_a, view_b, false ) )
			{
				const int row = static_cast< int >( std::floor( ( mouse.y - view_a.y + st.m_program_scroll_y ) / row_h ) );
				if ( row >= 0 && row < static_cast< int >( st.m_program_results.size( ) ) )
				{
					clicked_result = st.m_program_results[ row ];
					jumped = true;
				}
			}
			if ( jumped )
				jump_to_program( st, all_streams, clicked_result, now_sec );

			player::render_overlay( panel_a, panel_b );
		}

		bool category_combo( const char* id, ImVec2 pos, float width, float height, const std::vector< xtream::category_t >& categories, std::string& selected_id, float& scroll_y )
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
					draw_scrollbar( pdl, true, ImVec2( content_b.x - scrollbar_size, content_a.y ), content_b, &scroll_value, max_scroll, list_h, total_h, item_h, "##category_scroll" );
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

		void ensure_selection_visible( guide_state_t& st, const std::vector< const xtream::live_stream_t* >& streams, float view_h, double view_span )
		{
			if ( st.m_selected_channel < 0 || st.m_selected_channel >= static_cast< int >( streams.size( ) ) )
				return;

			const float max_scroll = std::max( 0.0f, static_cast< float >( streams.size( ) ) * row_h - view_h );
			const float row_top = static_cast< float >( st.m_selected_channel ) * row_h;
			if ( row_top < st.m_scroll_y )
				st.m_scroll_y = row_top;
			else if ( row_top + row_h > st.m_scroll_y + view_h )
				st.m_scroll_y = row_top + row_h - view_h;
			st.m_scroll_y = std::clamp( st.m_scroll_y, 0.0f, max_scroll );

			if ( st.m_selected_program < 0 )
				return;

			const std::vector< xtream::epg_program_t >& programs = programs_for( st, streams[ st.m_selected_channel ]->m_stream_id );
			if ( st.m_selected_program >= static_cast< int >( programs.size( ) ) )
				return;

			const xtream::epg_program_t& p = programs[ st.m_selected_program ];
			const double p_start = static_cast< double >( p.m_start );
			const double p_stop = static_cast< double >( p.m_stop );
			if ( p_start < st.m_view_start )
				st.m_view_start = p_start;
			else if ( p_stop > st.m_view_start + view_span )
				st.m_view_start = p_stop - view_span;
		}
	}

	void sync_session( )
	{
		guide_state_t& st = state( );
		const int session = xtream_service.session( );
		if ( st.m_session == session )
			return;

		epg_cache.flush( );
		st.m_session = session;
		st.m_epg.clear( );
		st.m_epg_generation++;
		st.m_epg_pending = 0;
		clear_icons( );
		player::reset( );
		st.m_selected_channel = -1;
		st.m_selected_program = -1;
		st.m_view_initialized = false;
		st.m_view_dirty = true;
		st.m_scroll_y = 0.0f;
		st.m_epg_min = 0;
		st.m_epg_max = 0;
		st.m_epg_offset_seconds = static_cast< std::int64_t >( settings.m_epg_time_offset_minutes ) * 60;
		st.m_focus_search = false;
		st.m_scroll_to_selection = false;
		st.m_favorites_only = false;
		st.m_category_id.clear( );
		st.m_category_scroll_y = 0.0f;
		st.m_search_programs = false;
		st.m_program_search_requested = false;
		st.m_program_search_dirty = true;
		st.m_program_results_truncated = false;
		st.m_program_scroll_y = 0.0f;
		st.m_search[ 0 ] = '\0';
		st.m_favorites.clear( );
		st.m_hidden.clear( );
		st.m_pinned.clear( );
		st.m_pinned_order.clear( );
		st.m_channel_groups.clear( );
		st.m_filter_categories.clear( );
		st.m_view.clear( );
		st.m_program_results.clear( );

		if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
		{
			const xtream::account_t account = xtream_service.account( );
			const auto& ids = favorites_store.favorites( account );
			st.m_favorites.insert( ids.begin( ), ids.end( ) );

			const channel_profile_prefs_t& prefs = channel_prefs_store.prefs( account );
			st.m_hidden.insert( prefs.m_hidden.begin( ), prefs.m_hidden.end( ) );
			st.m_pinned_order = prefs.m_pinned;
			for ( const int stream_id : st.m_pinned_order )
				st.m_pinned.insert( stream_id );
			for ( const auto& [ stream_id, group ] : prefs.m_groups )
				st.m_channel_groups[ stream_id ] = group;
			rebuild_filter_categories( st );

			const live_profile_state_t saved = live_state_store.get( account );
			bool category_cleared = false;
			if ( !saved.m_category_id.empty( ) )
			{
				bool category_valid = false;
				for ( const xtream::category_t& category : st.m_filter_categories )
				{
					if ( category.m_id == saved.m_category_id )
					{
						category_valid = true;
						break;
					}
				}
				if ( category_valid )
					st.m_category_id = saved.m_category_id;
				else
					category_cleared = true;
			}
			st.m_favorites_only = saved.m_favorites_only;
			st.m_search_programs = saved.m_search_programs;
			std::snprintf( st.m_search, sizeof( st.m_search ), "%s", saved.m_search.c_str( ) );

			rebuild_view( st, xtream_service.live_streams( ) );
			if ( category_cleared )
				save_filters( st );

			const xtream::live_stream_t* last_stream = nullptr;
			if ( saved.m_last_channel > 0 )
			{
				for ( const xtream::live_stream_t& stream : xtream_service.live_streams( ) )
				{
					if ( stream.m_stream_id == saved.m_last_channel )
					{
						last_stream = &stream;
						break;
					}
				}
			}

			if ( last_stream != nullptr )
			{
				for ( int i = 0; i < static_cast< int >( st.m_view.size( ) ); i++ )
				{
					if ( st.m_view[ i ]->m_stream_id == last_stream->m_stream_id )
					{
						st.m_selected_channel = i;
						st.m_scroll_to_selection = true;
						break;
					}
				}
				if ( saved.m_player_open )
					player::open( *last_stream );
			}
		}
	}

	void mark_view_dirty( )
	{
		guide_state_t& st = state( );
		st.m_view_dirty = true;
		st.m_program_search_dirty = true;
	}

	void refresh_organization( )
	{
		guide_state_t& st = state( );
		if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
		{
			const xtream::account_t account = xtream_service.account( );
			const channel_profile_prefs_t& prefs = channel_prefs_store.prefs( account );
			st.m_hidden.clear( );
			st.m_hidden.insert( prefs.m_hidden.begin( ), prefs.m_hidden.end( ) );
			st.m_pinned.clear( );
			st.m_pinned_order = prefs.m_pinned;
			for ( const int stream_id : st.m_pinned_order )
				st.m_pinned.insert( stream_id );
			st.m_channel_groups.clear( );
			for ( const auto& [ stream_id, group ] : prefs.m_groups )
				st.m_channel_groups[ stream_id ] = group;
			rebuild_filter_categories( st );

			if ( !st.m_category_id.empty( ) )
			{
				bool category_valid = false;
				for ( const xtream::category_t& category : st.m_filter_categories )
				{
					if ( category.m_id == st.m_category_id )
					{
						category_valid = true;
						break;
					}
				}
				if ( !category_valid )
				{
					st.m_category_id.clear( );
					save_filters( st );
				}
			}
		}

		st.m_view_dirty = true;
		st.m_program_search_dirty = true;
	}

	void sync_epg_offset( std::int64_t offset_seconds )
	{
		guide_state_t& st = state( );
		if ( st.m_epg_offset_seconds == offset_seconds )
			return;

		const std::int64_t delta = offset_seconds - st.m_epg_offset_seconds;
		st.m_epg_offset_seconds = offset_seconds;
		if ( delta == 0 )
			return;

		st.m_epg_min = 0;
		st.m_epg_max = 0;
		for ( auto& pair : st.m_epg )
		{
			epg_channel_t& entry = pair.second;
			for ( xtream::epg_program_t& program : entry.m_programs )
			{
				program.m_start += delta;
				program.m_stop += delta;
			}
			if ( entry.m_state == 2 )
				add_epg_range( st, entry.m_programs );
		}
		st.m_program_search_dirty = true;
	}

	void render( ImVec2 size )
	{
		sync_session( );
		guide_state_t& st = state( );

		const std::vector< xtream::live_stream_t >& all_streams = xtream_service.live_streams( );
		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImGuiIO& io = ImGui::GetIO( );
		const float lh = ImGui::GetTextLineHeight( );
		const double now_sec = static_cast< double >( std::time( nullptr ) );

		const ImVec2 area_min = ImGui::GetCursorScreenPos( );
		const ImVec2 area_max( area_min.x + size.x, area_min.y + size.y );

		const bool show_details = settings.m_show_details;
		const float details_panel_h = show_details ? details_h : 0.0f;
		const float search_y = area_min.y + toolbar_h + 2.0f;
		const float search_h = 22.0f;
		const float grid_top = search_y + search_h + gap;
		const float grid_bottom = area_max.y - details_panel_h - ( show_details ? gap : 0.0f );

		const ImVec2 details_a( area_min.x, area_max.y - details_panel_h );
		const ImVec2 details_b( area_max.x, area_max.y );

		const ImVec2 corner_a( area_min.x, grid_top );
		const ImVec2 corner_b( area_min.x + channel_col_w, grid_top + ruler_h );
		const ImVec2 ruler_a( area_min.x + channel_col_w, grid_top );
		const ImVec2 ruler_b( area_max.x - scrollbar_size, grid_top + ruler_h );
		const ImVec2 channel_a( area_min.x, grid_top + ruler_h );
		const ImVec2 channel_b( area_min.x + channel_col_w, grid_bottom - scrollbar_size );
		const ImVec2 grid_a( area_min.x + channel_col_w, grid_top + ruler_h );
		const ImVec2 grid_b( area_max.x - scrollbar_size, grid_bottom - scrollbar_size );
		const ImVec2 vbar_a( area_max.x - scrollbar_size, grid_top + ruler_h );
		const ImVec2 vbar_b( area_max.x, grid_bottom - scrollbar_size );
		const ImVec2 hbar_a( area_min.x + channel_col_w, grid_bottom - scrollbar_size );
		const ImVec2 hbar_b( area_max.x - scrollbar_size, grid_bottom );

		const float grid_view_w = grid_b.x - grid_a.x;
		const float grid_view_h = grid_b.y - grid_a.y;
		const float channel_view_h = channel_b.y - channel_a.y;

		double range_start = now_sec - 6.0 * 3600.0;
		double range_end = now_sec + 18.0 * 3600.0;
		if ( st.m_epg_min > 0 )
		{
			range_start = std::min( range_start, static_cast< double >( st.m_epg_min ) );
			range_end = std::max( range_end, static_cast< double >( st.m_epg_max ) );
		}

		float px_per_min = zoom_steps[ st.m_zoom ];
		double view_span = static_cast< double >( grid_view_w ) / px_per_min * 60.0;

		if ( !st.m_view_initialized )
		{
			st.m_view_start = now_sec - view_span * 0.5;
			st.m_view_initialized = true;
		}

		const float now_w = 46.0f;
		const float zoom_w = 24.0f;
		const float btn_h = 22.0f;
		const float btn_gap = 4.0f;
		const float btn_y = area_min.y + ( toolbar_h - btn_h ) * 0.5f;
		const float plus_x = area_max.x - zoom_w;
		const float minus_x = plus_x - btn_gap - zoom_w;
		const float now_btn_x = minus_x - btn_gap - now_w;
		const float category_w = 180.0f;
		const float category_x = now_btn_x - 10.0f - category_w;

		ImGui::SetCursorScreenPos( ImVec2( now_btn_x, btn_y ) );
		const bool now_clicked = win95::button( "Now", ImVec2( now_w, btn_h ) );

		ImGui::SetCursorScreenPos( ImVec2( minus_x, btn_y ) );
		const bool zoom_out_clicked = win95::button( "-", ImVec2( zoom_w, btn_h ) );

		ImGui::SetCursorScreenPos( ImVec2( plus_x, btn_y ) );
		const bool zoom_in_clicked = win95::button( "+", ImVec2( zoom_w, btn_h ) );

		const bool category_changed = category_combo( "##category_filter", ImVec2( category_x, btn_y ), category_w, btn_h, st.m_filter_categories, st.m_category_id, st.m_category_scroll_y );

		char date_buf[ 64 ]{ };
		format_date( static_cast< std::int64_t >( now_sec ), date_buf, sizeof( date_buf ) );
		char title_buf[ 128 ]{ };
		std::snprintf( title_buf, sizeof( title_buf ), "TV Guide - %s", date_buf );
		add_clipped_text( dl, ImVec2( area_min.x + 2.0f, std::floor( area_min.y + ( toolbar_h - lh ) * 0.5f ) ), c_text, title_buf, category_x - ( area_min.x + 2.0f ) - 8.0f );

		const float search_x = area_min.x + 2.0f;
		const float search_w = 260.0f;
		ImGui::SetCursorScreenPos( ImVec2( search_x, search_y + 1.0f ) );
		ImGui::SetNextItemWidth( search_w );
		if ( st.m_focus_search )
		{
			ImGui::SetKeyboardFocusHere( );
			st.m_focus_search = false;
		}
		ImGui::PushStyleColor( ImGuiCol_FrameBg, c_field_bg.Value );
		ImGui::PushStyleColor( ImGuiCol_FrameBgHovered, c_field_bg.Value );
		ImGui::PushStyleColor( ImGuiCol_FrameBgActive, c_field_bg.Value );
		ImGui::PushStyleColor( ImGuiCol_Text, c_text.Value );
		bool search_changed = ImGui::InputTextWithHint( "##channel_search", st.m_search_programs ? "Search programs..." : "Search channels...", st.m_search, sizeof( st.m_search ) );
		ImGui::PopStyleColor( 4 );
		draw_sunken( dl, ImGui::GetItemRectMin( ), ImGui::GetItemRectMax( ) );

		const float clear_x = search_x + search_w + 6.0f;
		ImGui::SetCursorScreenPos( ImVec2( clear_x, search_y + 0.5f ) );
		if ( win95::button( "Clear", ImVec2( 48.0f, 21.0f ) ) )
		{
			st.m_search[ 0 ] = '\0';
			search_changed = true;
		}

		const char* favorites_label = "Favorites only";
		const float favorites_w = 13.0f + 6.0f + ImGui::CalcTextSize( favorites_label ).x + 6.0f;
		const float favorites_x = clear_x + 48.0f + 10.0f;
		ImGui::SetCursorScreenPos( ImVec2( favorites_x, search_y + 0.5f ) );
		const bool favorites_changed = win95::checkbox( favorites_label, &st.m_favorites_only, favorites_w );

		const char* programs_label = "Programs";
		const float programs_w = 13.0f + 6.0f + ImGui::CalcTextSize( programs_label ).x + 6.0f;
		const float programs_x = favorites_x + favorites_w + 8.0f;
		ImGui::SetCursorScreenPos( ImVec2( programs_x, search_y + 0.5f ) );
		const bool programs_changed = win95::checkbox( programs_label, &st.m_search_programs, programs_w );

		if ( search_changed || favorites_changed || programs_changed || category_changed )
		{
			st.m_program_search_dirty = true;
			st.m_program_scroll_y = 0.0f;
			save_filters( st );
		}

		if ( search_changed || favorites_changed || category_changed || st.m_view_dirty )
		{
			const int previous_stream_id = st.m_selected_channel >= 0 && st.m_selected_channel < static_cast< int >( st.m_view.size( ) )
				? st.m_view[ st.m_selected_channel ]->m_stream_id
				: 0;
			const int previous_program = st.m_selected_program;
			const bool organization_only = st.m_view_dirty && !search_changed && !favorites_changed && !category_changed;

			rebuild_view( st, all_streams );
			st.m_selected_channel = -1;
			st.m_selected_program = -1;

			if ( organization_only && previous_stream_id > 0 )
			{
				for ( int i = 0; i < static_cast< int >( st.m_view.size( ) ); i++ )
				{
					if ( st.m_view[ i ]->m_stream_id == previous_stream_id )
					{
						st.m_selected_channel = i;
						st.m_selected_program = previous_program;
						break;
					}
				}
			}

			if ( !organization_only || st.m_selected_channel < 0 )
				st.m_scroll_y = 0.0f;
		}

		const std::vector< const xtream::live_stream_t* >& data = st.m_view;
		const bool programs_search = st.m_search_programs && st.m_search[ 0 ] != '\0';
		if ( programs_search )
		{
			if ( !st.m_program_search_requested )
			{
				for ( const xtream::live_stream_t& stream : all_streams )
					request_epg( stream );
				st.m_program_search_requested = true;
				st.m_program_search_dirty = true;
			}
			if ( st.m_program_search_dirty )
				rebuild_program_results( st, all_streams, now_sec );
		}

		const float count_x = programs_x + programs_w + 10.0f;
		if ( programs_search )
		{
			char count_buf[ 64 ]{ };
			if ( st.m_program_results_truncated )
				std::snprintf( count_buf, sizeof( count_buf ), "500+ programs" );
			else if ( st.m_program_results.size( ) == 1 )
				std::snprintf( count_buf, sizeof( count_buf ), "1 program" );
			else
				std::snprintf( count_buf, sizeof( count_buf ), "%d programs", static_cast< int >( st.m_program_results.size( ) ) );
			add_clipped_text( dl, ImVec2( count_x, std::floor( search_y + ( search_h - lh ) * 0.5f ) ), c_disabled, count_buf, area_max.x - count_x - 4.0f );
		}
		else if ( st.m_search[ 0 ] != '\0' || st.m_favorites_only || !st.m_category_id.empty( ) )
		{
			char count_buf[ 64 ]{ };
			std::snprintf( count_buf, sizeof( count_buf ), "%d of %d channels", static_cast< int >( data.size( ) ), static_cast< int >( all_streams.size( ) ) );
			add_clipped_text( dl, ImVec2( count_x, std::floor( search_y + ( search_h - lh ) * 0.5f ) ), c_disabled, count_buf, area_max.x - count_x - 4.0f );
		}

		if ( programs_search )
		{
			const ImVec2 panel_a( area_min.x, grid_top );
			const ImVec2 panel_b( area_max.x, area_max.y );
			render_program_results( st, all_streams, dl, panel_a, panel_b, now_sec, lh );
			return;
		}

		const bool popup_open = ImGui::IsPopupOpen( nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel );
		const bool nav_allowed = !popup_open && !io.WantTextInput;

		int zoom_delta = 0;
		if ( zoom_in_clicked )
			zoom_delta = 1;
		else if ( zoom_out_clicked )
			zoom_delta = -1;

		bool go_now = now_clicked;
		if ( nav_allowed )
		{
			if ( zoom_delta == 0 )
			{
				if ( ImGui::IsKeyPressed( ImGuiKey_Equal ) || ImGui::IsKeyPressed( ImGuiKey_KeypadAdd ) )
					zoom_delta = 1;
				else if ( ImGui::IsKeyPressed( ImGuiKey_Minus ) || ImGui::IsKeyPressed( ImGuiKey_KeypadSubtract ) )
					zoom_delta = -1;
			}
			if ( ImGui::IsKeyPressed( ImGuiKey_Home ) )
				go_now = true;
		}

		if ( zoom_delta != 0 )
		{
			const int new_zoom = std::clamp( st.m_zoom + zoom_delta, 0, static_cast< int >( IM_ARRAYSIZE( zoom_steps ) ) - 1 );
			if ( new_zoom != st.m_zoom )
			{
				const double center_time = st.m_view_start + view_span * 0.5;
				st.m_zoom = new_zoom;
				px_per_min = zoom_steps[ st.m_zoom ];
				view_span = static_cast< double >( grid_view_w ) / px_per_min * 60.0;
				st.m_view_start = center_time - view_span * 0.5;
			}
		}

		if ( go_now )
			st.m_view_start = now_sec - view_span * 0.5;

		const double max_view_offset = std::max( 0.0, ( range_end - range_start ) - view_span );
		st.m_view_start = range_start + std::clamp( st.m_view_start - range_start, 0.0, max_view_offset );

		const float channel_content_h = static_cast< float >( data.size( ) ) * row_h;
		const float max_scroll_y = std::max( 0.0f, channel_content_h - channel_view_h );
		st.m_scroll_y = std::clamp( st.m_scroll_y, 0.0f, max_scroll_y );

		if ( st.m_selected_channel >= static_cast< int >( data.size( ) ) )
		{
			st.m_selected_channel = -1;
			st.m_selected_program = -1;
		}
		else if ( st.m_selected_channel >= 0 )
		{
			const std::vector< xtream::epg_program_t >& programs = programs_for( st, data[ st.m_selected_channel ]->m_stream_id );
			if ( st.m_selected_program >= static_cast< int >( programs.size( ) ) )
				st.m_selected_program = -1;
		}

		if ( st.m_scroll_to_selection )
		{
			ensure_selection_visible( st, data, channel_view_h, view_span );
			st.m_scroll_to_selection = false;
		}

		const bool window_hovered = ImGui::IsWindowHovered( );
		const ImVec2 mouse = io.MousePos;
		ImVec2 player_min{ };
		ImVec2 player_max{ };
		const bool player_open = player::overlay_rect( grid_a, grid_b, player_min, player_max );
		const bool mouse_over_player = player_open && mouse.x >= player_min.x && mouse.x <= player_max.x && mouse.y >= player_min.y && mouse.y <= player_max.y;

		if ( window_hovered && !mouse_over_player && ImGui::IsMouseHoveringRect( ImVec2( area_min.x, grid_top ), ImVec2( area_max.x, grid_bottom ), false ) )
		{
			if ( io.KeyShift )
				st.m_view_start -= static_cast< double >( io.MouseWheel ) * view_span * 0.15;
			else
				st.m_scroll_y -= io.MouseWheel * row_h * 2.0f;

			if ( io.MouseWheelH != 0.0f )
				st.m_view_start -= static_cast< double >( io.MouseWheelH ) * view_span * 0.15;
		}

		bool selection_moved = false;
		if ( nav_allowed && !data.empty( ) )
		{
			const bool left = ImGui::IsKeyPressed( ImGuiKey_LeftArrow );
			const bool right = ImGui::IsKeyPressed( ImGuiKey_RightArrow );
			const bool up = ImGui::IsKeyPressed( ImGuiKey_UpArrow );
			const bool down = ImGui::IsKeyPressed( ImGuiKey_DownArrow );

			if ( ( left || right || up || down ) && ( st.m_selected_channel < 0 || st.m_selected_program < 0 ) )
			{
				st.m_selected_channel = 0;
				st.m_selected_program = find_program_near( programs_for( st, data[ 0 ]->m_stream_id ), now_sec );
				selection_moved = true;
			}

			if ( st.m_selected_channel >= 0 && st.m_selected_channel < static_cast< int >( data.size( ) ) )
			{
				const std::vector< xtream::epg_program_t >& programs = programs_for( st, data[ st.m_selected_channel ]->m_stream_id );

				if ( left && st.m_selected_program > 0 )
				{
					st.m_selected_program--;
					selection_moved = true;
				}
				if ( right && st.m_selected_program + 1 < static_cast< int >( programs.size( ) ) )
				{
					st.m_selected_program++;
					selection_moved = true;
				}
				if ( ( up || down ) && st.m_selected_program >= 0 && st.m_selected_program < static_cast< int >( programs.size( ) ) )
				{
					const int target_channel = st.m_selected_channel + ( up ? -1 : 1 );
					if ( target_channel >= 0 && target_channel < static_cast< int >( data.size( ) ) )
					{
						const xtream::epg_program_t& current = programs[ st.m_selected_program ];
						const double t = ( static_cast< double >( current.m_start ) + static_cast< double >( current.m_stop ) ) * 0.5;
						st.m_selected_channel = target_channel;
						st.m_selected_program = find_program_near( programs_for( st, data[ target_channel ]->m_stream_id ), t );
						selection_moved = true;
					}
				}
			}
		}

		if ( selection_moved )
			ensure_selection_visible( st, data, channel_view_h, view_span );

		const bool left_click = window_hovered && !mouse_over_player && ImGui::IsMouseClicked( 0 );

		if ( left_click && !data.empty( ) && ImGui::IsMouseHoveringRect( channel_a, channel_b, false ) )
		{
			const int row = static_cast< int >( std::floor( ( mouse.y - channel_a.y + st.m_scroll_y ) / row_h ) );
			if ( row >= 0 && row < static_cast< int >( data.size( ) ) )
			{
				const float ry = channel_a.y + static_cast< float >( row ) * row_h - st.m_scroll_y;
				const ImVec2 star_center = favorite_star_center( channel_b, ry );
				if ( favorite_star_hovered( mouse, star_center ) )
				{
					toggle_favorite( st, all_streams, data[ row ]->m_stream_id );
				}
				else
				{
					st.m_selected_channel = row;
					st.m_selected_program = find_program_near( programs_for( st, data[ row ]->m_stream_id ), now_sec );
					player::open( *data[ row ] );
				}
			}
		}

		if ( left_click && !data.empty( ) && ImGui::IsMouseHoveringRect( grid_a, grid_b, false ) )
		{
			const int row = static_cast< int >( std::floor( ( mouse.y - grid_a.y + st.m_scroll_y ) / row_h ) );
			const double click_time = st.m_view_start + ( static_cast< double >( mouse.x - grid_a.x ) / px_per_min ) * 60.0;
			if ( row >= 0 && row < static_cast< int >( data.size( ) ) )
			{
				const std::vector< xtream::epg_program_t >& programs = programs_for( st, data[ row ]->m_stream_id );
				const int program = find_program_at( programs, click_time );
				if ( program >= 0 )
				{
					st.m_selected_channel = row;
					st.m_selected_program = program;
				}
			}
		}

		st.m_scroll_y = std::clamp( st.m_scroll_y, 0.0f, max_scroll_y );
		st.m_view_start = range_start + std::clamp( st.m_view_start - range_start, 0.0, max_view_offset );

		float scroll_value = st.m_scroll_y;
		draw_scrollbar( dl, true, vbar_a, vbar_b, &scroll_value, max_scroll_y, channel_view_h, channel_content_h, row_h, "##vscroll" );
		st.m_scroll_y = std::clamp( scroll_value, 0.0f, max_scroll_y );

		float h_value = static_cast< float >( st.m_view_start - range_start );
		draw_scrollbar( dl, false, hbar_a, hbar_b, &h_value, static_cast< float >( max_view_offset ), static_cast< float >( view_span ), static_cast< float >( range_end - range_start ), 900.0f, "##hscroll" );
		st.m_view_start = range_start + std::clamp( static_cast< double >( h_value ), 0.0, max_view_offset );

		const int first_row = std::max( 0, static_cast< int >( std::floor( st.m_scroll_y / row_h ) ) );
		const int last_row = std::min( static_cast< int >( data.size( ) ) - 1, static_cast< int >( std::ceil( ( st.m_scroll_y + grid_view_h ) / row_h ) ) );

		constexpr float epg_scroll_settle_seconds = 0.25f;
		const bool scroll_moved = std::fabs( st.m_scroll_y - st.m_last_scroll_y ) > 0.5f || std::fabs( st.m_view_start - st.m_last_scroll_view_start ) > 0.01;
		st.m_last_scroll_y = st.m_scroll_y;
		st.m_last_scroll_view_start = st.m_view_start;
		if ( scroll_moved )
			st.m_epg_scroll_idle = 0.0f;
		else
			st.m_epg_scroll_idle += ImGui::GetIO( ).DeltaTime;
		const bool load_visible_epg = st.m_epg_scroll_idle >= epg_scroll_settle_seconds;

		int visible_total = 0;
		int visible_done = 0;
		for ( int row = first_row; row <= last_row; row++ )
		{
			const xtream::live_stream_t& stream = *data[ row ];
			if ( load_visible_epg )
				request_epg( stream );
			visible_total++;

			const epg_channel_t* entry = find_epg( st, stream.m_stream_id );
			if ( entry != nullptr && entry->m_state >= 2 )
				visible_done++;
		}

		if ( visible_total > 0 && visible_done < visible_total )
		{
			char epg_status[ 64 ]{ };
			std::snprintf( epg_status, sizeof( epg_status ), "Loading guide %d/%d", visible_done, visible_total );
			const float title_x = area_min.x + 2.0f;
			const float title_w = ImGui::CalcTextSize( title_buf ).x;
			const float status_x = std::floor( title_x + title_w + 12.0f );
			const float status_w = category_x - 10.0f - status_x;
			if ( status_w > 20.0f )
				add_clipped_text( dl, ImVec2( status_x, std::floor( area_min.y + ( toolbar_h - lh ) * 0.5f ) ), c_disabled, epg_status, status_w );
		}

		const ImColor grid_minor = mix_color( c_field_bg, c_text, 0.16f );
		const ImColor grid_major = mix_color( c_field_bg, c_text, 0.32f );
		const ImColor row_separator = mix_color( c_face, c_text, 0.18f );
		const ImColor separator_line = mix_color( c_face, c_text, 0.45f );
		const ImColor now_color( 220.0f / 255.0f, 40.0f / 255.0f, 40.0f / 255.0f, 1.0f );

		const double view_end = st.m_view_start + view_span;
		const double first_tick = std::ceil( st.m_view_start / 1800.0 ) * 1800.0;

		dl->AddRectFilled( corner_a, corner_b, c_face );
		dl->AddRectFilled( ruler_a, ruler_b, c_face );
		dl->AddRectFilled( ImVec2( ruler_b.x, grid_top ), ImVec2( area_max.x, grid_top + ruler_h ), c_face );
		dl->AddRectFilled( ImVec2( area_min.x, hbar_a.y ), ImVec2( area_min.x + channel_col_w, grid_bottom ), c_face );

		draw_raised( dl, corner_a, corner_b );
		draw_raised( dl, ruler_a, ruler_b );
		add_clipped_text( dl, ImVec2( corner_a.x + 8.0f, std::floor( corner_a.y + ( ruler_h - lh ) * 0.5f ) ), c_text, "Channel", channel_col_w - 16.0f );

		dl->PushClipRect( ruler_a, ruler_b, true );
		for ( double tick = first_tick; tick < view_end; tick += 1800.0 )
		{
			const float x = grid_a.x + static_cast< float >( ( tick - st.m_view_start ) / 60.0 * px_per_min );
			if ( x < ruler_a.x || x > ruler_b.x )
				continue;

			const std::time_t t = static_cast< std::time_t >( tick );
			std::tm tm{ };
			localtime_s( &tm, &t );
			if ( tm.tm_min == 0 )
			{
				const float lx = std::floor( x );
				px( dl, lx, ruler_a.y + 2.0f, 1.0f, ruler_h - 4.0f, c_shadow );
				char label[ 32 ]{ };
				format_ruler_label( static_cast< std::int64_t >( tick ), label, sizeof( label ) );
				dl->AddText( ImVec2( std::floor( lx + 4.0f ), std::floor( ruler_a.y + ( ruler_h - lh ) * 0.5f ) ), c_text, label );
			}
		}

		const float now_x = grid_a.x + static_cast< float >( ( now_sec - st.m_view_start ) / 60.0 * px_per_min );
		if ( now_x >= grid_a.x && now_x <= grid_b.x )
		{
			const float nx = std::floor( now_x );
			for ( int i = 0; i < 4; i++ )
				px( dl, nx - 3.0f + static_cast< float >( i ), ruler_b.y - 5.0f + static_cast< float >( i ), 7.0f - static_cast< float >( i * 2 ), 1.0f, now_color );
		}
		dl->PopClipRect( );

		dl->AddRectFilled( channel_a, channel_b, c_face );
		dl->AddRectFilled( grid_a, grid_b, c_field_bg );

		dl->PushClipRect( channel_a, channel_b, true );
		for ( int row = first_row; row <= last_row; row++ )
		{
			const xtream::live_stream_t& ch = *data[ row ];
			const float ry = channel_a.y + static_cast< float >( row ) * row_h - st.m_scroll_y;
			const float sep_y = std::floor( ry + row_h - 1.0f );
			px( dl, channel_a.x + 4.0f, sep_y, ( channel_b.x - channel_a.x ) - 8.0f, 1.0f, row_separator );

			if ( row == st.m_selected_channel )
				px( dl, channel_a.x + 2.0f, ry + 2.0f, 3.0f, row_h - 4.0f, c_select );

			const ImVec2 logo_a( channel_a.x + 36.0f, ry + ( row_h - 26.0f ) * 0.5f );
			const ImVec2 logo_b( logo_a.x + 26.0f, logo_a.y + 26.0f );
			dl->AddRectFilled( logo_a, logo_b, c_field_bg );
			draw_sunken( dl, logo_a, logo_b );

			const icon_view_t icon = get_icon( ch.m_icon );
			if ( icon.m_texture != 0 && icon.m_width > 0 && icon.m_height > 0 )
			{
				const ImVec2 inner_a( logo_a.x + 2.0f, logo_a.y + 2.0f );
				const ImVec2 inner_b( logo_b.x - 2.0f, logo_b.y - 2.0f );
				const float inner_w = inner_b.x - inner_a.x;
				const float inner_h = inner_b.y - inner_a.y;
				const float scale_x = inner_w / static_cast< float >( icon.m_width );
				const float scale_y = inner_h / static_cast< float >( icon.m_height );
				const float scale = scale_x < scale_y ? scale_x : scale_y;
				const float draw_w = static_cast< float >( icon.m_width ) * scale;
				const float draw_h = static_cast< float >( icon.m_height ) * scale;
				const ImVec2 img_a( inner_a.x + ( inner_w - draw_w ) * 0.5f, inner_a.y + ( inner_h - draw_h ) * 0.5f );
				dl->AddImage( ImTextureRef( icon.m_texture ), img_a, ImVec2( img_a.x + draw_w, img_a.y + draw_h ) );
			}
			else
			{
				const char initial[ 2 ] = { ch.m_name.empty( ) ? '?' : ch.m_name[ 0 ], '\0' };
				const ImVec2 initial_size = ImGui::CalcTextSize( initial );
				dl->AddText( ImVec2( std::floor( logo_a.x + ( 26.0f - initial_size.x ) * 0.5f ), std::floor( logo_a.y + ( 26.0f - initial_size.y ) * 0.5f ) ), c_text, initial );
			}

			char number_buf[ 16 ]{ };
			std::snprintf( number_buf, sizeof( number_buf ), "%d", ch.m_num > 0 ? ch.m_num : row + 1 );
			const ImVec2 number_size = ImGui::CalcTextSize( number_buf );
			dl->AddText( ImVec2( std::floor( channel_a.x + 30.0f - number_size.x ), std::floor( ry + ( row_h - number_size.y ) * 0.5f ) ), c_text, number_buf );

			const float name_x = channel_a.x + 68.0f;
			const float name_w = ( channel_b.x - 29.0f ) - name_x;
			const float name_y = ry + 3.0f;
			add_clipped_text( dl, ImVec2( name_x, name_y ), c_text, ch.m_name.c_str( ), name_w );

			const std::vector< xtream::epg_program_t >& programs = programs_for( st, ch.m_stream_id );
			const epg_channel_t* entry = find_epg( st, ch.m_stream_id );
			const float schedule_y = name_y + lh + 1.0f;
			const int current_index = find_program_at( programs, now_sec );
			if ( current_index >= 0 )
			{
				const xtream::epg_program_t& current = programs[ current_index ];
				add_clipped_text( dl, ImVec2( name_x, schedule_y ), c_text, current.m_title.c_str( ), name_w );

				const float bar_y = std::floor( ry + row_h - 7.0f );
				const double duration = static_cast< double >( current.m_stop - current.m_start );
				const float ratio = duration > 0.0 ? std::clamp( static_cast< float >( ( now_sec - current.m_start ) / duration ), 0.0f, 1.0f ) : 0.0f;
				px( dl, name_x, bar_y, name_w, 2.0f, row_separator );
				if ( ratio > 0.0f )
					px( dl, name_x, bar_y, name_w * ratio, 2.0f, c_select );
			}
			else
			{
				const int next_index = find_program_near( programs, now_sec );
				if ( next_index >= 0 && next_index < static_cast< int >( programs.size( ) ) && programs[ next_index ].m_start > now_sec )
				{
					std::string next_text = "Next: " + programs[ next_index ].m_title;
					add_clipped_text( dl, ImVec2( name_x, schedule_y ), c_disabled, next_text.c_str( ), name_w );
				}
				else if ( entry != nullptr && entry->m_state == 1 )
				{
					add_clipped_text( dl, ImVec2( name_x, schedule_y ), c_disabled, "Loading guide...", name_w );
				}
				else if ( entry != nullptr && entry->m_state >= 2 )
				{
					add_clipped_text( dl, ImVec2( name_x, schedule_y ), c_disabled, programs.empty( ) ? "No guide data" : "No current program", name_w );
				}
			}

			const ImVec2 star_center = favorite_star_center( channel_b, ry );
			const bool favorite = is_favorite( st, ch.m_stream_id );
			const bool star_hover = window_hovered && !mouse_over_player && favorite_star_hovered( mouse, star_center );
			if ( favorite || star_hover || row == st.m_selected_channel )
				draw_star( dl, star_center, c_select, favorite || star_hover ? c_text : c_disabled, favorite );
		}
		dl->PopClipRect( );

		dl->PushClipRect( grid_a, grid_b, true );
		for ( double tick = first_tick; tick < view_end; tick += 1800.0 )
		{
			const float x = grid_a.x + static_cast< float >( ( tick - st.m_view_start ) / 60.0 * px_per_min );
			if ( x < grid_a.x || x > grid_b.x )
				continue;

			const std::time_t t = static_cast< std::time_t >( tick );
			std::tm tm{ };
			localtime_s( &tm, &t );
			px( dl, std::floor( x ), grid_a.y, 1.0f, grid_view_h, tm.tm_min == 0 ? grid_major : grid_minor );
		}

		for ( int row = first_row; row <= last_row; row++ )
		{
			const float y = grid_a.y + static_cast< float >( row ) * row_h - st.m_scroll_y;
			px( dl, grid_a.x, std::floor( y ), grid_view_w, 1.0f, grid_minor );
		}

		if ( data.empty( ) )
		{
			const char* message = "No channels available";
			if ( !all_streams.empty( ) )
			{
				if ( st.m_favorites_only && st.m_favorites.empty( ) )
					message = "No favorite channels - click the star next to a channel to add one";
				else if ( st.m_search[ 0 ] != '\0' && st.m_favorites_only )
					message = "No favorite channels match your search";
				else if ( st.m_search[ 0 ] != '\0' )
					message = "No channels match your search";
				else if ( st.m_favorites_only )
					message = "No favorite channels";
				else if ( !st.m_category_id.empty( ) )
					message = "No channels in this category";
				else if ( !st.m_hidden.empty( ) )
					message = "No visible channels - open View > Organize Channels to unhide channels";
			}

			const ImVec2 message_size = ImGui::CalcTextSize( message );
			dl->AddText( ImVec2( std::floor( grid_a.x + ( grid_view_w - message_size.x ) * 0.5f ), std::floor( grid_a.y + ( grid_view_h - message_size.y ) * 0.5f ) ), c_disabled, message );
		}

		const float block_h = row_h - 6.0f;
		for ( int row = first_row; row <= last_row; row++ )
		{
			const xtream::live_stream_t& ch = *data[ row ];
			const std::vector< xtream::epg_program_t >& programs = programs_for( st, ch.m_stream_id );
			const float ry = grid_a.y + static_cast< float >( row ) * row_h - st.m_scroll_y;
			const float block_y = ry + 3.0f;

			if ( programs.empty( ) )
			{
				const epg_channel_t* entry = find_epg( st, ch.m_stream_id );
				if ( entry != nullptr && entry->m_state == 1 )
				{
					add_clipped_text( dl, ImVec2( grid_a.x + 8.0f, std::floor( ry + ( row_h - lh ) * 0.5f ) ), c_disabled, "Loading guide...", grid_view_w - 16.0f );
					continue;
				}

				const ImVec2 ba( grid_a.x + 1.0f, block_y );
				const ImVec2 bb( grid_b.x - 1.0f, block_y + block_h );
				dl->AddRectFilled( ba, bb, c_face );
				draw_raised( dl, ba, bb );
				add_clipped_text( dl, ImVec2( std::floor( ba.x + 8.0f ), std::floor( block_y + ( block_h - lh ) * 0.5f ) ), c_disabled, "No guide data", grid_view_w - 16.0f );
				continue;
			}

			for ( int pi = 0; pi < static_cast< int >( programs.size( ) ); pi++ )
			{
				const xtream::epg_program_t& p = programs[ pi ];
				const double p_start = static_cast< double >( p.m_start );
				const double p_stop = static_cast< double >( p.m_stop );
				if ( p_stop <= st.m_view_start )
					continue;
				if ( p_start >= view_end )
					break;

				const float bx0 = grid_a.x + static_cast< float >( ( p_start - st.m_view_start ) / 60.0 * px_per_min );
				const float bx1 = grid_a.x + static_cast< float >( ( p_stop - st.m_view_start ) / 60.0 * px_per_min );
				const ImVec2 ba( bx0 + 1.0f, block_y );
				const ImVec2 bb( bx1 - 1.0f, block_y + block_h );
				if ( bb.x <= ba.x + 2.0f )
					continue;

				const bool selected = row == st.m_selected_channel && pi == st.m_selected_program;
				const bool past = p_stop <= now_sec;
				const ImColor bg = selected ? c_select : c_face;
				const ImColor fg = selected ? c_select_text : ( past ? c_disabled : c_text );

				dl->AddRectFilled( ba, bb, bg );
				draw_raised( dl, ba, bb );

				const float text_x = std::max( ba.x + 4.0f, grid_a.x + 4.0f );
				const float text_w = ( bb.x - 4.0f ) - text_x;
				add_clipped_text( dl, ImVec2( std::floor( text_x ), std::floor( block_y + ( block_h - lh ) * 0.5f ) ), fg, p.m_title.c_str( ), text_w );
			}
		}

		if ( now_x >= grid_a.x && now_x <= grid_b.x )
			px( dl, std::floor( now_x ) - 1.0f, grid_a.y, 2.0f, grid_view_h, now_color );
		dl->PopClipRect( );

		px( dl, grid_a.x, grid_a.y, 1.0f, grid_view_h, separator_line );
		draw_sunken( dl, ImVec2( channel_a.x, channel_a.y ), grid_b );

		if ( show_details )
		{
			dl->AddRectFilled( details_a, details_b, c_face );
			draw_sunken( dl, details_a, details_b );

			const xtream::live_stream_t* selected_channel = nullptr;
			const xtream::epg_program_t* selected_program = nullptr;
			if ( st.m_selected_channel >= 0 && st.m_selected_channel < static_cast< int >( data.size( ) ) )
			{
				selected_channel = data[ st.m_selected_channel ];
				const std::vector< xtream::epg_program_t >& programs = programs_for( st, selected_channel->m_stream_id );
				if ( st.m_selected_program >= 0 && st.m_selected_program < static_cast< int >( programs.size( ) ) )
					selected_program = &programs[ st.m_selected_program ];
			}

			const char* favorite_label = "Favorite";
			const char* pinned_label = "Pinned";
			const char* hidden_label = "Hidden";
			const float favorite_w = 13.0f + 6.0f + ImGui::CalcTextSize( favorite_label ).x + 6.0f;
			const float pinned_w = 13.0f + 6.0f + ImGui::CalcTextSize( pinned_label ).x + 6.0f;
			const float hidden_w = 13.0f + 6.0f + ImGui::CalcTextSize( hidden_label ).x + 6.0f;
			const float favorite_x = details_b.x - favorite_w - 8.0f;
			const float hidden_x = favorite_x - 8.0f - hidden_w;
			const float pinned_x = hidden_x - 8.0f - pinned_w;
			const float text_x = details_a.x + 10.0f;
			const float text_w = selected_channel != nullptr ? ( pinned_x - 8.0f ) - text_x : ( details_b.x - details_a.x ) - 20.0f;

			if ( selected_channel != nullptr && selected_program != nullptr )
			{
				add_clipped_text( dl, ImVec2( text_x, details_a.y + 7.0f ), c_text, selected_program->m_title.c_str( ), text_w );

				char range_buf[ 64 ]{ };
				format_time_range( selected_program->m_start, selected_program->m_stop, range_buf, sizeof( range_buf ) );
				char meta_buf[ 192 ]{ };
				std::snprintf( meta_buf, sizeof( meta_buf ), "%s  -  %s", selected_channel->m_name.c_str( ), range_buf );
				add_clipped_text( dl, ImVec2( text_x, details_a.y + 7.0f + lh + 3.0f ), c_text, meta_buf, text_w );

				add_clipped_text( dl, ImVec2( text_x, details_a.y + 7.0f + ( lh + 3.0f ) * 2.0f ), c_disabled, selected_program->m_description.c_str( ), text_w );
			}
			else
			{
				dl->AddText( ImVec2( text_x, std::floor( details_a.y + ( details_h - lh ) * 0.5f ) ), c_disabled, "Select a program to view details" );
			}

			if ( selected_channel != nullptr )
			{
				const int stream_id = selected_channel->m_stream_id;
				const float checkbox_h = ( 13.0f > lh ? 13.0f : lh ) + 4.0f;
				const float checkbox_y = details_a.y + ( details_h - checkbox_h ) * 0.5f;

				bool favorite = is_favorite( st, stream_id );
				ImGui::SetCursorScreenPos( ImVec2( favorite_x, checkbox_y ) );
				if ( win95::checkbox( favorite_label, &favorite, favorite_w ) )
					toggle_favorite( st, all_streams, stream_id );

				bool pinned = st.m_pinned.find( stream_id ) != st.m_pinned.end( );
				ImGui::SetCursorScreenPos( ImVec2( pinned_x, checkbox_y ) );
				if ( win95::checkbox( pinned_label, &pinned, pinned_w ) )
				{
					channel_prefs_store.toggle_pinned( xtream_service.account( ), stream_id );
					refresh_organization( );
				}

				bool hidden = st.m_hidden.find( stream_id ) != st.m_hidden.end( );
				ImGui::SetCursorScreenPos( ImVec2( hidden_x, checkbox_y ) );
				if ( win95::checkbox( hidden_label, &hidden, hidden_w ) )
				{
					channel_prefs_store.toggle_hidden( xtream_service.account( ), stream_id );
					refresh_organization( );
				}
			}
		}

		player::render_overlay( grid_a, grid_b );
	}

	int selected_stream_id( )
	{
		sync_session( );
		if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
			return -1;

		const guide_state_t& st = state( );
		if ( st.m_selected_channel < 0 || st.m_selected_channel >= static_cast< int >( st.m_view.size( ) ) )
			return -1;

		return st.m_view[ st.m_selected_channel ]->m_stream_id;
	}

	int step_channel( int current_stream_id, int delta )
	{
		sync_session( );
		if ( xtream_service.login_state( ) != e_login_state::login_state_logged_in )
			return 0;

		guide_state_t& st = state( );
		if ( st.m_view_dirty )
		{
			rebuild_view( st, xtream_service.live_streams( ) );
			st.m_selected_channel = -1;
			st.m_selected_program = -1;
		}
		if ( st.m_view.empty( ) )
			return 0;

		int index = -1;
		for ( int i = 0; i < static_cast< int >( st.m_view.size( ) ); i++ )
		{
			if ( st.m_view[ i ]->m_stream_id == current_stream_id )
			{
				index = i;
				break;
			}
		}

		const int count = static_cast< int >( st.m_view.size( ) );
		const int next = index < 0 ? ( delta < 0 ? count - 1 : 0 ) : ( index + delta + count ) % count;
		return st.m_view[ next ]->m_stream_id;
	}

	void select_stream( int stream_id )
	{
		sync_session( );
		guide_state_t& st = state( );
		const std::vector< xtream::live_stream_t >& all_streams = xtream_service.live_streams( );
		if ( stream_id <= 0 || all_streams.empty( ) )
			return;

		bool exists = false;
		std::string target_category{ };
		for ( const xtream::live_stream_t& stream : all_streams )
		{
			if ( stream.m_stream_id == stream_id )
			{
				exists = true;
				target_category = stream.m_category_id;
				break;
			}
		}
		if ( !exists )
			return;

		bool in_view = false;
		if ( !st.m_view_dirty )
		{
			for ( const xtream::live_stream_t* stream : st.m_view )
			{
				if ( stream->m_stream_id == stream_id )
				{
					in_view = true;
					break;
				}
			}
		}

		if ( !in_view )
		{
			st.m_search[ 0 ] = '\0';
			if ( st.m_favorites_only && !is_favorite( st, stream_id ) )
				st.m_favorites_only = false;
			if ( !st.m_category_id.empty( ) && target_category != st.m_category_id )
				st.m_category_id.clear( );
			rebuild_view( st, all_streams );
			save_filters( st );
		}

		int row = -1;
		for ( int i = 0; i < static_cast< int >( st.m_view.size( ) ); i++ )
		{
			if ( st.m_view[ i ]->m_stream_id == stream_id )
			{
				row = i;
				break;
			}
		}
		if ( row < 0 )
			return;

		const double now_sec = static_cast< double >( std::time( nullptr ) );
		st.m_selected_channel = row;
		st.m_selected_program = find_program_near( programs_for( st, stream_id ), now_sec );
		st.m_scroll_to_selection = true;
	}

	void focus_search( )
	{
		state( ).m_focus_search = true;
	}

	void stop_epg_queue( )
	{
		guide_state_t& st = state( );
		st.m_epg_generation++;
		st.m_epg_pending = 0;
		epg_epoch.fetch_add( 1 );
		for ( auto& item : st.m_epg )
		{
			if ( item.second.m_state == 1 )
				item.second.m_state = 0;
		}
		st.m_program_search_requested = false;
		epg_worker.clear( );
		epg_cache.flush( );
	}

	void refresh_epg( )
	{
		guide_state_t& st = state( );
		epg_cache.flush( );
		if ( xtream_service.login_state( ) == e_login_state::login_state_logged_in )
			epg_cache.clear_account( xtream_service.account( ) );
		st.m_epg_generation++;
		st.m_epg_pending = 0;
		st.m_epg.clear( );
		st.m_epg_min = 0;
		st.m_epg_max = 0;
		st.m_selected_program = -1;
		st.m_program_search_requested = false;
		st.m_program_search_dirty = true;
		st.m_program_results_truncated = false;
		st.m_program_scroll_y = 0.0f;
		st.m_program_results.clear( );
	}
}
