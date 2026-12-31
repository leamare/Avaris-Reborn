// Terrain: a picture of heights, covered with layers of materials and with small decorations.
//
// The heights form quads with the corners (0,0) (1,0) (1,1) (0,1), numbered from 0. Each quad is cut into two
// triangles along one of its diagonals. The quads are grouped into square sectors, the units of drawing and lighting.
// The vertices of neighbouring sectors lie together in one stream for each block of sectors.
#pragma once

class UTerrainSectorBlock;

// The two triangles of a quad, by the numbers of the corners: Quad[cut from 1 to 3 instead of 0 to 2][triangle][corner].
namespace TerrainQuad
{
	// As they are drawn.
	const BYTE Drawn[2][2][3] = {{{0, 3, 2}, {0, 2, 1}}, {{0, 3, 1}, {3, 2, 1}}};
	// Turned so that the normals point upwards.
	const BYTE Upward[2][2][3] = {{{0, 1, 2}, {0, 2, 3}}, {{0, 1, 3}, {3, 1, 2}}};

	inline INT X(INT Corner)		{ return Corner == 1 || Corner == 2; }
	inline INT Y(INT Corner)		{ return Corner >= 2; }
}

struct FTerrainVertex
{
	FVector	Position;
	FVector	Normal;
	FColor	Color;
	FLOAT	U, V;		// place in the picture of heights, 0 to 1

	friend FArchive& operator<<(FArchive& Ar, FTerrainVertex& Vertex)
	{
		return Ar << Vertex.Position << Vertex.Normal << Vertex.Color << Vertex.U << Vertex.V;
	}
};

class ENGINE_API FTerrainVertexStream : public FVertexStream
{
public:
	TArray<FTerrainVertex>	Vertices;
	INT						Revision = 0;

	virtual INT GetRevision()										{ return Revision; }
	virtual INT GetStride()											{ return sizeof(FTerrainVertex); }
	virtual INT GetSize()											{ return Vertices.Num() * sizeof(FTerrainVertex); }
	virtual INT GetComponents(FVertexComponent* Components);
	virtual void GetStreamData(void* Dest)							{ appMemcpy(Dest, Vertices.GetData(), GetSize()); }
	virtual void GetRawStreamData(void** Dest, INT FirstVertex)		{ *Dest = &Vertices(FirstVertex); }

	friend FArchive& operator<<(FArchive& Ar, FTerrainVertexStream& Stream)
	{
		return Ar << Stream.Vertices << Stream.Revision;
	}
};

// Triangles with vertices of one block.
struct FTerrainTriangles
{
	TArray<_WORD>	Indices;
	INT				MinIndex = MAXINT, MaxIndex = 0;

	INT Num() const						{ return Indices.Num() / 3; }
	void Add(INT A, INT B, INT C)
	{
		const INT First = Indices.Add(3);
		Indices(First) = A;
		Indices(First + 1) = B;
		Indices(First + 2) = C;
		MinIndex = Min(MinIndex, Min(A, Min(B, C)));
		MaxIndex = Max(MaxIndex, Max(A, Max(B, C)));
	}

	friend FArchive& operator<<(FArchive& Ar, FTerrainTriangles& Triangles)
	{
		return Ar << Triangles.Indices << Triangles.MinIndex << Triangles.MaxIndex;
	}
};

// The next declarations are those of the script class.
enum
{
	TEXMAPAXIS_XY,
	TEXMAPAXIS_XZ,
	TEXMAPAXIS_YZ,
};

enum ESortOrder
{
	SORT_NoSort,
	SORT_BackToFront,
	SORT_FrontToBack,
};

struct FTerrainLayer
{
	UMaterial*		Texture;
	UTexture*		AlphaMap;
	FLOAT			UScale, VScale;
	FLOAT			UPan, VPan;
	BYTE			TextureMapAxis;
	FLOAT			TextureRotation;
	FRotator		LayerRotation;
	FMatrix			TextureMatrix;
	FLOAT			KFriction;
	FLOAT			KRestitution;
	UTexture*		LayerWeightMap;		// how much of the layer the layers above leave visible
};

