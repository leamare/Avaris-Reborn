// Setting up the canvas, things of the level on it, and the mask.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(UCanvas);

static UFont* LoadFont(const TCHAR* Name)
{
	UFont* const Font = LoadObject<UFont>(NULL, Name, NULL, LOAD_NoWarn, NULL);
	if (!Font)
		debugf(NAME_Warning, TEXT("Could not load the font %s"), Name);
	return Font;
}

void UCanvas::Init(UViewport* InViewport)
{
	guard(UCanvas::Init);

	Viewport = InViewport;
	Font = LoadFont(TEXT("WarfareFonts.DefaultFont"));
	if (GIsEditor)
		return;

	UFont** const Fonts[] = { &TinyFont, &SmallFont, &MedFont };
	const TCHAR* const Names[] = { *TinyFontName, *SmallFontName, *MedFontName };
	for (INT i = 0; i < 3; ++i)
	{
		*Fonts[i] = LoadFont(Names[i]);
		if (!*Fonts[i])
			*Fonts[i] = Font;
	}
	XBoxButtonFont = LoadFont(*XBoxButtonFontName);
	FButtonGlyph::ButtonFont = XBoxButtonFont;

	unguard;
}

void UCanvas::Update()
{
	guard(UCanvas::Update);

	if (FCanvasUtil* Util = GetCanvasUtil())
		Util->EndScaledCanvas(this);
	else
		pCanvasUtil = appPointerIndex(new FCanvasUtil(&Viewport->RenderTarget, Viewport->RI));
	eventReset();
	FButtonGlyph::Viewport = Viewport;

	SizeX = Viewport->SizeX;
	SizeY = Viewport->SizeY;
	ClipX = SizeX;
	ClipY = SizeY;
	GetCanvasUtil()->RI = Viewport->RI;
	GetCanvasUtil()->SetSize(ClipX, ClipY);

	unguard;
}

void UCanvas::Destroy()
{
	guard(UCanvas::Destroy);

	delete GetCanvasUtil();
	appPointerClear(pCanvasUtil);
	pCanvasUtil = 0;
	Super::Destroy();

	unguard;
}

void UCanvas::Flush()
{
	if (FCanvasUtil* Util = GetCanvasUtil())
		Util->Flush();
}

void UCanvas::SetClip(FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL)
{
	CurX = CurY = 0.f;
	OrgX = X;
	OrgY = Y;
	ClipX = XL;
	ClipY = YL;
}

/*-----------------------------------------------------------------------------
	Things of the level.
-----------------------------------------------------------------------------*/

void UCanvas::DrawActor(AActor* Actor, UBOOL bWireframe, UBOOL bClearZ, FLOAT FOV)
{
	guard(UCanvas::DrawActor);

	Flush();
	if (!Actor || Actor->bDeleteMe)
		return;

	APlayerController* const Player = Viewport->Actor;
	AActor* Camera = Player;
	FVector Location = Player->Location;
	FRotator Rotation = Player->Rotation;
	Player->eventPlayerCalcView(0.f, Camera, Location, Rotation, 0);

	const INT Mode = Player->RendMap;
	if (bWireframe)
		Player->RendMap = REN_Wire;
	if (bClearZ)
		Viewport->RI->Clear(0, FColor(0, 0, 0), 1, 1.f, 0);
	FActorSceneNode(Viewport, &Viewport->RenderTarget, Actor, Camera, Location, Rotation, FOV).Render(Viewport->RI);
	Player->RendMap = Mode;

	unguard;
}

