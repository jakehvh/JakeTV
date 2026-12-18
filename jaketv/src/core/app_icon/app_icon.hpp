#pragma once

#include "../../utils/dependencies/imgui/imgui.h"

namespace jaketv
{
	struct app_icon_view_t
	{
		ImTextureID m_texture = 0;
		int m_width = 0;
		int m_height = 0;
	};

	app_icon_view_t get_app_icon( );
	void release_app_icon( );
}
