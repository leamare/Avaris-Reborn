// Textures and light of the selected surfaces.
#include "MapTools.h"

namespace
{

class FSurfaceStep
{
public:
	FSurfaceStep(const TCHAR* Name)
	{
		GUnrealEd->Trans->Begin(Name);
		GUnrealEd->Level->Model->ModifySelectedSurfs(1);
	}
	~FSurfaceStep()
	{
		GUnrealEd->Trans->End();
		GUnrealEd->Level->Model->ClearRenderData(GUnrealEd->GRenDev);
		GUnrealEd->SetChanged(1);
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
};

template<class Function> void ForEachSelected(Function Change)
{
	UModel* const Model = GUnrealEd->Level->Model;
	for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
		if ((Model->Surfs(Index).PolyFlags & PF_Selected) && Model->Surfs(Index).Actor)
			Change(Model, Index, Model->Surfs(Index));
}

struct FTexturePlace
{
	FVector	Base = FVector(0, 0, 0), U = FVector(0, 0, 0), V = FVector(0, 0, 0);
};

// As seen along one axis of the level: 0 is X.
FTexturePlace LookAlong(INT Axis, const FVector& Normal)
{
	FTexturePlace Place;
	const FLOAT Side = Normal.Component(Axis) < 0.f ? 1.f : -1.f;
	Place.U = Axis == 1 ? FVector(-Side, 0, 0) : Axis == 2 ? FVector(Side, 0, 0) : FVector(0, Side, 0);
	Place.V = Axis == 2 ? FVector(0, -1, 0) : FVector(0, 0, -1);
	return Place;
}

INT FindAxis(const FVector& Normal, UBOOL bWalls)
{
	if (Abs(Normal.Y) >= 0.5f)
		return 1;
	return Abs(Normal.Z) >= 0.5f && !bWalls ? 2 : 0;
}

FTexturePlace Upright(const FVector& Normal)
{
	FTexturePlace Place;
	Normal.FindBestAxisVectors(Place.V, Place.U);
	Place.U *= -1.f;
	Place.V *= -1.f;
	return Place;
}

// The smallest rectangle around the polygon that lies along one of its edges. Its sides become those of the texture.
UBOOL FillFace(const FBspSurf& Surf, const FVector& Normal, FTexturePlace& Place)
{
	const FPoly& Poly = Surf.Actor->Brush->Polys->Element(Surf.iBrushPoly);
	const FMatrix ToWorld = Surf.Actor->LocalToWorld();
	FVector Corners[FPoly::MAX_VERTICES];
	for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
		Corners[Corner] = ToWorld.TransformFVector(Poly.Vertex[Corner]);
	const FTexturePlace Wanted = Upright(Normal);
	FLOAT Best = 0.f;
	for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
	{
		FVector Along = (Corners[(Corner + 1) % Poly.NumVertices] - Corners[Corner]).SafeNormal();
		if (Along.IsZero())
			continue;
		// Of the four ways to turn it the one that is nearest to upright.
		FVector Across = Along ^ Normal;
		if (Abs(Along | Wanted.U) < Abs(Across | Wanted.U))
			Exchange(Along, Across);
		if ((Along | Wanted.U) < 0.f)
			Along *= -1.f;
		if ((Across | Wanted.V) < 0.f)
			Across *= -1.f;
		const FLOAT Far = 2.f * WORLD_MAX;
		FLOAT Left = Far, Right = -Far, Top = Far, Bottom = -Far;
		for (INT Other = 0; Other < Poly.NumVertices; ++Other)
		{
			Left = Min(Left, Corners[Other] | Along);
			Right = Max(Right, Corners[Other] | Along);
			Top = Min(Top, Corners[Other] | Across);
			Bottom = Max(Bottom, Corners[Other] | Across);
		}
		const FLOAT Width = Right - Left, Height = Bottom - Top, Area = Width * Height;
		if (Area < SMALL_NUMBER || (Best > 0.f && Area > Best * 0.999f))
			continue;
		Best = Area;
		const FLOAT SizeU = Surf.Material ? Max(Surf.Material->MaterialUSize(), 1) : 256, SizeV = Surf.Material ? Max(Surf.Material->MaterialVSize(), 1) : 256;
		Place.Base = Along * Left + Across * Top + Normal * (Corners[0] | Normal);
		Place.U = Along * (SizeU / Width);
		Place.V = Across * (SizeV / Height);
	}
	return Best > 0.f;
}

void Align(UModel* Model, INT Index, FBspSurf& Surf, ESurfaceAlign Kind, FLOAT TilesU, FLOAT TilesV)
{
	const FVector Normal = Model->Vectors(Surf.vNormal);
	FTexturePlace Place;
	UBOOL bMovesBase = 1;
	switch (Kind)
	{
		case SURFACE_Default:
		{
			FPoly Poly;
			if (!GUnrealEd->polyFindMaster(Model, Index, Poly))
				return;
			Poly.Base = Poly.TextureU = Poly.TextureV = FVector(0, 0, 0);
			FModelCoords Coords, Uncoords;
			const FLOAT Orientation = Surf.Actor->BuildCoords(&Coords, &Uncoords);
			if (Poly.Finalize(1))
				return;
			Poly.Transform(Coords, FVector(0, 0, 0), FVector(0, 0, 0), Orientation);
			Place.U = Poly.TextureU;
			Place.V = Poly.TextureV;
			bMovesBase = 0;
			break;
		}
		case SURFACE_Planar: case SURFACE_Walls: case SURFACE_Floor:
			Place = LookAlong(Kind == SURFACE_Floor ? 2 : FindAxis(Normal, Kind == SURFACE_Walls), Normal);
			break;
		case SURFACE_Box:
			Place = Upright(Normal);
			break;
		case SURFACE_Face:
			if (!FillFace(Surf, Normal, Place))
				return;
			break;
	}
	Place.U *= TilesU;
	Place.V *= TilesV;
	if (bMovesBase)
		Surf.pBase = GUnrealEd->bspAddPoint(Model, &Place.Base, 1);
	Surf.vTextureU = GUnrealEd->bspAddVector(Model, &Place.U, 0);
	Surf.vTextureV = GUnrealEd->bspAddVector(Model, &Place.V, 0);
	GUnrealEd->polyUpdateMaster(Model, Index, 1);
}

}

FSurfaceSummary SumUpSurfaces()
{
	guard(SumUpSurfaces);
	FSurfaceSummary Result;
	Result.AllFlags = ~0u;
	UModel* const Model = GUnrealEd->Level->Model;
	TArray<BYTE> Selected;
	Selected.AddZeroed(Model->Surfs.Num());
	for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
	{
		const FBspSurf& Surf = Model->Surfs(Index);
		if (!(Surf.PolyFlags & PF_Selected))
			continue;
		Selected(Index) = 1;
		Result.AllFlags &= Surf.PolyFlags;
		Result.AnyFlags |= Surf.PolyFlags;
		if (!Result.Count++)
		{
			Result.Material = Surf.Material;
			Result.LightMapScale = Surf.LightMapScale;
		}
		Result.bManyMaterials |= Surf.Material != Result.Material;
		Result.bManyLightMaps |= Surf.LightMapScale != Result.LightMapScale;
	}
	if (!Result.Count)
		Result.AllFlags = 0;
	TArray<AActor*> Lights;
	for (INT Index = 0; Index < Model->LightMaps.Num(); ++Index)
	{
		const FLightMap& LightMap = Model->LightMaps(Index);
		if (!Selected.IsValidIndex(LightMap.iSurf) || !Selected(LightMap.iSurf))
			continue;
		++Result.LightMaps;
		Result.LightMapTexels += LightMap.SizeX * LightMap.SizeY;
		for (INT Light = 0; Light < LightMap.Bitmaps.Num(); ++Light)
			Lights.AddUniqueItem(LightMap.Bitmaps(Light).LightActor);
	}
	Result.Lights = Lights.Num();
	return Result;
	unguard;
}

void AlignSurfaces(ESurfaceAlign Kind, FLOAT TilesU, FLOAT TilesV)
{
	guard(AlignSurfaces);
	const FSurfaceStep Step(TEXT("Align Textures"));
	ForEachSelected([&](UModel* Model, INT Index, FBspSurf& Surf) { Align(Model, Index, Surf, Kind, TilesU, TilesV); });
	unguard;
}

void ResetSurfaces()
{
	guard(ResetSurfaces);
	const FSurfaceStep Step(TEXT("Reset Textures"));
	ForEachSelected([](UModel* Model, INT Index, FBspSurf& Surf)
	{
		const FPoly& Poly = Surf.Actor->Brush->Polys->Element(Surf.iBrushPoly);
		FVector Base = Surf.Actor->LocalToWorld().TransformFVector(Poly.Vertex[0]);
		Surf.pBase = GUnrealEd->bspAddPoint(Model, &Base, 1);
		Align(Model, Index, Surf, SURFACE_Default, 1.f, 1.f);
	});
	unguard;
}

void SetLightMapScale(FLOAT Scale)
{
	guard(SetLightMapScale);
	const FSurfaceStep Step(TEXT("Light Map Scale"));
	ForEachSelected([Scale](UModel* Model, INT Index, FBspSurf& Surf)
	{
		Surf.LightMapScale = Scale;
		Surf.Actor->Brush->Polys->Element(Surf.iBrushPoly).LightMapScale = Scale;
	});
	unguard;
}
