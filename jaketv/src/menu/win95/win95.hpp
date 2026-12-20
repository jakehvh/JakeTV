#pragma once

#include "../../utils/dependencies/imgui/imgui.h"

namespace jaketv::menu::win95
{
	extern ImColor c_face;
	extern ImColor c_white;
	extern ImColor c_light;
	extern ImColor c_shadow;
	extern ImColor c_black;
	extern ImColor c_text;
	extern ImColor c_disabled;
	extern ImColor c_navy;
	extern ImColor c_navy2;
	extern ImColor c_inactive;
	extern ImColor c_white_text;
	extern ImColor c_select;
	extern ImColor c_select_text;
	extern ImColor c_field_bg;

	void apply_theme( int mode, const float accent[ 4 ] );
	void apply_style( );

	void px( ImDrawList* dl, float x, float y, float w, float h, ImColor col );
	void draw_raised( ImDrawList* dl, ImVec2 a, ImVec2 b );
	void draw_sunken( ImDrawList* dl, ImVec2 a, ImVec2 b );
	void draw_star( ImDrawList* dl, ImVec2 center, ImColor fill, ImColor outline, bool filled );

	bool button( const char* label, ImVec2 size = ImVec2( 0, 0 ) );
	void label_text( const char* text );
	bool checkbox( const char* label, bool* v, float width = 0.0f );
	bool slider_float( const char* label, float* v, float v_min, float v_max, const char* fmt = "%.2f" );
	bool combo( const char* label, int* current, const char* const items[], int count );
	bool multi_combo( const char* label, const char* const items[], bool* selected, int count );
	bool color_edit( const char* label, float col[ 4 ], bool alt_color = false, bool inline_layout = true, bool show_alpha = true );
	ImGuiKey vk_to_imgui_key( int vk );
	bool keybind( const char* label, int& key, int& mode );

	void begin_panel( const char* id, ImVec2 size );
	void end_panel( );

	struct tab_layout
	{
		ImVec2 page_min;
		ImVec2 page_max;
		ImVec2 content_min;
		ImVec2 content_max;
	};

	tab_layout tabs_and_page( const char* const items[], int count, int* current, ImVec2 size );

	struct menu_entry
	{
		const char* label = nullptr;
		int id = 0;
		bool enabled = true;
		bool checkable = false;
		bool checked = false;
	};

	struct menu_definition
	{
		const char* title;
		const menu_entry* entries;
		int entry_count;
	};

	struct menu_bar_layout
	{
		ImVec2 content_min;
		ImVec2 content_max;
		int activated_menu = -1;
		int activated_item = -1;
	};

	menu_bar_layout menu_bar( const menu_definition* definitions, int count, ImVec2 area_min, ImVec2 area_max, int* open_menu );

	struct window_layout
	{
		ImVec2 content_min;
		ImVec2 content_max;
		bool close_clicked = false;
		bool minimize_clicked = false;
		bool maximize_clicked = false;
		bool drag_started = false;
		bool resize_started = false;
	};

	window_layout draw_chrome( const char* title, bool maximized );

}
