#include "icon_cache.hpp"

#include "../../worker/worker.hpp"
#include "../../utils/dependencies/d3d11-window/d3d11-window.hpp"
#include "../../utils/dependencies/http/http.hpp"
#include "../../utils/dependencies/image/image.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>

namespace jaketv
{
	enum e_icon_state
	{
		icon_state_loading = 0,
		icon_state_ready = 1,
		icon_state_failed = 2
	};

	struct icon_entry_t
	{
		e_icon_state m_state = e_icon_state::icon_state_loading;
		ID3D11Texture2D* m_texture = nullptr;
		ID3D11ShaderResourceView* m_view = nullptr;
		int m_width = 0;
		int m_height = 0;
	};

	static void release_entry( icon_entry_t& entry )
	{
		if ( entry.m_view != nullptr )
		{
			entry.m_view->Release( );
			entry.m_view = nullptr;
		}

		if ( entry.m_texture != nullptr )
		{
			entry.m_texture->Release( );
			entry.m_texture = nullptr;
		}
	}

	struct icon_cache_t
	{
		std::unordered_map< std::string, icon_entry_t > m_entries{ };
		int m_generation = 0;

		~icon_cache_t( )
		{
			for ( auto& pair : this->m_entries )
				release_entry( pair.second );
		}
	};

	static icon_cache_t& icon_cache( )
	{
		static icon_cache_t cache;
		return cache;
	}

	static void on_icon_loaded( const std::string& url, int generation, bool ok, const image_t& image )
	{
		icon_cache_t& cache = icon_cache( );
		if ( generation != cache.m_generation )
			return;

		const auto it = cache.m_entries.find( url );
		if ( it == cache.m_entries.end( ) || it->second.m_state != e_icon_state::icon_state_loading )
			return;

		icon_entry_t& entry = it->second;
		if ( !ok || image.m_width <= 0 || image.m_height <= 0 )
		{
			entry.m_state = e_icon_state::icon_state_failed;
			return;
		}

		ID3D11Device* device = window.device( );
		if ( device == nullptr )
		{
			entry.m_state = e_icon_state::icon_state_failed;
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

		D3D11_SUBRESOURCE_DATA resource{ };
		resource.pSysMem = image.m_pixels.data( );
		resource.SysMemPitch = static_cast< UINT >( image.m_width * 4 );

		ID3D11Texture2D* texture = nullptr;
		if ( FAILED( device->CreateTexture2D( &desc, &resource, &texture ) ) )
		{
			entry.m_state = e_icon_state::icon_state_failed;
			return;
		}

		D3D11_SHADER_RESOURCE_VIEW_DESC view_desc{ };
		view_desc.Format = desc.Format;
		view_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		view_desc.Texture2D.MipLevels = 1;

		ID3D11ShaderResourceView* view = nullptr;
		if ( FAILED( device->CreateShaderResourceView( texture, &view_desc, &view ) ) )
		{
			texture->Release( );
			entry.m_state = e_icon_state::icon_state_failed;
			return;
		}

		entry.m_texture = texture;
		entry.m_view = view;
		entry.m_width = image.m_width;
		entry.m_height = image.m_height;
		entry.m_state = e_icon_state::icon_state_ready;
	}

	icon_view_t get_icon( const std::string& url )
	{
		icon_view_t result{ };
		if ( url.empty( ) )
			return result;

		icon_cache_t& cache = icon_cache( );
		const auto it = cache.m_entries.find( url );
		if ( it != cache.m_entries.end( ) )
		{
			if ( it->second.m_state == e_icon_state::icon_state_ready && it->second.m_view != nullptr )
			{
				result.m_texture = static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( it->second.m_view ) );
				result.m_width = it->second.m_width;
				result.m_height = it->second.m_height;
			}

			return result;
		}

		icon_entry_t entry{ };
		entry.m_state = e_icon_state::icon_state_loading;
		cache.m_entries.emplace( url, entry );

		const int generation = cache.m_generation;
		worker.submit( [ url, generation ]
		{
			const http_response_t response = http_get( url );
			image_t image{ };
			const bool ok = response.m_ok && response.m_status >= 200 && response.m_status < 300 && response.m_body.size( ) <= 2u * 1024u * 1024u && decode_image( response.m_body, image, 128 );

			worker.post( [ url, generation, ok, image ]
			{
				on_icon_loaded( url, generation, ok, image );
			} );
		} );

		return result;
	}

	void clear_icons( )
	{
		icon_cache_t& cache = icon_cache( );
		for ( auto& pair : cache.m_entries )
			release_entry( pair.second );

		cache.m_entries.clear( );
		cache.m_generation++;
	}
}
