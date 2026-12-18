#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "media_player.hpp"

#include "../utils/dependencies/d3d11-window/d3d11-window.hpp"

#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <timeapi.h>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#pragma comment( lib, "ole32.lib" )
#pragma comment( lib, "winmm.lib" )

namespace jaketv
{
	static const int audio_sample_rate = 48000;
	static const int audio_channels = 2;
	static const std::size_t audio_ring_capacity = static_cast< std::size_t >( audio_sample_rate ) * audio_channels * 3;
	static const std::size_t audio_high_water = static_cast< std::size_t >( audio_sample_rate ) * audio_channels * 3 / 4;
	static const std::size_t audio_prefill_samples = static_cast< std::size_t >( audio_sample_rate ) * audio_channels / 4;
	static const int audio_buffer_ms = 100;
	static const int max_video_width = 1920;
	static const int max_video_height = 1080;
	static const double max_clock_jump_seconds = 3600.0;
	static const std::size_t video_queue_max_frames = 120;
	static const double video_queue_max_seconds = 1.5;
	static const double video_prefill_seconds = 0.75;
	static const int video_prefill_timeout_ms = 5000;
	static const long long video_starve_reset_ms = 120;
	static const long long max_video_late_ms = 250;

	struct audio_output_t
	{
		bool m_com_initialized = false;
		HANDLE m_event = nullptr;
		IMMDeviceEnumerator* m_enumerator = nullptr;
		IMMDevice* m_device = nullptr;
		IAudioClient* m_client = nullptr;
		IAudioRenderClient* m_render = nullptr;
		UINT32 m_buffer_frames = 0;
	};

	struct video_frame_item_t
	{
		AVFrame* m_frame = nullptr;
		double m_pts = 0.0;
	};

	static std::int64_t steady_now_ns( )
	{
		return std::chrono::duration_cast< std::chrono::nanoseconds >( std::chrono::steady_clock::now( ).time_since_epoch( ) ).count( );
	}

	static int interrupt_callback( void* opaque )
	{
		const std::atomic< bool >* stop = static_cast< std::atomic< bool >* >( opaque );
		return stop != nullptr && stop->load( ) ? 1 : 0;
	}

	static std::string format_av_error( int code )
	{
		char buffer[ AV_ERROR_MAX_STRING_SIZE ]{ };
		av_strerror( code, buffer, sizeof( buffer ) );
		return std::string( buffer );
	}

	static bool frame_pts_seconds( const AVFrame* frame, const AVStream* stream, double& seconds )
	{
		int64_t timestamp = frame->best_effort_timestamp;
		if ( timestamp == AV_NOPTS_VALUE )
			timestamp = frame->pts;
		if ( timestamp == AV_NOPTS_VALUE )
			return false;

		seconds = static_cast< double >( timestamp ) * av_q2d( stream->time_base );
		return true;
	}

	static bool open_audio_output( audio_output_t& output )
	{
		const HRESULT com_result = CoInitializeEx( nullptr, COINIT_MULTITHREADED );
		if ( com_result != S_OK && com_result != S_FALSE && com_result != RPC_E_CHANGED_MODE )
			return false;

		output.m_com_initialized = com_result == S_OK || com_result == S_FALSE;
		output.m_event = CreateEventW( nullptr, FALSE, FALSE, nullptr );
		if ( output.m_event == nullptr )
			return false;

		const HRESULT create_result = CoCreateInstance( __uuidof( MMDeviceEnumerator ), nullptr, CLSCTX_ALL, __uuidof( IMMDeviceEnumerator ), reinterpret_cast< void** >( &output.m_enumerator ) );
		if ( FAILED( create_result ) )
			return false;

		if ( FAILED( output.m_enumerator->GetDefaultAudioEndpoint( eRender, eConsole, &output.m_device ) ) )
			return false;

		if ( FAILED( output.m_device->Activate( __uuidof( IAudioClient ), CLSCTX_ALL, nullptr, reinterpret_cast< void** >( &output.m_client ) ) ) )
			return false;

		WAVEFORMATEX format{ };
		format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
		format.nChannels = static_cast< WORD >( audio_channels );
		format.nSamplesPerSec = static_cast< DWORD >( audio_sample_rate );
		format.wBitsPerSample = 32;
		format.nBlockAlign = static_cast< WORD >( audio_channels * sizeof( float ) );
		format.nAvgBytesPerSec = static_cast< DWORD >( audio_sample_rate * format.nBlockAlign );
		format.cbSize = 0;

		const REFERENCE_TIME duration = static_cast< REFERENCE_TIME >( audio_buffer_ms ) * 10000;
		const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;

		if ( FAILED( output.m_client->Initialize( AUDCLNT_SHAREMODE_SHARED, flags, duration, 0, &format, nullptr ) ) )
			return false;

		if ( FAILED( output.m_client->SetEventHandle( output.m_event ) ) )
			return false;

		if ( FAILED( output.m_client->GetService( __uuidof( IAudioRenderClient ), reinterpret_cast< void** >( &output.m_render ) ) ) )
			return false;

		if ( FAILED( output.m_client->GetBufferSize( &output.m_buffer_frames ) ) || output.m_buffer_frames == 0 )
			return false;

		return true;
	}

	static void close_audio_output( audio_output_t& output )
	{
		if ( output.m_client != nullptr )
			output.m_client->Stop( );

		if ( output.m_render != nullptr )
		{
			output.m_render->Release( );
			output.m_render = nullptr;
		}

		if ( output.m_client != nullptr )
		{
			output.m_client->Release( );
			output.m_client = nullptr;
		}

		if ( output.m_device != nullptr )
		{
			output.m_device->Release( );
			output.m_device = nullptr;
		}

		if ( output.m_enumerator != nullptr )
		{
			output.m_enumerator->Release( );
			output.m_enumerator = nullptr;
		}

		if ( output.m_event != nullptr )
		{
			CloseHandle( output.m_event );
			output.m_event = nullptr;
		}

		if ( output.m_com_initialized )
		{
			CoUninitialize( );
			output.m_com_initialized = false;
		}
	}

	struct playback_session_t
	{
		AVFormatContext* m_format = nullptr;
		AVCodecContext* m_video = nullptr;
		AVCodecContext* m_audio = nullptr;
		SwsContext* m_sws = nullptr;
		SwrContext* m_swr = nullptr;
		int m_video_index = -1;
		int m_audio_index = -1;
		int m_sws_source_width = 0;
		int m_sws_source_height = 0;
		int m_sws_source_format = -1;
		int m_sws_target_width = 0;
		int m_sws_target_height = 0;
		int m_swr_sample_rate = 0;
		int m_swr_channels = 0;
		int m_swr_format = -1;
		std::vector< std::uint8_t > m_convert_buffer{ };
		std::vector< float > m_resample_buffer{ };
		std::mutex m_video_mutex{ };
		std::condition_variable m_video_condition{ };
		std::deque< video_frame_item_t > m_video_frames{ };
		double m_last_pts = 0.0;
		double m_frame_step = 0.04;
		bool m_has_pts = false;
		double m_audio_next_pts = 0.0;
		bool m_audio_pts_valid = false;

		~playback_session_t( )
		{
			this->close( );
		}

