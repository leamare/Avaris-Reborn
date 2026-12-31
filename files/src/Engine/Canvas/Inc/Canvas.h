// The canvas that scripts draw the HUD and the menus on.
//
// The next thing is drawn at the cursor, which counts from the origin. Text that would go over the clipping size
// is wrapped or cut there.
#pragma once

class ENGINE_API UCanvas : public UObject
{
	DECLARE_CLASS(UCanvas, UObject, CLASS_Transient, Engine);
	NO_DEFAULT_CONSTRUCTOR(UCanvas);
public:
	// The variables of the script class, in its order.
	UFont*			Font;
	FLOAT			SpaceX, SpaceY;
	FLOAT			OrgX, OrgY;
	FLOAT			ClipX, ClipY;
	FLOAT			CurX, CurY;
	FLOAT			CurZ;
	BYTE			Style;							// ERenderStyle
	FLOAT			ForcedAlpha;
	FLOAT			CurYL;							// The tallest thing since the last new line.
	FColor			Color;
	BITFIELD		bCenter:1;
	BITFIELD		bNoSmooth:1;
	INT				SizeX, SizeY;
	UFont*			TinyFont;
	UFont*			SmallFont;
	UFont*			MedFont;
	FStringNoInit	TinyFontName, SmallFontName, MedFontName;
	FStringNoInit	XBoxButtonFontName;
	UFont*			XBoxButtonFont;
	UViewport*		Viewport;
	INT				pCanvasUtil;					// The number of a pointer.

	FCanvasUtil* GetCanvasUtil()					{ return (FCanvasUtil*)appPointerFromIndex(pCanvasUtil); }

	void Init(UViewport* InViewport);
	void Update();									// Before each picture.
	void Destroy();
	void Flush();									// Draws what was collected so far.
	void SetClip(FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL);

	// Pictures. Places are in pixels of the canvas and do not count from the origin. U, V, UL and VL are the part of the
	// material, in its pixels.
	void DrawTile(UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FLOAT Z,
		FPlane DrawColor, UBOOL bFlipUVsHoriz = 0, UBOOL bFlipUVsVert = 0, FMatrix* Transform = NULL);
	void DrawIcon(UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT Z, FPlane DrawColor);
	void DrawPattern(UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT Scale, FLOAT FromX, FLOAT FromY, FLOAT Z, FPlane DrawColor);
	// The corners keep their size, the rest is stretched.
	void DrawTileStretched(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	void DrawTileStretchedUV(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height,
		FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FMatrix* Transform = NULL);
	void DrawTileScaled(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT ScaleX, FLOAT ScaleY);
	// The material in its own size, repeated or cut to fill the box.
	void DrawTileBound(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	// The whole material in the size of the box.
	void DrawTileScaleBound(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	// The whole material in its own proportions. 0 puts it at the left or top end of the box, 1 in the middle, 2 at the other end.
	void DrawTileJustified(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height, BYTE Justification);

	// Text with new lines between words, from the cursor to the clipping size. Style STY_None only measures it.
	void WrappedPrint(ERenderStyle PrintStyle, FLOAT& XL, FLOAT& YL, UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, UBOOL bCentered, const TCHAR* Text);
	void VARARGS WrappedPrintf(UFont* PrintFont, UBOOL bCentered, const TCHAR* Format, ...);
	void VARARGS WrappedStrLenf(UFont* PrintFont, FLOAT& XL, FLOAT& YL, const TCHAR* Format, ...);
	// Adds the lines of the text to the array.
	void WrapStringToArray(const TCHAR* Text, TArray<FString>* Lines, FLOAT Width, UFont* LineFont = NULL, FLOAT ScaleX = 1.f, TCHAR LineEnd = '\n');

	// One line of text. If it does not fit it ends with an ellipsis.
	void ClippedPrint(UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, const TCHAR* Text);
	void ClippedStrLen(UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, FLOAT& XL, FLOAT& YL, const TCHAR* Text);
	void VARARGS DrawTextJustified(BYTE Justification, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT ScaleX, FLOAT ScaleY, const TCHAR* Format, ...);
	// The same for text with pictures of buttons: a character with code 2 says that the next one is from the font of the buttons.
	void XBoxClippedStrLen(UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, FLOAT& XL, FLOAT& YL, const TCHAR* Text);
	void VARARGS DrawXboxTextJustified(BYTE Justification, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT ScaleX, FLOAT ScaleY, BYTE ButtonAlpha,
		const TCHAR* Format, ...);

	// Things of the level.
	void DrawActor(AActor* Actor, UBOOL bWireframe, UBOOL bClearZ, FLOAT FOV);
	void DrawActorTile(AActor* Actor, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, const FRotator& CameraRotation, const FVector& CameraLocation, FLOAT FOV);

	// What follows shows only in this rectangle, until ClearCanvasMask.
	void SetCanvasMask(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z = FAR_CLIPPING_PLANE);
	void ClearCanvasMask();

	DECLARE_FUNCTION(execStrLen)
	DECLARE_FUNCTION(execTextSize)
	DECLARE_FUNCTION(execDrawText)
	DECLARE_FUNCTION(execDrawTextClipped)
	DECLARE_FUNCTION(execDrawTextJustified)
	DECLARE_FUNCTION(execDrawTextDualFont)
	DECLARE_FUNCTION(execWrapStringToArray)
	DECLARE_FUNCTION(execDrawTile)
	DECLARE_FUNCTION(execDrawTileClipped)
	DECLARE_FUNCTION(execDrawTileStretched)
	DECLARE_FUNCTION(execDrawTileStretchedUV)
	DECLARE_FUNCTION(execDrawTileJustified)
	DECLARE_FUNCTION(execDrawTileScaled)
	DECLARE_FUNCTION(execDrawActor)
	DECLARE_FUNCTION(execDrawActorTile)
	DECLARE_FUNCTION(execDrawPortal)
	DECLARE_FUNCTION(execSetCanvasMask)
	DECLARE_FUNCTION(execClearCanvasMask)
	DECLARE_FUNCTION(execSetCanvasMatrix)
	DECLARE_FUNCTION(execForceFlush)

	void eventReset()								{ ProcessEvent(FindFunctionChecked(FName(TEXT("Reset"))), NULL); }
};
