#include "EnginePrivate.h"
#include "FMallocAnsi.h"
#include "FConfigCacheIni.h"
#include <cerrno>
#include "FFileManagerLinux.h"
#define private public
#include "VulkanDrv.h"
#undef private
#include "FFmpegMoviePlayer.h"
#include "MoviePlayback.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

static FMallocAnsi Malloc;
static FFileManagerLinux FileManager;

class FMissingTexture : public FBaseTexture
{
public:
	INT GetWidth() override { return 1; }
	INT GetHeight() override { return 1; }
	INT GetFirstMip() override { return 0; }
	INT GetNumMips() override { return 1; }
	ETextureFormat GetFormat() override { return TEXF_RGBA8; }
	ETexClampMode GetUClamp() override { return TC_Clamp; }
	ETexClampMode GetVClamp() override { return TC_Clamp; }
	INT GetRevision() override { return 0; }
};

class FFailFileReader : public FFileManagerLinux
{
public:
	FArchive* CreateFileReader(const TCHAR*, DWORD, FOutputDevice*) override { return NULL; }
};

static FFailFileReader FailureFileManager;

static bool MovieBackgroundLoaded(UMovieMaterial* Movie)
{
	if (!Movie->ThreadSynch)
		return Movie->bDoneBackgroundLoading != 0;
	FScopeLock Lock((FSynchronize*)appPointerFromIndex(Movie->ThreadSynch));
	return Movie->bDoneBackgroundLoading != 0;
}

static bool PlayMemoryMovie(UVulkanRenderDevice* Device, UMovieMaterial* Movie)
{
	Device->RenderInterface.SetMaterial(Movie, nullptr, nullptr, nullptr);
	for (int Wait = 0; Wait < 5000 && !MovieBackgroundLoaded(Movie); ++Wait)
		appSleep(0.001f);
	Device->RenderInterface.SetMaterial(Movie, nullptr, nullptr, nullptr);
	std::printf("memory state size=%d loaded=%d decoder=%d error=%d thread=%d synch=%d\n", Movie->InMemoryBlockSize,
		(int)Movie->bDoneBackgroundLoading, Movie->MovieDecoder, (int)Movie->bHasError, Movie->Thread, Movie->ThreadSynch);
	FMoviePlayer* Player = Movie->MovieDecoder ? (FMoviePlayer*)appPointerFromIndex(Movie->MovieDecoder) : nullptr;
	return Player && Player->HasFrame();
}

