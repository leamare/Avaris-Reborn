// Draws the walls of a level, the moving lights on them, and what projectors throw onto them.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "ProjectorBatches.h"
#include "BspDrawing.h"

namespace
{

// A round spot, bright in the middle.
class FSpotTexture : public FTexture
{
public:
	explicit FSpotTexture(FLOAT InBrightness) : Brightness(InBrightness) {}

	INT GetRevision() override										{ return 1; }
	INT GetWidth() override											{ return Size; }
	INT GetHeight() override										{ return Size; }
	INT GetNumMips() override										{ return 1; }
	INT GetFirstMip() override										{ return 0; }
	ETextureFormat GetFormat() override								{ return TEXF_RGBA8; }
	ETexClampMode GetUClamp() override								{ return TC_Clamp; }
	ETexClampMode GetVClamp() override								{ return TC_Clamp; }
	UTexture* GetUTexture() override								{ return NULL; }
	void* GetRawTextureData(INT) override							{ return NULL; }
	void UnloadRawTextureData(INT) override							{}
	void GetTextureData(INT, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL) override
	{
		check(DestFormat == TEXF_RGBA8);
		// The border stays black, because the last texels go on for ever.
		const FLOAT Middle = (Size - 1) / 2.f, Radius = Middle - 1.f;
		for (INT Y = 0; Y < Size; ++Y)
		{
			FColor* const Row = (FColor*)((BYTE*)Dest + Y * DestStride);
			for (INT X = 0; X < Size; ++X)
			{
				const FLOAT Left = Max(0.f, 1.f - appSqrt(Square(X - Middle) + Square(Y - Middle)) / Radius);
				Row[X] = FColor(FPlane(Brightness * Left, Brightness * Left, Brightness * Left, Left));
			}
		}
	}

private:
	enum { Size = 64 };
	const FLOAT	Brightness;
};

struct FLightVertex
{
	FVector	Position;
	FColor	Color;
	FLOAT	U, V;				// of the wall
	FLOAT	SpotU, SpotV;
};

class FLightStream : public FVertexStream
{
public:
	TArray<FLightVertex>	Vertices;

