#pragma once

#include "../utils/dependencies/imgui/imgui.h"

namespace jaketv::menu::guide
{
	void render( ImVec2 size );
	void sync_session( );
	int selected_stream_id( );
	void select_stream( int stream_id );
	void focus_search( );
	void refresh_epg( );
}
