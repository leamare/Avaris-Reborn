// Sequences of animation sets and the parts of skeletal meshes, for the window of assets.
#include "AnimationTools.h"
#include "SkeletalImport.h"

// Parts of the package that are still on the disc would be written back as they are in memory: not at all.
static void Prepare(UObject* Asset)
{
	guard(PrepareAnimation);
	UPackage* const Package = GetAssetPackage(Asset);
	LoadRest(Package);
	UObject::ResetLoaders(Package, 0, 1);
	MarkChanged(Asset);
	unguard;
}

// Meshes that play the set look for its sequences again.
static void RefreshInstances(const UMeshAnimation* Animation)
{
	for (TObjectIterator<USkeletalMeshInstance> It; It; ++It)
		for (INT Index = 0; Index < It->AnimLinkups.Num(); ++Index)
			if (It->AnimLinkups(Index).Anim == Animation)
			{
				It->ActualizeAnimLinkups();
				break;
			}
}

/*-----------------------------------------------------------------------------
	Sequences.
-----------------------------------------------------------------------------*/

void LinkAnimation(USkeletalMesh* Mesh, UMeshAnimation* Animation)
{
	guard(LinkAnimation);
	Mesh->DefaultAnim = Animation;
	MarkChanged(Mesh);
	if (USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(Mesh->MeshGetInstance(NULL)))
	{
		Instance->ClearSkelAnims();
		if (Animation)
			Instance->SetSkelAnim(Animation, NULL);
	}
	unguard;
}

void DeleteSequence(UMeshAnimation* Animation, FName Sequence)
{
	guard(DeleteSequence);
	Prepare(Animation);
	const INT Index = Animation->FindSequence(Sequence);
	if (Index == INDEX_NONE)
		return;
	if (Index < Animation->Moves.Num())
		Animation->Moves.Remove(Index);
	Animation->AnimSeqs.Remove(Index);
	RefreshInstances(Animation);
	unguard;
}

UBOOL RenameSequence(UMeshAnimation* Animation, FName Sequence, FName NewName)
{
	guard(RenameSequence);
	const INT Index = Animation->FindSequence(Sequence);
	if (Index == INDEX_NONE || NewName == NAME_None || (NewName != Sequence && Animation->FindSequence(NewName) != INDEX_NONE))
		return 0;
	Animation->AnimSeqs(Index).Name = NewName;
	MarkChanged(Animation);
	RefreshInstances(Animation);
	return 1;
	unguard;
}

INT MergeAnimations(UMeshAnimation* Into, UMeshAnimation* From, USkeletalMesh* Mesh, UBOOL bReplace)
{
	guard(MergeAnimations);
	if (Into == From || From->AnimSeqs.Num() != From->Moves.Num())
		return 0;
	Prepare(Into);
	From->ConformBones(Into, Mesh);
	Into->ConformMoves(From, Mesh);
	INT Count = 0;
	for (INT Index = 0; Index < From->AnimSeqs.Num(); ++Index)
	{
		INT Place = Into->FindSequence(From->AnimSeqs(Index).Name);
		if (Place != INDEX_NONE && !bReplace)
			continue;
		if (Place == INDEX_NONE)
		{
			Place = Into->AnimSeqs.Num();
			new(Into->AnimSeqs) FMeshAnimSeq;
			new(Into->Moves) MotionChunk;
		}
		Into->AnimSeqs(Place) = From->AnimSeqs(Index);
		Into->Moves(Place) = From->Moves(Index);
		// They would be lost together with the other set.
		for (INT Event = 0; Event < Into->AnimSeqs(Place).Notifys.Num(); ++Event)
			if (UAnimNotify*& Object = Into->AnimSeqs(Place).Notifys(Event).NotifyObject)
				Object = (UAnimNotify*)UObject::StaticConstructObject(Object->GetClass(), Into, NAME_None, RF_Public, Object);
		++Count;
	}
	if (Count)
		Into->RefBones = From->RefBones;
	RefreshInstances(Into);
	return Count;
	unguard;
}

