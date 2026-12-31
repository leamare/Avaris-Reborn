// Draws a terrain, and in the editor what its tools show.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "UnRenderPrivate.h"

enum { MAX_TERRAIN_LIGHTS = 8 };
enum { TERRAIN_EDIT_MODE = 28 };		// EM_TerrainEdit of the editor

struct FTerrainView
{
	FLevelSceneNode*				SceneNode;
	FRenderInterface*				RI;
	FVisibilityInterface*			VI;
	FDynamicLight**					Lights;
	INT								NumLights;
	TArray<FProjectorRenderInfo*>	Projectors;		// the moving ones

	UBOOL Shows(const UTerrainSector* Sector) const			{ return !VI || VI->Visible(Sector->BoundingBox); }
	UBOOL ShowsProjectors() const							{ return !SceneNode->Viewport->IsWire() && (SceneNode->Viewport->Actor->ShowFlags & SHOW_Projectors); }
};

namespace
{

// The triangles of some passes together.
class FTerrainIndexBuffer : public FIndexBuffer
{
public:
	void Add(const FTerrainTriangles& Triangles)
	{
		if (!Triangles.Num())
			return;
		Parts.AddItem(&Triangles);
		NumTriangles += Triangles.Num();
		MinIndex = Min(MinIndex, Triangles.MinIndex);
		MaxIndex = Max(MaxIndex, Triangles.MaxIndex);
	}

	void Draw(FRenderInterface* RI)
	{
		if (!NumTriangles)
			return;
		const INT BaseIndex = RI->SetDynamicIndexBuffer(this, 0);
		RI->DrawPrimitive(PT_TriangleList, BaseIndex, NumTriangles, MinIndex, MaxIndex);
	}

	virtual INT GetRevision()		{ return 1; }
	virtual INT GetIndexSize()		{ return sizeof(_WORD); }
	virtual INT GetSize()			{ return NumTriangles * 3 * sizeof(_WORD); }
	virtual void GetContents(void* Data)
	{
		_WORD* Next = (_WORD*)Data;
		for (INT Index = 0; Index < Parts.Num(); ++Index)
		{
			const TArray<_WORD>& Indices = Parts(Index)->Indices;
			appMemcpy(Next, &Indices(0), Indices.Num() * sizeof(_WORD));
			Next += Indices.Num();
		}
	}

	INT NumTriangles = 0;

private:
	TArray<const FTerrainTriangles*>	Parts;
	INT									MinIndex = MAXINT, MaxIndex = 0;
};

// A pass of a sector.
struct FTerrainBatch
{
	INT								Order;			// 0 for the ground. Only blended passes have to keep their order above.
	INT								NumLayers;
	INT								Combination;
	FLOAT							Distance;
	const FTerrainTriangles*		Triangles;
	FDynamicLight*					Lights[MAX_TERRAIN_LIGHTS];

