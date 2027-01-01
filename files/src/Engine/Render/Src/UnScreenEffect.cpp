// Passes over the whole view: how they are drawn, and the one that fits the brightness of the scene to the screen.
#include "Engine.h"

struct FScreenVertex
{
	FVector Position;
	FColor Color;
	FLOAT U, V;
};

// Two triangles over the view for each layer.
class FScreenQuad : public FVertexStream
{
public:
	const FScreenLayer* const Layers;
	const INT NumLayers;

	FScreenQuad(const FScreenLayer* InLayers, INT InNumLayers) : Layers(InLayers), NumLayers(InNumLayers) {}
	INT GetRevision() { return 1; }
	INT GetSize() { return NumLayers * 6 * sizeof(FScreenVertex); }
	INT GetStride() { return sizeof(FScreenVertex); }
	INT GetComponents(FVertexComponent* Components)
	{
		Components[0].Type = CT_Float3;
		Components[0].Function = FVF_Position;
		Components[1].Type = CT_Color;
		Components[1].Function = FVF_Diffuse;
		Components[2].Type = CT_Float2;
		Components[2].Function = FVF_TexCoord0;
		return 3;
	}
	void GetStreamData(void* Data)
	{
		FScreenVertex* Vertices = (FScreenVertex*)Data;
		static const INT Corners[6] = { 0, 1, 2, 2, 1, 3 };
		for (INT Index = 0; Index < NumLayers * 6; ++Index)
		{
			const FScreenLayer& Layer = Layers[Index / 6];
			const INT Corner = Corners[Index % 6];
			const FLOAT U = Corner & 1, V = Corner >> 1;
			Vertices[Index].Position = FVector(U * 2.f - 1.f, 1.f - V * 2.f, Layer.Depth);
			Vertices[Index].Color = FColor(255, 255, 255, (BYTE)appRound(Clamp(Layer.Amount, 0.f, 1.f) * 255.f));
			Vertices[Index].U = U;
			Vertices[Index].V = V;
		}
	}
	void GetRawStreamData(void** Data, INT FirstVertex) { *Data = NULL; }
};

UBOOL DrawScreenEffect(FRenderInterface* RI, const FScreenEffect& Effect, UBOOL bSpareMarked, const FScreenLayer* Layers, INT NumLayers)
{
	static const FScreenLayer Whole = { 0.f, 1.f };
	RI->PushState();
	const UBOOL bDraw = RI->SetScreenEffect(Effect);
	if (bDraw)
	{
		FScreenQuad Quad(Layers ? Layers : &Whole, Layers ? NumLayers : 1);
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		RI->SetTransform(TT_WorldToCamera, FMatrix::Identity);
		RI->SetTransform(TT_CameraToScreen, FMatrix::Identity);
		RI->SetCullMode(CM_None);
		RI->EnableLighting(0, 0);
		if (bSpareMarked)
			RI->SetStencilOp(CF_NotEqual, SPARED_BY_EFFECTS, 0xff, SO_Keep, SO_Keep, SO_Keep, 0xff);
		const INT First = RI->SetDynamicStream(VS_FixedFunction, &Quad);
		RI->SetIndexBuffer(NULL, 0);
		RI->DrawPrimitive(PT_TriangleList, First, Quad.NumLayers * 2);
		if (bSpareMarked)
			RI->ResetStencilOp();
	}
	RI->PopState();
	return bDraw;
}

// =====================================================================================================================
//  Levels
// =====================================================================================================================

FSceneLevels GSceneLevels;

// Where the darkest and the brightest tenth of the last picture end, moved apart as far as the contrast of the level
// asks for.
void FSceneLevels::Measure(const TArray<BYTE>& Samples, const ALevelInfo* Level)
{
	INT Histogram[256] = {};
	const INT Count = Samples.Num() / 4;
	FLOAT Sum = 0.f;
	for (INT Index = 0; Index < Count; ++Index)
	{
		const BYTE* Color = &Samples(Index * 4);
		const INT Brightness = (Color[0] * 77 + Color[1] * 151 + Color[2] * 28) >> 8;
		++Histogram[Brightness];
		Sum += Brightness / 255.f;
	}
	const INT Tenth = Count / 10;
	INT Low = 0, High = 255;
	for (INT Below = Histogram[0]; Below <= Tenth && Low < 255; Below += Histogram[++Low]);
	for (INT Above = Histogram[255]; Above <= Tenth && High > Low; Above += Histogram[--High]);

	const FLOAT Middle = (Low + High) / 510.f, Reach = 1.f - Level->LevelContrast;
	WantedBlack = Min(Low / 255.f, Max(0.f, Middle - Reach));
	WantedWhite = Max(High / 255.f, Min(1.f, Middle + Reach));
	WantedAverage = Clamp(Sum / Count, WantedBlack, WantedWhite);
}

void FSceneLevels::Draw(UViewport* Viewport, FRenderInterface* RI)
{
	bShown = 0;
	if (!Viewport->GetOuterUClient()->DynamicGamma)
		return;
	const ALevelInfo* Level = Viewport->Actor->Level;
	const TArray<BYTE>& Samples = RI->GetSceneSamples();
	const DOUBLE Now = appSeconds();
	if (Samples.Num())
		Measure(Samples, Level);

	// The eye gets used to it. A long time without a picture was another place.
	const FLOAT Passed = Now - LastTime;
	const FLOAT Part = Passed > 1.f ? 1.f : 1.f - appPow(0.2f, Passed);
	LastTime = Now;
	Black += (WantedBlack - Black) * Part;
	White += (WantedWhite - White) * Part;
	Average += (WantedAverage - Average) * Part;

	FScreenEffect Effect(SE_Levels);
	const FLOAT Range = Max(White - Black, 0.05f);
	Effect.X = Black;
	Effect.Y = 1.f / Range;
	Effect.Z = 1.f / Max(Level->LevelGamma, 0.1f) + 0.3f * (Average - Black) / Range;
	bShown = DrawScreenEffect(RI, Effect);
}
