#pragma once

#include "../utils/dependencies/imgui/imgui.h"

#include <cstdint>

namespace jaketv::menu::guide
{
	void render( ImVec2 size );
	void sync_session( );
	void mark_view_dirty( );
	void refresh_organization( );
	void sync_epg_offset( std::int64_t offset_seconds );
	int selected_stream_id( );
	int step_channel( int current_stream_id, int delta );
	void select_stream( int stream_id );
	void focus_search( );
	void stop_epg_queue( );
	void refresh_epg( );
}
