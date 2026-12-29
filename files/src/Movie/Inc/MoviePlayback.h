#pragma once

class FMoviePlayer;
class UMovieMaterial;

// Opens, advances and loops a movie material's decoder for the renderers.
// Returns the player when a frame is ready; otherwise the caller draws the fallback material.
FMoviePlayer* UpdateMovieMaterial(UMovieMaterial* Movie, FLOAT Time, const TCHAR* Backend);
