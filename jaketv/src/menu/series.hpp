#pragma once

#include "../utils/dependencies/imgui/imgui.h"

#include <string>

namespace jaketv::menu::series
{
	void render( ImVec2 size );
	void reset( );
	void mark_view_dirty( );
	int selected_series_id( );
	std::string selected_url( );
}
