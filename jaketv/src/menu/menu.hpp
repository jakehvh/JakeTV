#pragma once

#include "../utils/utils.hpp"

namespace jaketv::menu
{
	enum e_theme : uint8_t
	{
		theme_system = 0,
		theme_dark = 1,
		theme_light = 2
	};

	struct settings_t
	{
		bool m_open = true;
		e_theme m_theme = e_theme::theme_system;
		e_theme m_theme_preference = e_theme::theme_system;
		bool m_theme_dirty = true;
		float m_accent_col[ 4 ] = { 0.0f, 0.0f, 0.5f, 1.0f };
		int m_tab = 0;
		int m_open_menu = -1;
		bool m_always_on_top = false;
		bool m_show_details = true;
		bool m_epg_multithreaded = true;
		bool m_hardware_decoding = true;
		float m_volume = 0.8f;
		bool m_muted = false;
		int m_player_mode = 0;
	};

	inline settings_t settings;
	void init( );
	void save_settings( );
	void render( );
}