struct FDecorationLayer
{
	UBOOL			ShowOnTerrain;
	UTexture*		ScaleMap;
	UTexture*		DensityMap;
	UTexture*		ColorMap;
	UStaticMesh*	StaticMesh;
	FRangeVector	ScaleMultiplier;
	FRange			FadeoutRadius;
	FRange			DensityMultiplier;
	INT				MaxPerQuad;
	INT				Seed;
	UBOOL			AlignToTerrain;
	BYTE			DrawOrder;
	UBOOL			ShowOnInvisibleTerrain;
	UBOOL			LitDirectional;
	UBOOL			DisregardTerrainLighting;
	UBOOL			RandomYaw;
};

// One decoration, a copy of the mesh of its layer.
struct FDecoInfo
{
	FVector		Location;
	FRotator	Rotation;
	FVector		Scale;
	FVector		TempScale;		// X: visibility in the last picture, below 0 for none. Y: distance to the viewer.
	FColor		Color;
	INT			Distance;		// The number in the sector.

	friend FArchive& operator<<(FArchive& Ar, FDecoInfo& Info)
	{
		return Ar << Info.Location << Info.Rotation << Info.Scale << Info.TempScale << Info.Color << Info.Distance;
	}
};

struct FDecoSectorInfo
{
	TArray<FDecoInfo>	DecoInfo;
	FVector				Location;
	FLOAT				Radius;

	friend FArchive& operator<<(FArchive& Ar, FDecoSectorInfo& Info)
	{
		return Ar << Info.DecoInfo << Info.Location << Info.Radius;
	}
};

struct FDecorationLayerData
{
	TArray<FDecoSectorInfo>	Sectors;

	friend FArchive& operator<<(FArchive& Ar, FDecorationLayerData& Data)
	{
		return Ar << Data.Sectors;
	}
};

struct FSelectedTerrainVertex
{
	INT		X, Y;
	INT		OldHeight;
	FLOAT	Weight, Delta;

	friend FArchive& operator<<(FArchive& Ar, FSelectedTerrainVertex& Vertex)
	{
		return Ar << Vertex.X << Vertex.Y << Vertex.Weight << Vertex.OldHeight << Vertex.Delta;
	}
};

struct FTerrainNormalPair
{
	FVector	Normal1, Normal2;

	friend FArchive& operator<<(FArchive& Ar, FTerrainNormalPair& Pair)
	{
		return Ar << Pair.Normal1 << Pair.Normal2;
	}
};

// How the layers of a pass are mixed.
enum ETerrainRenderMethod
{
	RM_WeightMap,			// each layer with its own picture of weights
	RM_CombinedWeightMap,	// up to four layers, the weights in the channels of one picture
	RM_AlphaMap,			// one layer blended over the passes before
};

// Layers that are drawn in one pass.
struct FTerrainRenderCombination
{
	TArray<INT>				Layers;
	ETerrainRenderMethod	RenderMethod;
	UTexture*				CombinedWeightMaps;

	friend FArchive& operator<<(FArchive& Ar, FTerrainRenderCombination& Combination)
	{
		BYTE Method = Combination.RenderMethod;
		Ar << Combination.Layers << Method << Combination.CombinedWeightMaps;
		Combination.RenderMethod = (ETerrainRenderMethod)Method;
		return Ar;
	}
};

struct FTerrainSectorRenderPass
{
	INT					Combination;	// in ATerrainInfo::RenderCombinations
	FTerrainTriangles	Triangles;

	friend FArchive& operator<<(FArchive& Ar, FTerrainSectorRenderPass& Pass)
	{
		return Ar << Pass.Combination << Pass.Triangles;
	}
};

// A light and the vertices of a sector that it reaches, one bit for each.
struct FTerrainSectorLightInfo
{
	AActor*			LightActor;
	TArray<BYTE>	VisibilityBitmap;

	FTerrainSectorLightInfo()									{}
	explicit FTerrainSectorLightInfo(AActor* InLightActor)		: LightActor(InLightActor)	{}

