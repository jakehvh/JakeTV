#pragma once

#include "../../utils/dependencies/imgui/imgui.h"

#include <string>

namespace jaketv
{
	struct icon_view_t
	{
		ImTextureID m_texture = 0;
		int m_width = 0;
		int m_height = 0;
	};

	icon_view_t get_icon( const std::string& url );
	void clear_icons( );
}
