// The level object: creation, saving, collision and the data for drawing.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#ifdef WITH_BULLET
#include "RigidPhysics.h"
#endif
#include "UnNet.h"

IMPLEMENT_CLASS(ULevelBase);
IMPLEMENT_CLASS(ULevel);

extern FCoronaRender GCoronaRender;

/*-----------------------------------------------------------------------------
	ULevelBase.
-----------------------------------------------------------------------------*/

ULevelBase::ULevelBase(UEngine* InEngine, const FURL& InURL)
:	Actors(this)
,	Engine(InEngine)
,	URL(InURL)
,	DemoRecDriver(NULL)
{
}

void ULevelBase::Serialize(FArchive& Ar)
{
	guard(ULevelBase::Serialize);
	Super::Serialize(Ar);
	if (Ar.IsTrans())
		Ar << Actors;
	else
	{
		// The list is stored with its length twice.
		INT Num = Actors.Num();
		INT Max = Num;
		Actors.CountBytes(Ar);
		Ar << Num << Max;
		if (Ar.IsLoading())
		{
			Actors.Empty(Num);
			Actors.Add(Num);
		}
		for (INT Index = 0; Index < Actors.Num(); ++Index)
			Ar << Actors(Index);
	}

	Ar << URL;
	if (!Ar.IsLoading() && !Ar.IsSaving())
		Ar << NetDriver << DemoRecDriver;
	unguard;
}

void ULevelBase::Destroy()
{
	guard(ULevelBase::Destroy);
	delete NetDriver;
	NetDriver = NULL;
	delete DemoRecDriver;
	DemoRecDriver = NULL;
	Super::Destroy();
	unguard;
}

void ULevelBase::NotifyProgress(const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds)
{
	Engine->SetProgress(Str1, Str2, Seconds);
}

/*-----------------------------------------------------------------------------
	Creation, saving and the end.
-----------------------------------------------------------------------------*/

// An empty level: only the settings, the brush for building and the default physics volume.
ULevel::ULevel(UEngine* InEngine, UBOOL RootOutside)
:	ULevelBase(InEngine)
{
	guard(ULevel::ULevel);
	SetFlags(RF_Transactional);
	Model = new(GetOuter()) UModel(NULL, RootOutside);
	Model->SetFlags(RF_Transactional);

	SpawnActor(ALevelInfo::StaticClass());
	check(GetLevelInfo());

	const DWORD BrushFlags = RF_NotForClient | RF_NotForServer | RF_Transactional;
	ABrush* const Builder = SpawnBrush();
	check(Builder == Actors(1));
	Builder->Brush = new(GetOuter(), TEXT("Brush")) UModel(Builder, 1);
	Builder->SetFlags(BrushFlags);
	Builder->Brush->SetFlags(BrushFlags);

	GetLevelInfo()->GetDefaultPhysicsVolume();
	GScriptEntryTag = GScriptCycles = FinishedPrecaching = 0;
	unguard;
}

void ULevel::Serialize(FArchive& Ar)
{
	guard(ULevel::Serialize);
	Super::Serialize(Ar);

	// The time is only written. A loaded level starts at zero.
	FLOAT Seconds = TimeSeconds;
	Ar << Model << Seconds << FirstDeleted;
	for (INT Index = 0; Index < NUM_LEVEL_TEXT_BLOCKS; ++Index)
		Ar << TextBlocks[Index];
	Ar << TravelInfo;
	if (Model && !Ar.IsTrans())
		Ar.Preload(Model);
	unguard;
}

void ULevel::PostLoad()
{
	guard(ULevel::PostLoad);
	Super::PostLoad();
	for (TObjectIterator<AActor> Actor; Actor; ++Actor)
	{
		if (Actor->GetOuter() != GetOuter())
			continue;
		const APlayerController* const Camera = Cast<APlayerController>(*Actor);
		if (!Camera || !(Camera->ShowFlags & SHOW_EdViewport))
			Actor->XLevel = this;
	}
	Model->BuildRenderData();
	unguard;
}