	UBOOL Reaches(INT Vertex) const			{ return (VisibilityBitmap(Vertex >> 3) >> (Vertex & 7)) & 1; }
	void SetReached(INT Vertex)				{ VisibilityBitmap(Vertex >> 3) |= 1 << (Vertex & 7); }
	UBOOL ReachesAnything() const;

	friend FArchive& operator<<(FArchive& Ar, FTerrainSectorLightInfo& Info)
	{
		return Ar << Info.LightActor << Info.VisibilityBitmap;
	}
};

class ENGINE_API UTerrainSector : public UObject
{
	DECLARE_CLASS(UTerrainSector, UObject, 0, Engine);
	NO_DEFAULT_CONSTRUCTOR(UTerrainSector)

	ATerrainInfo*						Info;
	INT									OffsetX, OffsetY;		// the first quad
	INT									QuadsX, QuadsY;
	FBox								BoundingBox;
	FVector								Location;				// the middle
	FLOAT								Radius;
	TArray<FTerrainSectorLightInfo>		LightInfos;
	TArray<FTerrainSectorRenderPass>	RenderPasses;
	TArray<FStaticProjectorInfo*>		Projectors;
	UTerrainSectorBlock*				Block;					// NULL until the vertices are made
	INT									FirstVertex;			// in the stream of the block

	UTerrainSector(ATerrainInfo* InInfo, INT InOffsetX, INT InOffsetY, INT InQuadsX, INT InQuadsY);

	virtual void Serialize(FArchive& Ar);
	virtual void Destroy();

	// The vertices, from 0 to QuadsX and to QuadsY.
	INT NumVertices() const										{ return (QuadsX + 1) * (QuadsY + 1); }
	INT GetLocalVertex(INT X, INT Y) const						{ return X + Y * (QuadsX + 1); }
	INT GetGlobalVertex(INT X, INT Y) const;
	FTerrainVertex& GetVertex(INT X, INT Y) const;
	INT GetCornerIndex(INT X, INT Y, INT Corner) const			{ return FirstVertex + GetLocalVertex(X + TerrainQuad::X(Corner), Y + TerrainQuad::Y(Corner)); }

	void UpdateVertices();
	void GenerateTriangles();
	void GetAllTriangles(FTerrainTriangles& Triangles) const;	// of the visible quads
	// Of these quads, as far as they are in the space of a projector.
	void GetProjectorTriangles(FTerrainTriangles& Triangles, const FPlane* FrustumPlanes, INT MinQuadX, INT MinQuadY, INT MaxQuadX, INT MaxQuadY) const;

	// Whether the layer has this alpha on the whole sector or on one of the triangles as drawn.
	UBOOL IsSectorAll(INT Layer, BYTE Alpha) const;
	UBOOL IsTriangleAll(INT Layer, INT X, INT Y, INT Triangle, BYTE Alpha) const;

	// Colours the vertices with the known lights. Without force only if one of the lights has changed.
	void StaticLight(UBOOL bForce);

	void AttachProjector(AProjector* Projector, FProjectorRenderInfo* RenderInfo, INT MinQuadX, INT MinQuadY, INT MaxQuadX, INT MaxQuadY);

private:
	const BYTE* GetTriangle(INT X, INT Y, INT Triangle) const;	// the numbers of its corners
	void AddTriangle(FTerrainTriangles& Triangles, INT X, INT Y, INT Triangle) const;
	UBOOL IsQuadVisible(INT X, INT Y) const;
	UBOOL IsInFrustum(INT X, INT Y, INT Triangle, const FPlane* FrustumPlanes) const;
	void FindLayers(TArray<INT>& Layers) const;
	void MakePasses(const TArray<INT>& Layers);
	UBOOL PassNeedsTriangle(INT Pass, INT X, INT Y, INT Triangle) const;
};

// The vertex of the packages on the Xbox disc.
struct FXboxTerrainVertex
{
	SWORD			Height;
	BYTE			OffsetXY[2];
	FPackedNormal	Normal;
	FColor			Color;

