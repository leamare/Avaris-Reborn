#pragma once

//
// Movies that fill the window while the game itself stands still: the cinematics between the matches of the story
// and the picture that is shown while a map loads.
//
class FMovieScreen
{
public:
	// Plays the movie that the URL names in this option, until it ends or a key is pressed.
	static void PlayCinematic( UViewport* Viewport, UAudioSubsystem* Audio, const FURL& URL, const TCHAR* Option );
	static void ForgetCinematics( FURL& URL );

	// The game cannot draw while it loads. The picture goes on when the map is there, if that was too fast to see it.
	static void BeginLoading( UViewport* Viewport );
	static void EndLoading( UViewport* Viewport, UBOOL Wait );

private:
	static UMovieMaterial* CreateMovie( const TCHAR* Filename );
	static UBOOL Draw( UViewport* Viewport, UMovieMaterial* Movie, FLOAT Time, FLOAT Top, FLOAT Bottom, const TCHAR* Text );
	static void DrawLoading( UViewport* Viewport );
};
