// Pictures on the canvas.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"
#include "CanvasParts.h"

namespace
{

// One axis of a tile, in up to three parts.
struct FParts
{
	INT		Count;
	FLOAT	Place[4];
	FLOAT	Tex[3][2];

	void Add(FLOAT End, FLOAT TexStart, FLOAT TexEnd)
	{
		Tex[Count][0] = TexStart;
		Tex[Count][1] = TexEnd;
		Place[++Count] = End;
	}
};

// At the edge of a texture that repeats, filtering would bring in a line of the opposite edge. The half of a pixel
// there becomes a part of its own, which shows the outermost pixel alone.
FParts SplitAtEdges(FLOAT Start, FLOAT Length, FLOAT TexStart, FLOAT TexLength, INT TexSize, UBOOL bRepeats)
{
	const FLOAT End = Start + Length, TexEnd = TexStart + TexLength;
	const UBOOL bSplit = bRepeats && TexLength >= 1.f && TexStart >= 0.f && TexEnd <= TexSize;
	const UBOOL bAtStart = bSplit && TexStart == 0.f, bAtEnd = bSplit && TexEnd == TexSize;
	const FLOAT Half = bSplit ? 0.5f * Length / TexLength : 0.f;

	FParts Parts;
	Parts.Count = 0;
	Parts.Place[0] = Start;
	if (bAtStart)
		Parts.Add(Start + Half, 0.5f, 0.5f);
	Parts.Add(bAtEnd ? End - Half : End, bAtStart ? 0.5f : TexStart, bAtEnd ? TexEnd - 0.5f : TexEnd);
	if (bAtEnd)
		Parts.Add(End, TexEnd - 0.5f, TexEnd - 0.5f);
	return Parts;
}

// One axis of a tile that is stretched in the middle: the beginning, the middle and the end. A tile of negative size
// goes to the other side.
struct FStretchedAxis
{
	FLOAT	Place[3], Length[3];
	FLOAT	Tex[3], TexLength[3];
	UBOOL	bHasMiddle;

	FStretchedAxis(FLOAT Start, FLOAT Size, FLOAT TexStart, FLOAT TexSize, FLOAT Inset)
	{
		const FLOAT Whole = Abs(Size), Shown = Min(TexSize, Whole) * 0.5f, End = appCopySign(Shown, Size);
		bHasMiddle = TexSize < Whole;
		Place[0] = Start;
		Place[1] = Start + End;
		Place[2] = Start + Size - End;
		Length[0] = Length[2] = End;
		Length[1] = appCopySign(Whole - TexSize, Size);
		Tex[0] = TexStart + Inset;
		Tex[1] = TexStart + Shown;
		Tex[2] = TexStart + TexSize - Shown;
		TexLength[0] = TexLength[2] = Shown - Inset;
		TexLength[1] = 1.f;
	}
};

// Turns a part of negative size around. Returns whether the tile has to be flipped for it.
UBOOL MakePositive(FLOAT& TexStart, FLOAT& TexLength)
{
	if (TexLength >= 0.f)
		return 0;
	TexStart += TexLength;
	TexLength = -TexLength;
	return 1;
}

UBOOL CanDraw(const UCanvas* Canvas, const UMaterial* Material, const TCHAR* Function)
{
	if (!Material)
		debugf(TEXT("%s: Missing Material"), Function);
	return Material && Canvas->Style != STY_None;
}

} // namespace

void UCanvas::DrawTile(UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FLOAT Z,
	FPlane DrawColor, UBOOL bFlipUVsHoriz, UBOOL bFlipUVsVert, FMatrix* Transform)
{
	guard(UCanvas::DrawTile);

	FCanvasUtil* const Util = GetCanvasUtil();
	if (!Util || !Material)
		return;

	DrawColor.W *= ForcedAlpha;
	if (DrawColor.W != 1.f)
		Style = STY_Alpha;

	if (FOutlineShapes::Draw(this, Material, X, Y, XL, YL, U, V, UL, VL, DrawColor, bFlipUVsHoriz, bFlipUVsVert, Transform))
		return;

	const UBitmapMaterial* const Bitmap = GIsEditor ? NULL : Cast<UBitmapMaterial>(Material);
	const FParts Columns = SplitAtEdges(X, XL, U, UL, Material->MaterialUSize(), Bitmap && Bitmap->UClampMode == TC_Wrap);
	const FParts Rows = SplitAtEdges(Y, YL, V, VL, Material->MaterialVSize(), Bitmap && Bitmap->VClampMode == TC_Wrap);
	// The depth is always that of the cursor.
	for (INT Row = 0; Row < Rows.Count; ++Row)
		for (INT Column = 0; Column < Columns.Count; ++Column)
			Util->DrawTile(Columns.Place[Column], Rows.Place[Row], Columns.Place[Column + 1], Rows.Place[Row + 1],
				Columns.Tex[Column][0], Rows.Tex[Row][0], Columns.Tex[Column][1], Rows.Tex[Row][1],
				CurZ / FAR_CLIPPING_PLANE, Material, DrawColor, Style, bFlipUVsHoriz, bFlipUVsVert, Transform);

	unguard;
}

