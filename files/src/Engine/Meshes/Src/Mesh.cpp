// Meshes that move: instances for actors, movements, and what is in the packages.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UMesh)
IMPLEMENT_CLASS(UMeshInstance)
IMPLEMENT_CLASS(ULodMesh)
IMPLEMENT_CLASS(ULodMeshInstance)

void UMesh::Serialize(FArchive& Ar)
{
	guard(UMesh::Serialize);
	Super::Serialize(Ar);
	if (!Ar.IsPersistent())
		Ar << DefMeshInstance;
	unguardobj;
}

UMeshInstance* UMesh::MeshGetInstance(const AActor* Actor)
{
	guard(UMesh::MeshGetInstance);
	UMeshInstance** Slot = &DefMeshInstance;
	if (Actor && !Actor->bDeleteMe)
	{
		UMeshInstance*& Own = const_cast<AActor*>(Actor)->MeshInstance;
		if (Own && Own->GetActor() == Actor && Own->GetMesh() == this)
			return Own;

		// One that calls a script right now deletes itself later.
		if (Own && (Own->GetStatus() & MINST_InUse))
			Own->SetStatus(MINST_DeleteMe);
		else
			delete Own;
		Slot = &Own;
	}
	else if (DefMeshInstance)
		return DefMeshInstance;
	else
		Actor = NULL;

	UClass* Class = MeshGetInstanceClass();
	if (!Class)
		Class = UMeshInstance::StaticClass();
	*Slot = (UMeshInstance*)StaticConstructObject(Class, GetOuter(), NAME_None, RF_Transient | RF_Public | RF_Standalone, Class->GetDefaultObject());
	(*Slot)->SetMesh(this);
	(*Slot)->SetActor(const_cast<AActor*>(Actor));
	return *Slot;
	unguard;
}

// =====================================================================================================================
//  Movements
// =====================================================================================================================

FArchive& operator<<(FArchive& Ar, FMeshAnimNotify& N)
{
	Ar << N.Time;
	if (Ar.LicenseeVer() != XBOX_PACKAGE_FORMAT)
		Ar << N.Function;
	return Ar << N.NotifyObject;
}

FArchive& operator<<(FArchive& Ar, FMeshAnimSeq& S)
{
	if (Ar.Ver() >= 115)
		Ar << S.Bookmark;
	else
		S.Bookmark = 0;
	return Ar << S.Name << S.Groups << S.StartFrame << S.NumFrames << S.Notifys << S.Rate;
}

void FMeshAnimSeq::UpdateOldNotifies(UObject* Outer)
{
	guard(FMeshAnimSeq::UpdateOldNotifies);
	for (INT Index = 0; Index < Notifys.Num(); ++Index)
	{
		FMeshAnimNotify& Notify = Notifys(Index);
		if (Notify.Function == NAME_None)
			continue;
		UAnimNotify_Script* const Script = ConstructObject<UAnimNotify_Script>(UAnimNotify_Script::StaticClass(), Outer, NAME_None, RF_Public);
		Script->NotifyName = Notify.Function;
		Notify.NotifyObject = Script;
		Notify.Function = NAME_None;
	}
	unguard;
}

// =====================================================================================================================
//  Meshes with levels of detail
// =====================================================================================================================

INT FAnimMeshVertexStream::GetComponents(FVertexComponent* Components)
{
	Components[0].Type = CT_Float3;
	Components[0].Function = FVF_Position;
	Components[1].Type = CT_Float3;
	Components[1].Function = FVF_Normal;
	Components[2].Type = CT_Float2;
	Components[2].Function = FVF_TexCoord0;
	return 3;
}

UClass* ULodMesh::MeshGetInstanceClass()
{
	return ULodMeshInstance::StaticClass();
}

UMaterial* ULodMesh::GetSkin(AActor* Owner, INT Index)
{
	UMaterial* const Skin = Owner->GetSkin(Index);
	return Skin ? Skin : Materials(Index);
}

void ULodMesh::Serialize(FArchive& Ar)
{
	guard(ULodMesh::Serialize);
	Super::Serialize(Ar);
	if (Ar.IsSaving())
		InternalVersion = LODMESH_VERSION;
	Ar << InternalVersion;
	if (Ar.IsLoading() && InternalVersion < 2)
		appThrowf(TEXT("%s is from a version of the engine that is too old"), GetPathName());

	Ar << ModelVerts << Verts << Materials << Scale << Origin << RotOrigin;
	Ar << FaceLevel << Faces << CollapseWedgeThus << Wedges << MeshMaterials;
	Ar << MeshScaleMax << LODHysteresis << LODStrength << LODMinVerts << LODMorph << LODZDisplace;
	if (InternalVersion >= 3)
		Ar << bImpostorPresent << ImpostorProps;
	if (InternalVersion >= 4)
		Ar << SkinTesselationFactor;
	unguardobj;
}

UMaterial* ULodMeshInstance::GetMaterial(INT Index, AActor* Owner)
{
	const TArray<UMaterial*>& Own = OurMesh->Materials;
	if (UMaterial* const Skin = Owner ? Owner->GetSkin(Index) : NULL)
		return Skin;
	if (Index > 0 && Index < Own.Num())
		return Own(Index);
	if (Owner && Owner->Skins.Num())
		return Owner->Skins(0);
	return Own.Num() ? Own(0) : NULL;
}
