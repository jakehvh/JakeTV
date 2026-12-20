#include "d3d11-window.hpp"
#include "../../../app_resource.hpp"

namespace jaketv
{
	LRESULT WINAPI wnd_proc( HWND window_handle, UINT message, WPARAM wide_param, LPARAM long_param )
	{
		if ( ImGui_ImplWin32_WndProcHandler( window_handle, message, wide_param, long_param ) )
			return true;

		switch ( message )
		{
			case WM_SIZE:
			{
				if ( wide_param == SIZE_MINIMIZED )
					return 0;

				window.set_resize( static_cast< UINT >( LOWORD( long_param ) ), static_cast< UINT >( HIWORD( long_param ) ) );
				return 0;
			}

			case WM_SYSCOMMAND:
			{
				if ( ( wide_param & 0xfff0 ) == SC_KEYMENU )
					return 0;

				break;
			}

			case WM_DESTROY:
			{
				PostQuitMessage( 0 );
				return 0;
			}
		}

		return DefWindowProcW( window_handle, message, wide_param, long_param );
	}

	d3d11_window::~d3d11_window( )
	{
		this->destroy( );
	}

	void d3d11_window::destroy( )
	{
		if ( this->m_imgui_dx11_initialized )
		{
			ImGui_ImplDX11_Shutdown( );
			this->m_imgui_dx11_initialized = false;
		}

		if ( this->m_imgui_win32_initialized )
		{
			ImGui_ImplWin32_Shutdown( );
			this->m_imgui_win32_initialized = false;
		}

		if ( this->m_imgui_context_created )
		{
			ImGui::DestroyContext( );
			this->m_imgui_context_created = false;
		}

		this->destroy_device_and_swap_chain( );

		if ( this->m_window_handle )
		{
			DestroyWindow( this->m_window_handle );
			this->m_window_handle = nullptr;
		}

		if ( this->m_instance && this->m_window_class )
		{
			UnregisterClassW( this->m_window_class, this->m_instance );
			this->m_instance = nullptr;
			this->m_window_class = nullptr;
		}

		this->m_resize_width = 0;
		this->m_resize_height = 0;
		this->m_normal_width = 0;
		this->m_normal_height = 0;
		this->m_maximized = false;
		this->m_fullscreen = false;
		this->m_fullscreen_restore_rect = { };
		this->m_fullscreen_restore_maximized = false;
		this->m_resizing = false;
		this->m_drag_pending = false;
		this->m_swap_chain_occluded = false;
	}