		void close( );
		void wake( );
		void clear_video_queue( );
		bool open( c_player& player, const std::string& url );
		bool open_codec( int index, AVCodecContext*& context, std::string& error );
		void publish_video( c_player& player, AVFrame* frame );
		bool queue_video( c_player& player, AVFrame* frame );
		bool process_audio( c_player& player, AVFrame* frame );
		bool decode_video( c_player& player, AVPacket* packet, AVFrame* frame );
		bool decode_audio( c_player& player, AVPacket* packet, AVFrame* frame );
		void push_audio( c_player& player, const float* samples, std::size_t count, double batch_pts );
	};

	void playback_session_t::close( )
	{
		this->clear_video_queue( );

		if ( this->m_sws != nullptr )
		{
			sws_freeContext( this->m_sws );
			this->m_sws = nullptr;
		}

		if ( this->m_swr != nullptr )
			swr_free( &this->m_swr );

		if ( this->m_video != nullptr )
			avcodec_free_context( &this->m_video );

		if ( this->m_audio != nullptr )
			avcodec_free_context( &this->m_audio );

		if ( this->m_format != nullptr )
			avformat_close_input( &this->m_format );

		this->m_video_index = -1;
		this->m_audio_index = -1;
		this->m_sws_source_width = 0;
		this->m_sws_source_height = 0;
		this->m_sws_source_format = -1;
		this->m_sws_target_width = 0;
		this->m_sws_target_height = 0;
		this->m_swr_sample_rate = 0;
		this->m_swr_channels = 0;
		this->m_swr_format = -1;
	}

	void playback_session_t::wake( )
	{
		std::lock_guard< std::mutex > lock( this->m_video_mutex );
		this->m_video_condition.notify_all( );
	}

	void playback_session_t::clear_video_queue( )
	{
		std::deque< video_frame_item_t > frames{ };
		{
			std::lock_guard< std::mutex > lock( this->m_video_mutex );
			frames.swap( this->m_video_frames );
		}

		for ( video_frame_item_t& item : frames )
			av_frame_free( &item.m_frame );
	}

	bool playback_session_t::open_codec( int index, AVCodecContext*& context, std::string& error )
	{
		const AVStream* stream = this->m_format->streams[ index ];
		const AVCodec* codec = avcodec_find_decoder( stream->codecpar->codec_id );
		if ( codec == nullptr )
		{
			error = "Unsupported codec";
			return false;
		}

		context = avcodec_alloc_context3( codec );
		if ( context == nullptr )
		{
			error = "Decoder allocation failed";
			return false;
		}

		const int parameters_result = avcodec_parameters_to_context( context, stream->codecpar );
		if ( parameters_result < 0 )
		{
			error = format_av_error( parameters_result );
			return false;
		}

		context->pkt_timebase = stream->time_base;
		if ( index == this->m_video_index )
			context->thread_count = 0;

		const int open_result = avcodec_open2( context, codec, nullptr );
		if ( open_result < 0 )
		{
			error = format_av_error( open_result );
			return false;
		}

		return true;
	}

	bool playback_session_t::open( c_player& player, const std::string& url )
	{
		this->m_format = avformat_alloc_context( );
		if ( this->m_format == nullptr )
		{
			player.set_error( "Out of memory" );
			return false;
		}

		this->m_format->interrupt_callback.callback = interrupt_callback;
		this->m_format->interrupt_callback.opaque = &player.m_stop_requested;
		this->m_format->probesize = 1500000;
		this->m_format->max_analyze_duration = 2000000;

		AVDictionary* options = nullptr;
		av_dict_set( &options, "rw_timeout", "15000000", 0 );
		av_dict_set( &options, "timeout", "10000000", 0 );
		av_dict_set( &options, "user_agent", "JakeTV/0.1", 0 );

		const int open_result = avformat_open_input( &this->m_format, url.c_str( ), nullptr, &options );
		av_dict_free( &options );
		if ( open_result < 0 )
		{
			if ( !player.m_stop_requested.load( ) )
				player.set_error( format_av_error( open_result ) );
			return false;
		}

		const int info_result = avformat_find_stream_info( this->m_format, nullptr );
		if ( info_result < 0 )
		{
			if ( !player.m_stop_requested.load( ) )
				player.set_error( format_av_error( info_result ) );
			return false;
		}

		if ( player.m_stop_requested.load( ) )
			return false;

		this->m_video_index = av_find_best_stream( this->m_format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0 );
		this->m_audio_index = av_find_best_stream( this->m_format, AVMEDIA_TYPE_AUDIO, -1, this->m_video_index, nullptr, 0 );
		if ( this->m_video_index < 0 && this->m_audio_index < 0 )
		{
			player.set_error( "No playable streams" );
			return false;
		}

		std::string codec_error{ };
		if ( this->m_video_index >= 0 && !this->open_codec( this->m_video_index, this->m_video, codec_error ) )
		{
			player.set_error( "Video: " + codec_error );
			return false;
		}

		if ( this->m_audio_index >= 0 && !this->open_codec( this->m_audio_index, this->m_audio, codec_error ) )
		{
			if ( this->m_audio != nullptr )
				avcodec_free_context( &this->m_audio );
			this->m_audio_index = -1;
		}

		if ( this->m_video_index >= 0 )
		{
			AVStream* video_stream = this->m_format->streams[ this->m_video_index ];
			const AVRational rate = av_guess_frame_rate( this->m_format, video_stream, nullptr );
			if ( rate.num > 0 && rate.den > 0 )
				this->m_frame_step = static_cast< double >( rate.den ) / static_cast< double >( rate.num );

			if ( this->m_frame_step < 0.001 || this->m_frame_step > 1.0 )
				this->m_frame_step = 0.04;
		}

		return true;
	}

	void playback_session_t::publish_video( c_player& player, AVFrame* frame )
	{
		if ( frame == nullptr || frame->width <= 0 || frame->height <= 0 || frame->format < 0 )
			return;

		const AVPixelFormat source_format = static_cast< AVPixelFormat >( frame->format );
		int target_width = frame->width;
		int target_height = frame->height;

		if ( target_width > max_video_width || target_height > max_video_height )
		{
			const double scale_x = static_cast< double >( max_video_width ) / static_cast< double >( target_width );
			const double scale_y = static_cast< double >( max_video_height ) / static_cast< double >( target_height );

			const double scale = scale_x < scale_y ? scale_x : scale_y;

			target_width = std::max( 2, static_cast< int >( std::lround( static_cast< double >( target_width ) * scale ) ) );
			target_height = std::max( 2, static_cast< int >( std::lround( static_cast< double >( target_height ) * scale ) ) );
		}

		if ( this->m_sws == nullptr || this->m_sws_source_width != frame->width || this->m_sws_source_height != frame->height || this->m_sws_source_format != frame->format || this->m_sws_target_width != target_width || this->m_sws_target_height != target_height )
		{
			if ( this->m_sws != nullptr )
				sws_freeContext( this->m_sws );

			this->m_sws = sws_getContext( frame->width, frame->height, source_format, target_width, target_height, AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr );
			if ( this->m_sws == nullptr )
				return;

			this->m_sws_source_width = frame->width;
			this->m_sws_source_height = frame->height;
			this->m_sws_source_format = frame->format;
			this->m_sws_target_width = target_width;
			this->m_sws_target_height = target_height;
		}

		const std::size_t pixel_bytes = static_cast< std::size_t >( target_width ) * static_cast< std::size_t >( target_height ) * 4;
		if ( this->m_convert_buffer.size( ) < pixel_bytes )
			this->m_convert_buffer.resize( pixel_bytes );

		uint8_t* destination[ 4 ] = { this->m_convert_buffer.data( ), nullptr, nullptr, nullptr };
		int destination_linesize[ 4 ] = { target_width * 4, 0, 0, 0 };

		const int scaled_height = sws_scale( this->m_sws, frame->data, frame->linesize, 0, frame->height, destination, destination_linesize );
		if ( scaled_height <= 0 )
			return;

		{
			std::lock_guard< std::mutex > lock( player.m_frame_mutex );
			player.m_frame_pixels.swap( this->m_convert_buffer );
			player.m_frame_width = target_width;
			player.m_frame_height = target_height;
			player.m_frame_sequence++;
		}
	}