	UBOOL CanJoin(const FTerrainBatch& Other) const
	{
		return Order == Other.Order && Combination == Other.Combination && !appMemcmp(Lights, Other.Lights, sizeof(Lights));
	}
};

// As few changes of the material as possible, then from front to back.
INT Compare(const FTerrainBatch& A, const FTerrainBatch& B)
{
	if (A.Order != B.Order)
		return A.Order - B.Order;
	if (A.NumLayers != B.NumLayers)
		return B.NumLayers - A.NumLayers;
	if (A.Combination != B.Combination)
		return A.Combination - B.Combination;
	return (A.Distance > B.Distance) - (A.Distance < B.Distance);
}

void SetStream(FRenderInterface* RI, UTerrainSectorBlock* Block)
{
	FVertexStream* Streams[1] = {&Block->VertexStream};
	RI->SetVertexStreams(VS_FixedFunction, Streams, 1);
}

UMaterial* GetWireMaterial(FColor Color)
{
	DECLARE_STATIC_UOBJECT(UConstantColor, WireColor, {});
	DECLARE_STATIC_UOBJECT(UShader, WireShader, { WireShader->Diffuse = WireColor; WireShader->Wireframe = 1; });
	WireColor->Color = Color;
	return WireShader;
}

UMaterial* GetPassMaterial(const ATerrainInfo* Terrain, const FTerrainRenderCombination& Combination, UBOOL bFirst)
{
	DECLARE_STATIC_UOBJECT(UTerrainMaterial, Material, {});
	Material->FirstPass = bFirst;
	Material->RenderMethod = Combination.RenderMethod;
	Material->Layers.Empty(Combination.Layers.Num());
	Material->Layers.AddZeroed(Combination.Layers.Num());
	for (INT Index = 0; Index < Combination.Layers.Num(); ++Index)
	{
		const FTerrainLayer& Source = Terrain->Layers[Combination.Layers(Index)];
		Material->Layers(Index).Texture = Source.Texture;
		Material->Layers(Index).TextureMatrix = Source.TextureMatrix;
		if (Combination.RenderMethod == RM_AlphaMap)
			Material->Layers(Index).AlphaWeight = Source.AlphaMap;
		else if (Combination.RenderMethod == RM_WeightMap)
			Material->Layers(Index).AlphaWeight = Source.LayerWeightMap;
		else
			Material->Layers(Index).AlphaWeight = Index ? NULL : Combination.CombinedWeightMaps;	// one for all
	}
	return Material;
}

void FindLights(const FTerrainView& View, const UTerrainSector* Sector, FDynamicLight** Lights)
{
	INT Num = 0;
	for (INT Index = 0; Index < View.NumLights && Num < MAX_TERRAIN_LIGHTS; ++Index)
	{
		FDynamicLight* Light = View.Lights[Index];
		if ((Light->Dynamic || Light->Changed) && FPointBoxIntersection(Light->Position, Sector->BoundingBox.ExpandBy(Light->Radius)))
			Lights[Num++] = Light;
	}
	while (Num < MAX_TERRAIN_LIGHTS)
		Lights[Num++] = NULL;
}

// Leaves the drawing to the batch for this material. All of them are drawn after the level.
void AddToProjectorBatch(FStaticProjectorInfo* Surface)
{
	FProjectorRenderInfo* Projection = Surface->RenderInfo;
	TList<FProjectorRenderBatch*>* Entry = GProjectorBatchList;
	while (Entry && !Entry->Element->MatchProjectorInfo(Projection, Surface->BaseMaterial, Surface->TwoSided))
		Entry = Entry->Next;
	if (!Entry)
	{
		FProjectorRenderBatch* Batch = new(GSceneMem) FProjectorRenderBatchDef(Surface->BaseMaterial, Projection->Material,
			(EProjectorBlending)Projection->MaterialBlendingOp, (EProjectorBlending)Projection->FrameBufferBlendingOp, Surface->TwoSided);
		Entry = GProjectorBatchList = new(GSceneMem) TList<FProjectorRenderBatch*>(Batch, GProjectorBatchList);
	}
	Entry->Element->AddPrimitive(new(GSceneMem) FStaticProjectorPrimitive(Surface));
}

}

UBOOL ATerrainInfo::IsHiddenFromView() const
{
	return GIsEditor && const_cast<ATerrainInfo*>(this)->IsHiddenEd();
}

void ATerrainInfo::Render(FLevelSceneNode* SceneNode, FRenderInterface* RI, FVisibilityInterface* VI, FDynamicLight** DynamicLights,
	INT NumDynamicLights, FProjectorRenderInfo** DynamicProjectors, INT NumDynamicProjectors)
{
	guard(ATerrainInfo::Render);
	if (!TerrainMap || IsHiddenFromView())
		return;
	CheckComputeDataOnLoad();

	UViewport* Viewport = SceneNode->Viewport;
	FTerrainView View = {SceneNode, RI, VI, DynamicLights, NumDynamicLights};
	RI->PushState();
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	PUSH_HIT(Viewport, HTerrain(this));
	if (Viewport->Actor->RendMap == REN_Wire)
		RenderPlain(View, GetWireMaterial(GetLevel()->Engine->C_TerrainWire));
	else if (CollapsedLayers && Viewport->RenDev->LowQualityTerrain)
		RenderPlain(View, CollapsedLayers);
	else
	{
		// The last ones are drawn first.
		for (INT Index = NumDynamicProjectors - 1; Index >= 0; --Index)
			if (DynamicProjectors[Index]->Render(Level->TimeSeconds) && DynamicProjectors[Index]->Projector->bProjectTerrain)
				View.Projectors.AddItem(DynamicProjectors[Index]);
		for (INT Index = 0; Index < SectorBlocks.Num(); ++Index)
			RenderBlock(SectorBlocks(Index), View);
	}
	POP_HIT(Viewport);
	RI->PopState();

	if (GIsEditor && GTerrainTools.EditorMode == TERRAIN_EDIT_MODE)
		RenderTools(SceneNode, RI);
	unguard;
}

