#pragma once

#include "../../utils/dependencies/imgui/imgui.h"

#include <string>

namespace jaketv
{
	struct poster_view_t
	{
		ImTextureID m_texture = 0;
		int m_width = 0;
		int m_height = 0;
	};

	poster_view_t get_poster( const std::string& url );
	void cancel_pending_posters( );
	void clear_posters( );
}