	bool playback_session_t::queue_video( c_player& player, AVFrame* frame )
	{
		if ( frame->width <= 0 || frame->height <= 0 || frame->format < 0 )
			return true;

		double pts = 0.0;
		const bool has_pts = frame_pts_seconds( frame, this->m_format->streams[ this->m_video_index ], pts );

		if ( !has_pts )
			pts = this->m_last_pts + this->m_frame_step;
		else if ( this->m_has_pts && pts <= this->m_last_pts )
			pts = this->m_last_pts + this->m_frame_step;

		this->m_last_pts = pts;
		this->m_has_pts = true;

		AVFrame* queued = av_frame_clone( frame );
		if ( queued == nullptr )
			return true;

		{
			std::unique_lock< std::mutex > lock( this->m_video_mutex );
			while ( !player.m_stop_requested.load( ) )
			{
				if ( this->m_video_frames.empty( ) )
					break;
				if ( this->m_video_frames.size( ) < video_queue_max_frames && pts - this->m_video_frames.front( ).m_pts < video_queue_max_seconds )
					break;

				this->m_video_condition.wait_for( lock, std::chrono::milliseconds( 20 ) );
			}

			if ( player.m_stop_requested.load( ) )
			{
				lock.unlock( );
				av_frame_free( &queued );
				return false;
			}

			video_frame_item_t item{ };
			item.m_frame = queued;
			item.m_pts = pts;
			this->m_video_frames.push_back( item );
		}

		this->m_video_condition.notify_all( );
		return true;
	}

	void playback_session_t::push_audio( c_player& player, const float* samples, std::size_t count, double batch_pts )
	{
		if ( samples == nullptr || count == 0 )
			return;

		const double frames_to_seconds = 1.0 / static_cast< double >( audio_sample_rate );

		if ( count > audio_ring_capacity )
		{
			const std::size_t dropped = count - audio_ring_capacity;
			batch_pts += static_cast< double >( dropped / audio_channels ) * frames_to_seconds;
			samples += dropped;
			count = audio_ring_capacity;
		}

		std::lock_guard< std::mutex > lock( player.m_audio_mutex );
		if ( player.m_audio_trim_enabled && batch_pts < player.m_audio_trim_pts )
		{
			const double ahead_seconds = player.m_audio_trim_pts - batch_pts;
			const std::size_t total_frames = count / audio_channels;
			const std::size_t skip_frames = static_cast< std::size_t >( std::ceil( ahead_seconds * static_cast< double >( audio_sample_rate ) ) );
			if ( skip_frames >= total_frames )
				return;

			batch_pts += static_cast< double >( skip_frames ) * frames_to_seconds;
			samples += skip_frames * audio_channels;
			count -= skip_frames * audio_channels;
		}

		std::deque< float >& buffer = player.m_audio_samples;
		if ( !player.m_audio_pts_valid )
		{
			player.m_audio_front_pts = batch_pts;
			player.m_audio_pts_valid = true;
		}
		else if ( buffer.empty( ) )
		{
			if ( std::abs( batch_pts - player.m_audio_front_pts ) > 0.02 )
				player.m_audio_front_pts = batch_pts;
		}

		const std::size_t total = buffer.size( ) + count;
		if ( total > audio_ring_capacity )
		{
			const std::size_t overflow = total - audio_ring_capacity;
			const std::size_t drop = overflow < buffer.size( ) ? overflow : buffer.size( );
			for ( std::size_t i = 0; i < drop; i++ )
				buffer.pop_front( );
			player.m_audio_front_pts += static_cast< double >( drop / audio_channels ) * frames_to_seconds;
		}

		buffer.insert( buffer.end( ), samples, samples + count );
	}

	bool playback_session_t::process_audio( c_player& player, AVFrame* frame )
	{
		if ( this->m_audio == nullptr || frame->nb_samples <= 0 || frame->sample_rate <= 0 || frame->format < 0 )
			return true;

		const int channels = frame->ch_layout.nb_channels > 0 ? frame->ch_layout.nb_channels : this->m_audio->ch_layout.nb_channels;
		if ( channels <= 0 )
			return true;

		if ( this->m_swr == nullptr || this->m_swr_sample_rate != frame->sample_rate || this->m_swr_channels != channels || this->m_swr_format != frame->format )
		{
			if ( this->m_swr != nullptr )
				swr_free( &this->m_swr );

			AVChannelLayout input_layout{ };
			if ( frame->ch_layout.nb_channels > 0 )
				av_channel_layout_copy( &input_layout, &frame->ch_layout );
			else if ( this->m_audio->ch_layout.nb_channels > 0 )
				av_channel_layout_copy( &input_layout, &this->m_audio->ch_layout );
			else
				av_channel_layout_default( &input_layout, channels );

			AVChannelLayout output_layout{ };
			av_channel_layout_default( &output_layout, audio_channels );

			SwrContext* resampler = nullptr;
			const int alloc_result = swr_alloc_set_opts2( &resampler, &output_layout, AV_SAMPLE_FMT_FLT, audio_sample_rate, &input_layout, static_cast< AVSampleFormat >( frame->format ), frame->sample_rate, 0, nullptr );
			av_channel_layout_uninit( &input_layout );
			av_channel_layout_uninit( &output_layout );
			if ( alloc_result < 0 || resampler == nullptr )
			{
				if ( resampler != nullptr )
					swr_free( &resampler );

				return true;
			}

			if ( swr_init( resampler ) < 0 )
			{
				swr_free( &resampler );
				return true;
			}

			this->m_swr = resampler;
			this->m_swr_sample_rate = frame->sample_rate;
			this->m_swr_channels = channels;
			this->m_swr_format = frame->format;
		}

		const int64_t delay = swr_get_delay( this->m_swr, frame->sample_rate );
		const int64_t output_capacity = av_rescale_rnd( delay + frame->nb_samples, audio_sample_rate, frame->sample_rate, AV_ROUND_UP );
		if ( output_capacity <= 0 || output_capacity > 1024 * 1024 )
			return true;

		const int max_samples = static_cast< int >( output_capacity );
		this->m_resample_buffer.resize( static_cast< std::size_t >( max_samples ) * audio_channels );

		uint8_t* output_data[ 1 ] = { reinterpret_cast< uint8_t* >( this->m_resample_buffer.data( ) ) };
		const uint8_t** input_data = const_cast< const uint8_t** >( frame->extended_data );

		const int converted = swr_convert( this->m_swr, output_data, max_samples, input_data, frame->nb_samples );
		if ( converted <= 0 )
			return true;

		double frame_pts = 0.0;
		const bool has_frame_pts = this->m_audio_index >= 0 && frame_pts_seconds( frame, this->m_format->streams[ this->m_audio_index ], frame_pts );
		if ( !this->m_audio_pts_valid )
		{
			this->m_audio_next_pts = has_frame_pts ? frame_pts : 0.0;
			this->m_audio_pts_valid = true;
		}
		else if ( has_frame_pts && std::abs( frame_pts - this->m_audio_next_pts ) > 0.5 )
		{
			this->m_audio_next_pts = frame_pts;
		}

		const double batch_pts = this->m_audio_next_pts;
		this->m_audio_next_pts += static_cast< double >( converted ) / static_cast< double >( audio_sample_rate );
		this->push_audio( player, this->m_resample_buffer.data( ), static_cast< std::size_t >( converted ) * audio_channels, batch_pts );

		return true;
	}

