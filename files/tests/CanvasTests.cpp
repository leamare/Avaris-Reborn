// The canvas without a game: where letters and tiles land, what is cut, which one is on top.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <initializer_list>
#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("CanvasTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B)	{ return Abs(A - B) < 0.01f; }

template<class T> static T* Make()
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), UObject::GetTransientPackage());
}

struct FTile
{
	UMaterial*	Material;			// Without the blending around it.
	INT			Blending;			// EFrameBufferBlending, -1 without.
	FLOAT		X, Y, XL, YL, U, V, UL, VL;

	bool Is(FLOAT InX, FLOAT InY, FLOAT InXL, FLOAT InYL) const	{ return Near(X, InX) && Near(Y, InY) && Near(XL, InXL) && Near(YL, InYL); }
};
static TArray<FTile> Tiles;			// In the order of drawing.
static INT NumDraws;

// Writes down what the canvas draws.
class FRecorder : public FRenderInterface
{
public:
	UMaterial*		Material;
	FVertexStream*	Stream;
	FMatrix			ToScreen;

	FRecorder() : Material(NULL), Stream(NULL) {}

	INT SetMaterial(UMaterial* InMaterial, FString*, UMaterial**, INT*)			{ Material = InMaterial; return 1; }
	INT SetDynamicStream(QWORD, FVertexStream* InStream)						{ Stream = InStream; return 0; }
	void SetTransform(ETransformType Type, const FMatrix& Matrix)				{ if (Type == TT_CameraToScreen) ToScreen = Matrix; }
	void DrawPrimitive(EPrimitiveType Type, INT, INT NumPrimitives, INT, INT)
	{
		++NumDraws;
		if (Type != PT_TriangleList)
			return;
		TArray<FCanvasVertex> Vertices(NumPrimitives * 3);
		Stream->GetStreamData(&Vertices(0));
		UFinalBlend* Blend = Cast<UFinalBlend>(Material);
		for (INT i = 0; i < Vertices.Num(); i += 6)
		{
			const FCanvasVertex& A = Vertices(i);
			const FCanvasVertex& B = Vertices(i + 2);
			const FTile Tile = { Blend ? Blend->Material : Material, Blend ? Blend->FrameBufferBlending : -1,
				A.Position.X, A.Position.Y, B.Position.X - A.Position.X, B.Position.Y - A.Position.Y, A.U, A.V, B.U - A.U, B.V - A.V };
			Tiles.AddItem(Tile);
		}
	}

	void PushState() {}
	void PopState() {}
	UBOOL SetRenderTarget(FRenderTarget*)										{ return 1; }
	void ResetRenderTarget() {}
	FRenderTarget* GetRenderTarget()											{ return NULL; }
	void SetViewport(INT, INT, INT, INT) {}
	void SetScreenSpaceOffset(FLOAT, FLOAT) {}
	void ResetViewport() {}
	void GetViewport(INT*, INT*, INT*, INT*) {}
	void Clear(UBOOL, FColor, UBOOL, FLOAT, UBOOL, DWORD) {}
	void SetVertexShaderConstant(INT, const void*, DWORD) {}
	void PushHit(const BYTE*, INT) {}
	void PopHit(INT, UBOOL) {}
	void SetCullMode(ECullMode) {}
	ECullMode GetCullMode()														{ return CM_None; }
	void SetAmbientLight(FColor) {}
	void EnableLighting(UBOOL, UBOOL, UBOOL, FBaseTexture*, UBOOL, const FSphere&) {}
	void SetLight(INT, FDynamicLight*, FLOAT) {}
	void SetNPatchTesselation(FLOAT) {}
	void SetDistanceFog(UBOOL, FLOAT, FLOAT, FColor) {}
	void SetGlobalColor(FColor) {}
	DWORD GetMaterialVertexShaderType(UMaterial*)								{ return 0; }
	void SetStencilOp(ECompareFunction, DWORD, DWORD, EStencilOp, EStencilOp, EStencilOp, DWORD) {}
	void ResetStencilOp() {}
	UBOOL IsDefaultRenderTarget()												{ return 1; }
	void EnableStencil(UBOOL) {}
	void EnableDepth(UBOOL) {}
	void SetPrecacheMode(EPrecacheMode) {}
	void SetZBias(INT) {}
	void AddVertexShaderEnum(QWORD) {}
	INT SetVertexStreams(QWORD, FVertexStream**, INT)							{ return 0; }
	INT SetIndexBuffer(FIndexBuffer*, INT)										{ return 0; }
	INT SetDynamicIndexBuffer(FIndexBuffer*, INT)								{ return 0; }
	UBOOL BeginOcclusionQuery()													{ return 0; }
	UBOOL EndOcclusionQuery(DWORD)												{ return 0; }
	UBOOL GetOcclusionQueryResults(DWORD, DWORD&)								{ return 0; }
};

