#pragma once

#include "../utils/dependencies/imgui/imgui.h"

#include <string>

namespace jaketv::menu::movies
{
	void render( ImVec2 size );
	void reset( );
	void mark_view_dirty( );
	int selected_stream_id( );
	std::string selected_url( );
}