void UCanvas::DrawIcon(UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT Z, FPlane DrawColor)
{
	if (Material)
		DrawTile(Material, X, Y, XL, YL, 0.f, 0.f, Material->MaterialUSize(), Material->MaterialVSize(), Z, DrawColor);
}

void UCanvas::DrawPattern(UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT Scale, FLOAT FromX, FLOAT FromY, FLOAT Z, FPlane DrawColor)
{
	if (Material)
		DrawTile(Material, X, Y, XL, YL, (X - FromX) * Scale + Material->MaterialUSize(), (Y - FromY) * Scale + Material->MaterialVSize(),
			XL * Scale, YL * Scale, Z, DrawColor);
}

void UCanvas::DrawTileStretched(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height)
{
	if (Material)
		DrawTileStretchedUV(Material, Left, Top, Width, Height, 0.f, 0.f, Material->MaterialUSize(), Material->MaterialVSize());
	else
		DrawTileStretchedUV(NULL, Left, Top, Width, Height, 0.f, 0.f, 0.f, 0.f);
}

void UCanvas::DrawTileStretchedUV(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height,
	FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FMatrix* Transform)
{
	guard(UCanvas::DrawTileStretchedUV);

	CurX = Left;
	CurY = Top;
	if (!CanDraw(this, Material, TEXT("DrawTileStretched")))
		return;

	const UBOOL bFlipX = MakePositive(U, UL), bFlipY = MakePositive(V, VL);
	const FLOAT USize = Material->MaterialUSize(), VSize = Material->MaterialVSize();
	if (!Transform && !bFlipX && !bFlipY && U == 0.f && V == 0.f && UL == USize && VL == VSize
		&& FOutlineShapes::DrawStretched(this, Material, Left, Top, Width, Height, Color))
		return;

	// A part of a picture that is enlarged must not mix with what is next to it: the outer edges begin in the middle of a pixel.
	const UBOOL bEnlarged = Transform && FVector(Transform->M[0][0], Transform->M[0][1], Transform->M[0][2]).SizeSquared() > 1.01f;
	const FStretchedAxis Columns(Left, Width, U, UL, bEnlarged && UL < USize ? 0.5f : 0.f);
	const FStretchedAxis Rows(Top, Height, V, VL, bEnlarged && VL < VSize ? 0.5f : 0.f);
	for (INT Row = 0; Row < 3; ++Row)
		for (INT Column = 0; Column < 3; ++Column)
			if ((Row != 1 || Rows.bHasMiddle) && (Column != 1 || Columns.bHasMiddle))
				DrawTile(Material, Columns.Place[Column], Rows.Place[Row], Columns.Length[Column], Rows.Length[Row],
					Columns.Tex[Column], Rows.Tex[Row], Columns.TexLength[Column], Rows.TexLength[Row], 0.f, Color, bFlipX, bFlipY, Transform);

	unguard;
}

void UCanvas::DrawTileScaled(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT ScaleX, FLOAT ScaleY)
{
	if (CanDraw(this, Material, TEXT("DrawTileScaled")))
		DrawIcon(Material, Left, Top, Material->MaterialUSize() * ScaleX, Material->MaterialVSize() * ScaleY, 0.f, Color);
}

void UCanvas::DrawTileBound(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height)
{
	if (CanDraw(this, Material, TEXT("DrawTileBound")))
		DrawTile(Material, Left, Top, Width, Height, 0.f, 0.f, Width, Height, 0.f, Color);
}

void UCanvas::DrawTileScaleBound(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height)
{
	if (CanDraw(this, Material, TEXT("DrawTileScaleBound")))
		DrawIcon(Material, Left, Top, Width, Height, 0.f, Color);
}

void UCanvas::DrawTileJustified(UMaterial* Material, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height, BYTE Justification)
{
	if (!CanDraw(this, Material, TEXT("DrawTileJustified")))
		return;
	const FLOAT USize = Material->MaterialUSize(), VSize = Material->MaterialVSize();
	if (USize <= 0.f || VSize <= 0.f || Width == 0.f || Height == 0.f)
		return;

	const FLOAT Before = Justification == 1 ? 0.5f : Justification == 2 ? 1.f : 0.f;
	if (VSize * Width > Height * USize)
	{
		const FLOAT Fitting = Height * USize / VSize;
		Left += (Width - Fitting) * Before;
		Width = Fitting;
	}
	else
	{
		const FLOAT Fitting = Width * VSize / USize;
		Top += (Height - Fitting) * Before;
		Height = Fitting;
	}
	DrawIcon(Material, Left, Top, Width, Height, 0.f, Color);
}