INT CompressSequences(UMeshAnimation* Animation, INT Index, FLOAT KeysToKeep, UBOOL bShortNumbers)
{
	guard(CompressSequences);
	Prepare(Animation);
	const INT AnyNumber = 10000000;
	const INT First = Index == INDEX_NONE ? 0 : Index, Last = Index == INDEX_NONE ? Animation->Moves.Num() : Index + 1;
	GWarn->BeginSlowTask(TEXT("Compressing the movements"), 1);
	for (INT Move = First; Move < Last; ++Move)
	{
		GWarn->StatusUpdatef(Move - First, Last - First, TEXT("Compressing the movements"));
		GUnrealEd->movementCompress(Animation, Move, AnyNumber, Clamp(KeysToKeep, 0.01f, 1.f));
		if (bShortNumbers)
			GUnrealEd->movementFlexConvert(Animation, Move);
	}
	GWarn->EndSlowTask();
	return Animation->MemFootprint();
	unguard;
}

/*-----------------------------------------------------------------------------
	Groups and events.
-----------------------------------------------------------------------------*/

struct FSequenceMarks
{
	FName				Sequence;
	TArray<FName>		Groups;
	struct FEvent
	{
		FLOAT			Time;
		FName			Function;
		UAnimNotify*	Object;
	};
	std::vector<FEvent>	Events;
};
static std::vector<FSequenceMarks> Marks;
// The copied events stay alive as parts of this one.
static UMeshAnimation* Keeper = NULL;

void CopySequenceMarks(UMeshAnimation* Animation)
{
	guard(CopySequenceMarks);
	Marks.clear();
	if (Keeper)
		Keeper->RemoveFromRoot();
	Keeper = CastChecked<UMeshAnimation>(UObject::StaticConstructObject(UMeshAnimation::StaticClass(), UObject::GetTransientPackage(), NAME_None, RF_Transient));
	Keeper->AddToRoot();
	for (INT Index = 0; Index < Animation->AnimSeqs.Num(); ++Index)
	{
		const FMeshAnimSeq& Sequence = Animation->AnimSeqs(Index);
		FSequenceMarks New;
		New.Sequence = Sequence.Name;
		New.Groups = Sequence.Groups;
		FMeshAnimSeq Kept;
		Kept.Name = Sequence.Name;
		for (INT Event = 0; Event < Sequence.Notifys.Num(); ++Event)
		{
			const FMeshAnimNotify& Old = Sequence.Notifys(Event);
			UAnimNotify* const Copy = Old.NotifyObject ? (UAnimNotify*)UObject::StaticConstructObject(Old.NotifyObject->GetClass(), Keeper, NAME_None, 0, Old.NotifyObject) : NULL;
			New.Events.push_back({ Old.Time, Old.Function, Copy });
			FMeshAnimNotify Note;
			Note.NotifyObject = Copy;
			Kept.Notifys.AddItem(Note);
		}
		Keeper->AnimSeqs.AddItem(Kept);
		Marks.push_back(New);
	}
	unguard;
}

UBOOL HasSequenceMarks()
{
	return !Marks.empty();
}

INT PasteSequenceGroups(UMeshAnimation* Animation)
{
	guard(PasteSequenceGroups);
	INT Count = 0;
	for (const FSequenceMarks& Mark : Marks)
		if (FMeshAnimSeq* const Sequence = Mark.Groups.Num() ? Animation->GetAnimSeq(Mark.Sequence) : NULL)
		{
			for (INT Index = 0; Index < Mark.Groups.Num(); ++Index)
				Sequence->AddGroup(Mark.Groups(Index));
			++Count;
		}
	if (Count)
		MarkChanged(Animation);
	return Count;
	unguard;
}

