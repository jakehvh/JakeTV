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
		bool m_vod_multithreaded = true;
		bool m_hardware_decoding = true;
		int m_buffer_mode = 1;
		int m_channel_sort = 0;
		bool m_hide_duplicates = false;
		bool m_hide_duplicate_movies = true;
		int m_epg_time_offset_minutes = 0;
		bool m_clock_24h = false;
		float m_volume = 0.8f;
		bool m_muted = false;
		int m_player_mode = 0;
		int m_window_width = 800;
		int m_window_height = 600;
		bool m_window_resizing = false;
	};

	inline settings_t settings;
	void init( );
	void save_settings( );
	void load_window_size( int& width, int& height );
	void save_window_size( );
	void render( );
}