namespace
{

// Makes the viewport and its player a small camera with a picture of its own.
class FViewInTile
{
public:
	FViewInTile(UViewport* InViewport, INT X, INT Y, INT Width, INT Height, const FVector& CameraLocation, const FRotator& CameraRotation)
		: Viewport(InViewport)
		, Location(InViewport->Actor->Location), Rotation(InViewport->Actor->Rotation)
		, ScaleX(InViewport->ScaleX), ScaleY(InViewport->ScaleY)
		, SizeX(InViewport->SizeX), SizeY(InViewport->SizeY), OffsetX(InViewport->OffsetX), OffsetY(InViewport->OffsetY)
	{
		Viewport->Actor->Location = CameraLocation;
		Viewport->Actor->Rotation = CameraRotation;
		Viewport->ScaleX = Viewport->ScaleY = 1.f;
		Viewport->SizeX = Width;
		Viewport->SizeY = Height;
		Viewport->OffsetX += X;
		Viewport->OffsetY += Y;
		Viewport->RI->SetViewport(Viewport->OffsetX, Viewport->OffsetY, Width, Height);
		Viewport->RI->EnableOverlay(1);
	}
	~FViewInTile()
	{
		Viewport->RI->EnableOverlay(0);
		Viewport->Actor->Location = Location;
		Viewport->Actor->Rotation = Rotation;
		Viewport->ScaleX = ScaleX;
		Viewport->ScaleY = ScaleY;
		Viewport->SizeX = SizeX;
		Viewport->SizeY = SizeY;
		Viewport->OffsetX = OffsetX;
		Viewport->OffsetY = OffsetY;
		// It goes back to the size that the viewport has now.
		Viewport->RI->ResetViewport();
	}

private:
	UViewport* Viewport;
	FVector Location;
	FRotator Rotation;
	FLOAT ScaleX, ScaleY;
	INT SizeX, SizeY, OffsetX, OffsetY;
};

} // namespace

void UCanvas::DrawActorTile(AActor* Actor, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, const FRotator& CameraRotation, const FVector& CameraLocation, FLOAT FOV)
{
	guard(UCanvas::DrawActorTile);

	FCanvasUtil* const Util = GetCanvasUtil();
	if (!Util || !Actor || Actor->bDeleteMe)
		return;
	Util->Flush();

	FLOAT Right = X + XL, Bottom = Y + YL;
	if (Util->bScaledCanvas)
	{
		Util->MapToPhysical(X, Y);
		Util->MapToPhysical(Right, Bottom);
	}
	const FLOAT ScaleX = Util->bScaledCanvas ? 1.f : Viewport->ScaleX, ScaleY = Util->bScaledCanvas ? 1.f : Viewport->ScaleY;
	const FViewInTile View(Viewport, appTrunc(X * ScaleX), appTrunc(Y * ScaleY), appTrunc((Right - X) * ScaleX), appTrunc((Bottom - Y) * ScaleY),
		CameraLocation, CameraRotation);
	Viewport->RI->Clear(0, FColor(0, 0, 0), 1, 1.f, 0);
	Viewport->RI->SetCullMode(CM_CW);
	FActorSceneNode(Viewport, &Viewport->RenderTarget, Actor, Viewport->Actor, CameraLocation, CameraRotation, FOV).Render(Viewport->RI);

	unguard;
}

/*-----------------------------------------------------------------------------
	The mask.
-----------------------------------------------------------------------------*/

// The depth of the whole screen becomes 0, where nothing passes, then the rectangle gets a depth of its own.
void UCanvas::SetCanvasMask(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z)
{
	guard(UCanvas::SetCanvasMask);

	FCanvasUtil* const Util = GetCanvasUtil();
	if (!Util)
		return;
	Util->Flush();

	Viewport->RI->Clear(0, FColor(0, 0, 0), 1, 0.f, 1);
	Viewport->RI->EnableColorWrites(0);
	DECLARE_STATIC_UOBJECT(UConstantColor, White, { White->Color = FColor(255, 255, 255, 255); });
	Util->DrawTile(X1, Y1, X2, Y2, 0.f, 0.f, 1.f, 1.f, Z / FAR_CLIPPING_PLANE, White, White->Color, STY_AlphaZ);
	Util->Flush();
	Viewport->RI->EnableColorWrites(1);
	Util->bZTest = 1;

	unguard;
}

