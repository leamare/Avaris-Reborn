// The material that shows a movie. The driver decodes the pictures (see MoviePlayback.h), the audio system plays the sound.
#include <atomic>
#include <system_error>
#include <thread>

#include "Engine.h"
#include "MoviePlayer.h"

IMPLEMENT_CLASS(UMovieMaterial);

/*-----------------------------------------------------------------------------
	Reading.
-----------------------------------------------------------------------------*/

// Reads a whole movie into memory while the game goes on.
class FMovieReader
{
public:
	explicit FMovieReader(const TCHAR* Filename)
	:	File(GFileManager->CreateFileReader(Filename))
	,	Size(File ? File->TotalSize() : 0)
	{
		if (Size <= 0)
		{
			bDone = true;
			return;
		}
		Data = new BYTE[Size];
		try
		{
			Worker = std::thread([this] { Read(); });
		}
		catch (const std::system_error&)
		{
			// No thread to be had: the game waits.
			Read();
		}
	}
	~FMovieReader()
	{
		bStopping = true;
		if (Worker.joinable())
			Worker.join();
		delete File;
		delete[] Data;
	}
	FMovieReader(const FMovieReader&) = delete;
	FMovieReader& operator=(const FMovieReader&) = delete;

	bool IsDone() const { return bDone; }
	// Only for a reader that is done. Nothing if the file cannot be read.
	BYTE* GetData() const { return bFailed ? NULL : Data; }
	INT GetSize() const { return bFailed ? 0 : Size; }

private:
	void Read()
	{
		enum { Step = 256 * 1024 };
		for (INT Position = 0; Position < Size && !bStopping && !File->IsError(); Position += Step)
			File->Serialize(Data + Position, Min<INT>(Step, Size - Position));
		bFailed = File->IsError() != 0;
		bDone = true;
	}

	FArchive*			File;
	INT					Size;
	BYTE*				Data = NULL;
	bool				bFailed = false;
	std::atomic<bool>	bStopping { false };
	std::atomic<bool>	bDone { false };	// Set after everything else.
	std::thread			Worker;
};

// Starts to read the movie, at the first call. Returns whether it is in memory, or cannot be read.
UBOOL UMovieMaterial::LoadInMemoryMovie()
{
	guard(UMovieMaterial::LoadInMemoryMovie);
	if (!Thread)
		Thread = appPointerIndex(new FMovieReader(*MovieFileName));

	const FMovieReader* Reader = (FMovieReader*)appPointerFromIndex(Thread);
	if (!bDoneBackgroundLoading && Reader->IsDone())
	{
		bDoneBackgroundLoading = 1;
		InMemoryBlockSize = Reader->GetSize();
		InMemoryDecodingBlock = InMemoryBlockSize ? appPointerIndex(Reader->GetData()) : 0;
	}
	return bDoneBackgroundLoading;
	unguard;
}

/*-----------------------------------------------------------------------------
	Picture.
-----------------------------------------------------------------------------*/

// The present picture of the movie as a texture.
class FMovieTexture : public FTexture
{
public:
	explicit FMovieTexture(UMovieMaterial* InMovie) : Movie(InMovie) {}

	FTexture* GetTextureInterface() { return this; }
	UTexture* GetUTexture() { return NULL; }
	INT GetRevision() { return Player() ? Player()->GetRevision() : 0; }
	INT GetWidth() { return Player() ? Player()->GetWidth() : Movie->USize; }
	INT GetHeight() { return Player() ? Player()->GetHeight() : Movie->VSize; }
	INT GetFirstMip() { return 0; }
	INT GetNumMips() { return 1; }
	ETextureFormat GetFormat() { return TEXF_RGBA8; }
	ETexClampMode GetUClamp() { return TC_Clamp; }
	ETexClampMode GetVClamp() { return TC_Clamp; }
	void* GetRawTextureData(INT Mip) { return Mip == 0 && Player() ? const_cast<void*>(Player()->GetFrameData()) : NULL; }
	void UnloadRawTextureData(INT) {}
	void GetTextureData(INT Mip, void* Dest, INT Stride, ETextureFormat Format, UBOOL)
	{
		const INT Width = GetWidth(), Height = GetHeight();
		if (Mip != 0 || !Dest || Format != TEXF_RGBA8 || Width <= 0 || Height <= 0 || Stride < Width * 4)
			return;
		const BYTE* Picture = (const BYTE*)GetRawTextureData(0);
		for (INT Y = 0; Y < Height; ++Y)
		{
			BYTE* Row = (BYTE*)Dest + Y * Stride;
			if (Picture)
				appMemcpy(Row, Picture + Y * Width * 4, Width * 4);
			else
				appMemzero(Row, Width * 4);
		}
	}

private:
	FMoviePlayer* Player() const { return Movie->MovieDecoder ? (FMoviePlayer*)appPointerFromIndex(Movie->MovieDecoder) : NULL; }