int main(int argc, char** argv)
{
	if (argc != 2)
		return 2;
	GMalloc = &Malloc;
	GMalloc->Init();
	GLog = GNull;
	GFileManager = &FileManager;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	UObject::StaticInit();
	UVulkanRenderDevice* Device = new UVulkanRenderDevice;
	UMovieMaterial* Movie = new UMovieMaterial;
	UProxyBitmapMaterial* Fallback = new UProxyBitmapMaterial;
	Movie->LoadingFallback = Fallback;
	std::vector<FSolidColorTexture*> Spacers;
	bool Stale = false;
	for (int Index = 0; Index < 6; ++Index)
	{
		FFMpegMoviePlayer* Decoder = new FFMpegMoviePlayer;
		bool Finished = false;
		if (!Decoder->OpenFile(argv[1], false) || !Decoder->AdvanceFrame(0.f, false, Finished))
		{
			std::fprintf(stderr, "decoder open/advance failed\n");
			return 2;
		}
		Movie->MovieDecoder = appPointerIndex(Decoder);
		Device->RenderInterface.SetMaterial(Movie, nullptr, nullptr, nullptr);
		FBaseTexture* Interface = (FBaseTexture*)appPointerFromIndex(Movie->RenderInterface);
		const size_t Before = Device->RenderInterface.TextureCache.size();
		Movie->Dispose();
		const size_t After = Device->RenderInterface.TextureCache.size();
		const size_t TexturesAfter = Device->GetContext()->Textures.size();
		const bool Retained = Device->RenderInterface.TextureCache.find(Interface) != Device->RenderInterface.TextureCache.end();
		Stale = Stale || Retained || TexturesAfter != 0;
		std::printf("iteration=%d interface=%p cacheBefore=%zu cacheAfterDispose=%zu contextAfterDispose=%zu staleKey=%d\n",
			Index, (void*)Interface, Before, After, TexturesAfter, (int)Retained);
		Spacers.push_back(new FSolidColorTexture(FColor(Index, Index, Index, 255)));
	}
	Movie->MovieFileName = argv[1];
	Movie->bDecodeFromMemory = 1;
	const bool InitialMemoryPlayback = PlayMemoryMovie(Device, Movie);
	FSolidColorTexture MaskTexture(FColor(255, 255, 255, 128));
	UProxyBitmapMaterial* MaskMaterial = new UProxyBitmapMaterial;
	MaskMaterial->SetTextureInterface(&MaskTexture);
	Movie->Mask = MaskMaterial;
	Device->RenderInterface.SetMaterial(Movie, nullptr, nullptr, nullptr);
	const bool MovieMask = Device->RenderInterface.Material.MaskTexture == Device->RenderInterface.GetTexture(MaskMaterial->GetRenderInterface()) &&
		Device->RenderInterface.Material.AlphaOperation == 0 && Device->RenderInterface.Material.BlendMode == FB_AlphaBlend;
	std::printf("movie mask texture=%d alphaOperation=%d blend=%d\n", Device->RenderInterface.Material.MaskTexture != nullptr,
		Device->RenderInterface.Material.AlphaOperation, Device->RenderInterface.Material.BlendMode);
	const INT ThreadHandle = Movie->Thread;
	const INT SynchronizeHandle = Movie->ThreadSynch;
	const bool OwnedThread = ThreadHandle != 0 && SynchronizeHandle != 0;
	Movie->Dispose();
	const bool ResetState = OwnedThread && Movie->InMemoryDecodingBlock == 0 && Movie->InMemoryBlockSize == 0 &&
		!Movie->bDoneBackgroundLoading && Movie->LastD3DTexture == 0 && Movie->Thread == 0 && Movie->ThreadSynch == 0 &&
		appPointerFromIndex(ThreadHandle) == NULL && appPointerFromIndex(SynchronizeHandle) == NULL;
	GFileManager = &FailureFileManager;
	const bool FailedExpected = !PlayMemoryMovie(Device, Movie) && Movie->bHasError;
	const INT FailureThread = Movie->Thread;
	Movie->Dispose();
	const bool FailureReset = FailureThread != 0 && appPointerFromIndex(FailureThread) == NULL &&
		Movie->Thread == 0 && Movie->ThreadSynch == 0 && Movie->InMemoryBlockSize == 0 &&
		!Movie->bDoneBackgroundLoading && !Movie->bHasError;
	GFileManager = &FileManager;
	const bool MemoryReplay = PlayMemoryMovie(Device, Movie);
	Movie->Dispose();
	const std::filesystem::path SlowFile = std::filesystem::absolute(std::filesystem::path(argv[1]).parent_path() / "MovieSlow.avi");
	std::filesystem::copy_file(argv[1], SlowFile, std::filesystem::copy_options::overwrite_existing);
	std::filesystem::resize_file(SlowFile, 8 * 1024 * 1024);
	Movie->MovieFileName = SlowFile.string().c_str();
	Device->RenderInterface.SetMaterial(Movie, nullptr, nullptr, nullptr);
	const INT CancelThread = Movie->Thread;
	Movie->Dispose();
	Movie->Dispose();
	const bool CancelledReset = CancelThread != 0 && appPointerFromIndex(CancelThread) == NULL &&
		Movie->Thread == 0 && Movie->ThreadSynch == 0 && Movie->InMemoryBlockSize == 0 && !Movie->bDoneBackgroundLoading;
	const bool ReplayAfterCancel = PlayMemoryMovie(Device, Movie);
	Movie->Dispose();
	std::printf("memory initial=%d reset=%d failed=%d failureReset=%d replay=%d cancelledReset=%d replayAfterCancel=%d\n",
		(int)InitialMemoryPlayback, (int)ResetState, (int)FailedExpected, (int)FailureReset,
		(int)MemoryReplay, (int)CancelledReset, (int)ReplayAfterCancel);
	// Menu previews (Portrait_*) replay after their last frame; other movies that do not loop end and keep their last picture.
	bool PreviewLoops = false, OtherFinishes = false;
	for (const char* Name : {"Portrait_Loop.avi", "Plain_Once.avi"})
	{
		const std::filesystem::path Copy = std::filesystem::absolute(std::filesystem::path(argv[1]).parent_path() / Name);
		std::filesystem::copy_file(argv[1], Copy, std::filesystem::copy_options::overwrite_existing);
		UMovieMaterial* Clip = new UMovieMaterial;
		Clip->MovieFileName = Copy.string().c_str();
		Clip->bNeedsFrameUpdate = 1;
		FMoviePlayer* Start = UpdateMovieMaterial(Clip, 0.f, TEXT("Test"));
		const std::vector<BYTE> First = Start ? std::vector<BYTE>((const BYTE*)Start->GetFrameData(), (const BYTE*)Start->GetFrameData() + Start->GetWidth() * Start->GetHeight() * 4) : std::vector<BYTE>();
		const auto Pixels = [](FMoviePlayer* Player) { return std::vector<BYTE>((const BYTE*)Player->GetFrameData(), (const BYTE*)Player->GetFrameData() + Player->GetWidth() * Player->GetHeight() * 4); };
		FMoviePlayer* End = UpdateMovieMaterial(Clip, 10.f, TEXT("Test"));
		const bool LastFrame = End != nullptr;
		const std::vector<BYTE> Last = End ? Pixels(End) : std::vector<BYTE>();
		FMoviePlayer* After = UpdateMovieMaterial(Clip, 11.f, TEXT("Test"));
		const bool Restarted = After && std::vector<BYTE>((const BYTE*)After->GetFrameData(), (const BYTE*)After->GetFrameData() + After->GetWidth() * After->GetHeight() * 4) == First;
		const bool KeepsPicture = After && Clip->LastD3DTexture == 0 && Pixels(After) == Last;
		const bool Second = UpdateMovieMaterial(Clip, 11.25f, TEXT("Test")) != nullptr;
		std::printf("%s start=%d last=%d afterEnd=%d restarted=%d next=%d error=%d\n", Name, Start != nullptr, (int)LastFrame,
			After != nullptr, (int)Restarted, (int)Second, (int)Clip->bHasError);
		if (std::strncmp(Name, "Portrait_", 9) == 0)
			PreviewLoops = Start && LastFrame && Restarted && Second && !Clip->bHasError;
		else
			OtherFinishes = Start && LastFrame && KeepsPicture && !Restarted && !Clip->bHasError;
		Clip->Dispose();
		delete Clip;
	}
	if (!PreviewLoops || !OtherFinishes)
		std::fprintf(stderr, "FAIL: preview movie loop=%d, non-preview movie finished=%d\n", (int)PreviewLoops, (int)OtherFinishes);
	FBaseTexture* Missing = new FMissingTexture;
	Device->RenderInterface.GetTexture(Missing);
	const bool WasTracked = Missing->m_pRenDev == Device && Missing->GetCacheId() != INVALID_CACHEID;
	Device->RenderInterface.FlushResource(Missing->GetCacheId());
	Missing->SetCacheId(INVALID_CACHEID, nullptr);
	Device->RenderInterface.NextCacheId = 0;
	std::vector<FBaseTexture*> ExhaustionSources;
	ExhaustionSources.reserve(INVALID_CACHEID);
	for (INT Index = 0; Index < INVALID_CACHEID; ++Index)
	{
		FBaseTexture* Source = new FMissingTexture;
		ExhaustionSources.push_back(Source);
		Device->RenderInterface.TextureIds[static_cast<_WORD>(Index)] = Source;
	}
	FBaseTexture* Exhaustion = new FMissingTexture;
	Device->RenderInterface.GetTexture(Exhaustion);
	const bool ExhaustionAssigned = Exhaustion->GetCacheId() == 0 && Exhaustion->m_pRenDev == Device &&
		Device->RenderInterface.TextureIds.size() == 1;
	Device->RenderInterface.FlushResources();
	for (FBaseTexture* Source : ExhaustionSources)
		delete Source;
	const bool ExhaustionDetached = Exhaustion->GetCacheId() == INVALID_CACHEID && Exhaustion->m_pRenDev == nullptr;
	delete Exhaustion;
	std::printf("exhaustion assigned=%d detached=%d\n", (int)ExhaustionAssigned, (int)ExhaustionDetached);
	Device->Exit(nullptr);
	const bool Detached = Missing->m_pRenDev == nullptr && Missing->GetCacheId() == INVALID_CACHEID;
	delete Missing;
	std::printf("uncached tracked=%d detached=%d\n", (int)WasTracked, (int)Detached);
	Device->Destroy();
	delete Movie;
	delete Fallback;
	delete MaskMaterial;
	delete Device;
	for (FSolidColorTexture* Spacer : Spacers)
		delete Spacer;
	UObject::StaticExit();
	FName::StaticExit();
	if (Stale)
		return 42;
	return InitialMemoryPlayback && MovieMask && ResetState && MemoryReplay && WasTracked && Detached &&
		FailedExpected && FailureReset && CancelledReset && ReplayAfterCancel && ExhaustionAssigned && ExhaustionDetached &&
		PreviewLoops && OtherFinishes ? 0 : 43;
}