	bool d3d11_window::create( HINSTANCE instance, const wchar_t* window_class, const wchar_t* window_name, int width, int height )
	{
		this->m_instance = instance;
		this->m_window_class = window_class;

		ImGui_ImplWin32_EnableDpiAwareness( );
		float main_scale = ImGui_ImplWin32_GetDpiScaleForMonitor( MonitorFromPoint( POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY ) );

		MONITORINFO monitor_info{ sizeof( monitor_info ) };
		if ( GetMonitorInfoW( MonitorFromPoint( POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY ), &monitor_info ) )
		{
			const int work_width = monitor_info.rcWork.right - monitor_info.rcWork.left;
			const int work_height = monitor_info.rcWork.bottom - monitor_info.rcWork.top;
			if ( width > work_width )
				width = work_width;
			if ( height > work_height )
				height = work_height;
		}

		if ( width < 680 )
			width = 680;
		if ( height < 460 )
			height = 460;

		this->m_normal_width = static_cast< UINT >( width );
		this->m_normal_height = static_cast< UINT >( height );

		HICON icon_big = static_cast< HICON >( LoadImageW( instance, MAKEINTRESOURCEW( IDI_APP_ICON ), IMAGE_ICON, GetSystemMetrics( SM_CXICON ), GetSystemMetrics( SM_CYICON ), LR_DEFAULTCOLOR | LR_SHARED ) );
		HICON icon_small = static_cast< HICON >( LoadImageW( instance, MAKEINTRESOURCEW( IDI_APP_ICON ), IMAGE_ICON, GetSystemMetrics( SM_CXSMICON ), GetSystemMetrics( SM_CYSMICON ), LR_DEFAULTCOLOR | LR_SHARED ) );

		WNDCLASSEXW wc = { sizeof( wc ), CS_CLASSDC, wnd_proc, 0l, 0l, instance, icon_big, nullptr, nullptr, nullptr, window_class, icon_small };
		RegisterClassExW( &wc );

		RECT desktop_rect{ };
		GetWindowRect( GetDesktopWindow( ), &desktop_rect );

		const int pos_x = desktop_rect.left + ( ( desktop_rect.right - desktop_rect.left ) - width ) / 2;
		const int pos_y = desktop_rect.top + ( ( desktop_rect.bottom - desktop_rect.top ) - height ) / 2;

		this->m_window_handle = CreateWindowExW( WS_EX_APPWINDOW, window_class, window_name, WS_POPUP | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU, pos_x, pos_y, width, height, nullptr, nullptr, instance, nullptr );

		if ( !this->m_window_handle )
			return false;

		if ( icon_big != nullptr )
			SendMessageW( this->m_window_handle, WM_SETICON, ICON_BIG, reinterpret_cast< LPARAM >( icon_big ) );
		if ( icon_small != nullptr )
			SendMessageW( this->m_window_handle, WM_SETICON, ICON_SMALL, reinterpret_cast< LPARAM >( icon_small ) );

		if ( !this->create_device_and_swap_chain( ) )
			return false;

		ShowWindow( this->m_window_handle, SW_SHOW );

		IMGUI_CHECKVERSION( );
		ImGui::CreateContext( );
		this->m_imgui_context_created = true;

		ImGuiIO& io = ImGui::GetIO( );
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
		io.IniFilename = nullptr;

		ImGui::StyleColorsDark( );

		ImGuiStyle& style = ImGui::GetStyle( );
		style.ScaleAllSizes( main_scale );
		style.FontScaleDpi = main_scale;

		if ( !ImGui_ImplWin32_Init( this->m_window_handle ) )
			return false;

		this->m_imgui_win32_initialized = true;

		if ( !ImGui_ImplDX11_Init( this->m_device, this->m_device_context ) )
			return false;

		this->m_imgui_dx11_initialized = true;

		return true;
	}

	void d3d11_window::run( const std::function< void( ) >& callback )
	{
		bool done = false;

		while ( !done )
		{
			MSG msg{ };
			while ( PeekMessageW( &msg, nullptr, 0U, 0U, PM_REMOVE ) )
			{
				TranslateMessage( &msg );
				DispatchMessageW( &msg );

				if ( msg.message == WM_QUIT )
					done = true;
			}

			if ( done )
				break;

			this->update_resize( );
			this->update_drag( );

			if ( this->m_swap_chain_occluded && this->m_swap_chain->Present( 0, DXGI_PRESENT_TEST ) == DXGI_STATUS_OCCLUDED )
			{
				Sleep( 10 );
				continue;
			}

			this->m_swap_chain_occluded = false;

			if ( this->m_resize_width != 0 && this->m_resize_height != 0 )
			{
				this->m_device_context->OMSetRenderTargets( 0, nullptr, nullptr );
				this->destroy_render_target( );

				const HRESULT resize_result = this->m_swap_chain->ResizeBuffers( 0, this->m_resize_width, this->m_resize_height, DXGI_FORMAT_UNKNOWN, 0 );
				this->m_resize_width = 0;
				this->m_resize_height = 0;

				if ( SUCCEEDED( resize_result ) )
					this->create_render_target( );
			}

			ImGui_ImplDX11_NewFrame( );
			ImGui_ImplWin32_NewFrame( );
			ImGui::NewFrame( );

			callback( );

			ImGui::Render( );
			if ( this->m_render_target )
			{
				const float clear[ 4 ] = { 0.0f, 0.0f, 0.0f, 0.0f };
				this->m_device_context->OMSetRenderTargets( 1, &this->m_render_target, nullptr );
				this->m_device_context->ClearRenderTargetView( this->m_render_target, clear );
			}

			ImGui_ImplDX11_RenderDrawData( ImGui::GetDrawData( ) );

			HRESULT hr = this->m_swap_chain->Present( 1, 0 );
			this->m_swap_chain_occluded = ( hr == DXGI_STATUS_OCCLUDED );
		}
	}