// All triangles with one material and without light.
void ATerrainInfo::RenderPlain(const FTerrainView& View, UMaterial* Material)
{
	View.RI->EnableLighting(0, 0);
	View.RI->SetMaterial(Material);
	for (INT Index = 0; Index < Sectors.Num(); ++Index)
	{
		if (!View.Shows(Sectors(Index)))
			continue;
		FTerrainTriangles Triangles;
		Sectors(Index)->GetAllTriangles(Triangles);
		FTerrainIndexBuffer Buffer;
		Buffer.Add(Triangles);
		SetStream(View.RI, Sectors(Index)->Block);
		Buffer.Draw(View.RI);
	}
}

void ATerrainInfo::RenderBlock(UTerrainSectorBlock* Block, const FTerrainView& View)
{
	guard(ATerrainInfo::RenderBlock);
	TArray<UTerrainSector*> Visible;
	for (INT Index = 0; Index < Block->Sectors.Num(); ++Index)
	{
		UTerrainSector* Sector = Block->Sectors(Index);
		if (!View.Shows(Sector))
			continue;
		if (GIsEditor)
			Sector->StaticLight(0);
		Visible.AddItem(Sector);
	}
	if (!Visible.Num())
		return;
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Terrain_Sectors), Visible.Num());

	RenderPasses(Visible, Block, View);
	if (View.ShowsProjectors())
	{
		FUNC_CLOCK(Projectors, GStats.DWORDStats(GEngineStats.STATS_Terrain_ProjectorRenderCycles));
		for (INT Index = 0; Index < Visible.Num(); ++Index)
			RenderProjectors(Visible(Index), View);
	}
	if (GIsEditor && ShowGrid)
		RenderLayerGrid(Visible, Block, View);
	unguard;
}

void ATerrainInfo::RenderPasses(const TArray<UTerrainSector*>& Visible, UTerrainSectorBlock* Block, const FTerrainView& View)
{
	guard(ATerrainInfo::RenderPasses);
	TArray<FTerrainBatch> Batches;
	for (INT Index = 0; Index < Visible.Num(); ++Index)
	{
		const UTerrainSector* Sector = Visible(Index);
		FTerrainBatch Batch;
		Batch.Distance = FDist(View.SceneNode->ViewOrigin, Sector->Location);
		FindLights(View, Sector, Batch.Lights);
		for (INT Pass = 0; Pass < Sector->RenderPasses.Num(); ++Pass)
		{
			Batch.Triangles = &Sector->RenderPasses(Pass).Triangles;
			Batch.Combination = Sector->RenderPasses(Pass).Combination;
			Batch.NumLayers = RenderCombinations(Batch.Combination).Layers.Num();
			Batch.Order = RenderCombinations(Batch.Combination).RenderMethod == RM_AlphaMap ? Pass : Min(Pass, 1);
			Batches.AddItem(Batch);
		}
	}
	if (!Batches.Num())
		return;
	Sort(&Batches(0), Batches.Num());

	FRenderInterface* RI = View.RI;
	const INT Mode = View.SceneNode->Viewport->Actor->RendMap;
	const UBOOL bJoin = GetLevel()->Engine->GRenDev->GetRenderCaps()->HardwareTL;		// Software would transform what lies between.
	SetStream(RI, Block);
	for (INT First = 0, Next; First < Batches.Num(); First = Next)
	{
		const FTerrainBatch& Batch = Batches(First);
		FTerrainIndexBuffer Buffer;
		for (Next = First; Next == First || (bJoin && Next < Batches.Num() && Batch.CanJoin(Batches(Next))); ++Next)
			Buffer.Add(*Batches(Next).Triangles);

		if (Mode == REN_PlainTex)
			RI->EnableLighting(0, 0);
		else
			RI->EnableLighting(1, 1, 1, NULL, Mode == REN_LightingOnly, FSphere(FVector(0, 0, 0), -1.f));
		RI->SetMaterial(GetPassMaterial(this, RenderCombinations(Batch.Combination), Batch.Order == 0));
		for (INT Light = 0; Light < MAX_TERRAIN_LIGHTS; ++Light)
			RI->SetLight(Light, Batch.Lights[Light]);
		Buffer.Draw(RI);
		STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Terrain_Triangles), Buffer.NumTriangles);
		STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Terrain_DrawPrimitives));
	}
	unguard;
}

