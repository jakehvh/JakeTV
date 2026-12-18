#include "menu/menu.hpp"
#include "core/app_icon.hpp"
#include "core/media_player.hpp"
#include "core/update_checker.hpp"
#include "core/xtream_service.hpp"
#include "worker/worker.hpp"

static void shutdown( )
{
	jaketv::media_player.stop( );
	jaketv::worker.stop( );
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