#include "app_icon.hpp"

#include "../../app_resource.hpp"
#include "../../utils/dependencies/d3d11-window/d3d11-window.hpp"
#include "../../utils/dependencies/image/image.hpp"

#include <windows.h>

#include <cstdint>
#include <string>

namespace jaketv
{
	struct app_icon_state_t
	{
		ID3D11Texture2D* m_texture = nullptr;
		ID3D11ShaderResourceView* m_view = nullptr;
		int m_width = 0;
		int m_height = 0;
		bool m_loaded = false;

		~app_icon_state_t( )
		{
			this->release( );
		}

		void release( )
		{
			if ( this->m_view != nullptr )
			{
				this->m_view->Release( );
				this->m_view = nullptr;
			}

			if ( this->m_texture != nullptr )
			{
				this->m_texture->Release( );
				this->m_texture = nullptr;
			}

			this->m_width = 0;
			this->m_height = 0;
		}
	};

	static app_icon_state_t& app_icon_state( )
	{
		static app_icon_state_t state;
		return state;
	}

	static void load_app_icon( app_icon_state_t& state )
	{
		state.m_loaded = true;

		HRSRC resource = FindResourceW( nullptr, MAKEINTRESOURCEW( IDR_APP_ICON ), RT_RCDATA );
		if ( resource == nullptr )
			return;

		HGLOBAL handle = LoadResource( nullptr, resource );
		if ( handle == nullptr )
			return;

		const void* data = LockResource( handle );
		const DWORD size = SizeofResource( nullptr, resource );
		if ( data == nullptr || size == 0 )
			return;

		std::string bytes( static_cast< const char* >( data ), static_cast< std::size_t >( size ) );
		image_t image{ };
		if ( !decode_image( bytes, image, 64 ) )
			return;

		ID3D11Device* device = window.device( );
		if ( device == nullptr )
		{
			state.m_loaded = false;
			return;
		}

		D3D11_TEXTURE2D_DESC desc{ };
		desc.Width = static_cast< UINT >( image.m_width );
		desc.Height = static_cast< UINT >( image.m_height );
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_IMMUTABLE;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

		D3D11_SUBRESOURCE_DATA resource_data{ };
		resource_data.pSysMem = image.m_pixels.data( );
		resource_data.SysMemPitch = static_cast< UINT >( image.m_width * 4 );

		ID3D11Texture2D* texture = nullptr;
		if ( FAILED( device->CreateTexture2D( &desc, &resource_data, &texture ) ) || texture == nullptr )
			return;

		D3D11_SHADER_RESOURCE_VIEW_DESC view_desc{ };
		view_desc.Format = desc.Format;
		view_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		view_desc.Texture2D.MipLevels = 1;

		ID3D11ShaderResourceView* view = nullptr;
		if ( FAILED( device->CreateShaderResourceView( texture, &view_desc, &view ) ) || view == nullptr )
		{
			texture->Release( );
			return;
		}

		state.m_texture = texture;
		state.m_view = view;
		state.m_width = image.m_width;
		state.m_height = image.m_height;
	}

	app_icon_view_t get_app_icon( )
	{
		app_icon_state_t& state = app_icon_state( );
		if ( state.m_view == nullptr && !state.m_loaded )
			load_app_icon( state );

		app_icon_view_t result{ };
		if ( state.m_view != nullptr )
		{
			result.m_texture = static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( state.m_view ) );
			result.m_width = state.m_width;
			result.m_height = state.m_height;
		}

		return result;
	}

	void release_app_icon( )
	{
		app_icon_state_t& state = app_icon_state( );
		state.release( );
		state.m_loaded = false;
	}
}
