#pragma once

#include "SDLDrv.h"
#include "SDLVideoMode.h"

// Shows the startup screens in a window of their own until the game opens its window.
class FSDLStartupScreens
{
public:
	FSDLStartupScreens( USDLClient* InClient ) : Client(InClient) {}
	~FSDLStartupScreens() { End(); }

	static UBOOL Wanted();
	void Begin( INT Width, INT Height, UBOOL Fullscreen );
	void Finish();
	void End();

private:
	USDLClient*		Client;
	SDL_Window*		Window = NULL;
	SDL_Renderer*	Renderer = NULL;
	SDL_Texture*	Picture = NULL;
	QWORD			ShownAt = 0;
	UBOOL			Leaving = 0;

	void LoadPicture( INT Index );
	void Draw();
	UBOOL Skipped();
	void PlayMovie();
};
