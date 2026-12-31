// The life of an actor and what it looks like: loading, undoing in the editor, size, picture, light of the surroundings.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "LipSync.h"
#ifdef WITH_BULLET
#include "RigidPhysics.h"
#endif

/*-----------------------------------------------------------------------------
	Life.
-----------------------------------------------------------------------------*/

template<class T> static void FreeRenderData(INT& Index)
{
	if (!Index)
		return;
	delete (T*)appPointerFromIndex(Index);
	appPointerClear(Index);
	Index = 0;
}

void AActor::Destroy()
{
	guard(AActor::Destroy);
	while (Projectors.Num())
		Projectors.Pop()->RemoveReference();
	for (INT Index = 0; Index < StaticMeshProjectors.Num(); ++Index)
	{
		StaticMeshProjectors(Index)->RenderInfo->RemoveReference();
		StaticMeshProjectors(Index)->RemoveRef();
	}
	StaticMeshProjectors.Empty();
	FreeRenderData<FDynamicLight>(LightRenderData);
	FreeRenderData<FDynamicActor>(ActorRenderData);
	LipSyncForget(this);
#ifdef WITH_BULLET
	RigidPhysicsForget(this);
#endif

	if (IsInOctree())
	{
		if (XLevel && XLevel->Hash)
			XLevel->Hash->RemoveActor(this);
		else
			debugf(TEXT("%s is destroyed while it is in an octree that nobody knows"), GetName());
	}
	if (bStatic && XLevel)
	{
		// The leaves of the level know the static actors that they show.
		for (INT Leaf = 0; Leaf < XLevel->LeafRenderInfo.Num(); ++Leaf)
			XLevel->LeafRenderInfo(Leaf).RenderActors.RemoveItem(this);
	}
	UObject::Destroy();
	unguard;
}

void AActor::Serialize(FArchive& Ar)
{
	guard(AActor::Serialize);
	Super::Serialize(Ar);
	if (!Ar.IsLoading() && !Ar.IsSaving())
		Ar << Projectors << StaticMeshProjectors;
	unguard;
}

void AActor::PostLoad()
{
	guard(AActor::PostLoad);
	Super::PostLoad();
	if (GetClass()->ClassFlags & CLASS_Localized)
		LoadLocalized();
	if (Brush)
	{
		Brush->SetFlags(RF_Transactional);
		if (Brush->Polys)
			Brush->Polys->SetFlags(RF_Transactional);
	}
	for (INT Index = Attached.Num() - 1; Index >= 0; --Index)
		if (!Attached(Index) || Attached(Index)->Base != this)
			Attached.Remove(Index);
	unguard;
}

// The scripts of a level run from its begin to its end.
void AActor::ProcessEvent(UFunction* Function, void* Parms, void* Result)
{
	if (Level->bBegunPlay && !GIsGarbageCollecting)
		Super::ProcessEvent(Function, Parms, Result);
}

/*-----------------------------------------------------------------------------
	Changes in the editor.
-----------------------------------------------------------------------------*/

void AActor::PostEditChange()
{
	guard(AActor::PostEditChange);
	Super::PostEditChange();
	Attached.RemoveItem(NULL);
	if (GIsEditor)
		bLightChanged = 1;
	ClearRenderData();
	unguard;
}

// An undo brings back all members at once. The octree has to let go of the actor before, because it finds it by them.
void AActor::PreEditUndo()
{
	if (bCollideActors && GetLevel() && GetLevel()->Hash)
		GetLevel()->Hash->RemoveActor(this);
}

void AActor::PostEditUndo()
{
	ClearOctreeData();
	if (bCollideActors && GetLevel() && GetLevel()->Hash)
		GetLevel()->Hash->AddActor(this);
}

// Only for an actor that is certainly in no octree. In all other cases the octree has to remove it.
void AActor::ClearOctreeData()
{
	OctreeNodes.Empty();
}

/*-----------------------------------------------------------------------------
	Shape and size.
-----------------------------------------------------------------------------*/

namespace
{

// The octree finds an actor by its place and size. While they change, the actor is taken out of it.
class FOutsideOctree
{
public:
	explicit FOutsideOctree(AActor* InActor) : Actor(InActor)
	{
		if (FCollisionHashBase* const Hash = FindHash())
			Hash->RemoveActor(Actor);
	}
	~FOutsideOctree()
	{
		if (FCollisionHashBase* const Hash = FindHash())
			Hash->AddActor(Actor);
	}

private:
	FCollisionHashBase* FindHash() const
	{
		return Actor->bCollideActors && Actor->GetLevel() ? Actor->GetLevel()->Hash : NULL;
	}
	AActor* Actor;
};

} // namespace

