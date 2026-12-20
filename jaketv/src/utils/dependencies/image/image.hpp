#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace jaketv
{
	struct image_t
	{
		int m_width = 0;
		int m_height = 0;
		std::vector< std::uint8_t > m_pixels{ };
	};

	bool decode_image( const std::string& data, image_t& out, int max_size = 128, int max_source_size = 1024, std::size_t max_bytes = 2u * 1024u * 1024u );
}