	void d3d11_window::set_resize( UINT width, UINT height )
	{
		if ( width > 0 && height > 0 && !this->m_maximized && !this->m_fullscreen )
		{
			this->m_normal_width = width;
			this->m_normal_height = height;
		}

		this->m_resize_width = width;
		this->m_resize_height = height;
	}

	void d3d11_window::close( )
	{
		if ( this->m_window_handle )
			PostMessageW( this->m_window_handle, WM_CLOSE, 0, 0 );
	}

	void d3d11_window::minimize( )
	{
		if ( this->m_window_handle )
			ShowWindow( this->m_window_handle, SW_MINIMIZE );
	}

	void d3d11_window::toggle_maximize( )
	{
		if ( !this->m_window_handle || this->m_fullscreen )
			return;

		if ( !this->m_maximized )
		{
			if ( !GetWindowRect( this->m_window_handle, &this->m_restore_rect ) )
				return;

			MONITORINFO monitor_info{ sizeof( monitor_info ) };
			if ( !GetMonitorInfoW( MonitorFromWindow( this->m_window_handle, MONITOR_DEFAULTTONEAREST ), &monitor_info ) )
				return;

			this->m_maximized = true;
			SetWindowPos( this->m_window_handle, nullptr, monitor_info.rcWork.left, monitor_info.rcWork.top, monitor_info.rcWork.right - monitor_info.rcWork.left, monitor_info.rcWork.bottom - monitor_info.rcWork.top, SWP_NOZORDER | SWP_NOACTIVATE );
			return;
		}

		this->m_maximized = false;
		SetWindowPos( this->m_window_handle, nullptr, this->m_restore_rect.left, this->m_restore_rect.top, this->m_restore_rect.right - this->m_restore_rect.left, this->m_restore_rect.bottom - this->m_restore_rect.top, SWP_NOZORDER | SWP_NOACTIVATE );
	}

	void d3d11_window::set_fullscreen( bool fullscreen )
	{
		if ( !this->m_window_handle || this->m_fullscreen == fullscreen )
			return;

		if ( fullscreen )
		{
			MONITORINFO monitor_info{ sizeof( monitor_info ) };
			if ( !GetMonitorInfoW( MonitorFromWindow( this->m_window_handle, MONITOR_DEFAULTTONEAREST ), &monitor_info ) )
				return;

			if ( !this->m_maximized && !GetWindowRect( this->m_window_handle, &this->m_fullscreen_restore_rect ) )
				return;

			this->m_fullscreen_restore_maximized = this->m_maximized;
			this->m_fullscreen = true;
			SetWindowPos( this->m_window_handle, nullptr, monitor_info.rcMonitor.left, monitor_info.rcMonitor.top, monitor_info.rcMonitor.right - monitor_info.rcMonitor.left, monitor_info.rcMonitor.bottom - monitor_info.rcMonitor.top, SWP_NOZORDER | SWP_NOACTIVATE );
			return;
		}

		this->m_fullscreen = false;
		if ( this->m_fullscreen_restore_maximized )
		{
			RECT target = this->m_restore_rect;
			MONITORINFO monitor_info{ sizeof( monitor_info ) };
			if ( GetMonitorInfoW( MonitorFromWindow( this->m_window_handle, MONITOR_DEFAULTTONEAREST ), &monitor_info ) )
				target = monitor_info.rcWork;

			SetWindowPos( this->m_window_handle, nullptr, target.left, target.top, target.right - target.left, target.bottom - target.top, SWP_NOZORDER | SWP_NOACTIVATE );
			return;
		}

		SetWindowPos( this->m_window_handle, nullptr, this->m_fullscreen_restore_rect.left, this->m_fullscreen_restore_rect.top, this->m_fullscreen_restore_rect.right - this->m_fullscreen_restore_rect.left, this->m_fullscreen_restore_rect.bottom - this->m_fullscreen_restore_rect.top, SWP_NOZORDER | SWP_NOACTIVATE );
	}

