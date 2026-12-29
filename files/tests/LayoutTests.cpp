#include "EnginePrivate.h"
#include "SDLDrv.h"
#include "FMallocAnsi.h"
#include "FConfigCacheIni.h"
#include "UnNet.h"
#include <cerrno>
#include "FFileManagerLinux.h"
#include "../src/Engine/GUI/Inc/GUI.h"
#define UCGAMEPLAY_API DLL_IMPORT
#include "../src/Game/UCGameplay/Inc/UCCameraEffects.h"
#include "../src/Game/UnrealGame/Inc/UnrealGame.h"
#include "../src/Game/UCGameplay/Inc/UCGameplayClasses.h"
#include "../src/Game/UCElements/Inc/UCElementsClasses.h"

#include <stdio.h>
#include <new>
#include <math.h>

class FTestCanvasRenderTarget : public FRenderTarget
{
public:
	INT GetRevision() override { return 1; }
	INT Width, Height;
	FTestCanvasRenderTarget(INT InWidth, INT InHeight) : Width(InWidth), Height(InHeight) {}
	INT GetWidth() override { return Width; }
	INT GetHeight() override { return Height; }
	INT GetFirstMip() override { return 0; }
	INT GetNumMips() override { return 1; }
	ETextureFormat GetFormat() override { return TEXF_RGBA8; }
};

class FTestCanvas : public UCanvas
{
public:
	FTestCanvas()
	{
		InitClassDefaultObject(UCanvas::StaticClass());
	}
};

static FMallocAnsi Malloc;
static FFileManagerLinux FileManager;

static UBOOL CheckCanvasScaling(INT Width, INT Height, FLOAT Scale, FLOAT Offset)
{
	FTestCanvasRenderTarget Target(Width, Height);
	FCanvasUtil Util(&Target, NULL);
	FTestCanvas Canvas;
	Canvas.SizeX = Width;
	Canvas.SizeY = Height;
	Canvas.ClipX = Width;
	Canvas.ClipY = Height;
	Canvas.OrgX = Canvas.OrgY = Canvas.CurX = Canvas.CurY = 0.f;
	FMatrix NativeTransform = Util.CanvasToScreen;
	Util.BeginScaledCanvas(&Canvas, 640, 480);
	FPlane ActualProjection = Util.CanvasToScreen.TransformFPlane(FPlane(0.f, 0.f, 0.f, 1.f));
	FPlane ExpectedProjection = NativeTransform.TransformFPlane(FPlane(Offset, 0.f, 0.f, 1.f));
	UBOOL ProjectionMatches = fabs(ActualProjection.X - ExpectedProjection.X) < 0.0001f &&
		fabs(ActualProjection.Y - ExpectedProjection.Y) < 0.0001f;
	ActualProjection = Util.CanvasToScreen.TransformFPlane(FPlane(640.f, 480.f, 0.f, 1.f));
	ExpectedProjection = NativeTransform.TransformFPlane(FPlane(Offset + 640.f * Scale, Height, 0.f, 1.f));
	ProjectionMatches &= fabs(ActualProjection.X - ExpectedProjection.X) < 0.0001f &&
		fabs(ActualProjection.Y - ExpectedProjection.Y) < 0.0001f;
	if (!ProjectionMatches)
		fprintf(stderr, "FAIL: actual canvas-to-screen projection has the wrong center offset at %dx%d\n", Width, Height);
	FLOAT X = 0.f, Y = 0.f;
	Util.MapToPhysical(X, Y);
	UBOOL Result = ProjectionMatches && Canvas.SizeX == 640 && Canvas.SizeY == 480 &&
		fabs(X - Offset) < 0.001f && fabs(Y) < 0.001f;
	X = 640.f;
	Y = 480.f;
	Util.MapToPhysical(X, Y);
	Result &= fabs(X - (Offset + 640.f * Scale)) < 0.001f && fabs(Y - Height) < 0.001f;
	Util.MapToLogical(X, Y);
	Result &= fabs(X - 640.f) < 0.001f && fabs(Y - 480.f) < 0.001f;
	X = Y = 3.f;
	Util.ScaleLogicalDelta(X, Y);
	Result &= fabs(X - 3.f / Scale) < 0.001f && fabs(Y - 3.f / Scale) < 0.001f;
	const FLOAT Side = Offset / Scale;
	FLOAT Bar[4] = { 0.f, 426.f, 640.f, 53.f }, Glow[4] = { 340.f, 360.f, 300.f, 120.f }, Icon[4] = { 40.f, 400.f, 64.f, 32.f };
	Util.ExtendToWindow(Bar[0], Bar[1], Bar[2], Bar[3]);
	UBOOL Extended = Bar[0] == 0.f && Bar[2] == 640.f && Bar[3] == 53.f;	// a menu, not the HUD
	Util.bHudCanvas = 1;
	Util.ExtendToWindow(Bar[0], Bar[1], Bar[2], Bar[3]);
	Util.ExtendToWindow(Glow[0], Glow[1], Glow[2], Glow[3]);
	Util.ExtendToWindow(Icon[0], Icon[1], Icon[2], Icon[3]);
	Extended &= fabs(Bar[0] + Side) < 0.01f && fabs(Bar[2] - (640.f + 2.f * Side)) < 0.01f && Bar[1] == 426.f && fabs(Bar[3] - 54.f) < 0.01f;
	Extended &= Glow[0] == 340.f && fabs(Glow[2] - (300.f + Side) * 1.04f) < 0.01f && fabs(Glow[3] - 120.f) < 0.01f;
	Extended &= Icon[0] == 40.f && Icon[1] == 400.f && Icon[2] == 64.f && Icon[3] == 32.f;
	if (!Extended)
		fprintf(stderr, "FAIL: tiles of the HUD at the edges of the canvas at %dx%d\n", Width, Height);
	Result &= Extended;
	Util.EndScaledCanvas(&Canvas);
	X = Offset;
	Y = 0.f;
	Util.MapToLogical(X, Y);
	Result &= fabs(X) < 0.001f && fabs(Y) < 0.001f;
	X = Y = 3.f;
	Util.ScaleLogicalDelta(X, Y);
	Result &= fabs(X - 3.f / Scale) < 0.001f && fabs(Y - 3.f / Scale) < 0.001f;
	Result &= Canvas.SizeX == Width && Canvas.SizeY == Height &&
		appMemcmp(&Util.CanvasToScreen, &NativeTransform, sizeof(FMatrix)) == 0;
	if (!Result)
		fprintf(stderr, "FAIL: aspect-correct canvas scaling or restoration at %dx%d\n", Width, Height);
	return Result;
}

