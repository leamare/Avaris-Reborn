// Collects tiles and lines, and draws those with the same material at once.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "CanvasParts.h"

FCanvasUtil::FCanvasUtil(FRenderTarget* RenderTarget, FRenderInterface* InRI)
	: RI(InRI)
	, bZTest(0)
	, bScaledCanvas(0), bHudCanvas(0), bMouseInitialized(0)
	, VirtualScale(0.f), VirtualOffsetX(0.f), VirtualOffsetY(0.f)
	, Side(HUD_Middle)
	, Drawn(NULL)
	, SideMargin(0.f)
{
	SetSize(RenderTarget->GetWidth(), RenderTarget->GetHeight());
}

FCanvasUtil::~FCanvasUtil()
{
	Flush();
}

void FCanvasUtil::SetCanvasToScreen(const FMatrix& Matrix)
{
	CanvasToScreen = Matrix;
	ScreenToCanvas = Matrix.Inverse();
}

// The screen goes from -1 to 1, upwards.
void FCanvasUtil::SetSize(FLOAT Width, FLOAT Height)
{
	SetCanvasToScreen(FTranslationMatrix(FVector(-0.5f * Width, -0.5f * Height, 0.f)) * FScaleMatrix(FVector(2.f / Width, -2.f / Height, 1.f)));
}

/*-----------------------------------------------------------------------------
	Collecting.
-----------------------------------------------------------------------------*/

UBOOL FCanvasUtil::FArea::Touches(const FArea& Other) const
{
	return MinX <= Other.MaxX && Other.MinX <= MaxX && MinY <= Other.MaxY && Other.MinY <= MaxY;
}

void FCanvasUtil::FArea::Include(const FArea& Other)
{
	MinX = Min(MinX, Other.MinX);
	MinY = Min(MinY, Other.MinY);
	MaxX = Max(MaxX, Other.MaxX);
	MaxY = Max(MaxY, Other.MaxY);
}

// Finds the last batch of this kind, unless a later one has something in the same place: that would cover the new tile.
FCanvasUtil::FBatch& FCanvasUtil::AddTo(EPrimitiveType Primitive, UMaterial* Material, BYTE Style, const FArea& Area)
{
	FUNC_CLOCK(BeginPrimitive, GStats.DWORDStats(GEngineStats.STATS_Canvas_BeginPrimitive));

	for (INT i = Batches.Num() - 1; i >= 0; --i)
	{
		FBatch& Batch = Batches(i);
		if (Batch.Material == Material && Batch.Primitive == Primitive && Batch.Style == Style)
		{
			Batch.Areas.AddItem(Area);
			Batch.Bounds.Include(Area);
			return Batch;
		}
		UBOOL bCovers = 0;
		if (Batch.Bounds.Touches(Area))
			for (INT k = 0; k < Batch.Areas.Num() && !bCovers; ++k)
				bCovers = Batch.Areas(k).Touches(Area);
		if (bCovers)
			break;
	}

	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Canvas_NumBatches));
	FBatch& Batch = Batches(Batches.AddZeroed());
	Batch.Material = Material;
	Batch.Primitive = Primitive;
	Batch.Style = Style;
	Batch.Areas.AddItem(Area);
	Batch.Bounds = Area;
	return Batch;
}

