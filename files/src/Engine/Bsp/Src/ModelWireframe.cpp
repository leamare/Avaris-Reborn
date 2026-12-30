// Brushes in the editor: their edges, and the points by which they are moved.
#include "Engine.h"

namespace
{

FColor GetEdgeColor(const ABrush* Brush, UBOOL IsBuilder, const UEngine* Engine)
{
	if (IsBuilder)
		return Engine->C_BrushWire;
	if (!Brush->IsStaticBrush())
		return Brush->IsVolumeBrush() ? Engine->C_Volume : FColor(0, 0, 0);
	if (Brush->bColored)
		return Brush->BrushColor;

	switch (Brush->CsgOper)
	{
	case CSG_Subtract:	return Engine->C_SubtractWire;
	case CSG_Add:		break;
	default:			return Engine->C_GreyWire;
	}
	return Brush->PolyFlags & PF_Portal ? Engine->C_SemiSolidWire
		: Brush->PolyFlags & PF_NotSolid ? Engine->C_NonSolidWire
		: Brush->PolyFlags & PF_Semisolid ? Engine->C_ScaleBoxHi
		: Engine->C_AddWire;
}

void DrawEdges(const UModel* Model, FColor Color, FRenderInterface* RI)
{
	FLineBatcher Lines(RI, 0);
	for (INT Index = 0; Index < Model->Polys->Element.Num(); ++Index)
	{
		const FPoly& Poly = Model->Polys->Element(Index);
		for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
			Lines.DrawLine(Poly.Vertex[Corner], Poly.Vertex[(Corner + 1) % Poly.NumVertices], Color);
	}
	Lines.Flush();
}

// The points of a brush that can be picked with the mouse.
class FHandlePainter
{
public:
	FHandlePainter(ABrush* InBrush, FLevelSceneNode* InSceneNode, FRenderInterface* RI)
	:	Brush(InBrush), SceneNode(InSceneNode), Viewport(InSceneNode->Viewport), Canvas(&InSceneNode->Viewport->RenderTarget, RI)
	{
		DECLARE_STATIC_UOBJECT(UFinalBlend, Overlay, {});
		Overlay->Material = Cast<UTexture>(UObject::StaticFindObject(UTexture::StaticClass(), ANY_PACKAGE, TEXT("Engine.LargeVertex")));
		check(Overlay->Material);
		Overlay->TwoSided = 0;
		Overlay->ZTest = 0;
		Picture = Overlay;
	}
	~FHandlePainter()	{ Canvas.Flush(); }

	void Draw(const FVector& World, UBOOL Large, FColor LargeColor, FColor SmallColor)
	{
		const FVector Place = Canvas.ScreenToCanvas.TransformFVector(SceneNode->Project(World));
		PUSH_HIT(Viewport, HBrushVertex(Brush, World));
		if (Large)
		{
			const INT SizeU = Picture->MaterialUSize(), SizeV = Picture->MaterialVSize();
			const FLOAT Left = Place.X - SizeU / 2, Top = Place.Y - SizeV / 2;
			Canvas.DrawTile(Left, Top, Left + 2 * (SizeU / 2), Top + 2 * (SizeV / 2), 0, 0, SizeU, SizeV, Place.Z, Picture, LargeColor);
		}
		else
			Canvas.DrawPoint(Place.X - 1, Place.Y - 1, Place.X + 1, Place.Y + 1, Place.Z, SmallColor);

		// What is under the mouse belongs to the last thing that was announced, so it has to be drawn before the next one.
		if (Viewport->HitTesting)
			Canvas.Flush();
		POP_HIT(Viewport);
	}

private:
	ABrush*				Brush;
	FLevelSceneNode*	SceneNode;
	UViewport*			Viewport;
	FCanvasUtil			Canvas;
	UMaterial*			Picture;
};

}

void UModel::Render(FDynamicActor* Owner, FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	guard(UModel::Render);

	ABrush* Brush = Cast<ABrush>(Owner->Actor);
	UViewport* Viewport = SceneNode->Viewport;
	const DWORD ShowFlags = Viewport->Actor->ShowFlags;
	const UBOOL IsBuilder = GIsEditor && Brush == Viewport->Actor->GetLevel()->Brush();
	if (IsBuilder ? !(ShowFlags & SHOW_Brush) : Brush->IsStaticBrush() && !Viewport->IsWire() && !Brush->bSelected)
		return;

	FColor EdgeColor = GetEdgeColor(Brush, IsBuilder, Viewport->GetOuterUClient()->Engine);
	if (!Brush->bSelected || !(ShowFlags & SHOW_SelectionHighlight))
		EdgeColor = FColor(EdgeColor.Plane() * 0.5f);
	const FColor CornerColor = FColor(EdgeColor.Plane() * 1.2f);

	const FMatrix ToWorld = Brush->LocalToWorld();
	DECLARE_STATIC_UOBJECT(UShader, Plain, {});
	RI->SetTransform(TT_LocalToWorld, ToWorld);
	RI->EnableLighting(0, 1);
	RI->SetMaterial(Plain);

	PUSH_HIT(Viewport, HActor(Brush));
	DrawEdges(Brush->Brush, EdgeColor, RI);
	POP_HIT(Viewport);

	if (!IsBuilder && !Brush->bSelected)
		return;

	FHandlePainter Handles(Brush, SceneNode, RI);
	const TArray<FPoly>& Polygons = Brush->Brush->Polys->Element;
	for (const FPoly& Poly : Polygons)
		for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
			Handles.Draw(ToWorld.TransformFVector(Poly.Vertex[Corner]), Viewport->bShowLargeVertices && Brush->bSelected, CornerColor, CornerColor);
	Handles.Draw(ToWorld.TransformFVector(Brush->PrePivot), Viewport->bShowLargeVertices, CornerColor, EdgeColor);

	unguard;
}
