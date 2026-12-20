#include "menu/menu.hpp"
#include "menu/player.hpp"
#include "core/app_icon/app_icon.hpp"
#include "core/epg_cache/epg_cache.hpp"
#include "core/media_player/media_player.hpp"
#include "core/update_checker/update_checker.hpp"
#include "core/xtream_service/xtream_service.hpp"
#include "worker/worker.hpp"

static void shutdown( )
{
	jaketv::menu::player::flush_progress( );
	jaketv::media_player.stop( );
	jaketv::poster_worker.stop( );
	jaketv::detail_worker.stop( );
	jaketv::media_worker.stop( );
	jaketv::epg_worker.stop( );
	jaketv::worker.stop( );
	jaketv::epg_cache.flush( );
	jaketv::release_app_icon( );
	jaketv::menu::save_window_size( );

	if ( jaketv::window.handle( ) )
		jaketv::window.destroy( );

#ifdef _DEBUG
	FreeConsole( );
	fclose( stdout );
#endif
}

int WINAPI WinMain( HINSTANCE instance_handle, HINSTANCE previous_instance, PSTR cmd_line, int cmd_show )
{
#ifdef _DEBUG
	AllocConsole( );
	freopen_s( reinterpret_cast< FILE** >( stdout ), "CONOUT$", "w", stdout );
#endif

	int width = 800;
	int height = 600;
	jaketv::menu::load_window_size( width, height );

	if ( !jaketv::window.create( instance_handle, L"JakeTVWnd", L"JakeTV", width, height ) )
	{
		jaketv::utils::throw_error( "Failed to create window!" );
		shutdown( );
		return EXIT_FAILURE;
	}

	jaketv::menu::init( );
	jaketv::worker.start( );
	jaketv::epg_worker.start( 3 );
	jaketv::media_worker.start( 3 );
	jaketv::detail_worker.start( 3 );
	jaketv::poster_worker.start( 8 );
	jaketv::xtream_service.init( );
	jaketv::updater.check( false );

	jaketv::window.run( [ ]( )
	{
		jaketv::worker.poll( );
		jaketv::menu::render( );
	} );

	shutdown( );

	return EXIT_SUCCESS;
}