	friend FArchive& operator<<(FArchive& Ar, FXboxTerrainVertex& Vertex)
	{
		return Ar << Vertex.Height << Vertex.OffsetXY[0] << Vertex.OffsetXY[1] << Vertex.Normal << Vertex.Color;
	}
};

class ENGINE_API UTerrainSectorBlock : public UObject
{
	DECLARE_CLASS(UTerrainSectorBlock, UObject, 0, Engine);
	NO_DEFAULT_CONSTRUCTOR(UTerrainSectorBlock)

	enum { MAX_SPAN_VERTICES = 256 };	// so that an index has room in 16 bits

	ATerrainInfo*				TerrainInfo;
	INT							OffsetX, OffsetY;		// the first quad
	INT							SizeX, SizeY;
	TArray<UTerrainSector*>		Sectors;
	FTerrainVertexStream		VertexStream;
	TArray<FXboxTerrainVertex>	XboxVertices;			// only while loading from the disc

	UTerrainSectorBlock(ATerrainInfo* InTerrainInfo, INT InOffsetX, INT InOffsetY, INT InSizeX, INT InSizeY);

	virtual void Serialize(FArchive& Ar);
};

class ENGINE_API UTerrainPrimitive : public UPrimitive
{
	DECLARE_CLASS(UTerrainPrimitive, UPrimitive, 0, Engine);
	NO_DEFAULT_CONSTRUCTOR(UTerrainPrimitive)

	ATerrainInfo* Info;

	explicit UTerrainPrimitive(ATerrainInfo* InInfo)	: Info(InInfo)	{}

	virtual void Serialize(FArchive& Ar);
	virtual UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
		const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags);
	virtual UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Point, const FVector& Extent, DWORD ExtraNodeFlags);
	virtual FBox GetRenderBoundingBox(const AActor* Owner, UBOOL Exact)		{ return FBox(Owner->Location, Owner->Location); }

	// Finds the lights that reach the sectors. bChangedOnly: only those that the editor has changed.
	virtual void Illuminate(AActor* Owner, UBOOL bChangedOnly);
};

class ENGINE_API ATerrainInfo : public AInfo
{
public:
	DECLARE_CLASS(ATerrainInfo, AInfo, 0, Engine)

	enum { MAX_LAYERS = 32 };

	// The order of the variables is the one of the script class.
	INT									TerrainSectorSize;
	UTexture*							TerrainMap;				// the heights
	FVector								TerrainScale;
	FTerrainLayer						Layers[MAX_LAYERS];
	TArray<FDecorationLayer>			DecoLayers;
	FLOAT								DecoLayerOffset;
	BITFIELD							Inverted:1 GCC_PACK(4);	// a ceiling
	BITFIELD							bKCollisionHalfRes:1;
	BYTE								_RetailPadding[3];
	BYTE								DecoDetailLevel;

	UBOOL								JustLoaded GCC_PACK(4);	// Update has to be called before the first use.
	TArray<FDecorationLayerData>		DecoLayerData;
	TArray<UTerrainSector*>				Sectors;
	TArray<FVector>						Vertices;				// in the world
	INT									HeightmapX, HeightmapY;
	INT									SectorsX, SectorsY;
	UTerrainPrimitive*					Primitive;
	TArray<FTerrainNormalPair>			FaceNormals;			// of the triangles of each quad
	FCoords								ToWorld;
	FCoords								ToHeightmap;
	TArray<FSelectedTerrainVertex>		SelectedVertices;
	INT									ShowGrid;				// layers whose triangles the editor shows, one bit for each
	TArray<DWORD>						QuadVisibilityBitmap;
	TArray<DWORD>						EdgeTurnBitmap;			// quads that are cut from corner 1 to 3
	TArray<BYTE>						QuadDomMaterialBitmap;	// the most visible layer of each quad, not in the editor
	TArray<FTerrainRenderCombination>	RenderCombinations;
	TArray<FColor>						VertexColors;
	TArray<FColor>						PaintedColor;
	UTexture*							CollapsedLayers;		// one picture instead of all layers for slow graphics cards
	TArray<UTerrainSectorBlock*>		SectorBlocks;
	UTexture*							OldTerrainMap;
	TArray<_WORD>						OldHeightmap;

