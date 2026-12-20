#include "win95.hpp"
#include "../../core/app_icon/app_icon.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

#include <windows.h>

namespace jaketv::menu::win95
{
	ImColor c_face( 192, 192, 192 );
	ImColor c_white( 255, 255, 255 );
	ImColor c_light( 223, 223, 223 );
	ImColor c_shadow( 128, 128, 128 );
	ImColor c_black( 0, 0, 0 );
	ImColor c_text( 0, 0, 0 );
	ImColor c_disabled( 132, 132, 132 );
	ImColor c_navy( 0, 0, 128 );
	ImColor c_navy2( 16, 132, 208 );
	ImColor c_inactive( 128, 128, 128 );
	ImColor c_white_text( 255, 255, 255 );
	ImColor c_select( 0, 0, 128 );
	ImColor c_select_text( 255, 255, 255 );
	ImColor c_field_bg( 255, 255, 255 );

	void apply_theme( int mode, const float accent[ 4 ] )
	{
		if ( mode == 1 )
		{
			c_face = ImColor( 38, 38, 38 );
			c_white = ImColor( 88, 88, 88 );
			c_light = ImColor( 60, 60, 60 );
			c_shadow = ImColor( 14, 14, 14 );
			c_black = ImColor( 0, 0, 0 );
			c_text = ImColor( 232, 232, 232 );
			c_disabled = ImColor( 110, 110, 110 );
			c_inactive = ImColor( 28, 28, 28 );
			c_white_text = ImColor( 255, 255, 255 );
			c_select_text = ImColor( 255, 255, 255 );
			c_field_bg = ImColor( 20, 20, 20 );
		}
		else
		{
			c_face = ImColor( 192, 192, 192 );
			c_white = ImColor( 255, 255, 255 );
			c_light = ImColor( 223, 223, 223 );
			c_shadow = ImColor( 128, 128, 128 );
			c_black = ImColor( 0, 0, 0 );
			c_text = ImColor( 0, 0, 0 );
			c_disabled = ImColor( 132, 132, 132 );
			c_inactive = ImColor( 128, 128, 128 );
			c_white_text = ImColor( 255, 255, 255 );
			c_select_text = ImColor( 255, 255, 255 );
			c_field_bg = ImColor( 255, 255, 255 );
		}

		float ar = accent[ 0 ], ag = accent[ 1 ], ab = accent[ 2 ];
		float lr = std::clamp( ar + 0.30f, 0.f, 1.f );
		float lg = std::clamp( ag + 0.30f, 0.f, 1.f );
		float lb = std::clamp( ab + 0.30f, 0.f, 1.f );

		c_navy = ImColor( ar, ag, ab );
		c_navy2 = ImColor( lr, lg, lb );
		c_select = c_navy;
	}

	void px( ImDrawList* dl, float x, float y, float w, float h, ImColor col )
	{
		dl->AddRectFilled( ImVec2( x, y ), ImVec2( x + w, y + h ), col );
	}

	const char* visible_end( const char* label )
	{
		const char* p = label;
		while ( *p && !( p[ 0 ] == '#' && p[ 1 ] == '#' ) )
			p++;
		return p;
	}

	void draw_mnemonic_text( ImDrawList* dl, ImVec2 pos, ImColor col, const char* label, float lh )
	{
		dl->AddText( pos, col, label );

		ImVec2 first = ImGui::CalcTextSize( label, label + 1 );
		if ( first.x > 2.0f )
			px( dl, pos.x + 1.0f, pos.y + lh - 1.0f, first.x - 2.0f, 1.0f, col );
	}

	void draw_raised( ImDrawList* dl, ImVec2 a, ImVec2 b )
	{
		float w = b.x - a.x, h = b.y - a.y;
		px( dl, a.x, a.y, w, 1.0f, c_white );
		px( dl, a.x, a.y, 1.0f, h, c_white );
		px( dl, a.x, b.y - 1.0f, w, 1.0f, c_black );
		px( dl, b.x - 1.0f, a.y, 1.0f, h, c_black );
		px( dl, a.x + 1.0f, b.y - 2.0f, w - 2.0f, 1.0f, c_shadow );
		px( dl, b.x - 2.0f, a.y + 1.0f, 1.0f, h - 3.0f, c_shadow );
	}

	void draw_sunken( ImDrawList* dl, ImVec2 a, ImVec2 b )
	{
		float w = b.x - a.x, h = b.y - a.y;
		px( dl, a.x, a.y, w, 1.0f, c_shadow );
		px( dl, a.x, a.y, 1.0f, h, c_shadow );
		px( dl, a.x, b.y - 1.0f, w, 1.0f, c_white );
		px( dl, b.x - 1.0f, a.y, 1.0f, h, c_white );
		px( dl, a.x + 1.0f, a.y + 1.0f, w - 3.0f, 1.0f, c_black );
		px( dl, a.x + 1.0f, a.y + 1.0f, 1.0f, h - 3.0f, c_black );
	}

	void draw_star( ImDrawList* dl, ImVec2 center, ImColor fill, ImColor outline, bool filled )
	{
		const float pi = 3.14159265358979323846f;
		ImVec2 points[ 10 ]{ };
		for ( int i = 0; i < 10; i++ )
		{
			const float radius = i % 2 == 0 ? 6.5f : 2.8f;
			const float angle = -pi * 0.5f + static_cast< float >( i ) * pi / 5.0f;
			points[ i ] = ImVec2( center.x + std::cos( angle ) * radius, center.y + std::sin( angle ) * radius );
		}

		if ( filled )
		{
			for ( int i = 0; i < 10; i++ )
				dl->AddTriangleFilled( center, points[ i ], points[ ( i + 1 ) % 10 ], fill );
		}

		dl->AddPolyline( points, 10, outline, ImDrawFlags_Closed, 1.0f );
	}

	void draw_thin_sunken( ImDrawList* dl, ImVec2 a, ImVec2 b )
	{
		float w = b.x - a.x, h = b.y - a.y;
		px( dl, a.x, a.y, w, 1.0f, c_shadow );
		px( dl, a.x, a.y, 1.0f, h, c_shadow );
		px( dl, a.x, b.y - 1.0f, w, 1.0f, c_white );
		px( dl, b.x - 1.0f, a.y, 1.0f, h, c_white );
	}

	void apply_style( )
	{
		ImGuiStyle& s = ImGui::GetStyle( );
		s.WindowRounding = 0.0f;
		s.ChildRounding = 0.0f;
		s.FrameRounding = 0.0f;
		s.PopupRounding = 0.0f;
		s.ScrollbarRounding = 0.0f;
		s.GrabRounding = 0.0f;
		s.TabRounding = 0.0f;
		s.WindowBorderSize = 0.0f;
		s.ChildBorderSize = 0.0f;
		s.FrameBorderSize = 0.0f;
		s.PopupBorderSize = 0.0f;
		s.WindowPadding = ImVec2( 0, 0 );
		s.FramePadding = ImVec2( 4, 3 );
		s.ItemSpacing = ImVec2( 6, 6 );
		s.ItemInnerSpacing = ImVec2( 4, 4 );
		s.IndentSpacing = 16.0f;
		s.ScrollbarSize = 16.0f;

		ImVec4* c = s.Colors;
		c[ ImGuiCol_WindowBg ] = c_face;
		c[ ImGuiCol_ChildBg ] = ImColor( 0, 0, 0, 0 );
		c[ ImGuiCol_PopupBg ] = c_face;
		c[ ImGuiCol_Border ] = c_black;
		c[ ImGuiCol_BorderShadow ] = ImColor( 0, 0, 0, 0 );
		c[ ImGuiCol_FrameBg ] = c_white;
		c[ ImGuiCol_FrameBgHovered ] = c_white;
		c[ ImGuiCol_FrameBgActive ] = c_white;
		c[ ImGuiCol_TitleBg ] = c_inactive;
		c[ ImGuiCol_TitleBgActive ] = c_navy;
		c[ ImGuiCol_TitleBgCollapsed ] = c_inactive;
		c[ ImGuiCol_MenuBarBg ] = c_face;
		c[ ImGuiCol_ScrollbarBg ] = c_face;
		c[ ImGuiCol_ScrollbarGrab ] = c_face;
		c[ ImGuiCol_ScrollbarGrabHovered ] = c_face;
		c[ ImGuiCol_ScrollbarGrabActive ] = c_face;
		c[ ImGuiCol_CheckMark ] = c_text;
		c[ ImGuiCol_SliderGrab ] = c_face;
		c[ ImGuiCol_SliderGrabActive ] = c_face;
		c[ ImGuiCol_Button ] = c_face;
		c[ ImGuiCol_ButtonHovered ] = c_face;
		c[ ImGuiCol_ButtonActive ] = c_face;
		c[ ImGuiCol_Header ] = c_select;
		c[ ImGuiCol_HeaderHovered ] = c_select;
		c[ ImGuiCol_HeaderActive ] = c_select;
		c[ ImGuiCol_Separator ] = c_shadow;
		c[ ImGuiCol_SeparatorHovered ] = c_shadow;
		c[ ImGuiCol_SeparatorActive ] = c_shadow;
		c[ ImGuiCol_Tab ] = c_face;
		c[ ImGuiCol_TabHovered ] = c_face;
		c[ ImGuiCol_TabSelected ] = c_face;
		c[ ImGuiCol_Text ] = c_text;
		c[ ImGuiCol_TextDisabled ] = c_disabled;
		c[ ImGuiCol_TextSelectedBg ] = c_select;
		c[ ImGuiCol_ResizeGrip ] = ImColor( 0, 0, 0, 0 );
		c[ ImGuiCol_ResizeGripHovered ] = ImColor( 0, 0, 0, 0 );
		c[ ImGuiCol_ResizeGripActive ] = ImColor( 0, 0, 0, 0 );
	}