	bool playback_session_t::decode_video( c_player& player, AVPacket* packet, AVFrame* frame )
	{
		if ( avcodec_send_packet( this->m_video, packet ) < 0 )
			return true;

		while ( !player.m_stop_requested.load( ) )
		{
			const int result = avcodec_receive_frame( this->m_video, frame );
			if ( result < 0 )
				break;

			const bool keep_going = this->queue_video( player, frame );
			av_frame_unref( frame );
			if ( !keep_going )
				return false;
		}

		return !player.m_stop_requested.load( );
	}

	bool playback_session_t::decode_audio( c_player& player, AVPacket* packet, AVFrame* frame )
	{
		if ( avcodec_send_packet( this->m_audio, packet ) < 0 )
			return true;

		while ( !player.m_stop_requested.load( ) )
		{
			const int result = avcodec_receive_frame( this->m_audio, frame );
			if ( result < 0 )
				break;

			this->process_audio( player, frame );
			av_frame_unref( frame );
		}

		return !player.m_stop_requested.load( );
	}

	c_player::c_player( )
	{
		timeBeginPeriod( 1 );
	}

	c_player::~c_player( )
	{
		this->stop( );
		timeEndPeriod( 1 );
	}

	void c_player::open( const std::string& url )
	{
		this->stop( );
		if ( url.empty( ) )
			return;

		this->m_stop_requested.store( false );
		this->m_paused.store( false );
		this->m_started.store( false );
		this->m_playback_done.store( false );
		this->m_audio_ready.store( false );
		this->m_audio_initialized.store( false );
		this->reset_audio_timeline( );
		this->m_state.store( e_playback_state::playback_state_connecting );
		this->m_session = std::make_unique< playback_session_t >( );

		this->m_audio_thread = std::thread( &c_player::audio_thread, this );
		this->m_playback_thread = std::thread( &c_player::playback_thread, this, url );
	}

	void c_player::stop( )
	{
		this->m_stop_requested.store( true );

		{
			std::lock_guard< std::mutex > lock( this->m_control_mutex );
			this->m_paused.store( false );
		}

		this->m_control_condition.notify_all( );

		if ( this->m_session != nullptr )
			this->m_session->wake( );

		if ( this->m_playback_thread.joinable( ) )
			this->m_playback_thread.join( );
		if ( this->m_presentation_thread.joinable( ) )
			this->m_presentation_thread.join( );
		if ( this->m_audio_thread.joinable( ) )
			this->m_audio_thread.join( );

		this->m_session.reset( );
		this->release_texture( );

		{
			std::lock_guard< std::mutex > lock( this->m_frame_mutex );
			this->m_frame_pixels.clear( );
			this->m_frame_width = 0;
			this->m_frame_height = 0;
			this->m_frame_sequence++;
			this->m_upload_pixels.clear( );
			this->m_upload_width = 0;
			this->m_upload_height = 0;
			this->m_upload_sequence = 0;
			this->m_uploaded_sequence = this->m_frame_sequence;
			this->m_upload_pending = false;
		}

		this->reset_audio_timeline( );

		{
			std::lock_guard< std::mutex > lock( this->m_error_mutex );
			this->m_error.clear( );
		}

		this->m_started.store( false );
		this->m_playback_done.store( false );
		this->m_audio_ready.store( false );
		this->m_audio_initialized.store( false );
		this->m_state.store( e_playback_state::playback_state_idle );
	}

	void c_player::reset_audio_timeline( )
	{
		{
			std::lock_guard< std::mutex > lock( this->m_audio_mutex );
			this->m_audio_samples.clear( );
			this->m_audio_front_pts = 0.0;
			this->m_audio_pts_valid = false;
			this->m_audio_trim_enabled = false;
			this->m_audio_trim_pts = 0.0;
		}

		this->m_audio_clock_pts.store( 0.0 );
		this->m_audio_clock_stamp_ns.store( 0 );
		this->m_audio_clock_valid.store( false );
		this->m_audio_clock_frozen.store( false );
		this->m_audio_clock_running.store( false );
	}

	void c_player::pause( )
	{
		const e_playback_state current = this->m_state.load( );
		if ( current != e_playback_state::playback_state_playing && current != e_playback_state::playback_state_connecting && current != e_playback_state::playback_state_paused )
			return;

		{
			std::lock_guard< std::mutex > lock( this->m_control_mutex );
			this->m_paused.store( true );
			this->m_state.store( e_playback_state::playback_state_paused );
		}

		this->m_control_condition.notify_all( );
	}

	void c_player::resume( )
	{
		if ( this->m_state.load( ) != e_playback_state::playback_state_paused )
			return;

		{
			std::lock_guard< std::mutex > lock( this->m_control_mutex );
			this->m_paused.store( false );
			this->m_state.store( e_playback_state::playback_state_playing );
		}

		this->m_control_condition.notify_all( );
	}

	void c_player::toggle_pause( )
	{
		const e_playback_state current = this->m_state.load( );
		if ( current == e_playback_state::playback_state_paused )
			this->resume( );
		else
			this->pause( );
	}

	void c_player::set_volume( float volume )
	{
		this->m_volume.store( std::clamp( volume, 0.0f, 1.0f ) );
	}

	void c_player::set_muted( bool muted )
	{
		this->m_muted.store( muted );
	}

