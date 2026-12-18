#pragma once

#include "../json/json.hpp"

#include <string>

namespace jaketv
{
	std::string config_file_path( const std::string& file_name );
	void ensure_config_parent_directory( const std::string& path );

	class c_config
	{
	public:
		explicit c_config( const std::string& file_name );

		const std::string& path( ) const;

		bool load( );
		bool save( ) const;
		bool remove( ) const;
		void clear( );

		std::string get_string( const std::string& key, const std::string& fallback = "" ) const;
		int get_int( const std::string& key, int fallback = 0 ) const;
		bool get_bool( const std::string& key, bool fallback = false ) const;

		void set_string( const std::string& key, const std::string& value );
		void set_int( const std::string& key, int value );
		void set_bool( const std::string& key, bool value );

	private:
		std::string m_path;
		nlohmann::json m_data{ };
	};
}