	bool button( const char* label, ImVec2 size )
	{
		if ( size.x <= 0.0f )
			size.x = ImGui::GetContentRegionAvail( ).x;
		if ( size.y <= 0.0f )
			size.y = 23.0f;

		ImVec2 pos = ImGui::GetCursorScreenPos( );
		ImGui::PushID( label );
		bool clicked = ImGui::InvisibleButton( "##b", size );
		bool held = ImGui::IsItemActive( );
		bool hovered = ImGui::IsItemHovered( );
		ImGui::PopID( );

		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImVec2 a = pos;
		ImVec2 b = ImVec2( pos.x + size.x, pos.y + size.y );
		bool pressed = held && hovered;

		dl->AddRectFilled( a, b, c_face );
		if ( pressed )
			draw_sunken( dl, a, b );
		else
			draw_raised( dl, a, b );

		const char* end = visible_end( label );
		ImVec2 ts = ImGui::CalcTextSize( label, end );
		float tx = std::floor( a.x + ( size.x - ts.x ) * 0.5f );
		float ty = std::floor( a.y + ( size.y - ts.y ) * 0.5f );
		if ( pressed )
		{
			tx += 1.0f;
			ty += 1.0f;
		}
		dl->AddText( ImVec2( tx, ty ), c_text, label, end );

		return clicked;
	}

	void label_text( const char* text )
	{
		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImVec2 pos = ImGui::GetCursorScreenPos( );
		const char* end = visible_end( text );
		float lh = ImGui::GetTextLineHeight( );
		float row_h = ( lh > 13.0f ? lh : 13.0f ) + 4.0f;
		dl->AddText( ImVec2( pos.x, std::floor( pos.y + ( row_h - lh ) * 0.5f ) ), c_text, text, end );
		ImGui::Dummy( ImVec2( 0.0f, row_h ) );
	}

	bool checkbox( const char* label, bool* v, float width )
	{
		ImVec2 pos = ImGui::GetCursorScreenPos( );
		float box = 13.0f;
		float lh = ImGui::GetTextLineHeight( );
		float h = ( box > lh ? box : lh ) + 4.0f;
		float w = width > 0.0f ? width : ImGui::GetContentRegionAvail( ).x;

		ImGui::PushID( label );
		ImGui::SetNextItemAllowOverlap( );
		bool clicked = ImGui::InvisibleButton( "##c", ImVec2( w, h ) );
		ImGui::PopID( );
		if ( clicked )
			*v = !*v;

		ImDrawList* dl = ImGui::GetWindowDrawList( );

		float by = std::floor( pos.y + ( h - box ) * 0.5f );
		ImVec2 ba = ImVec2( pos.x, by );
		ImVec2 bb = ImVec2( pos.x + box, by + box );

		dl->AddRectFilled( ba, bb, c_field_bg );
		draw_sunken( dl, ba, bb );

		if ( *v )
		{
			dl->AddLine( ImVec2( ba.x + 1.5f, ba.y + 5.5f ), ImVec2( ba.x + 4.5f, ba.y + 8.5f ), c_text, 1.5f );
			dl->AddLine( ImVec2( ba.x + 4.5f, ba.y + 8.5f ), ImVec2( ba.x + 10.0f, ba.y + 2.5f ), c_text, 1.5f );
		}

		const char* end = visible_end( label );
		ImVec2 ts = ImGui::CalcTextSize( label, end );
		dl->AddText( ImVec2( pos.x + box + 6.0f, std::floor( pos.y + ( h - ts.y ) * 0.5f ) ), c_text, label, end );

		return clicked;
	}

	bool slider_float( const char* label, float* v, float v_min, float v_max, const char* fmt )
	{
		ImVec2 pos = ImGui::GetCursorScreenPos( );
		float w = ImGui::GetContentRegionAvail( ).x;
		float lh = ImGui::GetTextLineHeight( );
		float grab_h = 18.0f;
		float gap = 4.0f;
		float total_h = lh + gap + grab_h;

		ImGui::PushID( label );
		ImGui::SetNextItemAllowOverlap( );
		ImGui::InvisibleButton( "##s", ImVec2( w, total_h ) );
		bool held = ImGui::IsItemActive( );
		ImGui::PopID( );

		ImDrawList* dl = ImGui::GetWindowDrawList( );

		const char* end = visible_end( label );
		dl->AddText( pos, c_text, label, end );

		char buf[ 32 ];
		std::snprintf( buf, sizeof( buf ), fmt, *v );
		ImVec2 vts = ImGui::CalcTextSize( buf );
		dl->AddText( ImVec2( pos.x + w - vts.x, pos.y ), c_text, buf );

		float trk_y = pos.y + lh + gap;
		float trk_h = 4.0f;
		float tx_a = pos.x + 2.0f;
		float tx_b = pos.x + w - 2.0f;
		float ty_c = trk_y + grab_h * 0.5f;
		ImVec2 ta( tx_a, std::floor( ty_c - trk_h * 0.5f ) );
		ImVec2 tb( tx_b, std::floor( ty_c + trk_h * 0.5f ) );
		dl->AddRectFilled( ta, tb, c_face );
		draw_thin_sunken( dl, ta, tb );

		if ( held )
		{
			float mx = ImGui::GetIO( ).MousePos.x;
			float t = std::clamp( ( mx - tx_a ) / ( tx_b - tx_a ), 0.f, 1.f );
			*v = v_min + t * ( v_max - v_min );
		}

		float t = std::clamp( ( *v - v_min ) / ( v_max - v_min ), 0.f, 1.f );
		float gw = 10.0f;
		float gx = std::floor( tx_a + t * ( tx_b - tx_a ) - gw * 0.5f );
		ImVec2 ga( gx, trk_y );
		ImVec2 gb( gx + gw, trk_y + grab_h );
		dl->AddRectFilled( ga, gb, c_face );
		draw_raised( dl, ga, gb );

		return held;
	}

	void draw_down_arrow( ImDrawList* dl, ImVec2 box_a, ImVec2 box_b, ImColor col )
	{
		float cx = std::floor( ( box_a.x + box_b.x ) * 0.5f );
		float cy = std::floor( ( box_a.y + box_b.y ) * 0.5f );
		px( dl, cx - 3.0f, cy - 1.0f, 7.0f, 1.0f, col );
		px( dl, cx - 2.0f, cy, 5.0f, 1.0f, col );
		px( dl, cx - 1.0f, cy + 1.0f, 3.0f, 1.0f, col );
		px( dl, cx, cy + 2.0f, 1.0f, 1.0f, col );
	}