void UCanvas::ClearCanvasMask()
{
	guard(UCanvas::ClearCanvasMask);

	FCanvasUtil* const Util = GetCanvasUtil();
	if (!Util)
		return;
	Util->Flush();
	Util->bZTest = 0;
	Viewport->RI->Clear(0, FColor(0, 0, 0), 1, 1.f, 0);

	unguard;
}

/*-----------------------------------------------------------------------------
	Script functions.
-----------------------------------------------------------------------------*/

namespace Natives
{

static void DrawActor(UCanvas* Canvas, AActor* Actor, UBOOL bWireframe, UBOOL bClearZ, Script::Optional<FLOAT> FOV)
{
	Canvas->DrawActor(Actor, bWireframe, bClearZ, FOV.Or(Canvas->Viewport->Actor->FovAngle));
}

static void DrawActorTile(UCanvas* Canvas, AActor* Actor, FLOAT XL, FLOAT YL, FRotator CameraRotation, Script::Optional<FVector> CameraLocation,
	Script::Optional<FLOAT> FOV)
{
	Canvas->DrawActorTile(Actor, Canvas->OrgX + Canvas->CurX, Canvas->OrgY + Canvas->CurY, XL, YL, CameraRotation,
		CameraLocation.Or(FVector(100.f, 0.f, 0.f)), FOV.Or(90.f));
}

// A view of the level. The depth is cleared in any case, or nothing of it would show.
static void DrawPortal(UCanvas* Canvas, INT X, INT Y, INT Width, INT Height, AActor* Camera, FVector Location, FRotator Rotation,
	Script::Optional<INT> FOV, UBOOL bClearZ)
{
	UViewport* const Viewport = Canvas->Viewport;
	FRenderInterface* const RI = Viewport->RI;
	Canvas->Flush();
	RI->PushState();
	FCanvasUtil(&Viewport->RenderTarget, RI).DrawTile(X, Y, X + Width, Y + Height, 0.f, 0.f, 0.f, 0.f, 1.f, NULL, FColor(0, 0, 0));
	RI->SetViewport(X, Y, Width, Height);

	const FLOAT PlayerFOV = Viewport->Actor->FovAngle;
	FCameraSceneNode View(Viewport, &Viewport->RenderTarget, Camera, Location, Rotation, FOV.Or(90));
	Viewport->Actor->FovAngle = FOV.Or(90);
	View.Render(RI);
	Viewport->Actor->FovAngle = PlayerFOV;

	RI->ResetViewport();
	RI->PopState();
}

static void SetCanvasMask(UCanvas* Canvas, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z)
{
	Canvas->SetCanvasMask(X1, Y1, X2, Y2, Z);
}

static void ClearCanvasMask(UCanvas* Canvas)
{
	Canvas->ClearCanvasMask();
}

static void SetCanvasMatrix(UCanvas* Canvas, Script::Optional<FVector> Scale, FRotator Rotation)
{
	if (FCanvasUtil* Util = Canvas->GetCanvasUtil())
		Util->SetTransform(Canvas, Scale.Or(FVector(1.f, 1.f, 1.f)), Rotation);
}

static void ForceFlush(UCanvas* Canvas)
{
	Canvas->Flush();
}

} // namespace Natives

SCRIPT_CODE(UCanvas, DrawActor)
SCRIPT_CODE(UCanvas, DrawActorTile)
SCRIPT_CODE(UCanvas, DrawPortal)
SCRIPT_CODE(UCanvas, SetCanvasMask)
SCRIPT_CODE(UCanvas, ClearCanvasMask)
SCRIPT_CODE(UCanvas, SetCanvasMatrix)
SCRIPT_CODE(UCanvas, ForceFlush)

IMPLEMENT_FUNCTION(UCanvas, 467, execDrawActor);
IMPLEMENT_FUNCTION(UCanvas, 480, execDrawPortal);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execDrawActorTile);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execSetCanvasMask);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execClearCanvasMask);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execSetCanvasMatrix);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execForceFlush);