	ATerrainInfo();

	virtual void Serialize(FArchive& Ar);
	virtual void PostLoad();
	virtual void PostEditChange();
	virtual void Destroy();
	virtual UPrimitive* GetPrimitive();
	virtual void CheckForErrors();

	// Makes everything anew that depends on the vertices from Start to before End, 0 for the last ones.
	void Update(FLOAT Time, INT StartX = 0, INT StartY = 0, INT EndX = 0, INT EndY = 0, UBOOL bUpdateLighting = 0);
	void CheckComputeDataOnLoad();
	void CalcLayerTexCoords();
	INT GetRenderCombination(const TArray<INT>& InLayers, ETerrainRenderMethod Method);

	// Places. The coordinates of the picture of heights have the height as Z.
	INT GetGlobalVertex(INT X, INT Y) const						{ return X + Y * HeightmapX; }
	UBOOL HasVertex(INT X, INT Y) const							{ return X >= 0 && Y >= 0 && X < HeightmapX && Y < HeightmapY; }
	const FVector& GetVertexPos(INT X, INT Y) const				{ return Vertices(GetGlobalVertex(X, Y)); }
	FVector GetVertexNormal(INT X, INT Y) const;
	void GetCorners(INT X, INT Y, FVector* Corners) const;		// of a quad
	FVector HeightmapToWorld(const FVector& Place) const		{ return Place.TransformPointBy(ToWorld); }
	FVector WorldToHeightmap(const FVector& Place) const		{ return Place.TransformPointBy(ToHeightmap); }
	INT GetSectorIndex(INT X, INT Y) const						{ return X / TerrainSectorSize + Y / TerrainSectorSize * SectorsX; }
	UTerrainSectorBlock* GetSectorBlock(INT X, INT Y) const;

	// The pictures, by the vertices.
	_WORD GetHeightmap(INT X, INT Y) const;
	void SetHeightmap(INT X, INT Y, _WORD Height);
	BYTE GetLayerAlpha(INT X, INT Y, UTexture* Picture) const;
	void SetLayerAlpha(INT X, INT Y, BYTE Alpha, UTexture* Picture);
	FColor GetTextureColor(INT X, INT Y, UTexture* Picture) const;
	void SetTextureColor(INT X, INT Y, UTexture* Picture, FColor Color);	// leaves the alpha

	// The quads.
	UBOOL GetQuadVisibilityBitmap(INT X, INT Y) const			{ return GetBit(QuadVisibilityBitmap, X, Y); }
	UBOOL GetEdgeTurnBitmap(INT X, INT Y) const					{ return GetBit(EdgeTurnBitmap, X, Y); }
	void SetQuadVisibilityBitmap(INT X, INT Y, UBOOL bVisible)	{ SetBit(QuadVisibilityBitmap, X, Y, bVisible); }
	void SetEdgeTurnBitmap(INT X, INT Y, UBOOL bTurned)			{ SetBit(EdgeTurnBitmap, X, Y, bTurned); }
	UMaterial* GetQuadDomMaterialBitmap(INT X, INT Y) const
	{
		return QuadDomMaterialBitmap.Num() ? Layers[QuadDomMaterialBitmap(GetGlobalVertex(X, Y))].Texture : NULL;
	}

	// Collision. They answer 0 for a hit.
	UBOOL LineCheck(FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, UBOOL bInvisibleToo);
	UBOOL PointCheck(FCheckResult& Result, const FVector& Point, const FVector& Extent, UBOOL bInvisibleToo = 0);

	// Drawing.
	void Render(FLevelSceneNode* SceneNode, FRenderInterface* RI, FVisibilityInterface* VI, FDynamicLight** DynamicLights,
		INT NumDynamicLights, FProjectorRenderInfo** DynamicProjectors, INT NumDynamicProjectors);
	void UpdateDecorations(INT SectorIndex);
	void RenderDecorations(FLevelSceneNode* SceneNode, FRenderInterface* RI, FVisibilityInterface* VI);