	void d3d11_window::set_topmost( bool topmost )
	{
		if ( this->m_window_handle == nullptr )
			return;

		SetWindowPos( this->m_window_handle, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
	}

	void d3d11_window::begin_drag( )
	{
		if ( !this->m_window_handle )
			return;

		if ( this->m_maximized )
		{
			if ( !GetCursorPos( &this->m_drag_origin ) )
				return;

			this->m_drag_pending = true;
			return;
		}

		ReleaseCapture( );
		SendMessageW( this->m_window_handle, WM_NCLBUTTONDOWN, static_cast< WPARAM >( HTCAPTION ), 0 );
		ImGui::GetIO( ).AddMouseButtonEvent( 0, false );
	}

	void d3d11_window::update_drag( )
	{
		if ( !this->m_drag_pending )
			return;

		if ( ( GetAsyncKeyState( VK_LBUTTON ) & 0x8000 ) == 0 )
		{
			this->m_drag_pending = false;
			return;
		}

		POINT cursor{ };
		if ( !GetCursorPos( &cursor ) )
			return;

		const int dx = static_cast< int >( cursor.x - this->m_drag_origin.x );
		const int dy = static_cast< int >( cursor.y - this->m_drag_origin.y );
		if ( dx > -4 && dx < 4 && dy > -4 && dy < 4 )
			return;

		this->m_drag_pending = false;

		RECT current_rect{ };
		if ( !GetWindowRect( this->m_window_handle, &current_rect ) )
			return;

		const int restore_w = this->m_restore_rect.right - this->m_restore_rect.left;
		const int restore_h = this->m_restore_rect.bottom - this->m_restore_rect.top;
		const int current_w = current_rect.right - current_rect.left;
		if ( restore_w <= 0 || restore_h <= 0 || current_w <= 0 )
			return;

		const int grab_offset_x = static_cast< int >( this->m_drag_origin.x - current_rect.left );
		const int grab_offset_y = static_cast< int >( this->m_drag_origin.y - current_rect.top );
		int new_left = static_cast< int >( cursor.x ) - ( grab_offset_x * restore_w ) / current_w;
		int new_top = static_cast< int >( cursor.y ) - grab_offset_y;

		MONITORINFO monitor_info{ sizeof( monitor_info ) };
		if ( GetMonitorInfoW( MonitorFromWindow( this->m_window_handle, MONITOR_DEFAULTTONEAREST ), &monitor_info ) )
		{
			const int max_left = monitor_info.rcWork.right - restore_w;
			const int max_top = monitor_info.rcWork.bottom - restore_h;
			if ( new_left < monitor_info.rcWork.left )
				new_left = monitor_info.rcWork.left;
			else if ( new_left > max_left )
				new_left = max_left;
			if ( new_top < monitor_info.rcWork.top )
				new_top = monitor_info.rcWork.top;
			else if ( new_top > max_top )
				new_top = max_top;
		}

		this->m_maximized = false;
		SetWindowPos( this->m_window_handle, nullptr, new_left, new_top, restore_w, restore_h, SWP_NOZORDER | SWP_NOACTIVATE );

		ReleaseCapture( );
		SendMessageW( this->m_window_handle, WM_NCLBUTTONDOWN, static_cast< WPARAM >( HTCAPTION ), 0 );
		ImGui::GetIO( ).AddMouseButtonEvent( 0, false );
	}

	void d3d11_window::begin_resize( )
	{
		if ( !this->m_window_handle || this->m_maximized || this->m_fullscreen )
			return;

		if ( !GetCursorPos( &this->m_resize_origin ) || !GetWindowRect( this->m_window_handle, &this->m_resize_rect ) )
			return;

		this->m_resizing = true;
		SetCapture( this->m_window_handle );
	}

	void d3d11_window::update_resize( )
	{
		if ( !this->m_resizing )
			return;

		if ( GetCapture( ) != this->m_window_handle || ( GetAsyncKeyState( VK_LBUTTON ) & 0x8000 ) == 0 )
		{
			this->m_resizing = false;
			ReleaseCapture( );
			return;
		}

		POINT cursor{ };
		if ( !GetCursorPos( &cursor ) )
			return;

		int width = ( this->m_resize_rect.right - this->m_resize_rect.left ) + ( cursor.x - this->m_resize_origin.x );
		int height = ( this->m_resize_rect.bottom - this->m_resize_rect.top ) + ( cursor.y - this->m_resize_origin.y );

		if ( width < 680 )
			width = 680;
		if ( height < 460 )
			height = 460;

		SetWindowPos( this->m_window_handle, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );
	}


	bool d3d11_window::create_device_and_swap_chain( )
	{
		DXGI_SWAP_CHAIN_DESC sd{ };
		sd.BufferCount = 2;
		sd.BufferDesc.Width = 0;
		sd.BufferDesc.Height = 0;
		sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		sd.BufferDesc.RefreshRate.Numerator = 60;
		sd.BufferDesc.RefreshRate.Denominator = 1;
		sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
		sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		sd.OutputWindow = this->m_window_handle;
		sd.SampleDesc.Count = 1;
		sd.SampleDesc.Quality = 0;
		sd.Windowed = TRUE;
		sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

		D3D_FEATURE_LEVEL feature_level;
		const D3D_FEATURE_LEVEL feature_level_array[ 2 ] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

		HRESULT res = D3D11CreateDeviceAndSwapChain( nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, feature_level_array, 2, D3D11_SDK_VERSION, &sd, &this->m_swap_chain, &this->m_device, &feature_level, &this->m_device_context );
		if ( res == DXGI_ERROR_UNSUPPORTED )
			res = D3D11CreateDeviceAndSwapChain( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, feature_level_array, 2, D3D11_SDK_VERSION, &sd, &this->m_swap_chain, &this->m_device, &feature_level, &this->m_device_context );

		if ( res != S_OK )
			return false;

		if ( !this->create_render_target( ) )
		{
			this->destroy_device_and_swap_chain( );
			return false;
		}

		return true;
	}

	void d3d11_window::destroy_device_and_swap_chain( )
	{
		this->destroy_render_target( );

		if ( this->m_swap_chain )
		{
			this->m_swap_chain->Release( );
			this->m_swap_chain = nullptr;
		}

		if ( this->m_device_context )
		{
			this->m_device_context->Release( );
			this->m_device_context = nullptr;
		}

		if ( this->m_device )
		{
			this->m_device->Release( );
			this->m_device = nullptr;
		}
	}

	bool d3d11_window::create_render_target( )
	{
		this->destroy_render_target( );

		ID3D11Texture2D* back_buffer = nullptr;
		const HRESULT get_result = this->m_swap_chain->GetBuffer( 0, IID_PPV_ARGS( &back_buffer ) );
		if ( FAILED( get_result ) || !back_buffer )
			return false;

		const HRESULT view_result = this->m_device->CreateRenderTargetView( back_buffer, nullptr, &this->m_render_target );
		back_buffer->Release( );

		if ( FAILED( view_result ) || !this->m_render_target )
		{
			this->destroy_render_target( );
			return false;
		}

		return true;
	}

	void d3d11_window::destroy_render_target( )
	{
		if ( this->m_render_target )
		{
			this->m_render_target->Release( );
			this->m_render_target = nullptr;
		}
	}
}