void ATerrainInfo::RenderProjectors(UTerrainSector* Sector, const FTerrainView& View)
{
	guard(ATerrainInfo::RenderProjectors);
	RemoveExpiredProjections(Sector->Projectors, Level->TimeSeconds);
	for (INT Index = 0; Index < Sector->Projectors.Num(); ++Index)
		AddToProjectorBatch(Sector->Projectors(Index));

	FRenderInterface* RI = View.RI;
	UBOOL bStarted = 0;
	for (INT Index = 0; Index < View.Projectors.Num(); ++Index)
	{
		FProjectorRenderInfo* Projection = View.Projectors(Index);
		if (!Sector->BoundingBox.Intersect(Projection->Projector->Box))
			continue;
		const FBox Covered = Projection->Projector->Box.TransformBy(ToHeightmap);
		FTerrainTriangles Triangles;
		Sector->GetProjectorTriangles(Triangles, Projection->FrustumPlanes,
			Clamp(appFloor(Covered.Min.X) - Sector->OffsetX, 0, Sector->QuadsX - 1), Clamp(appFloor(Covered.Min.Y) - Sector->OffsetY, 0, Sector->QuadsY - 1),
			Clamp(appFloor(Covered.Max.X) - Sector->OffsetX, 0, Sector->QuadsX - 1), Clamp(appFloor(Covered.Max.Y) - Sector->OffsetY, 0, Sector->QuadsY - 1));
		if (!Triangles.Num())
			continue;

		if (!bStarted)
		{
			RI->PushState();
			RI->EnableLighting(0, 0);
			SetStream(RI, Sector->Block);
			bStarted = 1;
		}
		FTerrainIndexBuffer Buffer;
		Buffer.Add(Triangles);
		RI->SetMaterial(Projection->GetMaterial(View.SceneNode, NULL));
		Buffer.Draw(RI);
		STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Projector_Projectors));
		STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Projector_Triangles), Buffer.NumTriangles);
	}
	if (bStarted)
		RI->PopState();
	unguard;
}

// The triangles of the layers that are marked in the editor.
void ATerrainInfo::RenderLayerGrid(const TArray<UTerrainSector*>& Visible, UTerrainSectorBlock* Block, const FTerrainView& View)
{
	View.RI->EnableLighting(0, 0);
	View.RI->SetMaterial(GetWireMaterial(GetLevel()->Engine->C_TerrainWire));
	SetStream(View.RI, Block);
	for (INT Index = 0; Index < Visible.Num(); ++Index)
	{
		for (INT Pass = 0; Pass < Visible(Index)->RenderPasses.Num(); ++Pass)
		{
			const FTerrainSectorRenderPass& Source = Visible(Index)->RenderPasses(Pass);
			const TArray<INT>& Shown = RenderCombinations(Source.Combination).Layers;
			UBOOL bMarked = 0;
			for (INT Layer = 0; Layer < Shown.Num(); ++Layer)
				bMarked |= (ShowGrid >> Shown(Layer)) & 1;
			if (bMarked)
			{
				FTerrainIndexBuffer Buffer;
				Buffer.Add(Source.Triangles);
				Buffer.Draw(View.RI);
			}
		}
	}
}

/*-----------------------------------------------------------------------------
	The tools of the editor.
-----------------------------------------------------------------------------*/