	INT GetRevision() override										{ return 1; }
	INT GetStride() override										{ return sizeof(FLightVertex); }
	INT GetSize() override											{ return Vertices.Num() * sizeof(FLightVertex); }
	INT GetComponents(FVertexComponent* Components) override
	{
		Components[0] = FVertexComponent(CT_Float3, FVF_Position);
		Components[1] = FVertexComponent(CT_Color, FVF_Diffuse);
		Components[2] = FVertexComponent(CT_Float2, FVF_TexCoord0);
		Components[3] = FVertexComponent(CT_Float2, FVF_TexCoord1);
		return 4;
	}
	void GetStreamData(void* Dest) override							{ appMemcpy(Dest, Vertices.GetData(), GetSize()); }
	void GetRawStreamData(void** Dest, INT First) override			{ *Dest = &Vertices(First); }
};

UMaterial* PlainMaterial(UFinalBlend* Blend, UProxyBitmapMaterial* Picture, FBaseTexture* Texture)
{
	Picture->SetTextureInterface(Texture);
	Blend->Material = Picture;
	return Blend;
}

// The material of a wall, added to what is there already.
void SetUpLightMaterial(UFinalBlend* Blend, UMaterial* Wall)
{
	UMaterial* Diffuse = Wall ? Wall : UMaterial::StaticClass()->GetDefaultObject<UMaterial>()->DefaultMaterial;
	UMaterial* Opacity = NULL;
	UBOOL bSmooth = 0;			// Glass gets less than a solid wall, by its opacity.
	Blend->AlphaTest = 0;
	Blend->AlphaRef = 0;

	if (const UShader* const Shader = Cast<UShader>(Wall))
	{
		Diffuse = Shader->Diffuse;
		Opacity = Shader->Opacity;
		bSmooth = Opacity && Shader->OutputBlending != OB_Masked;
	}
	else if (const UTexture* const Texture = Cast<UTexture>(Wall))
	{
		bSmooth = Texture->bAlphaTexture;
		if (!bSmooth && Texture->bMasked)
		{
			Blend->AlphaTest = 1;
			Blend->AlphaRef = 127;
		}
	}
	else if (const UFinalBlend* const Own = Cast<UFinalBlend>(Wall))
	{
		Diffuse = Own->Material;
		bSmooth = Own->FrameBufferBlending == FB_AlphaBlend;
		Blend->AlphaTest = Own->AlphaTest;
		Blend->AlphaRef = Own->AlphaRef;
	}

	Blend->FrameBufferBlending = bSmooth ? FB_Brighten : FB_Translucent;
	Blend->Material = Diffuse;
	if (Opacity && Opacity != Diffuse)
	{
		DECLARE_STATIC_UOBJECT(UCombiner, Combiner, {});
		Combiner->Material1 = Diffuse;
		Combiner->Mask = Opacity;
		Combiner->CombineOperation = CO_Use_Color_From_Material1;
		Combiner->AlphaOperation = AO_Use_Mask;
		Blend->Material = Combiner;
	}
}

// The material of a wall if a projector has to look for holes in it.
UMaterial* FindHoles(const FProjectorRenderInfo* Projection, UMaterial* Wall, UBOOL& TwoSided)
{
	TwoSided = 0;
	if (Projection->MaterialBlendingOp != PB_None)
		return Wall;
	if (const UTexture* const Texture = Cast<UTexture>(Wall))
		return Texture->bMasked || Texture->bAlphaTexture ? Wall : NULL;
	if (const UShader* const Shader = Cast<UShader>(Wall))
	{
		TwoSided = Shader->TwoSided;
		return Shader->Opacity ? Wall : NULL;
	}
	const UFinalBlend* const Blend = Cast<UFinalBlend>(Wall);
	if (!Blend || Blend->FrameBufferBlending != FB_AlphaBlend)
		return NULL;
	TwoSided = Blend->TwoSided;
	return Wall;
}

void Project(const FProjectorRenderInfo* Projection, UModel* Model, const FBspNode& Node, UMaterial* Wall)
{
	if (!Projection->Projector->bProjectBSP || (!Projection->Projector->bProjectOnBackfaces && (Node.Plane | Projection->FrustumPlanes[0]) > 0.f))
		return;
	FPoly Piece;
	Piece.Init();
	Piece.Normal = Node.Plane;
	Piece.NumVertices = Node.NumVertices;
	for (INT Index = 0; Index < Node.NumVertices; ++Index)
		Piece.Vertex[Index] = Model->Points(Model->Verts(Node.iVertPool + Index).pVertex);
	for (const FPlane& Side : Projection->FrustumPlanes)
		if (!Piece.Split(Side, Side * Side.W, 1))
			return;

	UBOOL TwoSided;
	UMaterial* const Holes = FindHoles(Projection, Wall, TwoSided);
	const FBspSurf& Surf = Model->Surfs(Node.iSurf);
	FVector AxisU(0, 0, 0), AxisV(0, 0, 0);
	if (Holes)
	{
		AxisU = Model->Vectors(Surf.vTextureU) / Max(Holes->MaterialUSize(), 1);
		AxisV = Model->Vectors(Surf.vTextureV) / Max(Holes->MaterialVSize(), 1);
	}
	GProjectorBatches.Add(*Projection, Holes, TwoSided, Piece, Model->Points(Surf.pBase), AxisU, AxisV);
}

FColor ColorOfNumber(INT Number, FLOAT Brightness = 1.f)
{
	return FColor(FVector((Number * 67) & 255, (Number * 1371) & 255, (Number * 1991) & 255) / 256.f * Brightness);
}

}

/*-----------------------------------------------------------------------------
	Lists of nodes.
-----------------------------------------------------------------------------*/

FBspNodeList::FBspNodeList(UModel* InModel, INT InSectionIndex, INT InMaxNodes)
:	Model(InModel)
,	SectionIndex(InSectionIndex)
,	NumNodes(0)
,	NumTriangles(0)
,	MaxNodes(InMaxNodes ? InMaxNodes : InModel->Sections(InSectionIndex).NumNodes)
,	Nodes(New<INT>(GSceneMem, MaxNodes))
{}

void FBspNodeList::AddNode(INT iNode)
{
	const FBspNode& Added = Model->Nodes(iNode);
	if (Added.iFirstVertex == INDEX_NONE || Added.NumVertices < 3 || NumNodes == MaxNodes)
		return;
	Nodes[NumNodes++] = iNode;
	NumTriangles += Added.NumVertices - 2;
}

FBspNodeList::FPlacing FBspNodeList::Send(FRenderInterface* RI) const
{
	FVertexStream* Stream = &Section().Vertices;
	RI->SetVertexStreams(VS_FixedFunction, &Stream, 1);

	FRawIndexBuffer Indices;
	Indices.Indices.Add(NumTriangles * 3);
	_WORD* Next = &Indices.Indices(0);
	FPlacing Placing = {0, MAXINT, 0};
	for (INT Index = 0; Index < NumNodes; ++Index)
	{
		const INT First = Node(Index).iFirstVertex, Num = Node(Index).NumVertices;
		for (INT Corner = 2; Corner < Num; ++Corner)
		{
			*Next++ = First;
			*Next++ = First + Corner;
			*Next++ = First + Corner - 1;
		}
		Placing.MinVertex = Min(Placing.MinVertex, First);
		Placing.MaxVertex = Max(Placing.MaxVertex, First + Num - 1);
	}
	Placing.FirstIndex = RI->SetDynamicIndexBuffer(&Indices, 0);
	return Placing;
}