void ULevel::Destroy()
{
	guard(ULevel::Destroy);

	// Actors may still try to leave the hash.
	FCollisionHashBase* const OldHash = Hash;
	Hash = NULL;
	delete OldHash;

	for (INT Index = 0; Index < DynamicProjectors.Num(); ++Index)
		DynamicProjectors(Index)->RemoveReference();
#ifdef WITH_BULLET
	RigidPhysicsForget(this);
#endif
	GCoronaRender.Reset();
	Super::Destroy();
	unguard;
}

void ULevel::Modify(UBOOL DoTransArrays)
{
	UObject::Modify();
	Model->Modify();
}

void ULevel::ShrinkLevel()
{
	Model->ShrinkModel();
}

/*-----------------------------------------------------------------------------
	Collision.
-----------------------------------------------------------------------------*/

// Switches the collision between actors on or off. bFastClear leaves the actors as they are, for the end of a level.
void ULevel::SetActorCollision(UBOOL bCollision, UBOOL bFastClear)
{
	guard(ULevel::SetActorCollision);
	if (GIsEditor)
	{
		// Only one default volume is needed. Old maps have been saved with more.
		for (INT Index = 0; Index < Actors.Num(); ++Index)
		{
			ADefaultPhysicsVolume* const Volume = Cast<ADefaultPhysicsVolume>(Actors(Index));
			if (Volume && Volume != GetLevelInfo()->GetDefaultPhysicsVolume())
				DestroyActor(Volume);
		}
	}

	if ((Hash != NULL) == (bCollision != 0))
		return;
	if (bCollision)
		Hash = GNewCollisionHash();
	if (bCollision || !bFastClear)
	{
		for (INT Index = 0; Index < Actors.Num(); ++Index)
		{
			if (!Actors(Index) || !Actors(Index)->bCollideActors)
				continue;
			if (bCollision)
				Hash->AddActor(Actors(Index));
			else
				Hash->RemoveActor(Actors(Index));
		}
	}
	if (!bCollision)
	{
		delete Hash;
		Hash = NULL;
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Data for drawing.
-----------------------------------------------------------------------------*/

void ULevel::BuildRenderData()
{
	guard(ULevel::BuildRenderData);
	UpdateTerrainArrays();
	for (INT Index = 0; Index < Model->NumZones; ++Index)
	{
		AZoneInfo* const Zone = GetZoneActor(Index);
		Zone->AmbientVector = FGetHSV(Zone->AmbientHue, Zone->AmbientSaturation, Zone->AmbientBrightness);
	}

	if (!GIsEditor)
	{
		for (INT Index = 0; Index < Model->Leaves.Num(); ++Index)
			new(LeafRenderInfo) FLeafRenderInfo;
		for (INT Index = 0; Index < Model->NumZones; ++Index)
			new(ZoneRenderInfo) FZoneRenderInfo;
		for (INT Index = 0; Index < Actors.Num(); ++Index)
		{
			AActor* const Actor = Actors(Index);
			if (!Actor || !Actor->bStatic)
				continue;
			Actor->GetActorRenderData();
			for (INT Leaf = 0; Leaf < Actor->Leaves.Num(); ++Leaf)
				LeafRenderInfo(Actor->Leaves(Leaf)).RenderActors.AddItem(Actor);
		}
		BuildStaticMeshBatches();
	}
	BuiltRenderData = 1;
	unguard;
}

// Joins static meshes, all if the settings say so, else only those that the author of the map has chosen.
void ULevel::BuildStaticMeshBatches()
{
	guard(ULevel::BuildStaticMeshBatches);
	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (!Actor || !Actor->bStatic || Actor->bHidden || Actor->DrawType != DT_StaticMesh || !Actor->StaticMesh || Actor->Projectors.Num())
			continue;
		const AStaticMeshActor* const Mesh = Cast<AStaticMeshActor>(Actor);
		if (Engine->UseStaticMeshBatching || (Mesh && Mesh->bManualBatching))
			AddToBatches(Actor);
	}

	INT VertexBytes = 0;
	INT IndexBytes = 0;
	for (INT Index = 0; Index < StaticMeshBatches.Num(); ++Index)
	{
		// The list does not grow any more, so now the addresses are final.
		FStaticMeshBatch& Batch = StaticMeshBatches(Index);
		Batch.Vertices.Batch = Batch.Indices.Batch = &Batch;
		VertexBytes += Batch.Vertices.Size;
		IndexBytes += Batch.Indices.Size;
	}
	debugf(TEXT("Joined static meshes: %i bytes of vertices, %i bytes of indices"), VertexBytes, IndexBytes);
	unguard;
}

void ULevel::AddToBatches(AActor* Actor)
{
	const INT MaxVertexBytes = 512 * 1024;
	for (INT Section = 0; Section < Actor->StaticMesh->Sections.Num(); ++Section)
	{
		UMaterial* const Material = Actor->StaticMesh->GetSkin(Actor, Section);
		INT Index = 0;
		for (; Index < StaticMeshBatches.Num(); ++Index)
		{
			const FStaticMeshBatch& Batch = StaticMeshBatches(Index);
			if (Batch.Material == Material && !(Actor->bDisableSorting && Batch.Sorted) && Batch.Vertices.Size < MaxVertexBytes)
				break;
		}
		if (Index == StaticMeshBatches.Num())
			new(StaticMeshBatches) FStaticMeshBatch(Material, Actor->bDisableSorting);

		FBatchReference Reference;
		Reference.BatchIndex = Index;
		Reference.ElementIndex = StaticMeshBatches(Index).AddElement(Actor, Section);
		Actor->StaticSectionBatches.AddItem(Reference);
	}
}

// Tells each zone which terrains lie in it.
void ULevel::UpdateTerrainArrays()
{
	guard(ULevel::UpdateTerrainArrays);
	if (!Model)
		return;
	for (INT Index = 0; Index < ARRAY_COUNT(Model->Zones); ++Index)
		if (Model->Zones[Index].ZoneActor)
			Model->Zones[Index].ZoneActor->Terrains.Empty();
	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		ATerrainInfo* const Terrain = Cast<ATerrainInfo>(Actors(Index));
		if (Terrain && !Terrain->bDeleteMe)
		{
			Terrain->SetZone(1, 0);
			Terrain->Region.Zone->Terrains.AddUniqueItem(Terrain);
		}
	}

	// The level itself stands for all places outside of the zones. Nothing is drawn there.
	if (ALevelInfo* const Info = GetLevelInfo())
		Info->Terrains.Empty();
	unguard;
}

/*-----------------------------------------------------------------------------
	Level of detail.
-----------------------------------------------------------------------------*/

void ULevel::DetailChange(EDetailMode NewDetailMode)
{
	guard(ULevel::DetailChange);
	GCoronaRender.Reset();

	// The script destroys the actors that are too much for this level of detail.
	GetLevelInfo()->eventLevelDetailChange(NewDetailMode, 0);
	CleanupDestroyed(1);
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (Actors(Index) && !Actors(Index)->bDeleteMe)
			Actors(Index)->StaticFilterState = FS_Maybe;
	unguard;
}

void ULevel::ForceDetailLevel(EDetailMode NewDetailMode)
{
	guard(ULevel::ForceDetailLevel);
	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (Actor && !Actor->bDeleteMe && Actor->DetailLevel != NewDetailMode)
		{
			Actor->DetailLevel = NewDetailMode;
			Actor->StaticFilterState = FS_Maybe;
		}
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Clock.
-----------------------------------------------------------------------------*/

void ULevel::UpdateTime(ALevelInfo* Info)
{
	appSystemTime(Info->Year, Info->Month, Info->DayOfWeek, Info->Day, Info->Hour, Info->Minute, Info->Second, Info->Millisecond);
}
