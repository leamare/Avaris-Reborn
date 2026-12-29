#include "EnginePrivate.h"
#include "MoviePlayback.h"
#include "FFmpegMoviePlayer.h"

#include <string>

static bool MovieBackgroundLoaded(UMovieMaterial* Movie)
{
	if (!Movie->ThreadSynch)
		return Movie->bDoneBackgroundLoading != 0;
	FScopeLock Lock((FSynchronize*)appPointerFromIndex(Movie->ThreadSynch));
	return Movie->bDoneBackgroundLoading != 0;
}

// Menu previews (Textures/Movies/Portrait_*) do not end on a still frame; replay them
// unless script asked for looping itself or listens for the end of the movie.
static bool LoopsAsPreview(UMovieMaterial* Movie)
{
	if (Movie->bPlayLooping || OBJ_DELEGATE_IS_SET(Movie, OnDonePlaying))
		return false;
	FString Name = Movie->MovieFileName.Caps();
	return Name.InStr(TEXT("PORTRAIT_")) != INDEX_NONE;
}

FMoviePlayer* UpdateMovieMaterial(UMovieMaterial* Movie, FLOAT Time, const TCHAR* Backend)
{
	// Whoever plays the movie sees by this that it is over.
	Movie->LastD3DTexture = 0;
	FMoviePlayer* Player = Movie->MovieDecoder ? (FMoviePlayer*)appPointerFromIndex(Movie->MovieDecoder) : NULL;
	if (Movie->bReset)
	{
		Movie->bHasError = Movie->bReset = 0;
		if (Player && !Player->Reset())
			Movie->bHasError = 1;
		else if (Player)
			Movie->StartSound();
	}
	if (!Player && !Movie->bHasError)
	{
		const std::string Filename = ResolveMoviePath(appToAnsi(*Movie->MovieFileName));
		if (Filename.empty())
		{
			GLog->Logf(TEXT("%s movie not found: %s"), Backend, *Movie->MovieFileName);
			Movie->bHasError = 1;
			return NULL;
		}
		Movie->MovieFileName = Filename.c_str();
		if (Movie->bDecodeFromMemory && !MovieBackgroundLoaded(Movie))
		{
			Movie->LoadInMemoryMovie();
			return NULL;
		}
		FFMpegMoviePlayer* Decoder = new FFMpegMoviePlayer;
		const bool Opened = Movie->bDecodeFromMemory
			? Decoder->OpenMemory(appPointerFromIndex(Movie->InMemoryDecodingBlock), Movie->InMemoryBlockSize, Movie->bPlayLooping != 0)
			: Decoder->OpenFile(Filename.c_str(), Movie->bPlayLooping != 0);
		if (!Opened)
		{
			GLog->Logf(TEXT("%s movie failed: %s (%s)"), Backend, *Movie->MovieFileName, appFromAnsi(Decoder->GetError()));
			Movie->bHasError = 1;
			delete Decoder;
			return NULL;
		}
		Movie->MovieDecoder = appPointerIndex(Decoder);
		Movie->StartSound();
		Player = Decoder;
	}
	if (Player && !Movie->bHasError && (Movie->bNeedsFrameUpdate || !Player->HasFrame()))
	{
		bool Finished = false;
		Player->AdvanceFrame(Time, Movie->bManualFramerateSynch != 0, Finished);
		if (Finished && OBJ_DELEGATE_IS_SET(Movie, OnDonePlaying))
			Movie->delegateOnDonePlaying();
		else if (Finished && LoopsAsPreview(Movie) && Player->Reset())
			Player->AdvanceFrame(Time, Movie->bManualFramerateSynch != 0, Finished);
		if (!Finished && !Player->HasFrame() && ((FFMpegMoviePlayer*)Player)->GetError()[0])
		{
			GLog->Logf(TEXT("%s movie playback failed: %s (%s)"), Backend, *Movie->MovieFileName, appFromAnsi(((FFMpegMoviePlayer*)Player)->GetError()));
			Movie->bHasError = 1;
		}
	}
	if (!Player || Movie->bHasError || (!Player->HasFrame() && !((FFMpegMoviePlayer*)Player)->KeepsLastFrame()))
		return NULL;
	Movie->USize = Player->GetWidth();
	Movie->VSize = Player->GetHeight();
	if (Player->HasFrame())
		Movie->LastD3DTexture = Movie->MovieDecoder;
	return Player;
}