INT PasteSequenceEvents(UMeshAnimation* Animation)
{
	guard(PasteSequenceEvents);
	INT Count = 0;
	for (const FSequenceMarks& Mark : Marks)
		if (FMeshAnimSeq* const Sequence = Mark.Events.empty() ? NULL : Animation->GetAnimSeq(Mark.Sequence))
		{
			Sequence->Notifys.Empty();
			for (const FSequenceMarks::FEvent& Event : Mark.Events)
			{
				FMeshAnimNotify Note;
				Note.Time = Event.Time;
				Note.Function = Event.Function;
				if (Event.Object)
					Note.NotifyObject = (UAnimNotify*)UObject::StaticConstructObject(Event.Object->GetClass(), Animation, NAME_None, RF_Public, Event.Object);
				Sequence->Notifys.AddItem(Note);
			}
			++Count;
		}
	if (Count)
		MarkChanged(Animation);
	return Count;
	unguard;
}

/*-----------------------------------------------------------------------------
	Models for distances.
-----------------------------------------------------------------------------*/

std::vector<FLodPlan> ReadLodPlans(USkeletalMesh* Mesh)
{
	guard(ReadLodPlans);
	std::vector<FLodPlan> Plans;
	Mesh->RawVerts.Load();
	for (INT Level = 0; Level < Mesh->LODModels.Num(); ++Level)
	{
		FStaticLODModel& Model = Mesh->LODModels(Level);
		FLodPlan Plan;
		Plan.Size = Model.DisplayFactor;
		Plan.Hysteresis = Model.LODHysteresis;
		Plan.MaxInfluences = Model.MaxInfluences;
		Plan.bMake = !Model.bUniqueSubset;
		Plan.bGraphicsChip = Model.GPUVertexStream.Vertices.Num() > 0;
		Plan.MaxParts = Max(Model.RigidSections.Num(), Plan.MaxParts);
		if (Model.RigidSections.Num())
			Plan.Method = Model.SmoothSections.Num() ? MSM_Mixed : Model.RigidSections.Num() == 1 ? MSM_SinglePiece : MSM_RigidOnly;
		Model.Points.Load();
		if (Plan.bMake && Mesh->RawVerts.Num())
			Plan.Part = Min(1.f, (FLOAT)Model.Points.Num() / Mesh->RawVerts.Num());
		Plans.push_back(Plan);
	}
	return Plans;
	unguard;
}

void MakeLodModels(USkeletalMesh* Mesh, const std::vector<FLodPlan>& Plans)
{
	guard(MakeLodModels);
	if (Plans.empty())
		return;
	Prepare(Mesh);
	const INT Count = (INT)Plans.size();
	UMeshInstance* const Instance = Mesh->MeshGetInstance(NULL);
	GWarn->BeginSlowTask(TEXT("Making the models for distances"), 1);
	for (INT Level = 0; Level < Count; ++Level)
	{
		const FLodPlan& Plan = Plans[Level];
		GWarn->StatusUpdatef(Level, Count, TEXT("Making the models for distances"));
		if (Plan.bMake)
			Mesh->GenerateLodModel(Level, Clamp(Plan.Part, 0.01f, 1.f), Plan.Size, Max(Plan.MaxInfluences, 1), 1);
		if (Level >= Mesh->LODModels.Num())
			continue;
		FStaticLODModel& Model = Mesh->LODModels(Level);
		Model.DisplayFactor = Plan.Size;
		Model.LODHysteresis = Plan.Hysteresis > 0.f ? Plan.Hysteresis : 0.01f;
		Model.bUniqueSubset = !Plan.bMake;
		if (Plan.bMake && Plan.Method != MSM_SmoothOnly)
			Mesh->ExtractRigidParts(Level, Plan.MinFaces, Plan.MaxParts, Plan.Method);
	}
	for (INT Level = Mesh->LODModels.Num() - 1; Level >= Count; --Level)
		Mesh->GenerateLodModel(Level, 0.f, 0.f, 0, 0);		// None of it is left.
	for (INT Level = 0; Level < Min(Count, Mesh->LODModels.Num()); ++Level)
	{
		FStaticLODModel& Model = Mesh->LODModels(Level);
		if (Plans[Level].bGraphicsChip)
			Model.ConstructGPUStream(Instance, GPUBONES_MAX);
		else
		{
			Model.GPUVertexStream.Vertices.Empty();
			Model.GPUIndexBuffer.Indices.Empty();
			Model.GPUMultiBoneSections.Empty();
			Model.GPUBoneChunks.Empty();
		}
	}
	Mesh->bIsTristripped = 0;
	for (TObjectIterator<USkeletalMeshInstance> It; It; ++It)
		if (It->GetMesh() == Mesh)
		{
			It->ForcedLodModel = Min(It->ForcedLodModel, Mesh->LODModels.Num());
			It->CurrentLODLevel = 0;
		}
	GWarn->EndSlowTask();
	unguard;
}