class FScreen : public FRenderTarget
{
public:
	INT GetRevision()				{ return 1; }
	INT GetWidth()					{ return 1280; }
	INT GetHeight()					{ return 720; }
	INT GetFirstMip()				{ return 0; }
	INT GetNumMips()				{ return 1; }
	ETextureFormat GetFormat()		{ return TEXF_RGBA8; }
};

static FRecorder Recorder;
static UCanvas* Canvas;
static UTexture* Letters;			// Of the font.
static UTexture* Buttons;
static UTexture* Picture;

static UTexture* MakePicture(INT USize, INT VSize)
{
	UTexture* Texture = Make<UTexture>();
	Texture->Format = TEXF_RGBA8;
	Texture->Init(USize, VSize);
	Texture->UClampMode = Texture->VClampMode = TC_Clamp;
	Texture->RenderHint = MRH_Texture;
	return Texture;
}

// Every character is 10 x 20, at a place in the picture that says which one it is.
static UFont* MakeFont(UTexture* Texture, INT Width, INT Height)
{
	UFont* Font = Make<UFont>();
	Font->Textures.AddItem(Texture);
	Font->Characters.AddZeroed(128);
	for (INT i = 32; i < 128; ++i)
	{
		FFontCharacter& Cell = Font->Characters(i);
		Cell.StartU = i;
		Cell.USize = Width;
		Cell.VSize = Height;
	}
	return Font;
}

static void Start()
{
	Canvas->GetCanvasUtil()->Flush();
	Tiles.Empty();
	NumDraws = 0;
	Canvas->SetClip(0, 0, 1280, 720);
	Canvas->Color = FColor(255, 255, 255, 255);
	Canvas->Style = STY_Normal;
	Canvas->SpaceX = Canvas->SpaceY = 0.f;
	Canvas->bCenter = 0;
	Canvas->ForcedAlpha = 1.f;
}

// Draws, and puts the letters in the order of reading. Returns the text of the font of the canvas.
static FString Drawn()
{
	Canvas->GetCanvasUtil()->Flush();
	Sort(&Tiles(0), Tiles.Num(), [](const FTile& A, const FTile& B) { return A.Y != B.Y ? A.Y > B.Y : A.X > B.X; });
	FString Text;
	for (INT i = 0; i < Tiles.Num(); ++i)
		if (Tiles(i).Material == Letters)
			Text += (TCHAR)appRound(Tiles(i).U * 128.f);
	return Text;
}

