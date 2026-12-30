// The picture of a projector and the materials that draw it.
#include "Engine.h"

IMPLEMENT_CLASS(UProjectorMaterial);
IMPLEMENT_CLASS(UProjectorMultiMaterial);
IMPLEMENT_CLASS(UStaticProjectorClippedPrim);

// A decal that nobody looked at for so long goes, in seconds.
static const DOUBLE UnseenTime = 1.0;

// The first bitmap inside of a material.
static UBitmapMaterial* FindBitmap(UMaterial* Material, INT Depth = 0)
{
	if (!Material || Depth > 16)
		return NULL;
	if (UBitmapMaterial* Bitmap = MaterialCast<UBitmapMaterial, MRH_BitmapMaterial>(Material))
		return Bitmap;
	if (UModifier* Modifier = MaterialCast<UModifier, MRH_Modifier>(Material))
		return FindBitmap(Modifier->Material, Depth + 1);
	if (UCombiner* Combiner = MaterialCast<UCombiner, MRH_Combiner>(Material))
	{
		UBitmapMaterial* First = FindBitmap(Combiner->Material1, Depth + 1);
		return First ? First : FindBitmap(Combiner->Material2, Depth + 1);
	}
	return NULL;
}

FProjectorRenderInfo::FProjectorRenderInfo(AProjector* InProjector, FLOAT InExpires)
:	Projector(InProjector)
,	ReferenceCount(0)
,	LastRenderTime(0)
,	Expires(InExpires)
,	Material(InProjector->ProjTexture)
,	GradientTexture(InProjector->GradientTexture)
,	ProjectedBitmap(FindBitmap(InProjector->ProjTexture))
	// The console draws every projector without the surface below it, whatever the map says here.
	// OD-Prism asks for PB_Add, which has no meaning for a surface and turned its walls black.
,	MaterialBlendingOp(PB_None)
,	FrameBufferBlendingOp(InProjector->FrameBufferBlendingOp)
,	ProjectorFlags(0)
,	Matrix(InProjector->Matrix)
,	GradientMatrix(InProjector->GradientMatrix)
,	BoundingBoxCenter(InProjector->Box.GetCenter())
,	BoundingBoxExtent(InProjector->Box.GetExtent())
{
	appMemcpy(FrustumPlanes, InProjector->FrustumPlanes, sizeof(FrustumPlanes));

	if (InProjector->FOV)
		ProjectorFlags |= PRF_Projected;
	if (InProjector->bProjectOnUnlit)
		ProjectorFlags |= PRF_ProjectOnUnlit;
	if (InProjector->bGradient && GradientTexture)
		ProjectorFlags |= PRF_Gradient;
	if (InProjector->bProjectOnAlpha)
		ProjectorFlags |= PRF_ProjectOnAlpha;
	if (InProjector->bProjectOnBackfaces)
		ProjectorFlags |= PRF_ProjectOnBackfaces;

	if (Material && !ProjectedBitmap)
		debugf(NAME_Warning, TEXT("%s projects %s, which has no picture in it"), Projector->GetFullName(), Material->GetFullName());
}

void FProjectorRenderInfo::RemoveReference()
{
	if (--ReferenceCount == 0)
	{
		appPointerClear(appPointerIndex(this));
		delete this;
	}
}

UBOOL FProjectorRenderInfo::Render(DOUBLE Now)
{
	if (Expires != 0)
	{
		const auto IsWanted = []
		{
			const UClient* Client = UTexture::__Client;
			return Client->Decals && Client->Projectors && Client->Engine->GRenDev->SupportsZBIAS;
		};
		const UBOOL Unseen = LastRenderTime != 0 && Now - LastRenderTime > UnseenTime;
		if (Expires <= Now || Unseen || !IsWanted())
		{
			RemoveReference();
			return 0;
		}
	}
	LastRenderTime = Now;
	return 1;
}

