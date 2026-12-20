#pragma once

#include "../utils/dependencies/imgui/imgui.h"
#include "../utils/dependencies/xtream-codes/xtream-codes.hpp"

#include <string>

namespace jaketv::menu::player
{
	void init( );
	void update( );
	void open( const xtream::live_stream_t& stream );
	void open_vod( const xtream::vod_stream_t& stream, double start_seconds );
	void open_episode( const xtream::series_t& series, const xtream::episode_t& episode, const xtream::episode_t* next_episode, double start_seconds );
	void close( );
	void reset( );
	void flush_progress( );
	bool is_open( );
	bool is_vod( );
	bool is_muted( );
	int current_stream_id( );
	std::string current_stream_url( );
	void toggle_playback( );
	void stop_playback( );
	void toggle_mute( );
	bool is_fullscreen( );
	bool is_fill( );
	void toggle_fullscreen( );
	void toggle_fill( );
	bool overlay_rect( ImVec2 area_min, ImVec2 area_max, ImVec2& rect_min, ImVec2& rect_max );
	void render_overlay( ImVec2 area_min, ImVec2 area_max );
	void render_fill( ImVec2 area_min, ImVec2 area_max );
	void render_fullscreen( ImVec2 display_size );
}
