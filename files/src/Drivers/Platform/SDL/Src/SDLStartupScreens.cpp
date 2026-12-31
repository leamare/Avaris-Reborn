#include "SDLStartupScreens.h"

#include "FFmpegMoviePlayer.h"
#include "XactAudio.h"

// The legal and the rating screen and the logo movie which the Xbox version shows at start.
static const TCHAR* const StartupPictures[] = { TEXT("../Startup/UC2Legal.bmp"), TEXT("../Startup/UC2ESRB.bmp") };
static const TCHAR* const StartupMovie = TEXT("UC2_Logos.xmv");
static const FLOAT PictureSeconds = 5.f;

UBOOL FSDLStartupScreens::Wanted()
{
	guard(FSDLStartupScreens::Wanted);
	if( GIsEditor || !GIsClient || ParseParam(appCmdLine(),TEXT("novid")) || ParseParam(appCmdLine(),TEXT("nosplash")) || ParseParam(appCmdLine(),TEXT("benchmark")) )
		return 0;
	// A map or server address on the command line goes straight into the game.
	const TCHAR* CommandLine = appCmdLine();
	TCHAR First[1024] = TEXT("");
	return !ParseToken( CommandLine, First, ARRAY_COUNT(First), 0 ) || First[0] == '-';
	unguard;
}

void FSDLStartupScreens::Begin( INT Width, INT Height, UBOOL Fullscreen )
{
	guard(FSDLStartupScreens::Begin);
	Window = SDLCreateGameWindow( Width > 0 ? Width : 1280, Height > 0 ? Height : 720, Fullscreen ? SDL_WINDOW_FULLSCREEN : 0 );
	Renderer = Window ? SDL_CreateRenderer( Window, NULL ) : NULL;
	if( !Renderer )
	{
		debugf( NAME_Warning, TEXT("No startup screens: %s"), appFromAnsi(SDL_GetError()) );
		End();
		return;
	}
	SDL_SetRenderVSync( Renderer, 1 );
	SDL_HideCursor();
	// The engine loads while the first picture is on the screen.
	LoadPicture( 0 );
	unguard;
}

void FSDLStartupScreens::Finish()
{
	guard(FSDLStartupScreens::Finish);
	if( !Renderer )
		return;
	for( INT i=0; i<ARRAY_COUNT(StartupPictures) && !Leaving; i++ )
	{
		if( i > 0 )
			LoadPicture( i );
		while( Picture && !Skipped() && SDL_GetTicks() - ShownAt < PictureSeconds * 1000.f )
		{
			Draw();
			SDL_Delay( 10 );
		}
	}
	if( !Leaving )
		PlayMovie();
	unguard;
}

void FSDLStartupScreens::End()
{
	guard(FSDLStartupScreens::End);
	// The game has its window already. Closing this renderer takes the current OpenGL context away, whoever's it is.
	SDL_Window* const CurrentWindow = SDL_GL_GetCurrentWindow();
	const SDL_GLContext CurrentContext = SDL_GL_GetCurrentContext();
	if( Picture )
		SDL_DestroyTexture( Picture );
	if( Renderer )
		SDL_DestroyRenderer( Renderer );
	if( Window )
	{
		SDL_ShowCursor();
		SDL_DestroyWindow( Window );
	}
	if( CurrentContext && CurrentWindow != Window )
		SDL_GL_MakeCurrent( CurrentWindow, CurrentContext );
	Picture = NULL;
	Renderer = NULL;
	Window = NULL;
	unguard;
}

void FSDLStartupScreens::LoadPicture( INT Index )
{
	guard(FSDLStartupScreens::LoadPicture);
	if( Picture )
		SDL_DestroyTexture( Picture );
	Picture = NULL;
	if( SDL_Surface* Surface = SDL_LoadBMP( appToAnsi(StartupPictures[Index]) ) )
	{
		Picture = SDL_CreateTextureFromSurface( Renderer, Surface );
		SDL_DestroySurface( Surface );
	}
	else
		debugf( NAME_Init, TEXT("Startup picture %s not found"), StartupPictures[Index] );
	ShownAt = SDL_GetTicks();
	Draw();
	unguard;
}