static void TestSingleLines()
{
	Start();
	Canvas->DrawTextJustified(0, 100, 50, 300, 90, 1.f, 1.f, TEXT("ABC"));
	Expect(Drawn() == TEXT("ABC") && Tiles(0).Is(100, 60, 10, 20) && Tiles(2).Is(120, 60, 10, 20), "text at the left of a box");

	Start();
	Canvas->DrawTextJustified(1, 100, 50, 300, 90, 2.f, 1.f, TEXT("ABC"));
	Drawn();
	Expect(Tiles(0).Is(170, 60, 20, 20), "text in the middle of a box");
	Expect(Canvas->OrgX == 0 && Canvas->ClipX == 1280, "the box is only for one text");

	Start();
	Canvas->DrawTextJustified(2, 100, 50, 300, 90, 1.f, 1.f, TEXT("ABC"));
	Drawn();
	Expect(Tiles(0).Is(270, 60, 10, 20), "text at the right of a box");

	// 25 pixels too wide: two letters are outside, half of the third is cut off, with the same half of its picture.
	Start();
	Canvas->DrawTextJustified(2, 100, 50, 135, 90, 1.f, 1.f, TEXT("ABCDEF"));
	Expect(Drawn() == TEXT("\x48" "DEF") && Tiles(0).Is(100, 60, 5, 20) && Near(Tiles(0).UL, 5.f / 128), "a letter at the edge is cut, not squeezed");

	Start();
	Canvas->DrawTextJustified(0, 100, 50, 155, 90, 1.f, 1.f, TEXT("ABCDEFGH"));
	Expect(Drawn() == TEXT("AB..."), "a long text ends with an ellipsis");

	Start();
	Canvas->DrawTextJustified(0, 100, 50, 150, 90, 1.f, 1.f, TEXT("ABCDE"));
	Expect(Drawn() == TEXT("ABCDE"), "a text that just fits has no ellipsis");
}

static void TestHotKeys()
{
	Start();
	Expect(Canvas->GetCanvasUtil()->DrawString(10, 10, TEXT("&Open"), Canvas->Font, FColor(255, 255, 255)) == 40, "a hot key has no width");
	Drawn();
	INT Lines = 0;
	for (INT i = 0; i < Tiles.Num(); ++i)
		if (Near(Tiles(i).U * 128.f, '_'))
			Lines += Tiles(i).Is(10, 10, 10, 20);
	Expect(Lines == 1 && Tiles.Num() == 5, "a hot key is underlined");

	Start();
	Canvas->GetCanvasUtil()->DrawString(10, 10, TEXT("A&&B&"), Canvas->Font, FColor(255, 255, 255));
	Expect(Drawn() == TEXT("A&B"), "two marks are a letter, one at the end is nothing");
}

static void TestWrapping()
{
	FLOAT XL, YL;
	Start();
	Canvas->SetClip(50, 10, 75, 200);
	Canvas->WrappedPrint(STY_Normal, XL, YL, Canvas->Font, 1.f, 1.f, 0, TEXT("one two three"));
	Expect(Drawn() == TEXT("one twothree") && XL == 70 && YL == 40, "lines end between words");
	Expect(Tiles(0).Is(50, 10, 10, 20) && Tiles(7).Is(50, 30, 10, 20), "each line begins at the left");
	Expect(Canvas->CurX == 0 && Canvas->CurY == 40, "the cursor is below the text");

	Start();
	Canvas->SetClip(0, 0, 35, 200);
	Canvas->WrappedPrint(STY_Normal, XL, YL, Canvas->Font, 1.f, 1.f, 0, TEXT("ABCDEFG"));
	Expect(Drawn() == TEXT("ABCDEFG") && Tiles(3).Is(0, 20, 10, 20) && Tiles(6).Is(0, 40, 10, 20), "a word that is too long is cut");

	Start();
	Canvas->SetClip(0, 0, 100, 200);
	Canvas->WrappedPrint(STY_Normal, XL, YL, Canvas->Font, 1.f, 1.f, 1, TEXT("AB"));
	Drawn();
	Expect(Tiles(0).Is(40, 0, 10, 20), "centered text");

	Start();
	Canvas->SetClip(0, 0, 70, 200);
	Canvas->WrappedPrint(STY_None, XL, YL, Canvas->Font, 1.f, 1.f, 0, TEXT("one two three"));
	Expect(Drawn() == TEXT("") && XL == 70 && YL == 40, "measuring draws nothing");

	TArray<FString> Lines;
	Canvas->WrapStringToArray(TEXT("one two|three"), &Lines, 1000.f, Canvas->Font, 1.f, '|');
	Expect(Lines.Num() == 2 && Lines(0) == TEXT("one two") && Lines(1) == TEXT("three"), "lines end at the mark");
	Canvas->WrapStringToArray(TEXT("one two"), &Lines, 35.f, Canvas->Font, 1.f, '|');
	Expect(Lines.Num() == 4 && Lines(3) == TEXT("two"), "lines are added to the array");
}