void FCanvasUtil::DrawTile(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, FLOAT Z, UMaterial* Material, FColor Color,
	BYTE RenderStyle, UBOOL bFlipUVsHoriz, UBOOL bFlipUVsVert, FMatrix* Transform)
{
	guard(FCanvasUtil::DrawTile);

	const FLOAT StepU = 1.f / (Material ? Max(Material->MaterialUSize(), 1) : 1), StepV = 1.f / (Material ? Max(Material->MaterialVSize(), 1) : 1);
	const FLOAT Us[2] = { bFlipUVsHoriz ? 1.f - U1 * StepU : U1 * StepU, bFlipUVsHoriz ? 1.f - U2 * StepU : U2 * StepU };
	const FLOAT Vs[2] = { bFlipUVsVert ? 1.f - V1 * StepV : V1 * StepV, bFlipUVsVert ? 1.f - V2 * StepV : V2 * StepV };

	// Clockwise from the top left.
	FCanvasVertex Corners[4] =
	{
		FCanvasVertex(FVector(X1, Y1, Z), Color, Us[0], Vs[0]),
		FCanvasVertex(FVector(X2, Y1, Z), Color, Us[1], Vs[0]),
		FCanvasVertex(FVector(X2, Y2, Z), Color, Us[1], Vs[1]),
		FCanvasVertex(FVector(X1, Y2, Z), Color, Us[0], Vs[1]),
	};
	FArea Area;
	for (INT i = 0; i < 4; ++i)
	{
		FVector& Place = Corners[i].Position;
		if (Transform)
			Place = Transform->TransformFVector(Place);
		const FArea Corner = { Place.X, Place.Y, Place.X, Place.Y };
		if (i)
			Area.Include(Corner);
		else
			Area = Corner;
	}

	FBatch& Batch = AddTo(PT_TriangleList, Material, RenderStyle, Area);
	static const BYTE Order[6] = { 0, 1, 2, 0, 2, 3 };
	const INT First = Batch.Vertices.Add(6);
	for (INT i = 0; i < 6; ++i)
		Batch.Vertices(First + i) = Corners[Order[i]];
	Batch.NumPrimitives += 2;
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Canvas_NumPrimitives), 2);

	// The editor finds out what is under the mouse by drawing one thing at a time.
	if (GIsEditor)
		Flush();

	unguard;
}

// Two points for each line.
void FCanvasUtil::AddLines(const FVector* Points, INT Count, FColor Color)
{
	static FSolidColorTexture White(FColor(255, 255, 255));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, WhiteMaterial, { WhiteMaterial->SetTextureInterface(&White); });
	DECLARE_STATIC_UOBJECT(UFinalBlend, LineMaterial, { LineMaterial->Material = WhiteMaterial; });

	FArea Area = { Points[0].X, Points[0].Y, Points[0].X, Points[0].Y };
	for (INT i = 1; i < Count; ++i)
	{
		const FArea Point = { Points[i].X, Points[i].Y, Points[i].X, Points[i].Y };
		Area.Include(Point);
	}
	FBatch& Batch = AddTo(PT_LineList, LineMaterial, STY_None, Area);
	for (INT i = 0; i < Count; ++i)
		Batch.Vertices.AddItem(FCanvasVertex(Points[i], Color, 0.f, 0.f));
	Batch.NumPrimitives += Count / 2;
}

void FCanvasUtil::DrawLine(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FColor Color)
{
	const FVector Points[2] = { FVector(X1, Y1, 0.f), FVector(X2, Y2, 0.f) };
	AddLines(Points, 2, Color);
}

void FCanvasUtil::DrawPoint(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z, FColor Color)
{
	const FVector A(X1, Y1, Z), B(X2, Y1, Z), C(X2, Y2, Z), D(X1, Y2, Z);
	const FVector Points[8] = { A, B, B, C, C, D, D, A };
	AddLines(Points, 8, Color);
}

INT FCanvasUtil::DrawString(INT StartX, INT StartY, const TCHAR* Text, UFont* Font, FColor Color)
{
	guard(FCanvasUtil::DrawString);

	const auto Draw = [&](INT X, const FFontCharacter& Cell, UTexture* Picture, INT Width)
	{
		DrawTile(X, StartY, X + Width, StartY + Cell.VSize, Cell.StartU, Cell.StartV, Cell.StartU + Width, Cell.StartV + Cell.VSize,
			1.f / FAR_CLIPPING_PLANE, Picture, Color);
	};
	INT X = StartX;
	TCHAR Character;
	UBOOL bUnderlined;
	while (*Text)
	{
		const FLetterPage Page(Text);
		if (!NextCharacter(Text, 1, Character, bUnderlined))
			break;
		FFontCharacter Cell, Line;
		UTexture* const Picture = FindCell(Font, Character, Cell) ? PictureOf(Font, Cell) : NULL;
		if (!Picture)
			continue;
		Draw(X, Cell, Picture, Cell.USize);
		UTexture* const LinePicture = bUnderlined && FindCell(Font, '_', Line) ? PictureOf(Font, Line) : NULL;
		if (LinePicture)
			Draw(X, Line, LinePicture, Min(Cell.USize, Line.USize));
		X += Cell.USize;
	}
	return X - StartX;

	unguard;
}

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