void AActor::SetCollisionSize(FLOAT NewRadius, FLOAT NewHeight)
{
	guard(AActor::SetCollisionSize);
	{
		FOutsideOctree Outside(this);
		CollisionRadius = NewRadius;
		CollisionHeight = NewHeight;
	}
	bNetDirty = 1;
	unguard;
}

void AActor::SetDrawScale(FLOAT NewScale)
{
	guard(AActor::SetDrawScale);
	if (NewScale == DrawScale)
		return;
	{
		FOutsideOctree Outside(this);
		DrawScale = NewScale;
	}
	bNetDirty = 1;
	ClearRenderData();
	eventDrawScaleChanged();
	unguard;
}

void AActor::SetDrawScale3D(FVector NewScale3D)
{
	guard(AActor::SetDrawScale3D);
	if (NewScale3D == DrawScale3D)
		return;
	{
		FOutsideOctree Outside(this);
		DrawScale3D = NewScale3D;
	}
	bNetDirty = 1;
	ClearRenderData();
	eventDrawScale3DChanged();
	unguard;
}

void AActor::SetStaticMesh(UStaticMesh* NewStaticMesh)
{
	guard(AActor::SetStaticMesh);
	if (NewStaticMesh == StaticMesh)
		return;
	{
		FOutsideOctree Outside(this);
		StaticMesh = NewStaticMesh;
	}
	bNetDirty = 1;
	bSkinsChanged = 1;
	ClearRenderData();
	unguard;
}

void AActor::SetDrawType(EDrawType NewDrawType)
{
	guard(AActor::SetDrawType);
	{
		FOutsideOctree Outside(this);
		DrawType = NewDrawType;
	}
	bNetDirty = 1;
	bSkinsChanged = 1;
	ClearRenderData();
	unguard;
}

// What is used for the collision of the actor.
UPrimitive* AActor::GetPrimitive()
{
	if (Mesh)
		return Mesh;
	if (StaticMesh)
		return StaticMesh;
	if (AntiPortal)
		return AntiPortal;
	return GetLevel()->Engine ? GetLevel()->Engine->Cylinder : NULL;
}

UPrimitive* ABrush::GetPrimitive()
{
	if (Brush)
		return Brush;
	return GetLevel()->Engine ? GetLevel()->Engine->Cylinder : NULL;
}