static void TestButtons()
{
	// Buttons are 40 x 40, in the text half as large.
	FLOAT XL, YL;
	Start();
	Canvas->XBoxClippedStrLen(Canvas->Font, 2.f, 2.f, XL, YL, TEXT("A\2XB"));
	Expect(XL == 80 && YL == 40, "the width of a text with a button");
	Canvas->XBoxClippedStrLen(Canvas->Font, 1.f, 1.f, XL, YL, TEXT("A\2"));
	Expect(XL == 10, "a mark at the end of a text");

	Canvas->DrawXboxTextJustified(1, 0, 0, 100, 60, 1.f, 1.f, 255, TEXT("A\2XB"));
	Expect(Drawn() == TEXT("AB") && Tiles.Num() == 3, "text and a button");
	Expect(Tiles(0).Material == Buttons && Tiles(0).Is(40, 10, 20, 20) && Tiles(1).Is(30, 20, 10, 20) && Tiles(2).Is(60, 20, 10, 20), "the button is between the letters");
}

static void TestTiles()
{
	// 64 x 32 in a larger box: corners as they are, the rest between them.
	Start();
	Canvas->DrawTileStretched(Picture, 100, 100, 200, 80);
	Canvas->GetCanvasUtil()->Flush();
	Expect(Tiles.Num() == 9, "a stretched tile has nine parts");
	FLOAT Covered = 0.f;
	INT Corners = 0;
	for (INT i = 0; i < Tiles.Num(); ++i)
	{
		const FTile& Tile = Tiles(i);
		Covered += Tile.XL * Tile.YL;
		Corners += Near(Tile.XL, 32) && Near(Tile.YL, 16) && Near(Tile.UL, 0.5f) && Near(Tile.VL, 0.5f);
	}
	Expect(Near(Covered, 200 * 80) && Corners == 4, "the corners of a stretched tile keep their size");

	Start();
	Canvas->DrawTileStretched(Picture, 100, 100, 40, 20);
	Canvas->GetCanvasUtil()->Flush();
	Covered = 0.f;
	for (INT i = 0; i < Tiles.Num(); ++i)
		Covered += Tiles(i).XL * Tiles(i).YL;
	Expect(Near(Covered, 40 * 20), "a stretched tile that is smaller than its picture");

	Start();
	Canvas->DrawTileJustified(Picture, 0, 0, 100, 100, 1);
	Canvas->DrawTileBound(Picture, 200, 0, 32, 100);
	Canvas->GetCanvasUtil()->Flush();
	Expect(Tiles.Num() == 2 && Tiles(0).Is(0, 25, 100, 50), "a tile keeps its proportions");
	Expect(Tiles.Num() == 2 && Tiles(1).Is(200, 0, 32, 100) && Near(Tiles(1).UL, 0.5f) && Near(Tiles(1).VL, 100.f / 32), "a tile in its own size");

	// A repeating texture would show a line of the opposite edge.
	Start();
	Picture->UClampMode = TC_Wrap;
	Canvas->DrawTile(Picture, 0, 0, 128, 32, 0, 0, 64, 32, 0, FPlane(1, 1, 1, 1));
	Picture->UClampMode = TC_Clamp;
	Canvas->GetCanvasUtil()->Flush();
	Expect(Tiles.Num() == 3 && Tiles(0).Is(0, 0, 1, 32) && Near(Tiles(0).UL, 0) && Tiles(1).Is(1, 0, 126, 32) && Tiles(2).Is(127, 0, 1, 32),
		"the outermost pixels of a repeating texture");

	// None of these may crash or divide by nothing.
	Start();
	Canvas->DrawTileStretched(NULL, 0, 0, 10, 10);
	Canvas->DrawTileJustified(NULL, 0, 0, 10, 10, 1);
	Canvas->DrawTileScaled(NULL, 0, 0, 1, 1);
	Canvas->DrawTileBound(NULL, 0, 0, 10, 10);
	Canvas->DrawTileStretched(Picture, 0, 0, 0, 0);
}