	void c_player::update( )
	{
		if ( !this->m_upload_pending )
		{
			std::lock_guard< std::mutex > lock( this->m_frame_mutex );
			if ( this->m_frame_sequence == this->m_uploaded_sequence || this->m_frame_width <= 0 || this->m_frame_height <= 0 )
				return;

			const std::size_t pixel_bytes = static_cast< std::size_t >( this->m_frame_width ) * static_cast< std::size_t >( this->m_frame_height ) * 4;
			if ( this->m_frame_pixels.size( ) < pixel_bytes )
				return;

			if ( this->m_upload_pixels.size( ) != pixel_bytes )
				this->m_upload_pixels.resize( pixel_bytes );
			memcpy( this->m_upload_pixels.data( ), this->m_frame_pixels.data( ), pixel_bytes );
			this->m_upload_width = this->m_frame_width;
			this->m_upload_height = this->m_frame_height;
			this->m_upload_sequence = this->m_frame_sequence;
			this->m_upload_pending = true;
		}

		ID3D11Device* device = window.device( );
		ID3D11DeviceContext* context = window.context( );
		if ( device == nullptr || context == nullptr )
			return;

		if ( this->m_texture == nullptr || this->m_texture_width != this->m_upload_width || this->m_texture_height != this->m_upload_height )
		{
			this->release_texture( );

			D3D11_TEXTURE2D_DESC desc{ };
			desc.Width = static_cast< UINT >( this->m_upload_width );
			desc.Height = static_cast< UINT >( this->m_upload_height );
			desc.MipLevels = 1;
			desc.ArraySize = 1;
			desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
			desc.SampleDesc.Count = 1;
			desc.Usage = D3D11_USAGE_DYNAMIC;
			desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			ID3D11Texture2D* texture = nullptr;
			if ( FAILED( device->CreateTexture2D( &desc, nullptr, &texture ) ) || texture == nullptr )
			{
				this->m_upload_pending = false;
				return;
			}

			D3D11_SHADER_RESOURCE_VIEW_DESC view_desc{ };
			view_desc.Format = desc.Format;
			view_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
			view_desc.Texture2D.MipLevels = 1;

			ID3D11ShaderResourceView* view = nullptr;
			if ( FAILED( device->CreateShaderResourceView( texture, &view_desc, &view ) ) || view == nullptr )
			{
				texture->Release( );
				this->m_upload_pending = false;
				return;
			}

			this->m_texture = texture;
			this->m_view = view;
			this->m_texture_width = this->m_upload_width;
			this->m_texture_height = this->m_upload_height;
		}

		D3D11_MAPPED_SUBRESOURCE mapped{ };
		if ( FAILED( context->Map( this->m_texture, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped ) ) || mapped.pData == nullptr )
		{
			this->m_upload_pending = false;
			return;
		}

		const std::size_t row_bytes = static_cast< std::size_t >( this->m_upload_width ) * 4;
		for ( int y = 0; y < this->m_upload_height; y++ )
		{
			std::uint8_t* destination = static_cast< std::uint8_t* >( mapped.pData ) + static_cast< std::size_t >( y ) * mapped.RowPitch;
			memcpy( destination, this->m_upload_pixels.data( ) + static_cast< std::size_t >( y ) * row_bytes, row_bytes );
		}

		context->Unmap( this->m_texture, 0 );
		this->m_uploaded_sequence = this->m_upload_sequence;
		this->m_upload_pending = false;
	}

	e_playback_state c_player::state( ) const
	{
		return this->m_state.load( );
	}

	std::string c_player::error( ) const
	{
		std::lock_guard< std::mutex > lock( this->m_error_mutex );
		return this->m_error;
	}

	ID3D11ShaderResourceView* c_player::video_view( ) const
	{
		return this->m_view;
	}

	int c_player::video_width( ) const
	{
		return this->m_texture_width;
	}

	int c_player::video_height( ) const
	{
		return this->m_texture_height;
	}

	float c_player::volume( ) const
	{
		return this->m_volume.load( );
	}

	bool c_player::muted( ) const
	{
		return this->m_muted.load( );
	}

	void c_player::playback_thread( const std::string& url )
	{
		if ( this->m_session == nullptr )
			return;

		playback_session_t& session = *this->m_session;
		if ( !session.open( *this, url ) )
		{
			this->m_playback_done.store( true );
			this->m_control_condition.notify_all( );
			session.wake( );
			return;
		}

		if ( this->m_stop_requested.load( ) )
		{
			this->m_playback_done.store( true );
			this->m_control_condition.notify_all( );
			session.wake( );
			return;
		}

		{
			std::lock_guard< std::mutex > lock( this->m_control_mutex );
			this->m_state.store( this->m_paused.load( ) ? e_playback_state::playback_state_paused : e_playback_state::playback_state_playing );
		}

		this->m_control_condition.notify_all( );
		this->m_presentation_thread = std::thread( &c_player::presentation_thread, this );

		AVPacket* packet = av_packet_alloc( );
		AVFrame* frame = av_frame_alloc( );
		if ( packet == nullptr || frame == nullptr )
			this->set_error( "Out of memory" );
		else
		{
			while ( !this->m_stop_requested.load( ) )
			{
				const int read_result = av_read_frame( session.m_format, packet );
				if ( read_result < 0 )
				{
					if ( !this->m_stop_requested.load( ) )
					{
						if ( read_result == AVERROR_EOF )
							this->set_error( "Stream ended" );
						else
							this->set_error( format_av_error( read_result ) );
					}

					break;
				}

				bool keep_going = true;
				if ( packet->stream_index == session.m_video_index )
					keep_going = session.decode_video( *this, packet, frame );
				else if ( packet->stream_index == session.m_audio_index )
					keep_going = session.decode_audio( *this, packet, frame );

				av_packet_unref( packet );

				if ( !keep_going )
					break;

				if ( session.m_video_index < 0 && !this->wait_audio_space( ) )
					break;
			}
		}

		if ( packet != nullptr )
			av_packet_free( &packet );
		if ( frame != nullptr )
			av_frame_free( &frame );

		this->m_playback_done.store( true );
		this->m_control_condition.notify_all( );

		session.wake( );
	}

	static void discard_video_before( playback_session_t& session, double pts )
	{
		std::deque< video_frame_item_t > dropped{ };
		{
			std::lock_guard< std::mutex > lock( session.m_video_mutex );
			while ( !session.m_video_frames.empty( ) && session.m_video_frames.front( ).m_pts < pts )
			{
				dropped.push_back( session.m_video_frames.front( ) );
				session.m_video_frames.pop_front( );
			}
			session.m_video_condition.notify_all( );
		}

		for ( video_frame_item_t& item : dropped )
			av_frame_free( &item.m_frame );
	}

	void c_player::set_audio_start( double pts )
	{
		std::lock_guard< std::mutex > lock( this->m_audio_mutex );
		this->m_audio_trim_enabled = true;
		this->m_audio_trim_pts = pts;

		if ( !this->m_audio_pts_valid )
		{
			this->m_audio_front_pts = pts;
			this->m_audio_pts_valid = true;
			return;
		}

		if ( this->m_audio_front_pts >= pts )
			return;

		const double ahead_seconds = pts - this->m_audio_front_pts;
		const std::size_t drop_frames = static_cast< std::size_t >( std::ceil( ahead_seconds * static_cast< double >( audio_sample_rate ) ) );
		const std::size_t available_frames = this->m_audio_samples.size( ) / audio_channels;
		if ( drop_frames >= available_frames )
		{
			this->m_audio_samples.clear( );
			this->m_audio_front_pts = pts;
			return;
		}

		const std::size_t drop_floats = drop_frames * audio_channels;
		for ( std::size_t i = 0; i < drop_floats; i++ )
			this->m_audio_samples.pop_front( );
		this->m_audio_front_pts += static_cast< double >( drop_frames ) / static_cast< double >( audio_sample_rate );
	}

