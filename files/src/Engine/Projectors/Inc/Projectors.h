// What projectors, decals and shadows cover and how it is drawn.
#ifndef AVARIS_PROJECTORS_H
#define AVARIS_PROJECTORS_H

// Covered corners carry their place in the picture and their strength.
#define DYNAMIC_PROJ_STREAM 1

class AProjector;

enum EProjectorFlags
{
	PRF_Projected			= 0x01,		// widens with the distance
	PRF_ProjectOnUnlit		= 0x02,
	PRF_Gradient			= 0x04,		// fades with the distance
	PRF_ProjectOnAlpha		= 0x08,
	PRF_ProjectOnBackfaces	= 0x10
};

// The picture of a projector. Everything that it covers holds a reference, so it can outlive the projector.
struct ENGINE_API FProjectorRenderInfo
{
	AProjector*			Projector;			// NULL once the projector has left
	INT					ReferenceCount;
	DOUBLE				LastRenderTime;
	DOUBLE				Expires;			// 0 for never
	UMaterial*			Material;
	UTexture*			GradientTexture;
	UBitmapMaterial*	ProjectedBitmap;	// the bitmap inside of the material
	BYTE				MaterialBlendingOp, FrameBufferBlendingOp;
	DWORD				ProjectorFlags;
	FMatrix				Matrix, GradientMatrix;
	FVector				BoundingBoxCenter, BoundingBoxExtent;
	FPlane				FrustumPlanes[6];

	FProjectorRenderInfo(AProjector* InProjector, FLOAT InExpires = 0);
	~FProjectorRenderInfo()								{ check(ReferenceCount == 0); }

	FProjectorRenderInfo* AddReference()				{ ++ReferenceCount; return this; }
	void RemoveReference();

	// To be asked before each use. On 0 the picture is over and the reference of the caller is already released.
	UBOOL Render(DOUBLE Now);

	UMaterial* GetMaterial(class FSceneNode* SceneNode, UMaterial* BaseMaterial);
	UBitmapMaterial* GetProjectedBitmap() const			{ return ProjectedBitmap; }

	friend FArchive& operator<<(FArchive& Ar, FProjectorRenderInfo* Info)
	{
		return Ar << Info->Material << Info->GradientTexture;
	}
};

struct ENGINE_API FStaticProjectorVertex
{
	FVector	WorldPosition;
	FVector	Normal;
	FLOAT	Attenuation;
	FVector	ProjectedPosition;
};

struct ENGINE_API FStaticProjectorUV
{
	FLOAT U, V;
};

// The triangles of one surface that a projector covers.
struct ENGINE_API FStaticProjectorInfo
{
	FProjectorRenderInfo*			RenderInfo = NULL;
	UMaterial*						BaseMaterial = NULL;	// if the surface has holes
	TArray<FStaticProjectorVertex>	Vertices;
	TArray<FStaticProjectorUV>		BaseUVs;				// only with a BaseMaterial
	TArray<_WORD>					Indices;
	UBOOL							TwoSided = 0;
	INT								RefCount = 1;

	FStaticProjectorInfo* AddRef()						{ ++RefCount; return this; }
	// Answers NULL if that was the last one.
	FStaticProjectorInfo* RemoveRef();

	friend FArchive& operator<<(FArchive& Ar, FStaticProjectorInfo* Info)
	{
		return Ar << Info->RenderInfo << Info->BaseMaterial;
	}
};

// Drops what is over from a list of covered surfaces.
ENGINE_API void RemoveExpiredProjections(TArray<FStaticProjectorInfo*>& List, DOUBLE Now);

// Adds the triangles of a static mesh that the projector covers to its actor.
void ProjectOnStaticMesh(AActor* Actor, FProjectorRenderInfo* RenderInfo);

// Collision with the volume that a projector lights. All projectors share one.
class ENGINE_API UProjectorPrimitive : public UPrimitive
{
	DECLARE_CLASS(UProjectorPrimitive, UPrimitive, 0, Engine);

	static UProjectorPrimitive* GetStaticInstance();

	virtual void Destroy();
	virtual UBOOL UseCylinderCollision(const AActor* Owner)		{ return 0; }
	virtual FBox GetCollisionBoundingBox(const AActor* Owner) const;
	virtual FVector GetEncroachExtent(AActor* Owner)			{ return GetCollisionBoundingBox(Owner).GetExtent(); }
	virtual FVector GetEncroachCenter(AActor* Owner)			{ return GetCollisionBoundingBox(Owner).GetCenter(); }
	virtual UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags);
	virtual UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
		const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags);

private:
	static UProjectorPrimitive* Shared;
};

// The console keeps the covered triangles of the maps in these objects, in a form for its graphics chip.
// They are read past, AProjector::Attach finds the triangles itself.
class ENGINE_API UStaticProjectorClippedPrim : public UPrimitive
{
	DECLARE_CLASS(UStaticProjectorClippedPrim, UPrimitive, 0, Engine);

	virtual void Serialize(FArchive& Ar);
};

// The materials for the pictures of several projectors in one pass, one for each way of blending.
class ENGINE_API FMultiMaterialProjectorInfo
{
public:
	FMultiMaterialProjectorInfo(UMaterial* BaseMaterial, UBOOL bEnableFrustumClip);
	UProjectorMultiMaterial* GetMaterial(EProjectorBlending Type);
	void AddProjectorEntry(FProjectorRenderInfo* RenderInfo);
};

#endif