namespace
{

const FVector PinHeight(0, 0, 32);

// A needle with a round head.
void DrawPin(FSceneNode* SceneNode, FRenderInterface* RI, const FVector& Head, FColor Color)
{
	FLineBatcher(RI).DrawLine(Head, Head - PinHeight, Color);
	UTexture* Circle = GTerrainTools.WhiteCircle;
	if (!Circle)
		return;
	FCanvasUtil Canvas(&SceneNode->Viewport->RenderTarget, RI);
	const FVector Place = Canvas.ScreenToCanvas.TransformFVector(SceneNode->Project(Head));
	const INT HalfX = Circle->USize / 2, HalfY = Circle->VSize / 2;
	Canvas.DrawTile(Place.X - HalfX, Place.Y - HalfY, Place.X + HalfX, Place.Y + HalfY, 0, 0, Circle->UClamp, Circle->VClamp, Place.Z, Circle, Color);
}

// A circle that lies on the ground.
void DrawCircle(FRenderInterface* RI, ATerrainInfo* Terrain, const FVector& Center, INT Radius, FColor Color)
{
	enum { MAX_SIDES = 32 };
	const INT NumSides = Clamp<INT>(Radius / 24, 8, MAX_SIDES);
	const FVector Down(0, 0, Terrain->Inverted ? WORLD_MAX : -WORLD_MAX);
	FVector Points[MAX_SIDES];
	for (INT Side = 0; Side < NumSides; ++Side)
	{
		FVector Point = Center + FRotator(0, 65536 / NumSides * Side, 0).Vector() * Radius;
		Point.Z = HALF_WORLD_MAX / 2;
		FCheckResult Hit;
		if (!Terrain->LineCheck(Hit, Point + Down, Point - Down, FVector(0, 0, 0), 0, 1))
			Points[Side] = Hit.Location;
		else
			Points[Side] = Side ? Points[Side - 1] : Center;
	}
	FLineBatcher Lines(RI, 0);
	for (INT Side = 0; Side < NumSides; ++Side)
		Lines.DrawLine(Points[Side], Points[(Side + 1) % NumSides], Color);
}

// The circle and those opposite on the mirror axes.
void DrawCircles(FRenderInterface* RI, ATerrainInfo* Terrain, const FVector& Center, INT Radius, FColor Color)
{
	const FVector Place = Terrain->WorldToHeightmap(Center);
	const FVector Mirrored = Terrain->HeightmapToWorld(FVector(Terrain->HeightmapX - Place.X, Terrain->HeightmapY - Place.Y, Place.Z));
	const INT Mirror = GTerrainTools.GetMirrorAxis();
	for (INT Side = 0; Side < 4; ++Side)
		if ((Side & Mirror) == Side)
			DrawCircle(RI, Terrain, FVector(Side & MIRRORAXIS_X ? Mirrored.X : Center.X, Side & MIRRORAXIS_Y ? Mirrored.Y : Center.Y, Center.Z), Radius, Color);
}

// The edge of a rectangle, from vertex to vertex.
void DrawRectangle(FRenderInterface* RI, const ATerrainInfo* Terrain, const FBox& Box, FColor Color)
{
	const FVector From = Terrain->WorldToHeightmap(Box.Min), To = Terrain->WorldToHeightmap(Box.Max);
	const INT MinX = Clamp(appRound(From.X), 0, Terrain->HeightmapX - 1), MaxX = Clamp(appRound(To.X), 0, Terrain->HeightmapX - 1);
	const INT MinY = Clamp(appRound(From.Y), 0, Terrain->HeightmapY - 1), MaxY = Clamp(appRound(To.Y), 0, Terrain->HeightmapY - 1);
	FLineBatcher Lines(RI, 0);
	for (INT X = MinX; X < MaxX; ++X)
	{
		Lines.DrawLine(Terrain->GetVertexPos(X, MinY), Terrain->GetVertexPos(X + 1, MinY), Color);
		Lines.DrawLine(Terrain->GetVertexPos(X, MaxY), Terrain->GetVertexPos(X + 1, MaxY), Color);
	}
	for (INT Y = MinY; Y < MaxY; ++Y)
	{
		Lines.DrawLine(Terrain->GetVertexPos(MinX, Y), Terrain->GetVertexPos(MinX, Y + 1), Color);
		Lines.DrawLine(Terrain->GetVertexPos(MaxX, Y), Terrain->GetVertexPos(MaxX, Y + 1), Color);
	}
}

}

void ATerrainInfo::RenderTools(FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	guard(ATerrainInfo::RenderTools);
	const FTerrainBrush* Brush = GTerrainTools.CurrentBrush;
	const UBOOL bCurrent = GTerrainTools.GetCurrentTerrainInfo() == this;
	const FVector Pointed = GTerrainTools.PointingAt + PinHeight;
	const UBOOL bShowPointed = bCurrent && Brush->bShowPointedVertex;
	if (bShowPointed)
		DrawPin(SceneNode, RI, Pointed, FColor(255, 0, 0));

	// Brighter with the weight, and red the one under the mouse.
	for (INT Index = 0; Brush->bShowVertices && Index < SelectedVertices.Num(); ++Index)
	{
		const FSelectedTerrainVertex& Vertex = SelectedVertices(Index);
		const FVector Head = GetVertexPos(Vertex.X, Vertex.Y) + PinHeight;
		const BYTE Grey = Vertex.Weight * 255, Half = Vertex.Weight * 128;
		const UBOOL bPointed = bShowPointed && Head.X == Pointed.X && Head.Y == Pointed.Y;
		DrawPin(SceneNode, RI, Head, bPointed ? FColor(255, Half, Half) : FColor(Grey, Grey, Grey));
	}

	if (bCurrent && Brush->bShowCircles)
	{
		const FVector& Center = SceneNode->Viewport->TerrainPointAtLocation;
		if (Brush->bUseInnerRadius)
			DrawCircles(RI, this, Center, GTerrainTools.GetInnerRadius(), FColor(255, 255, 0));
		DrawCircles(RI, this, Center, GTerrainTools.GetOuterRadius(), FColor(160, 160, 0));
	}
	if (bCurrent && Brush->bShowRectangle)
		DrawRectangle(RI, this, GTerrainTools.CurrentBrush->GetRect(), FColor(160, 160, 0));
	unguard;
}