	void c_player::update_audio_clock( double pts )
	{
		if ( !this->m_audio_clock_valid.load( ) )
		{
			this->begin_audio_clock( pts );
			return;
		}

		const std::int64_t now_ns = steady_now_ns( );
		const std::int64_t previous_stamp = this->m_audio_clock_stamp_ns.load( );
		double predicted = this->m_audio_clock_pts.load( );
		if ( !this->m_audio_clock_frozen.load( ) && previous_stamp > 0 && now_ns > previous_stamp )
			predicted += static_cast< double >( now_ns - previous_stamp ) * 1e-9;
		const double error = pts - predicted;
		if ( std::abs( error ) > 0.1 )
			this->m_audio_clock_pts.store( pts );
		else
			this->m_audio_clock_pts.store( predicted + error * 0.1 );
		this->m_audio_clock_stamp_ns.store( now_ns );
		this->m_audio_clock_frozen.store( false );
	}

	void c_player::begin_audio_clock( double pts )
	{
		this->m_audio_clock_pts.store( pts );
		this->m_audio_clock_stamp_ns.store( steady_now_ns( ) );
		this->m_audio_clock_frozen.store( false );
		this->m_audio_clock_valid.store( true );
		this->m_audio_clock_running.store( true );
		this->m_control_condition.notify_all( );
	}

	void c_player::freeze_audio_clock( double pts )
	{
		this->m_audio_clock_pts.store( pts );
		this->m_audio_clock_stamp_ns.store( steady_now_ns( ) );
		this->m_audio_clock_frozen.store( true );
		this->m_audio_clock_valid.store( true );
		this->m_audio_clock_running.store( false );
		this->m_control_condition.notify_all( );
	}

	void c_player::resume_audio_clock( )
	{
		if ( !this->m_audio_clock_valid.load( ) )
			return;

		this->m_audio_clock_stamp_ns.store( steady_now_ns( ) );
		this->m_audio_clock_frozen.store( false );
		this->m_audio_clock_running.store( true );
		this->m_control_condition.notify_all( );
	}

	double c_player::audio_clock_now( ) const
	{
		const double pts = this->m_audio_clock_pts.load( );
		if ( this->m_audio_clock_frozen.load( ) || !this->m_audio_clock_running.load( ) )
			return pts;

		const std::int64_t stamp = this->m_audio_clock_stamp_ns.load( );
		const std::int64_t now = steady_now_ns( );
		if ( stamp <= 0 || now <= stamp )
			return pts;

		const double elapsed = static_cast< double >( now - stamp ) * 1e-9;
		return pts + ( elapsed > 0.5 ? 0.5 : elapsed );
	}

	void c_player::fill_audio_buffer( std::uint32_t frames, std::uint8_t* data )
	{
		if ( data == nullptr || frames == 0 )
			return;

		const std::size_t total_floats = static_cast< std::size_t >( frames ) * audio_channels;
		float* samples = reinterpret_cast< float* >( data );
		std::size_t filled = 0;
		{
			std::lock_guard< std::mutex > lock( this->m_audio_mutex );
			const std::size_t available = total_floats < this->m_audio_samples.size( ) ? total_floats : this->m_audio_samples.size( );
			for ( std::size_t i = 0; i < available; i++ )
			{
				samples[ i ] = this->m_audio_samples.front( );
				this->m_audio_samples.pop_front( );
			}
			filled = available;
			if ( this->m_audio_pts_valid )
				this->m_audio_front_pts += static_cast< double >( frames ) / static_cast< double >( audio_sample_rate );
		}

		if ( filled < total_floats )
			memset( samples + filled, 0, ( total_floats - filled ) * sizeof( float ) );

		const float gain = this->m_muted.load( ) ? 0.0f : this->m_volume.load( );
		for ( std::size_t i = 0; i < total_floats; i++ )
			samples[ i ] *= gain;
	}

	void c_player::wait_prefill( playback_session_t& session, double video_seconds, double& start_pts )
	{
		const bool has_video = session.m_video_index >= 0;
		const bool has_audio_stream = session.m_audio_index >= 0;
		const std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now( ) + std::chrono::milliseconds( video_prefill_timeout_ms );
		start_pts = 0.0;

		while ( !this->m_stop_requested.load( ) && !this->m_playback_done.load( ) )
		{
			if ( has_audio_stream && !this->m_audio_initialized.load( ) )
			{
				if ( std::chrono::steady_clock::now( ) >= deadline )
					break;
				std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
				continue;
			}

			const bool audio_device = has_audio_stream && this->m_audio_ready.load( );

			bool video_has = false;
			double video_front_pts = 0.0;
			double video_span = 0.0;
			std::size_t video_size = 0;
			bool video_full = false;
			if ( has_video )
			{
				std::lock_guard< std::mutex > lock( session.m_video_mutex );
				if ( !session.m_video_frames.empty( ) )
				{
					video_has = true;
					video_size = session.m_video_frames.size( );
					video_front_pts = session.m_video_frames.front( ).m_pts;
					video_span = session.m_video_frames.back( ).m_pts - video_front_pts;
					video_full = video_size >= video_queue_max_frames || video_span >= video_queue_max_seconds - 0.02;
				}
			}

			if ( has_video && video_has && audio_device )
			{
				bool audio_has_pts = false;
				double audio_front_pts = 0.0;
				{
					std::lock_guard< std::mutex > lock( this->m_audio_mutex );
					audio_has_pts = this->m_audio_pts_valid;
					audio_front_pts = this->m_audio_front_pts;
				}

				if ( audio_has_pts && audio_front_pts > video_front_pts + 0.005 )
				{
					discard_video_before( session, audio_front_pts );
					continue;
				}

				if ( !this->m_audio_trim_enabled || start_pts != video_front_pts )
				{
					this->set_audio_start( video_front_pts );
					start_pts = video_front_pts;
				}
			}

			if ( has_video && !video_has && std::chrono::steady_clock::now( ) >= deadline )
				break;

			bool audio_ready = !audio_device;
			if ( audio_device )
			{
				std::size_t audio_floats = 0;
				{
					std::lock_guard< std::mutex > lock( this->m_audio_mutex );
					audio_floats = this->m_audio_samples.size( );
				}
				audio_ready = audio_floats >= audio_prefill_samples;
			}

			const bool video_ready = !has_video || ( video_has && ( ( video_size >= 2 && video_span >= video_seconds ) || video_full ) );
			if ( ( video_ready && audio_ready ) || std::chrono::steady_clock::now( ) >= deadline )
				break;

			std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
		}

		if ( start_pts == 0.0 && has_audio_stream && this->m_audio_ready.load( ) )
		{
			std::lock_guard< std::mutex > lock( this->m_audio_mutex );
			if ( this->m_audio_pts_valid )
				start_pts = this->m_audio_front_pts;
		}

		{
			std::lock_guard< std::mutex > lock( this->m_audio_mutex );
			this->m_audio_trim_enabled = false;
		}
	}

	void c_player::presentation_thread( )
	{
		if ( this->m_session == nullptr )
			return;

		playback_session_t& session = *this->m_session;
		double start_pts = 0.0;
		this->wait_prefill( session, video_prefill_seconds, start_pts );
		bool use_audio_clock = session.m_audio_index >= 0 && this->m_audio_ready.load( );
		this->m_started.store( true );
		this->m_control_condition.notify_all( );

		if ( session.m_video_index < 0 )
		{
			while ( !this->m_stop_requested.load( ) && !this->m_playback_done.load( ) )
				std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );

			session.clear_video_queue( );
			return;
		}