/*-----------------------------------------------------------------------------
	Walls.
-----------------------------------------------------------------------------*/

void FBspDrawList::AddLight(INT iNode, FDynamicLight* Light)
{
	const BYTE Effect = Light->Actor->LightEffect;
	if (!Light->Dynamic || Light->Actor->AffectType == AT_AffectSkeletal
		|| (Effect != LE_None && Effect != LE_NonIncidence && Effect != LE_QuadraticNonIncidence))
		return;
	const FBspNode& Hit = Model->Nodes(iNode);
	if (Abs(Hit.Plane.PlaneDot(Light->Position)) >= Light->Radius
		|| (Light->Position - Hit.ExclusiveSphereBound).SizeSquared() > Square(Light->Radius + Hit.ExclusiveSphereBound.W))
		return;

	FBspLightList* List = FirstLight;
	while (List && List->Light != Light)
		List = List->Next;
	if (!List)
		List = FirstLight = new(GSceneMem) FBspLightList(Model, SectionIndex, MaxNodes, Light, FirstLight);
	List->AddNode(iNode);
}

void FBspDrawList::AddNode(INT iNode, FDynamicLight* const* Lights, INT NumLights, FProjectorRenderInfo* const* Projectors, INT NumProjectors, DOUBLE Now)
{
	guard(FBspDrawList::AddNode);
	FBspNodeList::AddNode(iNode);
	const FBspSection& Own = Section();
	const UBOOL bUnlit = Own.PolyFlags & PF_Unlit;
	if (!bUnlit && Own.iLightMapTexture != INDEX_NONE)
		for (INT Index = 0; Index < NumLights; ++Index)
			AddLight(iNode, Lights[Index]);

	FUNC_CLOCK(Projectors, GStats.DWORDStats(GEngineStats.STATS_BSP_ProjectorRenderCycles));
	FBspNode& Added = Model->Nodes(iNode);
	RemoveExpiredProjections(Added.Projectors, Now);
	for (INT Index = 0; Index < Added.Projectors.Num(); ++Index)
		if (!bUnlit || (Added.Projectors(Index)->RenderInfo->ProjectorFlags & PRF_ProjectOnUnlit))
			GProjectorBatches.Add(*Added.Projectors(Index));
	for (INT Index = 0; Index < NumProjectors; ++Index)
		if (!bUnlit || (Projectors[Index]->ProjectorFlags & PRF_ProjectOnUnlit))
			Project(Projectors[Index], Model, Added, Own.Material);
	unguard;
}

FBaseTexture* FBspDrawList::FindLightMap(UViewport* Viewport) const
{
	const FBspSection& Own = Section();
	if (!Viewport->IsLit() || (Own.PolyFlags & PF_Unlit) || !Model->LightMapTextures.IsValidIndex(Own.iLightMapTexture))
		return NULL;
	FLightMapTexture& LightMap = Model->LightMapTextures(Own.iLightMapTexture);
	// Maps of the Xbox disc have no others than the finished ones.
	const UBOOL bFinished = LightMap.StaticTexture.bSingleMip
		|| (Viewport->RenDev->UseCompressedLightmaps && LightMap.StaticTexture.Revision == LightMap.Revision);
	return bFinished ? (FBaseTexture*)&LightMap.StaticTexture : &LightMap;
}

void FBspDrawList::SetMaterial(FLevelSceneNode* SceneNode, FRenderInterface* RI) const
{
	UViewport* const Viewport = SceneNode->Viewport;
	const INT Mode = Viewport->Actor->RendMap;
	if (Viewport->IsWire())
	{
		DECLARE_STATIC_UOBJECT(UShader, WireShader, { WireShader->Wireframe = 1; });
		RI->SetMaterial(WireShader);
		return;
	}
	if (Mode == REN_Zones || Mode == REN_Polys || Mode == REN_PolyCuts)
	{
		DECLARE_STATIC_UOBJECT(UShader, PlainShader, {});
		RI->EnableLighting(1, 0);
		RI->SetMaterial(PlainShader);
		return;
	}

	UMaterial* const Material = Section().Material;
	RI->EnableLighting(0, 0, 1, FindLightMap(Viewport), Mode == REN_LightingOnly);
	if (Material && (Material->RenderHint & MRH_TeamEvironShader))
		((UPSTeamShader*)Material)->Color = SceneNode->Level->GetZoneActor(Node(0).iZone[1])->TeamColor;
	RI->SetMaterial(Material);
}

