#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct ID3D11ShaderResourceView;
struct ID3D11Texture2D;

namespace jaketv
{
	enum e_playback_state : std::uint8_t
	{
		playback_state_idle = 0,
		playback_state_connecting = 1,
		playback_state_playing = 2,
		playback_state_paused = 3,
		playback_state_error = 4
	};

	struct playback_session_t;

	class c_player
	{
	public:
		c_player( );
		~c_player( );
		c_player( const c_player& ) = delete;
		c_player& operator=( const c_player& ) = delete;

		void open( const std::string& url );
		void stop( );
		void pause( );
		void resume( );
		void toggle_pause( );
		void set_volume( float volume );
		void set_muted( bool muted );
		void update( );

		e_playback_state state( ) const;
		std::string error( ) const;
		ID3D11ShaderResourceView* video_view( ) const;
		int video_width( ) const;
		int video_height( ) const;
		float volume( ) const;
		bool muted( ) const;

	private:
		friend struct playback_session_t;

		void playback_thread( const std::string& url );
		void presentation_thread( );
		void audio_thread( );
		bool wait_while_paused( std::chrono::steady_clock::time_point& base_wall );
		bool wait_audio_pause( );
		bool wait_until_due( std::chrono::steady_clock::time_point& base_wall, double due_seconds );
		bool wait_until_audio_due( double pts );
		bool wait_audio_clock_started( );
		void wait_prefill( playback_session_t& session, double video_seconds, double& start_pts );
		void fill_audio_buffer( std::uint32_t frames, std::uint8_t* data );
		void set_audio_start( double pts );
		void reset_audio_timeline( );
		void update_audio_clock( double pts );
		void begin_audio_clock( double pts );
		void freeze_audio_clock( double pts );
		void resume_audio_clock( );
		double audio_clock_now( ) const;
		bool wait_audio_space( );
		void set_error( const std::string& message );
		void release_texture( );

	private:
		std::thread m_playback_thread{ };
		std::thread m_presentation_thread{ };
		std::thread m_audio_thread{ };
		std::unique_ptr< playback_session_t > m_session{ };
		std::mutex m_control_mutex{ };
		std::condition_variable m_control_condition{ };
		std::mutex m_frame_mutex{ };
		std::mutex m_audio_mutex{ };
		mutable std::mutex m_error_mutex{ };

		std::vector< std::uint8_t > m_frame_pixels{ };
		int m_frame_width = 0;
		int m_frame_height = 0;
		std::uint64_t m_frame_sequence = 0;
		std::vector< std::uint8_t > m_upload_pixels{ };
		int m_upload_width = 0;
		int m_upload_height = 0;
		std::uint64_t m_upload_sequence = 0;
		std::uint64_t m_uploaded_sequence = 0;
		bool m_upload_pending = false;

		std::deque< float > m_audio_samples{ };
		double m_audio_front_pts = 0.0;
		bool m_audio_pts_valid = false;
		bool m_audio_trim_enabled = false;
		double m_audio_trim_pts = 0.0;
		std::atomic< double > m_audio_clock_pts{ 0.0 };
		std::atomic< std::int64_t > m_audio_clock_stamp_ns{ 0 };
		std::atomic< bool > m_audio_clock_valid{ false };
		std::atomic< bool > m_audio_clock_frozen{ false };
		std::atomic< bool > m_audio_clock_running{ false };
		std::atomic< bool > m_audio_initialized{ false };

		ID3D11Texture2D* m_texture = nullptr;
		ID3D11ShaderResourceView* m_view = nullptr;
		int m_texture_width = 0;
		int m_texture_height = 0;

		std::string m_error{ };
		std::atomic< e_playback_state > m_state{ e_playback_state::playback_state_idle };
		std::atomic< bool > m_stop_requested{ false };
		std::atomic< bool > m_paused{ false };
		std::atomic< bool > m_started{ false };
		std::atomic< bool > m_playback_done{ false };
		std::atomic< bool > m_audio_ready{ false };
		std::atomic< float > m_volume{ 0.8f };
		std::atomic< bool > m_muted{ false };
	};

	inline c_player media_player;
}