UBOOL ImportLodModel(USkeletalMesh* Mesh, INT Level, const TCHAR* Path)
{
	guard(ImportLodModel);
	if (Level < 0 || Level >= Mesh->LODModels.Num())
		return 0;
	Prepare(Mesh);
	const TCHAR* const Place = TEXT("EditorLodImport");
	GUnrealEd->Exec(*FString::Printf(TEXT("NEWANIM IMPORT FILE=\"%s\" PACKAGE=\"%s\" NAME=\"Model\" YAW=0 PITCH=0 ROLL=0"), Path, Place), *GLog);
	USkeletalMesh* const Source = FindObject<USkeletalMesh>(NULL, *(FString(Place) + TEXT(".Model")));
	if (!Source)
		return 0;
	const FLOAT Size = Mesh->LODModels(Level).DisplayFactor, Hysteresis = Mesh->LODModels(Level).LODHysteresis;
	Mesh->InsertLodModel(Level, Source, Size, 1);
	FStaticLODModel& Model = Mesh->LODModels(Level);
	Model.bUniqueSubset = 1;
	Model.LODHysteresis = Hysteresis;
	Model.MaxInfluences = 4;
	Model.ConstructGPUStream(Mesh->MeshGetInstance(NULL), GPUBONES_MAX);
	if (Mesh->bIsTristripped)					// By saving it. All models are of the same kind.
		for (INT Other = 0; Other < Mesh->LODModels.Num(); ++Other)
			if (Mesh->LODModels(Other).GPUVertexStream.Vertices.Num())
				Mesh->LODModels(Other).ConstructGPUStream(Mesh->MeshGetInstance(NULL), GPUBONES_MAX);
	Mesh->bIsTristripped = 0;
	DeleteAsset(Source);
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Sockets, boxes and the settings of a mesh.
-----------------------------------------------------------------------------*/

std::vector<FMeshSocket> ReadSockets(const USkeletalMesh* Mesh)
{
	guard(ReadSockets);
	std::vector<FMeshSocket> Sockets;
	for (INT Index = 0; Index < Min(Mesh->TagAliases.Num(), Min(Mesh->TagNames.Num(), Mesh->TagCoords.Num())); ++Index)
	{
		const FCoords& Axes = Mesh->TagCoords(Index);
		FMeshSocket Socket;
		Socket.Alias = Mesh->TagAliases(Index);
		Socket.Bone = Mesh->TagNames(Index);
		Socket.Turn = Axes.OrthoRotation();
		Socket.Place = Axes.Origin.TransformVectorBy(Axes);
		for (INT Axis = 0; Axis < 3; ++Axis)		// Rests of the way there and back.
			if (Abs(Socket.Place[Axis]) < 0.0001f)
				Socket.Place[Axis] = 0.f;
		Sockets.push_back(Socket);
	}
	return Sockets;
	unguard;
}

void WriteSockets(USkeletalMesh* Mesh, const std::vector<FMeshSocket>& Sockets)
{
	guard(WriteSockets);
	Mesh->TagAliases.Empty();
	Mesh->TagNames.Empty();
	Mesh->TagCoords.Empty();
	for (const FMeshSocket& Socket : Sockets)
	{
		FCoords Axes = GMath.UnitCoords / Socket.Place / Socket.Turn;
		Mesh->SetAttachAlias(Socket.Alias, Socket.Bone, Axes);
	}
	MarkChanged(Mesh);
	unguard;
}

void UpdateBoneBoxes(USkeletalMesh* Mesh)
{
	guard(UpdateBoneBoxes);
	Mesh->BoneCollisionBoxModels.Empty();
	MarkChanged(Mesh);
	if (!Mesh->Scale.IsUniform())			// Shots need them as they are.
		return;
	for (INT Index = 0; Index < Mesh->BoneCollisionBoxes.Num(); ++Index)
	{
		const FSkelBoneBox& Box = Mesh->BoneCollisionBoxes(Index);
		const FVector Middle = Box.Offset * Mesh->Scale, Half = Box.Radii * Mesh->Scale.X;
		UModel* const Model = new(Mesh) UModel(NULL, 1);
		for (INT Side = 0; Side < 6; ++Side)
		{
			// Across is the direction that it faces, the other two go along it.
			const INT Across = Side / 2, U = (Across + 1) % 3, V = (Across + 2) % 3;
			FVector Out(0, 0, 0);
			Out[Across] = Side & 1 ? -1.f : 1.f;
			FPoly* const Poly = new(Model->Polys->Element) FPoly;
			Poly->Init();
			Poly->NumVertices = 4;
			static const FLOAT Corners[4][2] = { { 1.f, 1.f }, { -1.f, 1.f }, { -1.f, -1.f }, { 1.f, -1.f } };
			for (INT Corner = 0; Corner < 4; ++Corner)
			{
				FVector Place = Out * Half;
				Place[U] = Corners[Corner][0] * Half.Component(U);
				Place[V] = Corners[Corner][1] * Half.Component(V);
				Poly->Vertex[Corner] = Middle + Place;
			}
			Poly->CalcNormal(1);
			if ((Poly->Normal | Out) < 0.f)
				Poly->Reverse();
			Poly->Base = Poly->Vertex[0];
			Poly->iLink = Side;
		}
		Model->BuildBound();
		GUnrealEd->bspBuild(Model, BSP_Good, 15, 70, 1, 0);
		GUnrealEd->bspRefresh(Model, 1);
		GUnrealEd->bspBuildBounds(Model);
		Mesh->BoneCollisionBoxModels.AddItem(Model);
	}
	unguard;
}

static struct FMeshSettings
{
	UBOOL		bFilled = 0;
	FVector		Scale, Origin;
	FRotator	Turn;
	FBox		Box;
	FSphere		Sphere;
	FLOAT		LODStrength, Tesselation;
	std::vector<FMeshSocket>	Sockets;
} Settings;

UBOOL HasMeshSettings()
{
	return Settings.bFilled;
}

void CopyMeshSettings(USkeletalMesh* Mesh)
{
	Settings.bFilled = 1;
	Settings.Scale = Mesh->Scale;
	Settings.Origin = Mesh->Origin;
	Settings.Turn = Mesh->RotOrigin;
	Settings.Box = Mesh->BoundingBox;
	Settings.Sphere = Mesh->BoundingSphere;
	Settings.LODStrength = Mesh->LODStrength;
	Settings.Tesselation = Mesh->SkinTesselationFactor;
	Settings.Sockets = ReadSockets(Mesh);
}

void PasteMeshSettings(USkeletalMesh* Mesh)
{
	guard(PasteMeshSettings);
	if (!Settings.bFilled)
		return;
	Mesh->Scale = Settings.Scale;
	Mesh->Origin = Settings.Origin;
	Mesh->RotOrigin = Settings.Turn;
	Mesh->BoundingBox = Settings.Box;
	Mesh->BoundingSphere = Settings.Sphere;
	Mesh->LODStrength = Settings.LODStrength;
	Mesh->SkinTesselationFactor = Settings.Tesselation;
	if (!Mesh->TagAliases.Num())			// Its own ones stay.
		WriteSockets(Mesh, Settings.Sockets);
	UpdateBoneBoxes(Mesh);
	unguard;
}