		if ( use_audio_clock && !this->wait_audio_clock_started( ) )
			use_audio_clock = false;

		if ( this->m_stop_requested.load( ) )
		{
			session.clear_video_queue( );
			return;
		}

		std::chrono::steady_clock::time_point base_wall{ };
		double base_pts = 0.0;
		bool clock_started = false;

		while ( !this->m_stop_requested.load( ) )
		{
			if ( use_audio_clock )
			{
				if ( !this->wait_audio_pause( ) )
					break;
			}
			else if ( !this->wait_while_paused( base_wall ) )
				break;

			AVFrame* frame = nullptr;
			double pts = 0.0;
			bool reset_clock = false;
			{
				std::unique_lock< std::mutex > lock( session.m_video_mutex );
				const std::chrono::steady_clock::time_point empty_begin = std::chrono::steady_clock::now( );

				while ( !this->m_stop_requested.load( ) && !this->m_playback_done.load( ) && session.m_video_frames.empty( ) )
					session.m_video_condition.wait_for( lock, std::chrono::milliseconds( 20 ) );

				if ( this->m_stop_requested.load( ) )
					break;

				if ( session.m_video_frames.empty( ) )
				{
					if ( this->m_playback_done.load( ) )
						break;

					continue;
				}

				const std::chrono::steady_clock::duration empty_duration = std::chrono::steady_clock::now( ) - empty_begin;
				if ( !use_audio_clock && clock_started && empty_duration >= std::chrono::milliseconds( video_starve_reset_ms ) )
					reset_clock = true;

				frame = session.m_video_frames.front( ).m_frame;
				pts = session.m_video_frames.front( ).m_pts;
				session.m_video_frames.pop_front( );
			}

			session.m_video_condition.notify_all( );

			if ( reset_clock )
				clock_started = false;

			bool timed_with_audio = false;
			if ( use_audio_clock )
			{
				if ( !this->wait_until_audio_due( pts ) )
				{
					av_frame_free( &frame );
					break;
				}

				if ( !this->m_audio_clock_running.load( ) && !this->m_paused.load( ) && !this->m_audio_ready.load( ) )
				{
					use_audio_clock = false;
					clock_started = false;
				}
				else
				{
					timed_with_audio = true;
					const double late_seconds = this->audio_clock_now( ) - pts;
					if ( late_seconds > static_cast< double >( max_video_late_ms ) * 0.001 )
					{
						av_frame_free( &frame );
						continue;
					}
				}
			}

			if ( !timed_with_audio )
			{
				double due_seconds = 0.0;
				if ( !clock_started )
				{
					clock_started = true;
					base_pts = pts;
					base_wall = std::chrono::steady_clock::now( );
				}
				else
				{
					due_seconds = pts - base_pts;
					if ( due_seconds < -1.0 || due_seconds > max_clock_jump_seconds )
					{
						base_pts = pts;
						base_wall = std::chrono::steady_clock::now( );
						due_seconds = 0.0;
					}

					if ( !this->wait_until_due( base_wall, due_seconds ) )
					{
						av_frame_free( &frame );
						break;
					}
				}

				const std::chrono::steady_clock::time_point due_wall = base_wall + std::chrono::duration_cast< std::chrono::steady_clock::duration >( std::chrono::duration< double >( due_seconds ) );
				const long long late_ms = std::chrono::duration_cast< std::chrono::milliseconds >( std::chrono::steady_clock::now( ) - due_wall ).count( );
				if ( late_ms > max_video_late_ms )
				{
					av_frame_free( &frame );
					continue;
				}
			}

			session.publish_video( *this, frame );
			av_frame_free( &frame );
		}