UMaterial* FProjectorRenderInfo::GetMaterial(FSceneNode* SceneNode, UMaterial* BaseMaterial)
{
	guard(FProjectorRenderInfo::GetMaterial);
	DECLARE_STATIC_UOBJECT(UProjectorMaterial, Result, {});

	const UShader* Shader = Cast<UShader>(BaseMaterial);
	const UFinalBlend* Blend = Cast<UFinalBlend>(BaseMaterial);
	Result->bTwoSided = Shader ? Shader->TwoSided : Blend ? Blend->TwoSided : 0;

	Result->Projected = Material;
	Result->BaseMaterial = BaseMaterial;
	Result->BaseMaterialBlending = MaterialBlendingOp;
	Result->FrameBufferBlending = FrameBufferBlendingOp;
	Result->Matrix = Matrix;
	Result->Gradient = GradientTexture;
	Result->GradientMatrix = GradientMatrix;
	Result->bProjected = (ProjectorFlags & PRF_Projected) != 0;
	Result->bProjectOnUnlit = (ProjectorFlags & PRF_ProjectOnUnlit) != 0;
	Result->bGradient = (ProjectorFlags & PRF_Gradient) != 0;
	Result->bProjectOnAlpha = (ProjectorFlags & PRF_ProjectOnAlpha) != 0;
	Result->bProjectOnBackfaces = (ProjectorFlags & PRF_ProjectOnBackfaces) != 0;
	Result->bStaticProjector = 0;
	return Result;

	unguard;
}

FStaticProjectorInfo* FStaticProjectorInfo::RemoveRef()
{
	check(RefCount > 0);
	if (--RefCount)
		return this;
	delete this;
	return NULL;
}

void RemoveExpiredProjections(TArray<FStaticProjectorInfo*>& List, DOUBLE Now)
{
	for (INT Index = List.Num() - 1; Index >= 0; --Index)
	{
		if (!List(Index)->RenderInfo->Render(Now))
		{
			List(Index)->RemoveRef();
			List.Remove(Index);
		}
	}
}

FMultiMaterialProjectorInfo::FMultiMaterialProjectorInfo(UMaterial* BaseMaterial, UBOOL bEnableFrustumClip)
{
	for (INT Type = 0; Type < PB_MAX; ++Type)
	{
		UProjectorMultiMaterial* Material = GetMaterial((EProjectorBlending)Type);
		Material->bFrustumClipPixels = bEnableFrustumClip;
		Material->BaseMaterial = BaseMaterial;
		Material->RenderEntries.Reset();
	}
}

UProjectorMultiMaterial* FMultiMaterialProjectorInfo::GetMaterial(EProjectorBlending Type)
{
	DECLARE_STATIC_UOBJECT_ARRAY(UProjectorMultiMaterial, Materials, PB_MAX,
	{
		for (INT Index = 0; Index < PB_MAX; ++Index)
			Materials[Index]->FrameBufferBlending = Index;
	});
	return Materials[Type];
}

void FMultiMaterialProjectorInfo::AddProjectorEntry(FProjectorRenderInfo* RenderInfo)
{
	if (RenderInfo->Projector)
		GetMaterial((EProjectorBlending)RenderInfo->FrameBufferBlendingOp)->RenderEntries.AddItem(RenderInfo);
}

// A stored corner takes 16 bytes on the console and 40 on the PC.
template<INT Floats> struct TStoredCorner
{
	FLOAT Values[Floats];

	friend FArchive& operator<<(FArchive& Ar, TStoredCorner& Corner)
	{
		for (FLOAT& Value : Corner.Values)
			Ar << Value;
		return Ar;
	}
};

void UStaticProjectorClippedPrim::Serialize(FArchive& Ar)
{
	guard(UStaticProjectorClippedPrim::Serialize);
	Super::Serialize(Ar);

	if (IsXboxPackage(Ar))
	{
		UBOOL Elsewhere = 0;		// In a resource file of its own.
		Ar << Elsewhere;
		if (!Elsewhere)
		{
			TArray<TStoredCorner<4>> Corners;
			Ar << Corners;
		}
	}
	else
	{
		TArray<TStoredCorner<10>> Corners;
		Ar << Corners;
	}

	INT Revision = 0;
	TArray<TStoredCorner<2>> Places;
	TArray<_WORD> Indices;
	UMaterial* Material = NULL;
	Ar << Revision << Places << Revision << Indices << Revision << Material;

	unguard;
}