// For the mouse of the editor, and for the views that give every wall a colour of its own.
void FBspDrawList::RenderOneByOne(FLevelSceneNode* SceneNode, FRenderInterface* RI, const FPlacing& Placing) const
{
	UViewport* const Viewport = SceneNode->Viewport;
	const INT Mode = Viewport->Actor->RendMap;
	INT FirstIndex = Placing.FirstIndex;
	for (INT Index = 0; Index < NumNodes; ++Index)
	{
		const FBspNode& Shown = Node(Index);
		if (Mode == REN_Polys)
			RI->SetAmbientLight(ColorOfNumber(Section().Material ? Section().Material->GetIndex() : 0));
		else if (Mode == REN_PolyCuts || (Mode == REN_Zones && !SceneNode->Model->NumZones))
			RI->SetAmbientLight(FColor(255, 255, 255));
		else if (Mode == REN_Zones)
		{
			const INT iZone = Shown.iZone[Model->Surfs(Shown.iSurf).Plane.PlaneDot(SceneNode->ViewOrigin) >= 0.f];
			const FLOAT Brightness = 0.5f + (Nodes[Index] & 7) / 16.f;
			RI->SetAmbientLight(iZone ? ColorOfNumber(iZone, Brightness) : FColor(FVector(Brightness, Brightness, Brightness)));
		}
		PUSH_HIT(Viewport, HBspSurf(Shown.iSurf));
		RI->DrawPrimitive(PT_TriangleList, FirstIndex, Shown.NumVertices - 2, Placing.MinVertex, Placing.MaxVertex);
		POP_HIT(Viewport);
		FirstIndex += (Shown.NumVertices - 2) * 3;
	}
}

void FBspDrawList::Render(FLevelSceneNode* SceneNode, FRenderInterface* RI) const
{
	guard(FBspDrawList::Render);
	FUNC_CLOCK(Walls, GStats.DWORDStats(GEngineStats.STATS_BSP_RenderCycles));
	if (!NumTriangles)
		return;
	UViewport* const Viewport = SceneNode->Viewport;
	const INT Mode = Viewport->Actor->RendMap;
	const DWORD PolyFlags = Section().PolyFlags;

	RI->PushState();
	SetMaterial(SceneNode, RI);
	const FPlacing Placing = Send(RI);
	if (PolyFlags & (PF_TwoSided | PF_Portal))
		RI->SetCullMode(CM_None);
	if (Viewport->HitTesting || (!Viewport->IsWire() && (Mode == REN_Zones || Mode == REN_Polys || Mode == REN_PolyCuts)))
		RenderOneByOne(SceneNode, RI, Placing);
	else
		RI->DrawPrimitive(PT_TriangleList, Placing.FirstIndex, NumTriangles, Placing.MinVertex, Placing.MaxVertex);

	if (!Viewport->HitTesting && Viewport->IsLit() && !(PolyFlags & PF_Unlit))
		for (const FBspLightList* List = FirstLight; List; List = List->Next)
			List->Render(SceneNode, RI);
	if (!Viewport->HitTesting && (PolyFlags & PF_Selected) && (Viewport->Actor->ShowFlags & SHOW_SelectionHighlight))
	{
		static FSolidColorTexture Blue(FColor(10, 5, 60, 255));
		DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, {});
		DECLARE_STATIC_UOBJECT(UFinalBlend, Highlight, { Highlight->FrameBufferBlending = FB_Brighten; Highlight->ZWrite = 0; });
		RI->EnableLighting(0, 0);
		RI->SetMaterial(PlainMaterial(Highlight, Picture, &Blue));
		RI->DrawPrimitive(PT_TriangleList, Placing.FirstIndex, NumTriangles, Placing.MinVertex, Placing.MaxVertex);
	}
	RI->PopState();

	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_BSP_Sections));
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_BSP_Nodes), NumNodes);
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_BSP_Triangles), NumTriangles);
	unguard;
}

/*-----------------------------------------------------------------------------
	Moving lights.
-----------------------------------------------------------------------------*/