void ABrush::InitPosRotScale()
{
	guard(ABrush::InitPosRotScale);
	check(Brush);
	MainScale = PostScale = GMath.UnitScale;
	Location = PrePivot = FVector(0, 0, 0);
	Rotation = FRotator(0, 0, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	Materials.
-----------------------------------------------------------------------------*/

UMaterial* AActor::GetSkin(INT Index)
{
	return Index < Skins.Num() ? Skins(Index) : NULL;
}

// Fills the list of skins with the materials that the mesh brings along, so single ones can be replaced.
void AActor::CopyMaterialsToSkins(UBOOL bSetDefault)
{
	guard(AActor::CopyMaterialsToSkins);
	ULodMesh* const Animated = IsDTMesh() ? (ULodMesh*)Mesh : NULL;
	UStaticMesh* const Rigid = DrawType == DT_StaticMesh ? StaticMesh : NULL;
	if (!Animated && !Rigid)
		return;

	const INT Count = Animated ? Animated->Materials.Num() : Rigid->Materials.Num();
	Skins.Empty();
	Skins.AddZeroed(Count);
	for (INT Index = 0; Index < Count; ++Index)
		Skins(Index) = Animated ? Animated->Materials(Index) : Rigid->GetSkin(this, Index);
	if (bSetDefault)
		GetClass()->GetDefaultActor()->Skins = Skins;
	unguard;
}

/*-----------------------------------------------------------------------------
	Animation.
-----------------------------------------------------------------------------*/

UBOOL AActor::IsAnimating(INT Channel) const
{
	return IsDTMesh() && Mesh && Mesh->MeshGetInstance(this)->IsAnimating(Channel);
}

void AActor::UpdateAnimation(FLOAT DeltaSeconds)
{
	if (Mesh && !bMirrorAnimFromOwner)
		Mesh->MeshGetInstance(this)->UpdateAnimation(DeltaSeconds);
}

void AActor::NotifyAnimEnd(INT Channel)
{
	eventAnimEnd(Channel);
}

/*-----------------------------------------------------------------------------
	What the renderer keeps about an actor.
-----------------------------------------------------------------------------*/

static const FLOAT RoomToMove = 128.f;		// The actor may go so far before its leaves are looked for again.

static bool Contains(const FBox& Outer, const FBox& Inner)
{
	return Outer.IsValid() && FPointBoxIntersection(Inner.Min, Outer) && FPointBoxIntersection(Inner.Max, Outer);
}

void AActor::ClearRenderData()
{
	++RenderRevision;
	if (GIsEditor || !AntiPortal)
		return;
	for (INT Index = 0; Index < Leaves.Num(); ++Index)
		XLevel->ZoneRenderInfo(XLevel->Model->Leaves(Leaves(Index)).iZone).AntiPortals.RemoveItem(this);
}

// Finds the leaves of the level in which the actor may be seen for a while.
void AActor::FindLeaves(FDynamicActor* Data)
{
	Data->PredictedBox = Data->BoundingBox;
	if (Physics == PHYS_Rotating)
	{
		FVector Center, Extent;
		Data->BoundingBox.GetCenterAndExtents(Center, Extent);
		Data->PredictedBox.Min = Data->PredictedBox.Max = Center;
		Data->PredictedBox = Data->PredictedBox.ExpandBy(Extent.Size() * 1.2f);
	}
	else if (Physics != PHYS_None)
	{
		Data->PredictedBox = Data->BoundingBox.ExpandBy(RoomToMove);
	}

	Leaves.Reset();
	XLevel->Model->BoxLeaves(Leaves, Data->PredictedBox);
	if (ForcedVisibilityZoneTag == NAME_None)
		return;
	for (INT Index = Leaves.Num() - 1; Index >= 0; --Index)
		if (XLevel->GetZoneActor(XLevel->Model->Leaves(Leaves(Index)).iZone)->Tag != ForcedVisibilityZoneTag)
			Leaves.Remove(Index);
}

void AActor::UpdateRenderData()
{
	guard(AActor::UpdateRenderData);
	FUNC_CLOCK(UpRenCyc, GStats.DWORDStats(GEngineStats.STATS_Game_UpdateRenderData));
	if (bDeleteMe)
		return;		// A touch during the move has destroyed it.

	FDynamicActor* const Data = (FDynamicActor*)appPointerFromIndex(ActorRenderData);
	Data->Update();
	Data->Revision = RenderRevision;

	const bool bMoved = GIsEditor || !Contains(Data->PredictedBox, Data->BoundingBox);
	if (bMoved)
		FindLeaves(Data);

	AActor* const Lit = GetAmbientLightingActor();
	if (bUnlit)
	{
		Data->AmbientColor = FColor(255, 255, 255, 0);
		if (bMoved)
			Data->AmbientVector = FVector(0, 0, 0);
	}
	else if (Lit != this)
	{
		// It has the light of what carries it.
		const FDynamicActor* const Carrier = Lit->GetActorRenderData();
		Data->AmbientColor = Carrier->AmbientColor;
		Data->AmbientVector = Carrier->AmbientVector;
	}
	else
	{
		if (bMoved)
		{
			// The brightest of the zones in which it is.
			FVector Brightest(0, 0, 0);
			for (INT Index = 0; Index < Leaves.Num(); ++Index)
			{
				const FVector& Zone = XLevel->GetZoneActor(XLevel->Model->Leaves(Leaves(Index)).iZone)->AmbientVector;
				Brightest = FVector(Max(Brightest.X, Zone.X), Max(Brightest.Y, Zone.Y), Max(Brightest.Z, Zone.Z));
			}
			Data->AmbientVector = Brightest;
		}
		// The highest glow pulses.
		const FLOAT Glow = AmbientGlow == 255 ? 0.25f + 0.2f * appSin(8.0f * Level->TimeSeconds) : (FLOAT)(AmbientGlow / 255.0);
		Data->AmbientColor = FColor(Data->AmbientVector + FVector(Glow, Glow, Glow));
	}

	if (!GIsEditor && DrawType == DT_AntiPortal && AntiPortal)
		for (INT Index = 0; Index < Leaves.Num(); ++Index)
			XLevel->ZoneRenderInfo(XLevel->Model->Leaves(Leaves(Index)).iZone).AntiPortals.AddUniqueItem(this);
	unguardf((TEXT("%s"), GetFullName()));
}