		session.clear_video_queue( );
	}

	void c_player::audio_thread( )
	{
		audio_output_t output{ };
		if ( !open_audio_output( output ) )
		{
			close_audio_output( output );
			this->m_audio_ready.store( false );
			this->m_audio_initialized.store( true );
			this->m_control_condition.notify_all( );
			return;
		}

		this->m_audio_ready.store( true );
		this->m_audio_initialized.store( true );
		this->m_control_condition.notify_all( );

		bool device_started = false;
		bool primed = false;
		while ( !this->m_stop_requested.load( ) )
		{
			if ( !this->m_started.load( ) )
			{
				if ( this->m_playback_done.load( ) )
					break;
				std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
				continue;
			}

			if ( this->m_paused.load( ) )
			{
				if ( device_started )
				{
					UINT32 padding = 0;
					if ( SUCCEEDED( output.m_client->GetCurrentPadding( &padding ) ) )
					{
						double front_pts = 0.0;
						bool pts_valid = false;
						{
							std::lock_guard< std::mutex > lock( this->m_audio_mutex );
							front_pts = this->m_audio_front_pts;
							pts_valid = this->m_audio_pts_valid;
						}
						if ( pts_valid )
							this->freeze_audio_clock( front_pts - static_cast< double >( padding ) / static_cast< double >( audio_sample_rate ) );
						else
							this->freeze_audio_clock( this->audio_clock_now( ) );
					}
					else
					{
						this->freeze_audio_clock( this->audio_clock_now( ) );
					}
					output.m_client->Stop( );
					device_started = false;
				}
				else if ( this->m_audio_clock_running.load( ) )
				{
					this->m_audio_clock_running.store( false );
					this->m_audio_clock_frozen.store( true );
					this->m_audio_clock_stamp_ns.store( steady_now_ns( ) );
				}

				std::unique_lock< std::mutex > lock( this->m_control_mutex );
				this->m_control_condition.wait_for( lock, std::chrono::milliseconds( 20 ), [ this ]
				{
					return !this->m_paused.load( ) || this->m_stop_requested.load( );
				} );
				continue;
			}

			if ( this->m_playback_done.load( ) )
			{
				bool empty = false;
				{
					std::lock_guard< std::mutex > lock( this->m_audio_mutex );
					empty = this->m_audio_samples.empty( );
				}
				if ( empty )
					break;
			}

			if ( !device_started )
			{
				if ( !primed )
				{
					UINT32 padding = 0;
					if ( FAILED( output.m_client->GetCurrentPadding( &padding ) ) )
						break;
					const UINT32 frames = output.m_buffer_frames > padding ? output.m_buffer_frames - padding : 0;
					double first_pts = 0.0;
					bool pts_valid = false;
					{
						std::lock_guard< std::mutex > lock( this->m_audio_mutex );
						first_pts = this->m_audio_front_pts;
						pts_valid = this->m_audio_pts_valid;
					}
					if ( frames > 0 )
					{
						BYTE* data = nullptr;
						if ( FAILED( output.m_render->GetBuffer( frames, &data ) ) || data == nullptr )
							break;
						this->fill_audio_buffer( frames, data );
						output.m_render->ReleaseBuffer( frames, 0 );
					}
					const HRESULT start_result = output.m_client->Start( );
					if ( FAILED( start_result ) )
					{
						this->m_audio_ready.store( false );
						this->m_control_condition.notify_all( );
						break;
					}
					device_started = true;
					primed = true;
					if ( pts_valid )
						this->begin_audio_clock( first_pts );
				}
				else
				{
					const HRESULT start_result = output.m_client->Start( );
					if ( FAILED( start_result ) )
					{
						this->m_audio_ready.store( false );
						this->m_control_condition.notify_all( );
						break;
					}
					device_started = true;
					this->resume_audio_clock( );
				}
				continue;
			}

			const DWORD wait_result = WaitForSingleObject( output.m_event, 20 );
			if ( this->m_stop_requested.load( ) )
				break;
			if ( this->m_paused.load( ) )
				continue;
			if ( this->m_playback_done.load( ) )
			{
				bool empty = false;
				{
					std::lock_guard< std::mutex > lock( this->m_audio_mutex );
					empty = this->m_audio_samples.empty( );
				}
				if ( empty )
					break;
			}

			if ( wait_result != WAIT_OBJECT_0 )
				continue;

			UINT32 padding = 0;
			if ( FAILED( output.m_client->GetCurrentPadding( &padding ) ) )
				break;

			double front_pts = 0.0;
			bool pts_valid = false;
			{
				std::lock_guard< std::mutex > lock( this->m_audio_mutex );
				front_pts = this->m_audio_front_pts;
				pts_valid = this->m_audio_pts_valid;
			}
			if ( pts_valid )
				this->update_audio_clock( front_pts - static_cast< double >( padding ) / static_cast< double >( audio_sample_rate ) );

			if ( padding >= output.m_buffer_frames )
				continue;

			const UINT32 frames = output.m_buffer_frames - padding;
			BYTE* data = nullptr;
			if ( FAILED( output.m_render->GetBuffer( frames, &data ) ) || data == nullptr )
				continue;
			this->fill_audio_buffer( frames, data );
			output.m_render->ReleaseBuffer( frames, 0 );
		}

		close_audio_output( output );
		this->m_audio_ready.store( false );
		this->m_audio_clock_running.store( false );
		this->m_control_condition.notify_all( );
	}

	bool c_player::wait_while_paused( std::chrono::steady_clock::time_point& base_wall )
	{
		if ( !this->m_paused.load( ) )
			return !this->m_stop_requested.load( );

		const std::chrono::steady_clock::time_point pause_begin = std::chrono::steady_clock::now( );

		std::unique_lock< std::mutex > lock( this->m_control_mutex );

		this->m_control_condition.wait( lock, [ this ]
		{
			return !this->m_paused.load( ) || this->m_stop_requested.load( );
		} );

		base_wall += std::chrono::steady_clock::now( ) - pause_begin;
		return !this->m_stop_requested.load( );
	}

	bool c_player::wait_audio_pause( )
	{
		if ( !this->m_paused.load( ) )
			return !this->m_stop_requested.load( );

		std::unique_lock< std::mutex > lock( this->m_control_mutex );
		this->m_control_condition.wait( lock, [ this ]
		{
			return !this->m_paused.load( ) || this->m_stop_requested.load( );
		} );
		return !this->m_stop_requested.load( );
	}

	bool c_player::wait_audio_clock_started( )
	{
		std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now( ) + std::chrono::milliseconds( 1500 );
		while ( !this->m_stop_requested.load( ) )
		{
			if ( this->m_audio_clock_running.load( ) )
				return true;
			if ( !this->m_audio_ready.load( ) || this->m_playback_done.load( ) )
				return false;

			std::unique_lock< std::mutex > lock( this->m_control_mutex );
			if ( this->m_paused.load( ) )
			{
				this->m_control_condition.wait( lock, [ this ]
				{
					return !this->m_paused.load( ) || this->m_stop_requested.load( );
				} );
				deadline = std::chrono::steady_clock::now( ) + std::chrono::milliseconds( 1500 );
				continue;
			}

			if ( std::chrono::steady_clock::now( ) >= deadline )
				return false;

			this->m_control_condition.wait_for( lock, std::chrono::milliseconds( 10 ) );
		}
		return false;
	}

	bool c_player::wait_until_audio_due( double pts )
	{
		while ( !this->m_stop_requested.load( ) )
		{
			std::unique_lock< std::mutex > lock( this->m_control_mutex );
			if ( this->m_paused.load( ) )
			{
				this->m_control_condition.wait( lock, [ this ]
				{
					return !this->m_paused.load( ) || this->m_stop_requested.load( );
				} );
				continue;
			}

			if ( !this->m_audio_clock_running.load( ) )
			{
				if ( !this->m_audio_ready.load( ) )
					return true;
				this->m_control_condition.wait_for( lock, std::chrono::milliseconds( 5 ), [ this ]
				{
					return this->m_stop_requested.load( ) || this->m_paused.load( );
				} );
				continue;
			}

			const double delta = pts - this->audio_clock_now( );
			if ( delta <= 0.0 )
				return true;
			const double wait_seconds = delta > 0.02 ? 0.02 : delta;
			const std::chrono::steady_clock::duration wait_duration = std::chrono::duration_cast< std::chrono::steady_clock::duration >( std::chrono::duration< double >( wait_seconds ) );
			this->m_control_condition.wait_for( lock, wait_duration, [ this ]
			{
				return this->m_stop_requested.load( ) || this->m_paused.load( );
			} );
		}
		return false;
	}

	bool c_player::wait_until_due( std::chrono::steady_clock::time_point& base_wall, double due_seconds )
	{
		const std::chrono::steady_clock::duration due_duration = std::chrono::duration_cast< std::chrono::steady_clock::duration >( std::chrono::duration< double >( due_seconds ) );
		while ( !this->m_stop_requested.load( ) )
		{
			std::unique_lock< std::mutex > lock( this->m_control_mutex );
			if ( this->m_paused.load( ) )
			{
				const std::chrono::steady_clock::time_point pause_begin = std::chrono::steady_clock::now( );

				this->m_control_condition.wait( lock, [ this ]
				{
					return !this->m_paused.load( ) || this->m_stop_requested.load( );
				} );

				base_wall += std::chrono::steady_clock::now( ) - pause_begin;
				continue;
			}

			const std::chrono::steady_clock::time_point due_wall = base_wall + due_duration;
			const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now( );
			if ( now >= due_wall )
				return true;

			this->m_control_condition.wait_until( lock, due_wall, [ this ]
			{
				return this->m_stop_requested.load( ) || this->m_paused.load( );
			} );
		}

		return false;
	}

	bool c_player::wait_audio_space( )
	{
		while ( !this->m_stop_requested.load( ) )
		{
			if ( !this->m_audio_ready.load( ) )
				return true;

			std::size_t pending = 0;
			{
				std::lock_guard< std::mutex > lock( this->m_audio_mutex );
				pending = this->m_audio_samples.size( );
			}

			if ( pending <= audio_high_water )
				return true;

			std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
		}

		return false;
	}

	void c_player::set_error( const std::string& message )
	{
		{
			std::lock_guard< std::mutex > lock( this->m_error_mutex );
			this->m_error = message;
		}

		this->m_state.store( e_playback_state::playback_state_error );
		this->m_control_condition.notify_all( );
	}

	void c_player::release_texture( )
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

		this->m_texture_width = 0;
		this->m_texture_height = 0;
	}
}