// Each wall gets a picture of a round spot, where the ball of light cuts through it.
void FBspLightList::Render(FLevelSceneNode* SceneNode, FRenderInterface* RI) const
{
	guard(FBspLightList::Render);
	FUNC_CLOCK(Lights, GStats.DWORDStats(GEngineStats.STATS_BSP_DynamicLightingCycles));
	if (!NumTriangles)
		return;
	const UBOOL bWide = Light->Actor->LightEffect == LE_QuadraticNonIncidence;

	FLightStream Stream;
	Stream.Vertices.Add(NumTriangles * 3);
	FLightVertex* Next = &Stream.Vertices(0);
	const FBspVertex* const Walls = &Section().Vertices.Vertices(0);
	for (INT Index = 0; Index < NumNodes; ++Index)
	{
		const FBspNode& Lit = Node(Index);
		const FLOAT Away = Abs(Lit.Plane.PlaneDot(Light->Position)) / Light->Radius;
		const FLOAT SpotSize = 2.f * Light->Radius * appSqrt(Max(1.f - Away * Away, 0.0001f));
		FColor Color(Light->Color * appSqrt(1.f - (bWide ? Away * Away : Away)));
		Color.A = 255;
		FVector AxisU, AxisV;
		const FVector Normal = Lit.Plane;
		Normal.FindBestAxisVectors(AxisU, AxisV);

		for (INT Corner = 2; Corner < Lit.NumVertices; ++Corner)
			for (INT Used : {0, Corner, Corner - 1})
			{
				const FBspVertex& Wall = Walls[Lit.iFirstVertex + Used];
				const FVector Offset = Wall.Position - Light->Position;
				*Next++ = {Wall.Position, Color, Wall.U, Wall.V, 0.5f + (Offset | AxisU) / SpotSize, 0.5f + (Offset | AxisV) / SpotSize};
			}
	}

	RI->PushState();
	RI->EnableStencil(0);
	DECLARE_STATIC_UOBJECT(UFinalBlend, Blend, { Blend->ZWrite = 0; });
	if (SceneNode->Viewport->Actor->RendMap == REN_LightingOnly)
	{
		static FSolidColorTexture White(FColor(255, 255, 255, 255));
		DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, {});
		PlainMaterial(Blend, Picture, &White);
		Blend->FrameBufferBlending = FB_Translucent;
		Blend->AlphaTest = 0;
	}
	else
		SetUpLightMaterial(Blend, Section().Material);
	static FSpotTexture Spot(0.5f), BrightSpot(1.f);
	RI->EnableLighting(0, 1, 1, bWide ? &BrightSpot : &Spot, 0);
	RI->SetMaterial(Blend);
	const INT FirstVertex = RI->SetDynamicStream(VS_FixedFunction, &Stream);
	RI->SetIndexBuffer(NULL, 0);
	RI->DrawPrimitive(PT_TriangleList, FirstVertex, NumTriangles);
	RI->EnableStencil(1);
	RI->PopState();

	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_BSP_DynamicLights));
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_BSP_Triangles), NumTriangles);
	unguard;
}

/*-----------------------------------------------------------------------------
	Masks.
-----------------------------------------------------------------------------*/

void FBspStencilList::Render(FLevelSceneNode* SceneNode, FRenderInterface* RI) const
{
	guard(FBspStencilList::Render);
	FUNC_CLOCK(Masks, GStats.DWORDStats(GEngineStats.STATS_Stencil_RenderCycles));
	if (!NumTriangles)
		return;
	static FSolidColorTexture Grey(FColor(128, 128, 128));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, {});
	DECLARE_STATIC_UOBJECT(UFinalBlend, Solid, { Solid->FrameBufferBlending = FB_Overwrite; Solid->ZWrite = 1; Solid->TwoSided = 1; });

	RI->PushState();
	RI->EnableLighting(0, 0);
	RI->SetMaterial(PlainMaterial(Solid, Picture, &Grey));
	// Inside of a mirror only where the mirror is.
	const DWORD Around = SceneNode->StencilMask, Free = ~StencilMask & ~DEPTH_COMPLEXITY_MASK(SceneNode->Viewport);
	if (Around)
		RI->SetStencilOp(CF_NotEqual, Around, Around, SO_Keep, SO_Keep, SO_Replace, StencilMask);
	else
		RI->SetStencilOp(CF_Equal, Free, Free, SO_Keep, SO_Keep, SO_Replace, StencilMask);
	const FPlacing Placing = Send(RI);
	RI->DrawPrimitive(PT_TriangleList, Placing.FirstIndex, NumTriangles, Placing.MinVertex, Placing.MaxVertex);
	RI->ResetStencilOp();
	RI->PopState();

	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Stencil_Nodes), NumNodes);
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Stencil_Triangles), NumTriangles);
	unguard;
}
