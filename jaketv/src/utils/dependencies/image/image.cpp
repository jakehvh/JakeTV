#include "image.hpp"

#include "stb_image.hpp"

#include <cstring>

namespace jaketv
{
	bool decode_image( const std::string& data, image_t& out, int max_size, int max_source_size, std::size_t max_bytes )
	{
		out = image_t{ };

		if ( data.empty( ) || data.size( ) > max_bytes )
			return false;

		const stbi_uc* buffer = reinterpret_cast< const stbi_uc* >( data.data( ) );
		const int length = static_cast< int >( data.size( ) );

		int width = 0;
		int height = 0;
		int channels = 0;
		if ( !stbi_info_from_memory( buffer, length, &width, &height, &channels ) )
			return false;

		if ( width <= 0 || height <= 0 || width > max_source_size || height > max_source_size )
			return false;

		int decoded_width = 0;
		int decoded_height = 0;
		int decoded_channels = 0;
		stbi_uc* pixels = stbi_load_from_memory( buffer, length, &decoded_width, &decoded_height, &decoded_channels, 4 );
		if ( pixels == nullptr )
			return false;

		if ( decoded_width <= 0 || decoded_height <= 0 )
		{
			stbi_image_free( pixels );
			return false;
		}

		int target_width = decoded_width;
		int target_height = decoded_height;
		if ( max_size > 0 && ( target_width > max_size || target_height > max_size ) )
		{
			const int largest = target_width > target_height ? target_width : target_height;
			const float scale = static_cast< float >( max_size ) / static_cast< float >( largest );
			target_width = static_cast< int >( static_cast< float >( decoded_width ) * scale );
			target_height = static_cast< int >( static_cast< float >( decoded_height ) * scale );

			if ( target_width < 1 )
				target_width = 1;
			if ( target_height < 1 )
				target_height = 1;
		}

		out.m_width = target_width;
		out.m_height = target_height;
		out.m_pixels.resize( static_cast< std::size_t >( target_width ) * static_cast< std::size_t >( target_height ) * 4 );

		if ( target_width == decoded_width && target_height == decoded_height )
			std::memcpy( out.m_pixels.data( ), pixels, out.m_pixels.size( ) );
		else
		{
			for ( int y = 0; y < target_height; y++ )
			{
				const int source_y = y * decoded_height / target_height;

				for ( int x = 0; x < target_width; x++ )
				{
					const int source_x = x * decoded_width / target_width;
					const std::size_t source_offset = ( static_cast< std::size_t >( source_y ) * static_cast< std::size_t >( decoded_width ) + static_cast< std::size_t >( source_x ) ) * 4;
					const std::size_t target_offset = ( static_cast< std::size_t >( y ) * static_cast< std::size_t >( target_width ) + static_cast< std::size_t >( x ) ) * 4;

					for ( int channel = 0; channel < 4; channel++ )
						out.m_pixels[ target_offset + static_cast< std::size_t >( channel ) ] = pixels[ source_offset + static_cast< std::size_t >( channel ) ];
				}
			}
		}

		stbi_image_free( pixels );
		return true;
	}
}