/*-----------------------------------------------------------------------------
	Script functions.
-----------------------------------------------------------------------------*/

namespace Natives
{

// The cursor goes to the right of the tile.
static void Advance(UCanvas* Canvas, FLOAT XL, FLOAT YL)
{
	Canvas->CurX += XL + Canvas->SpaceX;
	Canvas->CurYL = Max(Canvas->CurYL, YL);
}

static void DrawTile(UCanvas* Canvas, UMaterial* Material, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL,
	UBOOL bFlipX, UBOOL bFlipY, FRotator Rotation, FFrame& Stack)
{
	if (!Material)
	{
		Stack.Logf(TEXT("DrawTile: Missing Material"));
		return;
	}
	if (Canvas->Style != STY_None && !FButtonGlyph::DrawIcon(Canvas, Material, Canvas->CurX, Canvas->CurY, XL, YL, Canvas->Color))
	{
		FLOAT X = Canvas->OrgX + Canvas->CurX, Y = Canvas->OrgY + Canvas->CurY, Width = XL, Height = YL;
		FMatrix* Transform = NULL;
		FRotationMatrix Turn(Rotation);
		if (!Rotation.IsZero())
			Transform = &Turn;
		else if (const FCanvasUtil* Util = Canvas->GetCanvasUtil())
			Util->ExtendToWindow(X, Y, Width, Height);
		Canvas->DrawTile(Material, X, Y, Width, Height, U, V, UL, VL, 0.f, Canvas->Color, bFlipX, bFlipY, Transform);
	}
	Advance(Canvas, XL, YL);
}

static void DrawTileClipped(UCanvas* Canvas, UMaterial* Material, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FFrame& Stack)
{
	if (!Material)
	{
		Stack.Logf(TEXT("DrawTileClipped: Missing Material"));
		return;
	}
	if (XL <= 0.f || YL <= 0.f)
		return;
	ClipToAxis(Canvas->CurX, XL, U, UL, Canvas->ClipX);
	ClipToAxis(Canvas->CurY, YL, V, VL, Canvas->ClipY);
	if (XL > 0.f && YL > 0.f && Canvas->Style != STY_None)
		Canvas->DrawTile(Material, Canvas->OrgX + Canvas->CurX, Canvas->OrgY + Canvas->CurY, XL, YL, U, V, UL, VL, 0.f, Canvas->Color);
	Advance(Canvas, XL, YL);
}

// These leave the cursor where it is and do not count from the origin.
static void DrawTileStretched(UCanvas* Canvas, UMaterial* Material, FLOAT Width, FLOAT Height)
{
	const FLOAT X = Canvas->CurX, Y = Canvas->CurY;
	FLOAT Left = X, Top = Y;
	if (const FCanvasUtil* Util = Canvas->GetCanvasUtil())
		Util->ExtendToWindow(Left, Top, Width, Height);
	Canvas->DrawTileStretched(Material, Left, Top, Width, Height);
	Canvas->CurX = X;
	Canvas->CurY = Y;
}
static void DrawTileStretchedUV(UCanvas* Canvas, UMaterial* Material, FLOAT Width, FLOAT Height, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL)
{
	Canvas->DrawTileStretchedUV(Material, Canvas->CurX, Canvas->CurY, Width, Height, U, V, UL, VL);
}
static void DrawTileJustified(UCanvas* Canvas, UMaterial* Material, BYTE Justification, FLOAT Width, FLOAT Height)
{
	Canvas->DrawTileJustified(Material, Canvas->CurX, Canvas->CurY, Width, Height, Justification);
}
static void DrawTileScaled(UCanvas* Canvas, UMaterial* Material, FLOAT ScaleX, FLOAT ScaleY)
{
	Canvas->DrawTileScaled(Material, Canvas->CurX, Canvas->CurY, ScaleX, ScaleY);
}

} // namespace Natives

SCRIPT_CODE(UCanvas, DrawTile)
SCRIPT_CODE(UCanvas, DrawTileClipped)
SCRIPT_CODE(UCanvas, DrawTileStretched)
SCRIPT_CODE(UCanvas, DrawTileStretchedUV)
SCRIPT_CODE(UCanvas, DrawTileJustified)
SCRIPT_CODE(UCanvas, DrawTileScaled)

IMPLEMENT_FUNCTION(UCanvas, 466, execDrawTile);
IMPLEMENT_FUNCTION(UCanvas, 468, execDrawTileClipped);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execDrawTileStretched);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execDrawTileStretchedUV);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execDrawTileJustified);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execDrawTileScaled);