	// The editor.
	UBOOL GetClosestVertex(const FVector& Place, FVector* OutVertex, INT* OutX, INT* OutY) const;
	UBOOL SelectVertex(const FVector& Place);					// and those opposite on the axes of the tools
	void SelectVerticesInBox(const FBox& Box);
	void SoftSelect(FLOAT InnerRadius, FLOAT OuterRadius);		// weaker with the distance to the ones selected
	void SoftDeselect();
	void MoveVertices(FLOAT Delta);
	void ResetMove();
	void UpdateFromSelectedVertices();
	void ConvertHeightmapFormat();								// from 8 to 16 bits

private:
	UBOOL GetBit(const TArray<DWORD>& Bitmap, INT X, INT Y) const
	{
		const INT Bit = GetGlobalVertex(X, Y);
		return (Bitmap(Bit >> 5) >> (Bit & 31)) & 1;
	}
	void SetBit(TArray<DWORD>& Bitmap, INT X, INT Y, UBOOL bSet)
	{
		const INT Bit = GetGlobalVertex(X, Y);
		const DWORD Mask = 1u << (Bit & 31);
		Bitmap(Bit >> 5) = bSet ? Bitmap(Bit >> 5) | Mask : Bitmap(Bit >> 5) & ~Mask;
	}

	void CalcCoords();
	void SetupSectors();
	void SetupSectorBlocks();
	void RestoreFromXbox();
	void FindDominantLayers();
	INT GetSectorBlockSize() const								{ return Max(UTerrainSectorBlock::MAX_SPAN_VERTICES / (TerrainSectorSize + 1), 1) * TerrainSectorSize; }
	void UpdateVertices(INT StartX, INT StartY, INT EndX, INT EndY);
	void PrecomputeLayerWeights();
	void CombineLayerWeights();
	UBOOL QuadLineCheck(INT X, INT Y, struct FTerrainTrace& Trace) const;
	INT FindSelectedVertex(INT X, INT Y) const;
	void AddSelectedVertex(INT X, INT Y, FLOAT Weight);
	UBOOL IsHiddenFromView() const;
	void RenderPlain(const struct FTerrainView& View, UMaterial* Material);
	void RenderBlock(UTerrainSectorBlock* Block, const struct FTerrainView& View);
	void RenderPasses(const TArray<UTerrainSector*>& Visible, UTerrainSectorBlock* Block, const struct FTerrainView& View);
	void RenderProjectors(UTerrainSector* Sector, const struct FTerrainView& View);
	void RenderLayerGrid(const TArray<UTerrainSector*>& Visible, UTerrainSectorBlock* Block, const struct FTerrainView& View);
	void RenderTools(FLevelSceneNode* SceneNode, FRenderInterface* RI);
};

inline INT UTerrainSector::GetGlobalVertex(INT X, INT Y) const		{ return Info->GetGlobalVertex(OffsetX + X, OffsetY + Y); }
inline FTerrainVertex& UTerrainSector::GetVertex(INT X, INT Y) const	{ return Block->VertexStream.Vertices(FirstVertex + GetLocalVertex(X, Y)); }

// The first mip of a picture. Alpha is what the layers use: the grey of a picture without alpha.
class FTerrainPicture
{
public:
	explicit FTerrainPicture(UTexture* InTexture);

	BYTE GetAlpha(INT X, INT Y) const;
	FColor GetColor(INT X, INT Y) const				{ return Format == TEXF_RGBA8 && Has(X, Y) ? ((const FColor*)Data)[X + Y * SizeX] : FColor(0, 0, 0, 0); }
	void SetAlpha(INT X, INT Y, BYTE Alpha);
	void SetColor(INT X, INT Y, FColor Color);

	const INT	SizeX, SizeY;

private:
	UBOOL Has(INT X, INT Y) const					{ return Data && X >= 0 && Y >= 0 && X < SizeX && Y < SizeY; }

	UTexture*	Texture;
	INT			Format;
	BYTE*		Data;
};