static void TestOrder()
{
	FCanvasUtil* Util = Canvas->GetCanvasUtil();
	const FColor White(255, 255, 255);
	Start();
	Util->DrawTile(0, 0, 10, 10, 0, 0, 1, 1, 0, Picture, White, STY_Alpha);
	Util->DrawTile(100, 0, 110, 10, 0, 0, 1, 1, 0, Letters, White, STY_Alpha);
	Util->DrawTile(20, 0, 30, 10, 0, 0, 1, 1, 0, Picture, White, STY_Alpha);
	Util->Flush();
	Expect(NumDraws == 2 && Tiles.Num() == 3, "tiles of one material are drawn together");
	Expect(Tiles(0).Blending == FB_AlphaBlend, "the style of a tile");

	Start();
	Util->DrawTile(0, 0, 10, 10, 0, 0, 1, 1, 0, Picture, White, STY_Alpha);
	Util->DrawTile(5, 5, 15, 15, 0, 0, 1, 1, 0, Letters, White, STY_Alpha);
	Util->DrawTile(14, 14, 20, 20, 0, 0, 1, 1, 0, Picture, White, STY_Alpha);
	Util->Flush();
	Expect(NumDraws == 3 && Tiles(1).Material == Letters && Tiles(2).X == 14, "a tile is above the earlier ones");

	// Mirrored: the right edge is given first.
	Start();
	Util->DrawTile(0, 0, 10, 10, 0, 0, 1, 1, 0, Picture, White, STY_Alpha);
	Util->DrawTile(15, 15, 5, 5, 0, 0, 1, 1, 0, Letters, White, STY_Alpha);
	Util->DrawTile(12, 12, 20, 20, 0, 0, 1, 1, 0, Picture, White, STY_Alpha);
	Util->Flush();
	Expect(NumDraws == 3, "a mirrored tile covers as well");
}

static void TestScaledCanvas()
{
	FCanvasUtil* Util = Canvas->GetCanvasUtil();
	const FPlane Middle(320.f, 240.f, 0.f, 1.f), Corner(0.f, 0.f, 0.f, 1.f);
	Start();
	Util->BeginScaledCanvas(Canvas, 640, 480);
	const FPlane Before = Util->CanvasToScreen.TransformFPlane(Corner);
	Util->SetTransform(Canvas, FVector(1, 1, 1), FRotator(0, 0, 0));
	FPlane After = Util->CanvasToScreen.TransformFPlane(Corner);
	Expect(Near(Before.X, After.X) && Near(Before.Y, After.Y), "no turn leaves the scaled canvas where it is");
	Util->SetTransform(Canvas, FVector(2, 2, 1), FRotator(0, 0, 0));
	After = Util->CanvasToScreen.TransformFPlane(Middle);
	Expect(Near(After.X, 0) && Near(After.Y, 0), "the canvas is scaled around its middle");
	After = Util->CanvasToScreen.TransformFPlane(Corner);
	Expect(Near(After.X, Before.X * 2) && Near(After.Y, Before.Y * 2), "the size of the scaled canvas");
	Util->EndScaledCanvas(Canvas);
	Expect(Near(Util->CanvasToScreen.TransformFPlane(Corner).X, -1.f) && Canvas->SizeX == 1280, "the canvas is as before");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GEngineStats.Init();
	GGlobalTempObjects = (UGlobalTempObjects*)UObject::StaticConstructObject(UGlobalTempObjects::StaticClass());

	static FScreen Screen;
	Letters = MakePicture(128, 32);
	Buttons = MakePicture(128, 64);
	Picture = MakePicture(64, 32);
	Canvas = Make<UCanvas>();
	Canvas->pCanvasUtil = appPointerIndex(new FCanvasUtil(&Screen, &Recorder));
	Canvas->SizeX = Screen.GetWidth();
	Canvas->SizeY = Screen.GetHeight();
	Canvas->Font = MakeFont(Letters, 10, 20);
	Canvas->XBoxButtonFont = MakeFont(Buttons, 40, 40);

	TestSingleLines();
	TestHotKeys();
	TestWrapping();
	TestButtons();
	TestTiles();
	TestOrder();
	TestScaledCanvas();

	if (!Failures)
		printf("Canvas: all checks passed\n");
	fflush(NULL);
	_exit(Failures ? 1 : 0);
}
