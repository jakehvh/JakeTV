#include "poster_cache.hpp"

#include "../../worker/worker.hpp"
#include "../../utils/dependencies/d3d11-window/d3d11-window.hpp"
#include "../../utils/dependencies/http/http.hpp"
#include "../../utils/dependencies/image/image.hpp"

#include <cstddef>
#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>

namespace jaketv
{
	static const std::size_t max_poster_entries = 192;
	static const int poster_max_size = 384;
	static const int poster_max_source_size = 4096;
	static const std::size_t poster_max_bytes = 8u * 1024u * 1024u;

	enum e_poster_state
	{
		poster_state_loading = 0,
		poster_state_ready = 1,
		poster_state_failed = 2
	};

	struct poster_entry_t
	{
		e_poster_state m_state = e_poster_state::poster_state_loading;
		ID3D11Texture2D* m_texture = nullptr;
		ID3D11ShaderResourceView* m_view = nullptr;
		int m_width = 0;
		int m_height = 0;
	};

	static void release_entry( poster_entry_t& entry )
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

	struct poster_cache_t
	{
		std::unordered_map< std::string, poster_entry_t > m_entries{ };
		std::list< std::string > m_order{ };
		int m_generation = 0;

		~poster_cache_t( )
		{
			for ( auto& pair : this->m_entries )
				release_entry( pair.second );
		}
	};

	static poster_cache_t& poster_cache( )
	{
		static poster_cache_t cache;
		return cache;
	}

	static void touch_entry( poster_cache_t& cache, const std::string& url )
	{
		cache.m_order.remove( url );
		cache.m_order.push_back( url );
	}

	static void trim_cache( poster_cache_t& cache )
	{
		while ( cache.m_entries.size( ) > max_poster_entries && !cache.m_order.empty( ) )
		{
			const std::string oldest = cache.m_order.front( );
			cache.m_order.pop_front( );
			const auto it = cache.m_entries.find( oldest );
			if ( it == cache.m_entries.end( ) )
				continue;

			release_entry( it->second );
			cache.m_entries.erase( it );
		}
	}

	static void on_poster_loaded( const std::string& url, int generation, bool ok, const image_t& image )
	{
		poster_cache_t& cache = poster_cache( );
		if ( generation != cache.m_generation )
			return;

		const auto it = cache.m_entries.find( url );
		if ( it == cache.m_entries.end( ) || it->second.m_state != e_poster_state::poster_state_loading )
			return;

		poster_entry_t& entry = it->second;
		if ( !ok || image.m_width <= 0 || image.m_height <= 0 )
		{
			entry.m_state = e_poster_state::poster_state_failed;
			return;
		}

		ID3D11Device* device = window.device( );
		if ( device == nullptr )
		{
			entry.m_state = e_poster_state::poster_state_failed;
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
			entry.m_state = e_poster_state::poster_state_failed;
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
			entry.m_state = e_poster_state::poster_state_failed;
			return;
		}

		entry.m_texture = texture;
		entry.m_view = view;
		entry.m_width = image.m_width;
		entry.m_height = image.m_height;
		entry.m_state = e_poster_state::poster_state_ready;
		touch_entry( cache, url );
	}

	poster_view_t get_poster( const std::string& url )
	{
		poster_view_t result{ };
		if ( url.empty( ) )
			return result;

		poster_cache_t& cache = poster_cache( );
		const auto it = cache.m_entries.find( url );
		if ( it != cache.m_entries.end( ) )
		{
			touch_entry( cache, url );
			if ( it->second.m_state == e_poster_state::poster_state_ready && it->second.m_view != nullptr )
			{
				result.m_texture = static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( it->second.m_view ) );
				result.m_width = it->second.m_width;
				result.m_height = it->second.m_height;
			}

			return result;
		}

		poster_entry_t entry{ };
		entry.m_state = e_poster_state::poster_state_loading;
		cache.m_entries.emplace( url, entry );
		touch_entry( cache, url );
		trim_cache( cache );

		const int generation = cache.m_generation;
		poster_worker.submit( [ url, generation ]
		{
			const http_response_t response = http_get( url );
			image_t image{ };
			const bool ok = response.m_ok && response.m_status >= 200 && response.m_status < 300 && response.m_body.size( ) <= poster_max_bytes && decode_image( response.m_body, image, poster_max_size, poster_max_source_size, poster_max_bytes );

			worker.post( [ url, generation, ok, image = std::move( image ) ]( ) mutable
			{
				on_poster_loaded( url, generation, ok, image );
			} );
		} );

		return result;
	}

	void cancel_pending_posters( )
	{
		poster_cache_t& cache = poster_cache( );
		cache.m_generation++;
		for ( auto it = cache.m_entries.begin( ); it != cache.m_entries.end( ); )
		{
			if ( it->second.m_state == e_poster_state::poster_state_loading )
				it = cache.m_entries.erase( it );
			else
				++it;
		}

		std::list< std::string > order{ };
		for ( const std::string& url : cache.m_order )
		{
			if ( cache.m_entries.find( url ) != cache.m_entries.end( ) )
				order.push_back( url );
		}
		cache.m_order.swap( order );
		poster_worker.clear( );
	}

	void clear_posters( )
	{
		poster_cache_t& cache = poster_cache( );
		for ( auto& pair : cache.m_entries )
			release_entry( pair.second );

		cache.m_entries.clear( );
		cache.m_order.clear( );
		cache.m_generation++;
		poster_worker.clear( );
	}
}