	void push_popup_style( )
	{
		ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 2, 2 ) );
		ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 0, 0 ) );
		ImGui::PushStyleColor( ImGuiCol_PopupBg, c_field_bg.Value );
	}

	void pop_popup_style( )
	{
		ImGui::PopStyleColor( );
		ImGui::PopStyleVar( 2 );
	}

	bool combo( const char* label, int* current, const char* const items[], int count )
	{
		ImVec2 pos = ImGui::GetCursorScreenPos( );
		float w = ImGui::GetContentRegionAvail( ).x;
		float lh = ImGui::GetTextLineHeight( );
		float fh = 21.0f;
		float gap = 3.0f;
		float arrow_w = 18.0f;
		float total_h = lh + gap + fh;

		ImGui::PushID( label );
		ImGui::SetNextItemAllowOverlap( );
		bool clicked = ImGui::InvisibleButton( "##cb", ImVec2( w, total_h ) );
		ImGui::PopID( );

		if ( clicked )
			ImGui::OpenPopup( label );

		ImDrawList* dl = ImGui::GetWindowDrawList( );

		const char* end = visible_end( label );
		dl->AddText( pos, c_text, label, end );

		float fy = pos.y + lh + gap;

		ImVec2 fa = ImVec2( pos.x, fy );
		ImVec2 fb = ImVec2( pos.x + w, fy + fh );

		dl->AddRectFilled( fa, fb, c_field_bg );
		draw_sunken( dl, fa, fb );

		if ( *current >= 0 && *current < count )
		{
			dl->PushClipRect( ImVec2( fa.x + 2.0f, fa.y + 2.0f ), ImVec2( fb.x - arrow_w - 4.0f, fb.y - 2.0f ), true );
			dl->AddText( ImVec2( fa.x + 4.0f, std::floor( fa.y + ( fh - lh ) * 0.5f ) ), c_text, items[ *current ] );
			dl->PopClipRect( );
		}

		ImVec2 aa = ImVec2( fb.x - arrow_w - 2.0f, fa.y + 2.0f );
		ImVec2 ab = ImVec2( fb.x - 2.0f, fb.y - 2.0f );
		dl->AddRectFilled( aa, ab, c_face );
		draw_raised( dl, aa, ab );
		draw_down_arrow( dl, aa, ab, c_text );

		bool changed = false;
		ImGui::SetNextWindowPos( ImVec2( fa.x, fb.y ) );
		ImGui::SetNextWindowSize( ImVec2( fb.x - fa.x, 0.0f ) );
		push_popup_style( );
		if ( ImGui::BeginPopup( label ) )
		{
			ImVec2 pp = ImGui::GetWindowPos( );
			ImVec2 ps = ImGui::GetWindowSize( );
			ImDrawList* pdl = ImGui::GetWindowDrawList( );
			pdl->AddRect( pp, ImVec2( pp.x + ps.x, pp.y + ps.y ), c_black, 0.0f, 0, 1.0f );

			for ( int i = 0; i < count; i++ )
			{
				ImVec2 ip = ImGui::GetCursorScreenPos( );
				float iw = ImGui::GetContentRegionAvail( ).x;
				float ih = lh + 4.0f;
				ImGui::PushID( i );
				bool ihit = ImGui::InvisibleButton( "##ci", ImVec2( iw, ih ) );
				bool ihov = ImGui::IsItemHovered( );
				ImGui::PopID( );

				ImColor bg = ihov ? c_select : c_field_bg;
				ImColor fg = ihov ? c_select_text : c_text;
				pdl->AddRectFilled( ip, ImVec2( ip.x + iw, ip.y + ih ), bg );
				pdl->AddText( ImVec2( ip.x + 6.0f, std::floor( ip.y + ( ih - lh ) * 0.5f ) ), fg, items[ i ] );

				if ( ihit )
				{
					*current = i;
					changed = true;
					ImGui::CloseCurrentPopup( );
				}
			}
			ImGui::EndPopup( );
		}
		pop_popup_style( );

		return changed;
	}

	bool multi_combo( const char* label, const char* const items[], bool* selected, int count )
	{
		ImVec2 pos = ImGui::GetCursorScreenPos( );
		float w = ImGui::GetContentRegionAvail( ).x;
		float lh = ImGui::GetTextLineHeight( );
		float fh = 21.0f;
		float gap = 3.0f;
		float arrow_w = 18.0f;
		float total_h = lh + gap + fh;

		ImGui::PushID( label );
		ImGui::SetNextItemAllowOverlap( );
		bool clicked = ImGui::InvisibleButton( "##mcb", ImVec2( w, total_h ) );
		ImGui::PopID( );

		if ( clicked )
			ImGui::OpenPopup( label );

		ImDrawList* dl = ImGui::GetWindowDrawList( );

		const char* end = visible_end( label );
		dl->AddText( pos, c_text, label, end );

		std::string preview;
		for ( int i = 0; i < count; i++ )
		{
			if ( selected[ i ] )
			{
				if ( !preview.empty( ) )
					preview += ", ";
				preview += items[ i ];
			}
		}
		if ( preview.empty( ) )
			preview = "None";

		float fy = pos.y + lh + gap;

		ImVec2 fa = ImVec2( pos.x, fy );
		ImVec2 fb = ImVec2( pos.x + w, fy + fh );
		dl->AddRectFilled( fa, fb, c_field_bg );
		draw_sunken( dl, fa, fb );

		dl->PushClipRect( ImVec2( fa.x + 2.0f, fa.y + 2.0f ), ImVec2( fb.x - arrow_w - 4.0f, fb.y - 2.0f ), true );
		dl->AddText( ImVec2( fa.x + 4.0f, std::floor( fa.y + ( fh - lh ) * 0.5f ) ), c_text, preview.c_str( ) );
		dl->PopClipRect( );

		ImVec2 aa = ImVec2( fb.x - arrow_w - 2.0f, fa.y + 2.0f );
		ImVec2 ab = ImVec2( fb.x - 2.0f, fb.y - 2.0f );
		dl->AddRectFilled( aa, ab, c_face );
		draw_raised( dl, aa, ab );
		draw_down_arrow( dl, aa, ab, c_text );

		bool changed = false;
		ImGui::SetNextWindowPos( ImVec2( fa.x, fb.y ) );
		ImGui::SetNextWindowSize( ImVec2( fb.x - fa.x, 0.0f ) );
		push_popup_style( );
		if ( ImGui::BeginPopup( label ) )
		{
			ImVec2 pp = ImGui::GetWindowPos( );
			ImVec2 ps = ImGui::GetWindowSize( );
			ImDrawList* pdl = ImGui::GetWindowDrawList( );
			pdl->AddRect( pp, ImVec2( pp.x + ps.x, pp.y + ps.y ), c_black, 0.0f, 0, 1.0f );

			for ( int i = 0; i < count; i++ )
			{
				ImVec2 ip = ImGui::GetCursorScreenPos( );
				float iw = ImGui::GetContentRegionAvail( ).x;
				float ih = lh + 4.0f;
				ImGui::PushID( i );
				bool ihit = ImGui::InvisibleButton( "##mi", ImVec2( iw, ih ) );
				bool ihov = ImGui::IsItemHovered( );
				ImGui::PopID( );

				ImColor bg = ihov ? c_select : c_field_bg;
				ImColor fg = ihov ? c_select_text : c_text;
				pdl->AddRectFilled( ip, ImVec2( ip.x + iw, ip.y + ih ), bg );

				float cb = 11.0f;
				float cb_x = ip.x + 4.0f;
				float cb_y = std::floor( ip.y + ( ih - cb ) * 0.5f );
				ImVec2 cba( cb_x, cb_y );
				ImVec2 cbb( cb_x + cb, cb_y + cb );
				pdl->AddRectFilled( cba, cbb, c_field_bg );
				draw_sunken( pdl, cba, cbb );
				if ( selected[ i ] )
				{
					pdl->AddLine( ImVec2( cba.x + 1.0f, cba.y + 4.0f ), ImVec2( cba.x + 3.5f, cba.y + 7.0f ), c_text, 1.4f );
					pdl->AddLine( ImVec2( cba.x + 3.5f, cba.y + 7.0f ), ImVec2( cba.x + 8.0f, cba.y + 1.5f ), c_text, 1.4f );
				}

				pdl->AddText( ImVec2( cb_x + cb + 6.0f, std::floor( ip.y + ( ih - lh ) * 0.5f ) ), fg, items[ i ] );

				if ( ihit )
				{
					selected[ i ] = !selected[ i ];
					changed = true;
				}
			}
			ImGui::EndPopup( );
		}
		pop_popup_style( );

		return changed;
	}

	bool color_edit( const char* label, float col[ 4 ], bool alt_color, bool inline_layout, bool show_alpha )
	{
		static float s_clipboard[ 4 ] = { 0.0f, 0.0f, 0.0f, 1.0f };
		static bool s_clipboard_valid = false;

		float lh = ImGui::GetTextLineHeight( );
		float swatch_h = ( lh > 13.0f ? lh : 13.0f ) + 4.0f;
		float swatch_w = swatch_h;

		if ( inline_layout )
		{
			ImGui::SameLine( );
			float right_x = ImGui::GetContentRegionMax( ).x - swatch_w;

			if ( alt_color )
				right_x -= swatch_w + ImGui::GetStyle( ).ItemInnerSpacing.x;

			ImGui::SetCursorPosX( right_x );
		}

		ImVec2 pos = ImGui::GetCursorScreenPos( );

		ImGui::PushID( label );
		bool clicked = ImGui::InvisibleButton( "##ce", ImVec2( swatch_w, swatch_h ) );
		ImGui::OpenPopupOnItemClick( "##ce_menu", ImGuiPopupFlags_MouseButtonRight );

		if ( clicked )
			ImGui::OpenPopup( "##picker" );

		ImDrawList* dl = ImGui::GetWindowDrawList( );
		ImVec2 a = pos;
		ImVec2 b = ImVec2( pos.x + swatch_w, pos.y + swatch_h );

		ImColor c( col[ 0 ], col[ 1 ], col[ 2 ], col[ 3 ] );
		dl->AddRectFilled( ImVec2( a.x + 2.0f, a.y + 2.0f ), ImVec2( b.x - 2.0f, b.y - 2.0f ), c );
		draw_sunken( dl, a, b );

		bool changed = false;
		ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 8, 8 ) );
		if ( ImGui::BeginPopup( "##picker" ) )
		{
			const float sq_w = 128.0f;
			const float sq_h = 128.0f;
			const float bar_w = 18.0f;
			const float gap = 8.0f;

			ImVec2 sq_a = ImGui::GetCursorScreenPos( );
			ImGui::InvisibleButton( "##hsv_sq", ImVec2( sq_w, sq_h ) );
			bool sq_active = ImGui::IsItemActive( );
			ImVec2 sq_b( sq_a.x + sq_w, sq_a.y + sq_h );
			ImVec2 si_a( sq_a.x + 2.0f, sq_a.y + 2.0f );
			ImVec2 si_b( sq_b.x - 2.0f, sq_b.y - 2.0f );
			float si_w = si_b.x - si_a.x;
			float si_h = si_b.y - si_a.y;

			ImGui::SameLine( 0, gap );
			ImVec2 hue_a = ImGui::GetCursorScreenPos( );
			ImGui::InvisibleButton( "##hue_bar", ImVec2( bar_w, sq_h ) );
			bool hue_active = ImGui::IsItemActive( );
			ImVec2 hue_b( hue_a.x + bar_w, hue_a.y + sq_h );
			ImVec2 hi_a( hue_a.x + 2.0f, hue_a.y + 2.0f );
			ImVec2 hi_b( hue_b.x - 2.0f, hue_b.y - 2.0f );
			float hi_h = hi_b.y - hi_a.y;

			ImVec2 alp_a{ };
			ImVec2 alp_b{ };
			ImVec2 ai_a{ };
			ImVec2 ai_b{ };
			float ai_w = 0.0f;
			float ai_h = 0.0f;
			bool alp_active = false;
			if ( show_alpha )
			{
				ImGui::SetCursorScreenPos( ImVec2( sq_a.x, sq_b.y + gap ) );
				alp_a = ImGui::GetCursorScreenPos( );
				ImGui::InvisibleButton( "##alpha_bar", ImVec2( sq_w, bar_w ) );
				alp_active = ImGui::IsItemActive( );
				alp_b = ImVec2( alp_a.x + sq_w, alp_a.y + bar_w );
				ai_a = ImVec2( alp_a.x + 2.0f, alp_a.y + 2.0f );
				ai_b = ImVec2( alp_b.x - 2.0f, alp_b.y - 2.0f );
				ai_w = ai_b.x - ai_a.x;
				ai_h = ai_b.y - ai_a.y;
			}

			static float s_h = 0.0f, s_s = 0.0f, s_v = 0.0f;
			static float s_prev_r = -1.0f, s_prev_g = -1.0f, s_prev_b = -1.0f;

			if ( col[ 0 ] != s_prev_r || col[ 1 ] != s_prev_g || col[ 2 ] != s_prev_b )
			{
				float eh, es, ev;
				ImGui::ColorConvertRGBtoHSV( col[ 0 ], col[ 1 ], col[ 2 ], eh, es, ev );
				if ( es > 0.001f && ev > 0.001f )
					s_h = eh;
				s_s = es;
				s_v = ev;
			}

			if ( sq_active )
			{
				ImVec2 mp = ImGui::GetIO( ).MousePos;
				s_s = std::clamp( ( mp.x - si_a.x ) / si_w, 0.f, 1.f );
				s_v = std::clamp( 1.0f - ( mp.y - si_a.y ) / si_h, 0.f, 1.f );
				changed = true;
			}
			if ( hue_active )
			{
				ImVec2 mp = ImGui::GetIO( ).MousePos;
				float nh = ( mp.y - hi_a.y ) / hi_h;
				if ( nh < 0.0f )
					nh = 0.0f;
				if ( nh > 0.9999f )
					nh = 0.9999f;
				s_h = nh;
				changed = true;
			}
			if ( alp_active )
			{
				ImVec2 mp = ImGui::GetIO( ).MousePos;
				col[ 3 ] = std::clamp( ( mp.x - ai_a.x ) / ai_w, 0.f, 1.f );
				changed = true;
			}

			if ( sq_active || hue_active )
			{
				float nr, ng, nb;
				ImGui::ColorConvertHSVtoRGB( s_h, s_s, s_v, nr, ng, nb );
				col[ 0 ] = nr;
				col[ 1 ] = ng;
				col[ 2 ] = nb;
			}

			s_prev_r = col[ 0 ];
			s_prev_g = col[ 1 ];
			s_prev_b = col[ 2 ];

			ImDrawList* pdl = ImGui::GetWindowDrawList( );

			float hr, hg, hb;
			ImGui::ColorConvertHSVtoRGB( s_h, 1.0f, 1.0f, hr, hg, hb );
			ImColor hue_col( hr, hg, hb );
			pdl->AddRectFilledMultiColor( si_a, si_b, ImColor( 255, 255, 255 ), hue_col, ImColor( 0, 0, 0 ), ImColor( 0, 0, 0 ) );
			draw_sunken( pdl, sq_a, sq_b );

			float cx = si_a.x + s_s * si_w;
			float cy = si_a.y + ( 1.0f - s_v ) * si_h;
			pdl->AddCircle( ImVec2( cx, cy ), 4.0f, ImColor( 0, 0, 0 ), 12, 2.0f );
			pdl->AddCircle( ImVec2( cx, cy ), 4.0f, ImColor( 255, 255, 255 ), 12, 1.0f );

			ImColor hue_colors[ 7 ] = {
				ImColor( 255, 0, 0 ),
				ImColor( 255, 255, 0 ),
				ImColor( 0, 255, 0 ),
				ImColor( 0, 255, 255 ),
				ImColor( 0, 0, 255 ),
				ImColor( 255, 0, 255 ),
				ImColor( 255, 0, 0 ),
			};
			float seg_h = hi_h / 6.0f;
			for ( int i = 0; i < 6; i++ )
			{
				ImVec2 ga( hi_a.x, hi_a.y + i * seg_h );
				ImVec2 gb( hi_b.x, hi_a.y + ( i + 1 ) * seg_h );
				pdl->AddRectFilledMultiColor( ga, gb, hue_colors[ i ], hue_colors[ i ], hue_colors[ i + 1 ], hue_colors[ i + 1 ] );
			}
			draw_sunken( pdl, hue_a, hue_b );

			float hy = hi_a.y + s_h * hi_h;
			pdl->AddLine( ImVec2( hue_a.x - 2.0f, hy ), ImVec2( hue_b.x + 1.0f, hy ), ImColor( 0, 0, 0 ), 1.0f );
			pdl->AddLine( ImVec2( hue_a.x - 2.0f, hy + 1.0f ), ImVec2( hue_b.x + 1.0f, hy + 1.0f ), ImColor( 255, 255, 255 ), 1.0f );

			if ( show_alpha )
			{
				int cbs = 4;
				for ( int yy = 0; yy < static_cast< int >( ai_h ); yy += cbs )
				{
					for ( int xx = 0; xx < static_cast< int >( ai_w ); xx += cbs )
					{
						bool dark = ( ( xx / cbs ) + ( yy / cbs ) ) & 1;
						ImColor cbg = dark ? ImColor( 102, 102, 102 ) : ImColor( 204, 204, 204 );
						float rx = ai_a.x + static_cast< float >( xx + cbs );
						if ( rx > ai_b.x )
							rx = ai_b.x;
						float ry = ai_a.y + static_cast< float >( yy + cbs );
						if ( ry > ai_b.y )
							ry = ai_b.y;
						pdl->AddRectFilled( ImVec2( ai_a.x + static_cast< float >( xx ), ai_a.y + static_cast< float >( yy ) ), ImVec2( rx, ry ), cbg );
					}
				}
				ImColor co_opaque( col[ 0 ], col[ 1 ], col[ 2 ] );
				ImColor co_clear( col[ 0 ], col[ 1 ], col[ 2 ], 0.0f );
				pdl->AddRectFilledMultiColor( ai_a, ai_b, co_clear, co_opaque, co_opaque, co_clear );
				draw_sunken( pdl, alp_a, alp_b );

				float ax = ai_a.x + col[ 3 ] * ai_w;
				pdl->AddLine( ImVec2( ax, alp_a.y - 2.0f ), ImVec2( ax, alp_b.y + 1.0f ), ImColor( 0, 0, 0 ), 1.0f );
				pdl->AddLine( ImVec2( ax + 1.0f, alp_a.y - 2.0f ), ImVec2( ax + 1.0f, alp_b.y + 1.0f ), ImColor( 255, 255, 255 ), 1.0f );
			}

			ImVec2 pp = ImGui::GetWindowPos( );
			ImVec2 ps = ImGui::GetWindowSize( );
			pdl->AddRect( pp, ImVec2( pp.x + ps.x, pp.y + ps.y ), c_black, 0.0f, 0, 1.0f );

			ImGui::EndPopup( );
		}
		ImGui::PopStyleVar( );

		push_popup_style( );
		ImGui::SetNextWindowSize( ImVec2( 72.0f, 0.0f ) );
		if ( ImGui::BeginPopup( "##ce_menu" ) )
		{
			ImDrawList* pdl = ImGui::GetWindowDrawList( );

			const char* items[] = { "Copy", "Paste" };
			float iw = ImGui::GetContentRegionAvail( ).x;
			float ih = lh + 4.0f;
			for ( int i = 0; i < 2; i++ )
			{
				ImVec2 ip = ImGui::GetCursorScreenPos( );
				ImGui::PushID( i );
				bool ihit = ImGui::InvisibleButton( "##cei", ImVec2( iw, ih ) );
				bool ihov = ImGui::IsItemHovered( );
				ImGui::PopID( );

				ImColor bg = ihov ? c_select : c_field_bg;
				ImColor fg = ihov ? c_select_text : c_text;
				pdl->AddRectFilled( ip, ImVec2( ip.x + iw, ip.y + ih ), bg );
				pdl->AddText( ImVec2( ip.x + 8.0f, std::floor( ip.y + ( ih - lh ) * 0.5f ) ), fg, items[ i ] );

				if ( ihit )
				{
					if ( i == 0 )
					{
						s_clipboard[ 0 ] = col[ 0 ];
						s_clipboard[ 1 ] = col[ 1 ];
						s_clipboard[ 2 ] = col[ 2 ];
						s_clipboard[ 3 ] = col[ 3 ];
						s_clipboard_valid = true;
					}
					else if ( s_clipboard_valid )
					{
						col[ 0 ] = s_clipboard[ 0 ];
						col[ 1 ] = s_clipboard[ 1 ];
						col[ 2 ] = s_clipboard[ 2 ];
						col[ 3 ] = s_clipboard[ 3 ];
						changed = true;
					}
					ImGui::CloseCurrentPopup( );
				}
			}

			ImVec2 pp = ImGui::GetWindowPos( );
			ImVec2 ps = ImGui::GetWindowSize( );
			pdl->AddRect( pp, ImVec2( pp.x + ps.x, pp.y + ps.y ), c_black, 0.0f, 0, 1.0f );

			ImGui::EndPopup( );
		}
		pop_popup_style( );

		ImGui::PopID( );

		return changed;
	}

	ImGuiKey vk_to_imgui_key( int vk )
	{
		switch ( vk )
		{
			case VK_LBUTTON: return ImGuiKey_MouseLeft;
			case VK_RBUTTON: return ImGuiKey_MouseRight;
			case VK_MBUTTON: return ImGuiKey_MouseMiddle;
			case VK_XBUTTON1: return ImGuiKey_MouseX1;
			case VK_XBUTTON2: return ImGuiKey_MouseX2;
			case VK_BACK: return ImGuiKey_Backspace;
			case VK_TAB: return ImGuiKey_Tab;
			case VK_RETURN: return ImGuiKey_Enter;
			case VK_SHIFT: return ImGuiKey_LeftShift;
			case VK_CONTROL: return ImGuiKey_LeftCtrl;
			case VK_MENU: return ImGuiKey_LeftAlt;
			case VK_PAUSE: return ImGuiKey_Pause;
			case VK_CAPITAL: return ImGuiKey_CapsLock;
			case VK_ESCAPE: return ImGuiKey_Escape;
			case VK_SPACE: return ImGuiKey_Space;
			case VK_PRIOR: return ImGuiKey_PageUp;
			case VK_NEXT: return ImGuiKey_PageDown;
			case VK_END: return ImGuiKey_End;
			case VK_HOME: return ImGuiKey_Home;
			case VK_LEFT: return ImGuiKey_LeftArrow;
			case VK_UP: return ImGuiKey_UpArrow;
			case VK_RIGHT: return ImGuiKey_RightArrow;
			case VK_DOWN: return ImGuiKey_DownArrow;
			case VK_SNAPSHOT: return ImGuiKey_PrintScreen;
			case VK_INSERT: return ImGuiKey_Insert;
			case VK_DELETE: return ImGuiKey_Delete;
			case VK_NUMPAD0: return ImGuiKey_Keypad0;
			case VK_NUMPAD1: return ImGuiKey_Keypad1;
			case VK_NUMPAD2: return ImGuiKey_Keypad2;
			case VK_NUMPAD3: return ImGuiKey_Keypad3;
			case VK_NUMPAD4: return ImGuiKey_Keypad4;
			case VK_NUMPAD5: return ImGuiKey_Keypad5;
			case VK_NUMPAD6: return ImGuiKey_Keypad6;
			case VK_NUMPAD7: return ImGuiKey_Keypad7;
			case VK_NUMPAD8: return ImGuiKey_Keypad8;
			case VK_NUMPAD9: return ImGuiKey_Keypad9;
			case VK_MULTIPLY: return ImGuiKey_KeypadMultiply;
			case VK_ADD: return ImGuiKey_KeypadAdd;
			case VK_SUBTRACT: return ImGuiKey_KeypadSubtract;
			case VK_DECIMAL: return ImGuiKey_KeypadDecimal;
			case VK_DIVIDE: return ImGuiKey_KeypadDivide;
			case VK_F1: return ImGuiKey_F1;
			case VK_F2: return ImGuiKey_F2;
			case VK_F3: return ImGuiKey_F3;
			case VK_F4: return ImGuiKey_F4;
			case VK_F5: return ImGuiKey_F5;
			case VK_F6: return ImGuiKey_F6;
			case VK_F7: return ImGuiKey_F7;
			case VK_F8: return ImGuiKey_F8;
			case VK_F9: return ImGuiKey_F9;
			case VK_F10: return ImGuiKey_F10;
			case VK_F11: return ImGuiKey_F11;
			case VK_F12: return ImGuiKey_F12;
			case VK_NUMLOCK: return ImGuiKey_NumLock;
			case VK_SCROLL: return ImGuiKey_ScrollLock;
			case VK_LSHIFT: return ImGuiKey_LeftShift;
			case VK_RSHIFT: return ImGuiKey_RightShift;
			case VK_LCONTROL: return ImGuiKey_LeftCtrl;
			case VK_RCONTROL: return ImGuiKey_RightCtrl;
			case VK_LMENU: return ImGuiKey_LeftAlt;
			case VK_RMENU: return ImGuiKey_RightAlt;
			case VK_OEM_1: return ImGuiKey_Semicolon;
			case VK_OEM_PLUS: return ImGuiKey_Equal;
			case VK_OEM_COMMA: return ImGuiKey_Comma;
			case VK_OEM_MINUS: return ImGuiKey_Minus;
			case VK_OEM_PERIOD: return ImGuiKey_Period;
			case VK_OEM_2: return ImGuiKey_Slash;
			case VK_OEM_3: return ImGuiKey_GraveAccent;
			case VK_OEM_4: return ImGuiKey_LeftBracket;
			case VK_OEM_5: return ImGuiKey_Backslash;
			case VK_OEM_6: return ImGuiKey_RightBracket;
			case VK_OEM_7: return ImGuiKey_Apostrophe;
			default:
				if ( vk >= '0' && vk <= '9' ) return static_cast< ImGuiKey >( ImGuiKey_0 + ( vk - '0' ) );
				if ( vk >= 'A' && vk <= 'Z' ) return static_cast< ImGuiKey >( ImGuiKey_A + ( vk - 'A' ) );
				return ImGuiKey_None;
		}
	}

	std::unordered_map< int, const char* > keybind_name_map{
		{ 0x01, "Mouse1" },
		{ 0x02, "Mouse2" },
		{ 0x04, "Mouse3" },
		{ 0x05, "Mouse4" },
		{ 0x06, "Mouse5" },
		{ 0x08, "Backspace" },
		{ 0x09, "Tab" },
		{ 0x0D, "Enter" },
		{ 0x10, "Shift" },
		{ 0x11, "Ctrl" },
		{ 0x12, "Alt" },
		{ 0x13, "Pause" },
		{ 0x14, "Caps Lock" },
		{ 0x1B, "Escape" },
		{ 0x20, "Space" },
		{ 0x21, "Page Up" },
		{ 0x22, "Page Down" },
		{ 0x23, "End" },
		{ 0x24, "Home" },
		{ 0x25, "Left" },
		{ 0x26, "Up" },
		{ 0x27, "Right" },
		{ 0x28, "Down" },
		{ 0x2C, "Print Screen" },
		{ 0x2D, "Insert" },
		{ 0x2E, "Delete" },
		{ 0x30, "0" },
		{ 0x31, "1" },
		{ 0x32, "2" },
		{ 0x33, "3" },
		{ 0x34, "4" },
		{ 0x35, "5" },
		{ 0x36, "6" },
		{ 0x37, "7" },
		{ 0x38, "8" },
		{ 0x39, "9" },
		{ 0x41, "A" },
		{ 0x42, "B" },
		{ 0x43, "C" },
		{ 0x44, "D" },
		{ 0x45, "E" },
		{ 0x46, "F" },
		{ 0x47, "G" },
		{ 0x48, "H" },
		{ 0x49, "I" },
		{ 0x4A, "J" },
		{ 0x4B, "K" },
		{ 0x4C, "L" },
		{ 0x4D, "M" },
		{ 0x4E, "N" },
		{ 0x4F, "O" },
		{ 0x50, "P" },
		{ 0x51, "Q" },
		{ 0x52, "R" },
		{ 0x53, "S" },
		{ 0x54, "T" },
		{ 0x55, "U" },
		{ 0x56, "V" },
		{ 0x57, "W" },
		{ 0x58, "X" },
		{ 0x59, "Y" },
		{ 0x5A, "Z" },
		{ 0x60, "Num 0" },
		{ 0x61, "Num 1" },
		{ 0x62, "Num 2" },
		{ 0x63, "Num 3" },
		{ 0x64, "Num 4" },
		{ 0x65, "Num 5" },
		{ 0x66, "Num 6" },
		{ 0x67, "Num 7" },
		{ 0x68, "Num 8" },
		{ 0x69, "Num 9" },
		{ 0x6A, "Num *" },
		{ 0x6B, "Num +" },
		{ 0x6D, "Num -" },
		{ 0x6E, "Num ." },
		{ 0x6F, "Num /" },
		{ 0x70, "F1" },
		{ 0x71, "F2" },
		{ 0x72, "F3" },
		{ 0x73, "F4" },
		{ 0x74, "F5" },
		{ 0x75, "F6" },
		{ 0x76, "F7" },
		{ 0x77, "F8" },
		{ 0x78, "F9" },
		{ 0x79, "F10" },
		{ 0x7A, "F11" },
		{ 0x7B, "F12" },
		{ 0x90, "Num Lock" },
		{ 0x91, "Scroll Lock" },
		{ 0xA0, "LShift" },
		{ 0xA1, "RShift" },
		{ 0xA2, "LCtrl" },
		{ 0xA3, "RCtrl" },
		{ 0xA4, "LAlt" },
		{ 0xA5, "RAlt" },
		{ 0xBA, ";" },
		{ 0xBB, "=" },
		{ 0xBC, "," },
		{ 0xBD, "-" },
		{ 0xBE, "." },
		{ 0xBF, "/" },
		{ 0xC0, "`" },
		{ 0xDB, "[" },
		{ 0xDC, "\\" },
		{ 0xDD, "]" },
		{ 0xDE, "'" },
	};

	bool keybind( const char* label, int& key, int& mode )
	{
		static const char* waiting_for = nullptr;
		static bool awaiting_release = false;

		ImGui::PushID( label );

		char display[ 32 ];
		strcpy_s( display, "None" );

		if ( waiting_for == label )
		{
			strcpy_s( display, "..." );

			if ( awaiting_release )
			{
				bool any_down = false;
				for ( const auto& kv : keybind_name_map )
				{
					ImGuiKey imgui_key = vk_to_imgui_key( kv.first );
					if ( imgui_key != ImGuiKey_None && ImGui::IsKeyDown( imgui_key ) )
					{
						any_down = true;
						break;
					}
				}

				if ( !any_down )
					awaiting_release = false;
			}
			else
			{
				for ( const auto& kv : keybind_name_map )
				{
					int k = kv.first;
					ImGuiKey imgui_key = vk_to_imgui_key( k );
					if ( imgui_key != ImGuiKey_None && ImGui::IsKeyDown( imgui_key ) )
					{
						if ( k == VK_ESCAPE )
							key = 0;
						else
							key = k;

						waiting_for = nullptr;
						break;
					}
				}
			}
		}
		else if ( key > 0 )
		{
			auto it = keybind_name_map.find( key );
			if ( it != keybind_name_map.end( ) )
				sprintf_s( display, "%s", it->second );
			else
				sprintf_s( display, "VK 0x%02X", key );
		}

		char btn_label[ 64 ];
		sprintf_s( btn_label, "[%s]##kb", display );

		ImVec2 ts = ImGui::CalcTextSize( btn_label, visible_end( btn_label ) );
		float bw = ts.x + 6.0f;
		float lh = ImGui::GetTextLineHeight( );
		float bh = ( lh > 13.0f ? lh : 13.0f ) + 4.0f;

		ImGui::SameLine( );
		float right_x = ImGui::GetContentRegionMax( ).x - bw;
		ImGui::SetCursorPosX( right_x );

		if ( button( btn_label, ImVec2( bw, bh ) ) )
		{
			waiting_for = label;
			awaiting_release = true;
		}

		ImGui::OpenPopupOnItemClick( "##kb_mode", ImGuiPopupFlags_MouseButtonRight );

		push_popup_style( );
		ImGui::SetNextWindowSize( ImVec2( 72.0f, 0.0f ) );
		if ( ImGui::BeginPopup( "##kb_mode" ) )
		{
			ImDrawList* pdl = ImGui::GetWindowDrawList( );

			const char* modes[] = { "Hold", "Toggle" };
			float iw = ImGui::GetContentRegionAvail( ).x;
			float ih = lh + 4.0f;
			for ( int i = 0; i < 2; i++ )
			{
				ImVec2 ip = ImGui::GetCursorScreenPos( );
				ImGui::PushID( i );
				bool ihit = ImGui::InvisibleButton( "##kmi", ImVec2( iw, ih ) );
				bool ihov = ImGui::IsItemHovered( );
				ImGui::PopID( );

				ImColor bg = ihov ? c_select : c_field_bg;
				ImColor fg = ihov ? c_select_text : c_text;
				pdl->AddRectFilled( ip, ImVec2( ip.x + iw, ip.y + ih ), bg );

				float dot_cx = ip.x + 8.0f;
				float dot_cy = std::floor( ip.y + ih * 0.5f );
				if ( mode == i )
					pdl->AddCircleFilled( ImVec2( dot_cx, dot_cy ), 2.5f, fg );

				pdl->AddText( ImVec2( ip.x + 16.0f, std::floor( ip.y + ( ih - lh ) * 0.5f ) ), fg, modes[ i ] );

				if ( ihit )
				{
					mode = i;
					ImGui::CloseCurrentPopup( );
				}
			}

			ImVec2 pp = ImGui::GetWindowPos( );
			ImVec2 ps = ImGui::GetWindowSize( );
			pdl->AddRect( pp, ImVec2( pp.x + ps.x, pp.y + ps.y ), c_black, 0.0f, 0, 1.0f );

			ImGui::EndPopup( );
		}
		pop_popup_style( );

		ImGui::PopID( );
		return waiting_for == nullptr && key > 0;
	}

	void begin_panel( const char* id, ImVec2 size )
	{
		ImVec2 pos = ImGui::GetCursorScreenPos( );
		ImDrawList* parent_dl = ImGui::GetWindowDrawList( );

		parent_dl->AddRectFilled( pos, ImVec2( pos.x + size.x, pos.y + size.y ), c_face );
		draw_sunken( parent_dl, pos, ImVec2( pos.x + size.x, pos.y + size.y ) );

		ImGui::PushStyleColor( ImGuiCol_ChildBg, ImColor( 0, 0, 0, 0 ).Value );
		ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 12, 10 ) );
		ImGui::BeginChild( id, size, ImGuiChildFlags_AlwaysUseWindowPadding );
	}

	void end_panel( )
	{
		ImGui::EndChild( );
		ImGui::PopStyleVar( );
		ImGui::PopStyleColor( );
	}

	tab_layout tabs_and_page( const char* const items[], int count, int* current, ImVec2 size )
	{
		ImVec2 pos = ImGui::GetCursorScreenPos( );
		float tab_h = 22.0f;
		float page_top = pos.y + tab_h - 2.0f;

		ImVec2 page_min( pos.x, page_top );
		ImVec2 page_max( pos.x + size.x, pos.y + size.y );

		ImDrawList* dl = ImGui::GetWindowDrawList( );

		dl->AddRectFilled( page_min, page_max, c_face );
		draw_raised( dl, page_min, page_max );

		float x = pos.x + 6.0f;
		for ( int i = 0; i < count; i++ )
		{
			bool sel = ( i == *current );
			ImVec2 ts = ImGui::CalcTextSize( items[ i ] );
			float tw = ts.x + 24.0f;
			float top = sel ? pos.y : pos.y + 2.0f;
			float bot = page_top + ( sel ? 2.0f : 0.0f );
			ImVec2 ta = ImVec2( x, top );
			ImVec2 tb = ImVec2( x + tw, bot );

			ImGui::SetCursorScreenPos( ta );
			ImGui::PushID( i );
			if ( ImGui::InvisibleButton( "##tab", ImVec2( tw, tb.y - ta.y ) ) )
				*current = i;
			ImGui::PopID( );

			dl->AddRectFilled( ta, tb, c_face );

			float tw_px = tb.x - ta.x;
			float th_px = tb.y - ta.y;
			px( dl, ta.x + 1.0f, ta.y, tw_px - 2.0f, 1.0f, c_white );
			px( dl, ta.x, ta.y + 1.0f, 1.0f, 1.0f, c_white );
			px( dl, ta.x, ta.y + 1.0f, 1.0f, th_px - 1.0f, c_white );
			px( dl, tb.x - 1.0f, ta.y + 1.0f, 1.0f, th_px - 1.0f, c_black );
			px( dl, tb.x - 2.0f, ta.y + 1.0f, 1.0f, th_px - 1.0f, c_shadow );
			px( dl, tb.x - 1.0f, ta.y, 1.0f, 1.0f, c_black );

			float tx = std::floor( ta.x + ( tw - ts.x ) * 0.5f );
			float ty = std::floor( ta.y + ( th_px - ts.y ) * 0.5f );
			if ( !sel )
				ty += 1.0f;
			dl->AddText( ImVec2( tx, ty ), c_text, items[ i ] );

			x += tw - 1.0f;
		}

		tab_layout L;
		L.page_min = page_min;
		L.page_max = page_max;
		L.content_min = ImVec2( page_min.x + 8.0f, page_min.y + 8.0f );
		L.content_max = ImVec2( page_max.x - 8.0f, page_max.y - 8.0f );
		return L;
	}

	menu_bar_layout menu_bar( const menu_definition* definitions, int count, ImVec2 area_min, ImVec2 area_max, int* open_menu )
	{
		menu_bar_layout L{ };
		float lh = ImGui::GetTextLineHeight( );
		float bar_h = lh + 6.0f;
		const float pad_x = 8.0f;

		if ( *open_menu < 0 || *open_menu >= count )
			*open_menu = -1;

		bool alive = false;
		if ( *open_menu >= 0 )
		{
			ImGui::PushID( *open_menu );
			alive = ImGui::IsPopupOpen( "##menu" );
			ImGui::PopID( );
		}

		int hovered_index = -1;
		int clicked_index = -1;
		float x = area_min.x + 2.0f;

		for ( int i = 0; i < count; i++ )
		{
			ImVec2 ts = ImGui::CalcTextSize( definitions[ i ].title );
			float w = ts.x + pad_x * 2.0f;
			ImVec2 item_a( x, area_min.y );
			ImVec2 item_b( x + w, area_min.y + bar_h );

			if ( ImGui::IsMouseHoveringRect( item_a, item_b, false ) )
			{
				hovered_index = i;
				if ( ImGui::IsMouseClicked( 0 ) )
					clicked_index = i;
			}

			x += w;
		}

		bool open_request = false;
		if ( clicked_index >= 0 )
		{
			if ( *open_menu == clicked_index )
			{
				*open_menu = -1;
				alive = false;
			}
			else
			{
				*open_menu = clicked_index;
				open_request = true;
			}
		}
		else if ( alive && *open_menu >= 0 && hovered_index >= 0 && hovered_index != *open_menu )
		{
			*open_menu = hovered_index;
			open_request = true;
		}
		else if ( !alive )
		{
			*open_menu = -1;
		}

		if ( open_request && *open_menu >= 0 )
		{
			ImGui::PushID( *open_menu );
			ImGui::OpenPopup( "##menu" );
			ImGui::PopID( );
		}

		ImDrawList* dl = ImGui::GetWindowDrawList( );
		dl->AddRectFilled( area_min, ImVec2( area_max.x, area_min.y + bar_h ), c_face );

		float active_x = 0.0f;
		x = area_min.x + 2.0f;

		for ( int i = 0; i < count; i++ )
		{
			const char* title = definitions[ i ].title;
			ImVec2 ts = ImGui::CalcTextSize( title );
			float w = ts.x + pad_x * 2.0f;
			ImVec2 item_a( x, area_min.y );
			ImVec2 item_b( x + w, area_min.y + bar_h );

			if ( *open_menu == i )
			{
				active_x = x;
				dl->AddRectFilled( item_a, item_b, c_face );
				draw_raised( dl, item_a, item_b );
			}

			draw_mnemonic_text( dl, ImVec2( std::floor( x + pad_x ), std::floor( area_min.y + ( bar_h - lh ) * 0.5f ) ), c_text, title, lh );

			x += w;
		}

		if ( *open_menu >= 0 )
		{
			int menu_index = *open_menu;
			const menu_definition& def = definitions[ menu_index ];

			float popup_w = 120.0f;
			for ( int i = 0; i < def.entry_count; i++ )
			{
				if ( def.entries[ i ].label == nullptr )
					continue;

				float tw = ImGui::CalcTextSize( def.entries[ i ].label ).x + 16.0f + ( def.entries[ i ].checkable ? 10.0f : 0.0f );
				if ( tw > popup_w )
					popup_w = tw;
			}

			ImGui::PushID( menu_index );
			ImGui::SetNextWindowPos( ImVec2( active_x, area_min.y + bar_h ) );
			ImGui::SetNextWindowSize( ImVec2( popup_w, 0.0f ) );
			ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 3.0f, 3.0f ) );
			ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 0.0f, 0.0f ) );
			ImGui::PushStyleColor( ImGuiCol_PopupBg, c_face.Value );

			if ( ImGui::BeginPopup( "##menu" ) )
			{
				ImDrawList* pdl = ImGui::GetWindowDrawList( );

				for ( int i = 0; i < def.entry_count; i++ )
				{
					const menu_entry& entry = def.entries[ i ];
					const char* label = entry.label;
					ImVec2 ip = ImGui::GetCursorScreenPos( );
					float iw = ImGui::GetContentRegionAvail( ).x;

					if ( label == nullptr )
					{
						ImGui::Dummy( ImVec2( iw, 7.0f ) );
						px( pdl, ip.x + 4.0f, ip.y + 3.0f, iw - 8.0f, 1.0f, c_shadow );
						px( pdl, ip.x + 4.0f, ip.y + 4.0f, iw - 8.0f, 1.0f, c_white );
						continue;
					}

					float ih = lh + 4.0f;
					ImGui::PushID( i );
					bool ihit = ImGui::InvisibleButton( "##mi", ImVec2( iw, ih ) );
					bool ihov = entry.enabled && ImGui::IsItemHovered( );
					ImGui::PopID( );

					ImColor bg = ihov ? c_select : c_face;
					ImColor fg = !entry.enabled ? c_disabled : ( ihov ? c_select_text : c_text );
					pdl->AddRectFilled( ip, ImVec2( ip.x + iw, ip.y + ih ), bg );
					const float mid_y = std::floor( ip.y + ih * 0.5f );
					if ( entry.checkable )
					{
						if ( entry.checked )
						{
							pdl->AddLine( ImVec2( ip.x + 5.0f, mid_y ), ImVec2( ip.x + 7.5f, mid_y + 2.5f ), fg, 1.4f );
							pdl->AddLine( ImVec2( ip.x + 7.5f, mid_y + 2.5f ), ImVec2( ip.x + 12.0f, mid_y - 3.0f ), fg, 1.4f );
						}
						pdl->AddText( ImVec2( ip.x + 18.0f, std::floor( ip.y + ( ih - lh ) * 0.5f ) ), fg, label );
					}
					else
					{
						pdl->AddText( ImVec2( ip.x + 8.0f, std::floor( ip.y + ( ih - lh ) * 0.5f ) ), fg, label );
					}

					if ( ihit && entry.enabled )
					{
						L.activated_menu = menu_index;
						L.activated_item = i;
						*open_menu = -1;
						ImGui::CloseCurrentPopup( );
					}
				}

				ImVec2 pp = ImGui::GetWindowPos( );
				ImVec2 ps = ImGui::GetWindowSize( );
				draw_raised( pdl, pp, ImVec2( pp.x + ps.x, pp.y + ps.y ) );

				ImGui::EndPopup( );
			}
			else
			{
				*open_menu = -1;
			}

			ImGui::PopStyleColor( );
			ImGui::PopStyleVar( 2 );
			ImGui::PopID( );
		}

		L.content_min = ImVec2( area_min.x, area_min.y + bar_h + 2.0f );
		L.content_max = area_max;
		return L;
	}

	enum chrome_glyph
	{
		glyph_minimize,
		glyph_maximize,
		glyph_restore,
		glyph_close,
	};

	bool chrome_button( ImDrawList* dl, const char* id, ImVec2 a, ImVec2 b, chrome_glyph glyph )
	{
		ImGui::SetCursorScreenPos( a );
		ImGui::PushID( id );
		const bool clicked = ImGui::InvisibleButton( "##chrome_btn", ImVec2( b.x - a.x, b.y - a.y ) );
		const bool held = ImGui::IsItemActive( );
		const bool hovered = ImGui::IsItemHovered( );
		ImGui::PopID( );

		dl->AddRectFilled( a, b, c_face );

		const bool pressed = held && hovered;
		if ( pressed )
			draw_sunken( dl, a, b );
		else
			draw_raised( dl, a, b );

		const float ox = pressed ? 1.0f : 0.0f;
		const float oy = pressed ? 1.0f : 0.0f;

		switch ( glyph )
		{
			case glyph_minimize:
			{
				px( dl, a.x + ox + 4.0f, a.y + oy + ( b.y - a.y ) - 5.0f, 6.0f, 2.0f, c_text );
				break;
			}
			case glyph_maximize:
			{
				const float x = a.x + ox + 4.0f;
				const float y = a.y + oy + 3.0f;
				px( dl, x, y, 8.0f, 2.0f, c_text );
				px( dl, x, y, 1.0f, 8.0f, c_text );
				px( dl, x + 7.0f, y, 1.0f, 8.0f, c_text );
				px( dl, x, y + 7.0f, 8.0f, 1.0f, c_text );
				break;
			}
			case glyph_restore:
			{
				const float x = a.x + ox + 3.0f;
				const float y = a.y + oy + 2.0f;
				px( dl, x + 2.0f, y, 6.0f, 1.0f, c_text );
				px( dl, x + 7.0f, y, 1.0f, 5.0f, c_text );
				px( dl, x + 2.0f, y, 1.0f, 3.0f, c_text );
				px( dl, x, y + 2.0f, 7.0f, 1.0f, c_text );
				px( dl, x, y + 2.0f, 1.0f, 6.0f, c_text );
				px( dl, x, y + 7.0f, 8.0f, 1.0f, c_text );
				px( dl, x + 7.0f, y + 2.0f, 1.0f, 5.0f, c_text );
				break;
			}
			case glyph_close:
			{
				const float ix = 4.0f + ox;
				const float iy = 3.0f + oy;
				dl->AddLine( ImVec2( a.x + ix, a.y + iy ), ImVec2( b.x - ix, b.y - iy ), c_text, 1.4f );
				dl->AddLine( ImVec2( b.x - ix, a.y + iy ), ImVec2( a.x + ix, b.y - iy ), c_text, 1.4f );
				break;
			}
		}

		return clicked;
	}

	window_layout draw_chrome( const char* title, bool maximized )
	{
		ImVec2 wp = ImGui::GetWindowPos( );
		ImVec2 ws = ImGui::GetWindowSize( );
		ImDrawList* dl = ImGui::GetWindowDrawList( );

		ImVec2 wmin = wp;
		ImVec2 wmax = ImVec2( wp.x + ws.x, wp.y + ws.y );

		dl->AddRectFilled( wmin, wmax, c_face );
		draw_raised( dl, wmin, wmax );

		float tb_h = 18.0f;
		ImVec2 tba = ImVec2( wp.x + 3.0f, wp.y + 3.0f );
		ImVec2 tbb = ImVec2( wp.x + ws.x - 3.0f, wp.y + 3.0f + tb_h );
		dl->AddRectFilledMultiColor( tba, tbb, c_navy, c_navy2, c_navy2, c_navy );

		float lh = ImGui::GetTextLineHeight( );
		float title_x = tba.x + 4.0f;
		const app_icon_view_t icon = get_app_icon( );
		if ( icon.m_texture != 0 && icon.m_width > 0 && icon.m_height > 0 )
		{
			const float icon_box = 16.0f;
			const float scale_x = icon_box / static_cast< float >( icon.m_width );
			const float scale_y = icon_box / static_cast< float >( icon.m_height );
			const float scale = scale_x < scale_y ? scale_x : scale_y;
			const float icon_w = static_cast< float >( icon.m_width ) * scale;
			const float icon_h = static_cast< float >( icon.m_height ) * scale;
			const ImVec2 icon_a( std::floor( tba.x + 4.0f + ( icon_box - icon_w ) * 0.5f ), std::floor( tba.y + ( tb_h - icon_h ) * 0.5f ) );
			dl->AddImage( ImTextureRef( icon.m_texture ), icon_a, ImVec2( icon_a.x + icon_w, icon_a.y + icon_h ) );
			title_x += icon_box + 4.0f;
		}

		dl->AddText( ImVec2( title_x, std::floor( tba.y + ( tb_h - lh ) * 0.5f ) ), c_white_text, title );

		const float btn_w = 16.0f;
		const float btn_h = tb_h - 4.0f;
		const float btn_gap = 2.0f;

		const ImVec2 close_b = ImVec2( tbb.x - 2.0f, tba.y + 2.0f + btn_h );
		const ImVec2 close_a = ImVec2( close_b.x - btn_w, tba.y + 2.0f );
		const ImVec2 max_a = ImVec2( close_a.x - btn_gap - btn_w, close_a.y );
		const ImVec2 max_b = ImVec2( max_a.x + btn_w, close_b.y );
		const ImVec2 min_a = ImVec2( max_a.x - btn_gap - btn_w, close_a.y );
		const ImVec2 min_b = ImVec2( min_a.x + btn_w, close_b.y );

		window_layout L{ };
		L.minimize_clicked = chrome_button( dl, "##win95_min", min_a, min_b, glyph_minimize );
		L.maximize_clicked = chrome_button( dl, "##win95_max", max_a, max_b, maximized ? glyph_restore : glyph_maximize );
		L.close_clicked = chrome_button( dl, "##win95_close", close_a, close_b, glyph_close );

		const ImVec2 drag_a = tba;
		const ImVec2 drag_b = ImVec2( min_a.x - 2.0f, tbb.y );
		const bool drag_hov = ImGui::IsMouseHoveringRect( drag_a, drag_b, false );
		if ( drag_hov && ImGui::IsMouseClicked( 0 ) && ImGui::IsWindowHovered( ) )
			L.drag_started = true;

		if ( !maximized )
		{
			float gx = wp.x + ws.x - 14.0f;
			float gy = wp.y + ws.y - 14.0f;
			for ( int i = 0; i < 3; i++ )
			{
				for ( int j = 0; j <= i; j++ )
				{
					float dx = gx + static_cast< float >( ( 2 - i ) * 4 + j * 4 );
					float dy = gy + static_cast< float >( i * 4 );
					px( dl, dx, dy, 2.0f, 2.0f, c_white );
					px( dl, dx + 1.0f, dy + 1.0f, 1.0f, 1.0f, c_shadow );
				}
			}

			const ImVec2 grip_a( wp.x + ws.x - 18.0f, wp.y + ws.y - 18.0f );
			const ImVec2 grip_b( wp.x + ws.x - 3.0f, wp.y + ws.y - 3.0f );
			if ( ImGui::IsMouseHoveringRect( grip_a, grip_b, false ) )
			{
				ImGui::SetMouseCursor( ImGuiMouseCursor_ResizeNWSE );
				if ( ImGui::IsMouseClicked( 0 ) && ImGui::IsWindowHovered( ) )
					L.resize_started = true;
			}
		}

		L.content_min = ImVec2( wp.x + 4.0f, tbb.y + 2.0f );
		L.content_max = ImVec2( wp.x + ws.x - 4.0f, wp.y + ws.y - 4.0f );
		return L;

	}
}