#define NATIVE_SIZE(X86, X64) (sizeof(void*) == 4 ? (X86) : (X64))
#define CHECK_SIZE(Type, X86, X64) \
	static_assert(sizeof(Type) == NATIVE_SIZE(X86, X64), #Type " does not match its package-compatible native layout")
#define CHECK_OFFSET(Type, Field, X86, X64) \
	static_assert(__builtin_offsetof(Type, Field) == NATIVE_SIZE(X86, X64), #Type "." #Field " does not match its package-compatible native offset")

static_assert(sizeof(FArray) == NATIVE_SIZE(12, 16), "Native arrays retain a pointer and two 32-bit counts with four-byte packing");
static_assert(sizeof(FString) == sizeof(FArray), "Strings retain the native array layout");
static_assert(alignof(FArray) == 4, "Script arrays retain four-byte alignment on 64-bit");
CHECK_SIZE(FScriptDelegate, 8, 8);
CHECK_OFFSET(FScriptDelegate, FunctionName, 4, 4);
static_assert(sizeof(FScriptDelegate::Object) == sizeof(INT), "Delegate objects must retain their script handle width");
CHECK_SIZE(FStateInfo, 16, 16);
static_assert(sizeof(void*) != 8 || __builtin_offsetof(UGUIController, FontStack) == 252, "GUI Boolean packing must preserve the script property offsets");
static_assert(sizeof(void*) != 8 || sizeof(UGUIController) == 1276, "GUI controller must retain its script-compatible native layout");
static_assert(sizeof(void*) != 8 || __builtin_offsetof(UGUIPage, __OnOpen__Delegate) == 900, "GUI page Boolean packing must preserve delegate offsets");
static_assert(sizeof(void*) != 8 || __builtin_offsetof(AUCHUD, Elements) == 1684, "UCHUD Boolean packing must preserve the first array offset");
static_assert(sizeof(void*) != 8 || __builtin_offsetof(AUCHUD, XboxButtons) == 3980, "UCHUD Xbox-button array must match its script offset");
static_assert(sizeof(void*) != 8 || sizeof(AUCHUD) == 4016, "UCHUD must retain its script-compatible native size");
CHECK_SIZE(FOrientation, 72, 76);
static_assert(sizeof(UTexture::RenderInterface) == sizeof(INT), "Texture RenderInterface must retain its script handle width");
static_assert(sizeof(UCubemap::CubemapRenderInterface) == sizeof(INT), "Cubemap RenderInterface must retain its script handle width");
static_assert(sizeof(FActorRenderDataPtr) == sizeof(INT), "Actor render data must retain its script handle width");
static_assert(sizeof(FLightRenderDataPtr) == sizeof(INT), "Light render data must retain its script handle width");
static_assert(sizeof(FProjectorRenderInfoPtr) == sizeof(INT), "Projector render info must retain its script handle width");
static_assert(sizeof(UCanvas::pCanvasUtil) == sizeof(INT), "Canvas utility must retain its script handle width");
static_assert(sizeof(AFluidSurfaceInfo::Indices) == sizeof(INT), "Fluid indices must retain their script handle width");
static_assert(sizeof(UMotionBlur::RenderTargets[0]) == sizeof(INT), "Motion blur targets must retain their script handle width");
static_assert(sizeof(FOrientation::MA) == sizeof(INT), "Orientation action must retain its script handle width");
static_assert(sizeof(FOrientation::CamOrientation) == sizeof(BYTE), "Orientation enum must match the script property width");
static_assert(__builtin_offsetof(UTexture, __LastUpdateTime) + sizeof(DOUBLE) == __builtin_offsetof(UTexture, MemUsage), "Texture timestamp and memory accounting must follow Texture.uc");
CHECK_SIZE(UTexture, 204, 272);
CHECK_OFFSET(UTexture, RenderInterface, 188, 256);
static_assert(sizeof(UUCScreenEmissive::BackBufferTarget) == sizeof(INT), "Bloom back-buffer target must retain its script handle width");
static_assert(sizeof(UUCScreenEmissive::SelectTarget) == sizeof(INT), "Bloom select target must retain its script handle width");
static_assert(sizeof(UUCScreenBloom::EmissiveResultTarget) == sizeof(INT), "Bloom result target must retain its script handle width");
CHECK_OFFSET(UUCScreenEmissive, BlurTargets, 68, 104);
CHECK_OFFSET(UTexture, __LastUpdateTime, 192, 260);
CHECK_OFFSET(UTexture, MemUsage, 200, 268);
CHECK_SIZE(UObject, 44, 80);
CHECK_SIZE(UElementAction, 88, 136);
CHECK_OFFSET(UElementAction, PendingAction, 80, 124);
static_assert(__builtin_offsetof(UElementAction, PendingAction) + sizeof(((UElementAction*)0)->PendingAction) == NATIVE_SIZE(84, 132), "UElementAction Boolean state must begin immediately after PendingAction");
CHECK_SIZE(UMaterial, 60, 100);
CHECK_OFFSET(UMaterial, DefaultMaterial, 48, 84);
CHECK_SIZE(USubsystem, 48, 88);
CHECK_SIZE(UEngine, 316, 400);
CHECK_SIZE(UGameEngine, 468, 608);
CHECK_SIZE(AActor, 576, 712);
CHECK_OFFSET(AActor, LightHue, 60, 96);
CHECK_OFFSET(AActor, PhysicsVolume, 320, 412);
CHECK_OFFSET(AActor, Brush, 448, 564);
CHECK_OFFSET(AActor, DrawScale, 452, 572);
CHECK_SIZE(ALevelInfo, 1212, 1516);
CHECK_SIZE(ANavigationPoint, 688, 852);
CHECK_SIZE(APlayerStart, 700, 864);
CHECK_OFFSET(APlayerStart, TeamNumber, 688, 852);
CHECK_SIZE(APlayerController, 2020, 2492);
CHECK_SIZE(AGameInfo, 1048, 1360);
CHECK_SIZE(APlayerReplicationInfo, 812, 1020);
CHECK_SIZE(UPlayerProfile, 428, 544);
CHECK_SIZE(UPlayerStatCache, 156, 220);
CHECK_SIZE(UCameraEffect, 60, 96);
CHECK_SIZE(UMotionBlur, 76, 112);
CHECK_SIZE(UCanvas, 184, 260);
CHECK_SIZE(UPlayer, 108, 172);
CHECK_OFFSET(UMotionBlur, BlurAlpha, 60, 96);
CHECK_SIZE(USubActionCameraEffect, 100, 148);
CHECK_SIZE(UTexModifier, 72, 116);
CHECK_SIZE(UTexEnvMap, 76, 120);
CHECK_OFFSET(UTexEnvMap, EnvMapType, 72, 116);
CHECK_SIZE(UParticleEmitter, 1160, 1240);
CHECK_SIZE(USpriteEmitter, 1188, 1268);
CHECK_OFFSET(USpriteEmitter, ProjectionNormal, 1164, 1244);
CHECK_SIZE(UUCTrailEmitter, 1228, 1324);
CHECK_SIZE(UActionMoveCamera, 152, 204);
CHECK_OFFSET(UActionMoveCamera, PathStyle, 148, 200);
CHECK_SIZE(ATerrainInfo, 4748, 5340);
CHECK_OFFSET(ATerrainInfo, DecoDetailLevel, 4456, 4984);

int main()
{
	GMalloc = &Malloc;
	GMalloc->Init();
	GFileManager = &FileManager;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Canvas"), TEXT("Engine.Canvas"));
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Input"), TEXT("Engine.Input"));
	GLog = GNull;
	UObject::StaticInit();
	GSys = new USystem;
	GSys->AddToRoot();
	GEngineStats.Init();
	struct FDelegateConstructionProbe
	{
		FScriptDelegate OnPreDraw;
	};
	alignas(FDelegateConstructionProbe) BYTE Storage[sizeof(FDelegateConstructionProbe)] = {};
	FDelegateConstructionProbe* Component = reinterpret_cast<FDelegateConstructionProbe*>(Storage);
	Component->OnPreDraw.Object.Value = 1234;
	Component->OnPreDraw.FunctionName = NAME_None;
	new (Storage) FDelegateConstructionProbe;
	UBOOL Success = Component->OnPreDraw.Object.Value == 1234;
	if (!Success)
		fprintf(stderr, "FAIL: native GUI construction erased a delegate object handle\n");
	Component->~FDelegateConstructionProbe();
	if (!CheckCanvasScaling(1280, 720, 1.5f, 160.f) ||
		!CheckCanvasScaling(1920, 1080, 2.25f, 240.f) ||
		!CheckCanvasScaling(3440, 1440, 3.f, 760.f))
		Success = 0;
	UPackage* FontPackage = UObject::CreatePackage(NULL, TEXT("WarfareFonts"));
	UFont* DefaultFont = ConstructObject<UFont>(UFont::StaticClass(), FontPackage, TEXT("DefaultFont"), RF_Public|RF_Standalone);
	USDLClient* Client = new USDLClient;
	Client->Engine = (UEngine*)UObject::StaticConstructObject(UGameEngine::StaticClass());
	const UBOOL WasEditor = GIsEditor;
	GIsEditor = 1;
	USDLViewport* Viewport = new(Client) USDLViewport;
	GIsEditor = WasEditor;
	Client->StartupFullscreen = 1;
	Client->WindowedViewportX = 1280;
	Client->WindowedViewportY = 720;
	Client->FullscreenViewportX = 2560;
	Client->FullscreenViewportY = 1440;
	Viewport->BlitFlags = 0;
	INT ScreenX = 0, ScreenY = 0;
	Client->GetInitScreenSize(ScreenX, ScreenY);
	if (ScreenX != 1280 || ScreenY != 720)
	{
		fprintf(stderr, "FAIL: windowed viewport uses startup/fullscreen size %dx%d instead of 1280x720\n", ScreenX, ScreenY);
		Success = 0;
	}
	Viewport->BlitFlags = BLIT_Fullscreen;
	Client->GetInitScreenSize(ScreenX, ScreenY);
	if (ScreenX != 2560 || ScreenY != 1440)
	{
		fprintf(stderr, "FAIL: fullscreen viewport did not use its configured 2560x1440 size\n");
		Success = 0;
	}
	// Copies must stay inside the bunch, whatever padding its base class has.
	struct { FOutBunch Bunch; BYTE Guard[16]; } Source, Copy;
	appMemset(Source.Guard, 0x11, sizeof(Source.Guard));
	appMemset(Copy.Guard, 0x22, sizeof(Copy.Guard));
	Source.Bunch.ChType = 7;
	Copy.Bunch = Source.Bunch;
	if (Copy.Guard[0] != 0x22 || Copy.Bunch.ChType != 7)
	{
		fprintf(stderr, "FAIL: copying a bunch writes past its end or misses a field\n");
		Success = 0;
	}
	printf("LayoutTests: package-compatible 32-bit and 64-bit native layouts match; delegate handles survive native construction; canvas scaling is aspect-correct\n");
	UObject::StaticExit();
	FName::StaticExit();
	return Success ? 0 : 1;
}