namespace
{

struct FStyle
{
	BYTE			Style;				// ERenderStyle
	EFrameBufferBlending	Blending;
	INT				AlphaRef;			// -1 for no alpha test.
};
const FStyle Styles[] =
{
	{ STY_Masked,		FB_Overwrite,	127	},
	{ STY_Translucent,	FB_Translucent,	-1	},
	{ STY_Modulated,	FB_Modulate,	-1	},
	{ STY_Alpha,		FB_AlphaBlend,	0	},
	{ STY_Additive,		FB_Brighten,	0	},
	{ STY_Subtractive,	FB_Darken,		-1	},
	{ STY_AlphaZ,		FB_Overwrite,	-1	},	// Only the depth.
};

// A picture is blended as the style says. Other materials know how they are blended.
UMaterial* WithStyle(UMaterial* Material, BYTE Style, UBOOL bZTest)
{
	const UBOOL bOnlyDepth = Style == STY_AlphaZ;
	if (!Material || !(bOnlyDepth || (Material->RenderHint & MRH_Texture)))
		return Material;
	for (INT i = 0; i < ARRAY_COUNT(Styles); ++i)
		if (Styles[i].Style == Style)
		{
			DECLARE_STATIC_UOBJECT(UFinalBlend, Blend, {});
			Blend->Material = Material;
			Blend->FrameBufferBlending = Styles[i].Blending;
			Blend->AlphaTest = Styles[i].AlphaRef >= 0;
			Blend->AlphaRef = Max(Styles[i].AlphaRef, 0);
			Blend->TwoSided = 0;
			Blend->ZTest = bZTest;
			Blend->ZWrite = bOnlyDepth;
			Blend->ColorWriteEnable = !bOnlyDepth;
			return Blend;
		}
	return Material;
}

} // namespace

void FCanvasUtil::Flush()
{
	guard(FCanvasUtil::Flush);

	if (!Batches.Num())
		return;
	FUNC_CLOCK(Flush, GStats.DWORDStats(GEngineStats.STATS_Canvas_Flush));

	RI->PushState();
	RI->SetDistanceFog(0, 0.f, 0.f, FColor(0, 0, 0));
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	RI->SetTransform(TT_WorldToCamera, FMatrix::Identity);
	RI->SetTransform(TT_CameraToScreen, CanvasToScreen);
	RI->EnableLighting(0, 1);
	for (INT i = 0; i < Batches.Num(); ++i)
	{
		Drawn = &Batches(i);
		RI->SetMaterial(WithStyle(Drawn->Material, Drawn->Style, bZTest));
		RI->SetIndexBuffer(NULL, 0);
		RI->SetCullMode(CM_None);
		const INT First = RI->SetDynamicStream(0, this);
		RI->DrawPrimitive(Drawn->Primitive, First, Drawn->NumPrimitives, 0, Drawn->Vertices.Num() - 1);
	}
	Drawn = NULL;
	RI->PopState();
	Batches.Empty(Batches.Num());

	unguard;
}

INT FCanvasUtil::GetRevision()
{
	return 1;
}

INT FCanvasUtil::GetSize()
{
	return Drawn->Vertices.Num() * sizeof(FCanvasVertex);
}

INT FCanvasUtil::GetStride()
{
	return sizeof(FCanvasVertex);
}

INT FCanvasUtil::GetComponents(FVertexComponent* OutComponents)
{
	const FVertexComponent Components[] = { { CT_Float3, FVF_Position }, { CT_Color, FVF_Diffuse }, { CT_Float2, FVF_TexCoord0 } };
	for (INT i = 0; i < ARRAY_COUNT(Components); ++i)
		OutComponents[i] = Components[i];
	return ARRAY_COUNT(Components);
}

void FCanvasUtil::GetStreamData(void* Dest)
{
	appMemcpy(Dest, &Drawn->Vertices(0), GetSize());
}

void FCanvasUtil::GetRawStreamData(void** Dest, INT FirstVertex)
{
	*Dest = (void*)&Drawn->Vertices(FirstVertex);
}