void FSDLStartupScreens::Draw()
{
	guard(FSDLStartupScreens::Draw);
	SDL_SetRenderDrawColor( Renderer, 0, 0, 0, 255 );
	SDL_RenderClear( Renderer );
	FLOAT PictureX, PictureY;
	if( Picture && SDL_GetTextureSize( Picture, &PictureX, &PictureY ) )
	{
		INT X = 0, Y = 0;
		SDL_GetRenderOutputSize( Renderer, &X, &Y );
		const FLOAT Scale = Min( X / PictureX, Y / PictureY );
		const SDL_FRect Target = { (X - PictureX * Scale) / 2.f, (Y - PictureY * Scale) / 2.f, PictureX * Scale, PictureY * Scale };
		SDL_RenderTexture( Renderer, Picture, NULL, &Target );
	}
	SDL_RenderPresent( Renderer );
	unguard;
}

// Any key or button goes on to the next screen, Escape and closing the window leave all of them.
UBOOL FSDLStartupScreens::Skipped()
{
	guard(FSDLStartupScreens::Skipped);
	UBOOL Skip = 0;
	SDL_Event Event;
	while( SDL_PollEvent( &Event ) )
	{
		switch( Event.type )
		{
			case SDL_EVENT_QUIT:
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
				appRequestExit( 0 );
				Leaving = Skip = 1;
				break;
			case SDL_EVENT_KEY_DOWN:
				if( Event.key.repeat || (Event.key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI)) )
					break;
				Leaving |= Event.key.key == SDLK_ESCAPE;
				Skip = 1;
				break;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
			case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
				Skip = 1;
				break;
			case SDL_EVENT_GAMEPAD_ADDED:
				Client->AddGamepad( Event.gdevice.which );
				break;
			case SDL_EVENT_GAMEPAD_REMOVED:
				Client->RemoveGamepad( Event.gdevice.which );
				break;
		}
	}
	return Skip;
	unguard;
}

void FSDLStartupScreens::PlayMovie()
{
	guard(FSDLStartupScreens::PlayMovie);
	const std::string Filename = ResolveMoviePath( appToAnsi(StartupMovie) );
	size_t Size = 0;
	void* Data = Filename.empty() ? NULL : SDL_LoadFile( Filename.c_str(), &Size );
	if( !Data )
	{
		debugf( NAME_Init, TEXT("Startup movie %s not found"), StartupMovie );
		return;
	}

	FFMpegMoviePlayer Movie;
	if( Movie.OpenMemory( Data, Size, false ) )
	{
		if( Picture )
			SDL_DestroyTexture( Picture );
		Picture = SDL_CreateTexture( Renderer, SDL_PIXELFORMAT_BGRA32, SDL_TEXTUREACCESS_STREAMING, Movie.GetWidth(), Movie.GetHeight() );
		SDL_SetTextureBlendMode( Picture, SDL_BLENDMODE_NONE );

		// The sound track is short enough to be decoded at once. Without a sound device the movie stays silent.
		FXactMusic Sound;
		std::string Error;
		SDL_AudioStream* Audio = NULL;
		if( !ParseParam(appCmdLine(),TEXT("nosound")) && DecodeFFmpegAudio( Data, Size, Sound, Error ) && SDL_InitSubSystem( SDL_INIT_AUDIO ) )
		{
			const SDL_AudioSpec Format = { SDL_AUDIO_S16, Sound.Channels, Sound.SampleRate };
			Audio = SDL_OpenAudioDeviceStream( SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &Format, NULL, NULL );
			if( Audio )
			{
				SDL_PutAudioStreamData( Audio, Sound.Samples.data(), INT(Sound.Samples.size() * sizeof(Sound.Samples[0])) );
				SDL_FlushAudioStream( Audio );
				SDL_ResumeAudioStreamDevice( Audio );
			}
			else
			{
				debugf( NAME_Warning, TEXT("Startup movie without sound: %s"), appFromAnsi(SDL_GetError()) );
				SDL_QuitSubSystem( SDL_INIT_AUDIO );
			}
		}

		const QWORD Start = SDL_GetTicks();
		INT Revision = -1;
		bool Finished = false;
		while( Picture && !Skipped() )
		{
			Movie.AdvanceFrame( (SDL_GetTicks() - Start) / 1000.f, false, Finished );
			if( Finished || !Movie.HasFrame() )
				break;
			if( Movie.GetRevision() != Revision )
			{
				Revision = Movie.GetRevision();
				SDL_UpdateTexture( Picture, NULL, Movie.GetFrameData(), Movie.GetWidth() * 4 );
			}
			Draw();
			SDL_Delay( 5 );
		}
		if( Audio )
		{
			SDL_DestroyAudioStream( Audio );
			SDL_QuitSubSystem( SDL_INIT_AUDIO );
		}
	}
	if( Movie.GetError()[0] )
		debugf( NAME_Warning, TEXT("Startup movie failed: %s"), appFromAnsi(Movie.GetError()) );
	SDL_free( Data );
	unguard;
}
