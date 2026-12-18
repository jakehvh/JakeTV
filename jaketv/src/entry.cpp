#include "menu/menu.hpp"
#include "core/app_icon/app_icon.hpp"
#include "core/epg_cache/epg_cache.hpp"
#include "core/media_player/media_player.hpp"
#include "core/update_checker/update_checker.hpp"
#include "core/xtream_service/xtream_service.hpp"
#include "worker/worker.hpp"

static void shutdown( )
{
	jaketv::media_player.stop( );
	jaketv::epg_worker.stop( );
	jaketv::worker.stop( );
	jaketv::epg_cache.flush( );
	jaketv::release_app_icon( );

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

	if ( !jaketv::window.create( instance_handle, L"JakeTVWnd", L"JakeTV" ) )
	{
		jaketv::utils::throw_error( "Failed to create window!" );
		shutdown( );
		return EXIT_FAILURE;
	}

	jaketv::menu::init( );
	jaketv::worker.start( );
	jaketv::epg_worker.start( 3 );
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