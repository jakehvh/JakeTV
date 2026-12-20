#pragma once

#include <d3d11.h>
#pragma comment( lib, "d3d11.lib" )

#include <functional>
#include <dwmapi.h>

#include "../imgui/imgui.h"
#include "../imgui/imgui_internal.h"
#include "../imgui/imgui_impl_win32.h"
#include "../imgui/imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler( HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam );

namespace jaketv
{
	class d3d11_window
	{
	public:
		d3d11_window( ) = default;
		~d3d11_window( );

		bool create( HINSTANCE instance, const wchar_t* window_class, const wchar_t* window_name, int width = 800, int height = 600 );
		void destroy( );
		void run( const std::function< void( ) >& callback );

		void close( );
		void minimize( );
		void toggle_maximize( );
		void set_fullscreen( bool fullscreen );
		void set_topmost( bool topmost );
		void begin_drag( );
		void begin_resize( );

		bool is_maximized( ) const
		{
			return this->m_maximized;
		}

		bool is_resizing( ) const
		{
			return this->m_resizing;
		}

		void set_resize( UINT width, UINT height );

		void normal_size( UINT& width, UINT& height ) const
		{
			width = this->m_normal_width;
			height = this->m_normal_height;
		}

		HWND handle( ) const
		{
			return this->m_window_handle;
		}

		ID3D11Device* device( ) const
		{
			return this->m_device;
		}

		ID3D11DeviceContext* context( ) const
		{
			return this->m_device_context;
		}

	private:
		bool create_device_and_swap_chain( );
		void destroy_device_and_swap_chain( );

		bool create_render_target( );
		void destroy_render_target( );

		void update_resize( );
		void update_drag( );

	private:
		HINSTANCE m_instance = nullptr;
		HWND m_window_handle = nullptr;
		const wchar_t* m_window_class = nullptr;

		UINT m_resize_width = 0;
		UINT m_resize_height = 0;
		UINT m_normal_width = 0;
		UINT m_normal_height = 0;

		ID3D11Device* m_device = nullptr;
		ID3D11DeviceContext* m_device_context = nullptr;
		IDXGISwapChain* m_swap_chain = nullptr;
		ID3D11RenderTargetView* m_render_target = nullptr;

		RECT m_restore_rect{ };
		POINT m_resize_origin{ };
		RECT m_resize_rect{ };
		POINT m_drag_origin{ };
		RECT m_fullscreen_restore_rect{ };
		bool m_maximized = false;
		bool m_fullscreen = false;
		bool m_fullscreen_restore_maximized = false;
		bool m_resizing = false;
		bool m_drag_pending = false;

		bool m_imgui_context_created = false;

		bool m_imgui_win32_initialized = false;
		bool m_imgui_dx11_initialized = false;
		bool m_swap_chain_occluded = false;
	};

	inline d3d11_window window;
}