	UMovieMaterial* Movie;
};

void UMovieMaterial::PreSetMaterial(FLOAT TimeSeconds)
{
	// Shown until the first picture is there.
	if (!LoadingFallback)
		LoadingFallback = LoadObject<UMaterial>(NULL, TEXT("T_Portrait.Arena.UI_Arena_Null_Portrait"), NULL, 0, NULL);

	bNeedsFrameUpdate = TimeSeconds != LastAdvanceTime || bUpdateWhenPaused;
	LastAdvanceTime = TimeSeconds;
}

FBaseTexture* UMovieMaterial::GetRenderInterface()
{
	if (!RenderInterface)
		RenderInterface = appPointerIndex(new FMovieTexture(this));
	return (FBaseTexture*)appPointerFromIndex(RenderInterface);
}

/*-----------------------------------------------------------------------------
	Sound.
-----------------------------------------------------------------------------*/

static UMovieMaterial* MovieWithSound = NULL;

void UMovieMaterial::StartSound()
{
	guard(UMovieMaterial::StartSound);
	if (!bEnableAudio)
		return;
	MovieWithSound = this;
	for (TObjectIterator<UAudioSubsystem> It; It; ++It)
		if (!(It->GetFlags() & RF_Destroyed))
			It->PlayMovieSound(*MovieFileName, bPlayLooping);
	unguard;
}

void UMovieMaterial::StopSound()
{
	guard(UMovieMaterial::StopSound);
	if (MovieWithSound != this)
		return;
	MovieWithSound = NULL;
	for (TObjectIterator<UAudioSubsystem> It; It; ++It)
		if (!(It->GetFlags() & RF_Destroyed))
			It->StopMovieSound();
	unguard;
}

/*-----------------------------------------------------------------------------
	End.
-----------------------------------------------------------------------------*/

template <class T> static void DeleteHandle(INT& Handle)
{
	if (!Handle)
		return;
	T* Object = (T*)appPointerFromIndex(Handle);
	appPointerClear(Handle);
	Handle = 0;
	delete Object;
}

// Gives everything back. The movie can be played again from its start.
void UMovieMaterial::Dispose()
{
	guard(UMovieMaterial::Dispose);
	StopSound();
	DeleteHandle<FBaseTexture>(RenderInterface);
	DeleteHandle<FMoviePlayer>(MovieDecoder);

	// The block belongs to the reader. The decoder has read from it until now.
	if (InMemoryDecodingBlock)
		appPointerClear(InMemoryDecodingBlock);
	InMemoryDecodingBlock = 0;
	InMemoryBlockSize = 0;
	DeleteHandle<FMovieReader>(Thread);

	bDoneBackgroundLoading = 0;
	LastD3DTexture = 0;
	LastAdvanceTime = 0.f;
	bNeedsFrameUpdate = 0;
	bHasError = 0;
	unguard;
}

void UMovieMaterial::Destroy()
{
	guard(UMovieMaterial::Destroy);
	Dispose();
	Super::Destroy();
	unguard;
}

/*-----------------------------------------------------------------------------
	Script functions.
-----------------------------------------------------------------------------*/

void UMovieMaterial::execDispose(FFrame& Stack, RESULT_DECL)
{
	P_FINISH;
	Dispose();
}

// A movie is read when it is first drawn, there is nothing to do ahead of it.
void UMovieMaterial::execStartStreaming(FFrame& Stack, RESULT_DECL)
{
	P_FINISH;
}

void UMovieMaterial::execStopStreaming(FFrame& Stack, RESULT_DECL)
{
	P_FINISH;
}
