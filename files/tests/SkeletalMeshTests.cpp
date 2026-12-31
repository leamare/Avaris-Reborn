// Skeletal meshes: packed keys, movements on channels, bones that something else turns, the skin over them, and making them.
#include "Engine.h"
#include "SkinningStream.h"
#include "FConfigCacheIni.h"
#include "MemoryArchives.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("SkeletalMeshTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)						{ return Abs(A - B) < Tolerance; }
static bool Near(const FVector& A, const FVector& B, FLOAT Tolerance = 0.01f)	{ return (A - B).Size() < Tolerance; }

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

class FBytesReader : public FArchive
{
public:
	explicit FBytesReader(TArray<BYTE>& InBytes) : Bytes(InBytes), Offset(0)
	{
		ArIsLoading = ArIsPersistent = 1;
		ArVer = PACKAGE_FILE_VERSION;
	}
	void Serialize(void* Data, INT Num) override
	{
		if (Offset + Num > Bytes.Num())
			appThrowf(TEXT("%s"), TEXT("read behind the end"));
		appMemcpy(Data, &Bytes(Offset), Num);
		Offset += Num;
	}
	UBOOL AtEnd() override		{ return Offset == Bytes.Num(); }

private:
	TArray<BYTE>&	Bytes;
	INT				Offset;
};

static FQuat Turned(FLOAT Degrees)
{
	const FLOAT Half = Degrees * PI / 360.f;
	return FQuat(0.f, 0.f, appSin(Half), appCos(Half));
}

static bool Alike(const FQuat& A, const FQuat& B)
{
	return Abs(A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W) > 0.9999f;
}

static void TestKeys()
{
	AnalogTrack Source;
	Source.Flags = 0;
	for (INT Key = 0; Key < 3; ++Key)
	{
		Source.KeyQuat.AddItem(Turned(Key * 60));
		Source.KeyPos.AddItem(FVector(Key * 10, 0, 0));
		Source.KeyTime.AddItem(Key * 4);
	}
	FBoneTrack Track;
	Track.Pack(Source, 12);
	Expect(Track.Format == TRACK_Packed && Track.Times.Num() == 3, "a track with everything");
	FQuat Rotation;
	FVector Position;
	const FVector Reference(1, 2, 3);
	Track.GetKey(6, Reference, Rotation, Position);
	Expect(Alike(Rotation, Turned(90)) && Near(Position, FVector(15, 0, 0)), "between two keys");
	Track.GetKey(0, Reference, Rotation, Position);
	Expect(Alike(Rotation, Turned(0)) && Near(Position, FVector(0, 0, 0)), "the first key");

	Source.KeyPos.Empty();
	Track.Pack(Source, 12);
	Track.GetKey(4, Reference, Rotation, Position);
	Expect(Track.Format == TRACK_PackedTurnOnly && Alike(Rotation, Turned(60)) && Position == Reference, "a bone that only turns");

	Source.KeyQuat.Remove(1, 2);
	Source.KeyTime.Remove(1, 2);
	Track.Pack(Source, 12);
	Expect(Track.Format == TRACK_Empty, "a bone that does nothing takes no room");
	Source.KeyQuat(0) = FQuat(0, 0, -2 * appSin(0.5f), -2 * appCos(0.5f));
	Track.Pack(Source, 12);
	Track.GetKey(7, Reference, Rotation, Position);
	Expect(Track.Format == TRACK_PackedStaticTurn && Near(Rotation.Z, appSin(0.5f), 0.001f) && Near(Rotation.W, appCos(0.5f), 0.001f),
		"a rotation of any length and sign");

	Track.SetStatic(Turned(40));
	Track.Positions.AddItem(FVector(5, 5, 5));
	Expect(Track.Repack() && Track.Format == TRACK_PackedStatic && !Track.Repack(), "full numbers of older packages are packed once");
	Track.GetKey(0, Reference, Rotation, Position);
	Expect(Alike(Rotation, Turned(40)) && Position == FVector(5, 5, 5), "and stay what they were");
}

// Root, arm and hand in one line along X, 10 apart. "Wave" lifts the root and turns the arm, "Bend" turns only the hand.
static USkeletalMesh* MakeMesh()
{
	static const TCHAR* const Names[] = { TEXT("Root"), TEXT("Arm"), TEXT("Hand") };
	USkeletalMesh* const Mesh = Make<USkeletalMesh>();
	UMeshAnimation* const Animation = Make<UMeshAnimation>();
	Mesh->Scale = FVector(1, 1, 1);
	Mesh->DefaultAnim = Animation;
	for (INT Index = 0; Index < 3; ++Index)
	{
		FMeshBone& Bone = Mesh->RefSkeleton(Mesh->RefSkeleton.AddZeroed());
		Bone.Name = FName(Names[Index]);
		Bone.ParentIndex = Max(Index - 1, 0);
		Bone.BonePos.Orientation = FQuat(0, 0, 0, 1);
		Bone.BonePos.Position = FVector(Index ? 10 : 0, 0, 0);

		// The set has its bones the other way round, and one more.
		FNamedBone& Named = Animation->RefBones(Animation->RefBones.AddZeroed());
		Named.Name = FName(Names[2 - Index]);
	}
	Animation->RefBones(Animation->RefBones.AddZeroed()).Name = FName(TEXT("Tail"));

	for (INT Move = 0; Move < 2; ++Move)
	{
		FMeshAnimSeq* const Sequence = new(Animation->AnimSeqs) FMeshAnimSeq;
		Sequence->Name = FName(Move ? TEXT("Bend") : TEXT("Wave"));
		Sequence->NumFrames = 4;
		Sequence->Rate = 4;
		MotionChunk* const Chunk = new(Animation->Moves) MotionChunk;
		Chunk->TrackTime = 4;
		Chunk->InternalVersion = MESHANIM_VERSION;
		for (INT Track = 0; Track < 4; ++Track)
		{
			AnalogTrack Source;
			Source.Flags = 0;
			for (INT Key = 0; Key < 4; ++Key)
			{
				Source.KeyQuat.AddItem(Turned(Track == (Move ? 0 : 1) ? Key * 30 : 0));
				Source.KeyTime.AddItem(Key);
				if (Track == 2)
					Source.KeyPos.AddItem(FVector(0, 0, Move ? 0 : Key * 10));
			}
			new(Chunk->BoneTracks) FBoneTrack;
			Chunk->BoneTracks(Track).Pack(Source, 4);
		}
	}

	// Three vertices: at the hand, between arm and hand, and the first one again with another place on the texture.
	FStaticLODModel* const Model = new(Mesh->LODModels) FStaticLODModel;
	const FMeshNorm Up(511, 511, 1022);
	Model->SmoothVerts.AddItem({ FVector(20, 0, 0), Up });
	Model->SmoothVerts.AddItem({ FVector(20, 0, 0), Up });
	Model->SmoothStreamWedges = 3;
	Model->DupVertCount = 1;
	const FLOAT One = 65535.f * 4096.f;
	const DWORD Whole = (DWORD)(INT)One & 0x0ffff000, Half = (DWORD)(INT)(One / 2) & 0x0ffff000;
	const DWORD Stream[] = { SKIN_Keep | Whole | 2 * 6, 0, 0, 1u << 28 | Half | 0 * 6, Half | 2 * 6, 0, 0, SKIN_Again | 0, 0, 0x3f800000, SKIN_End };
	for (DWORD Word : Stream)
		Model->SkinningStream.AddItem(Word);
	return Mesh;
}

static ULevel* Level;

static AActor* MakeActor(UMesh* Mesh)
{
	AActor* const Actor = Make<AActor>(Level);
	Actor->Level = Level->GetLevelInfo();
	Actor->XLevel = Level;
	Actor->Region.Zone = Actor->Level;
	Actor->Mesh = Mesh;
	Actor->DrawType = DT_Mesh;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->bMovable = 1;
	Level->Actors.AddItem(Actor);
	return Actor;
}

static USkeletalMeshInstance* InstanceOf(AActor* Actor)		{ return CastChecked<USkeletalMeshInstance>(Actor->Mesh->MeshGetInstance(Actor)); }

static FVector Bone(USkeletalMeshInstance* Instance, INT Index)
{
	++GTicks;
	Instance->ForceUpdate();
	return Instance->SpaceBases(Index).Origin;
}

static void TestPlaying()
{
	const FName Wave(TEXT("Wave")), Bend(TEXT("Bend"));
	USkeletalMesh* const Mesh = MakeMesh();
	USkeletalMeshInstance* const Instance = InstanceOf(MakeActor(Mesh));
	Expect(Mesh->MatchRefBone(FName(TEXT("Hand"))) == 2 && Mesh->MatchRefBone(FName(TEXT("Tail"))) == INDEX_NONE, "bones by their names");
	Expect(Near(Bone(Instance, 2), FVector(20, 0, 0)), "the pose of the mesh");

	Expect(!Instance->PlayAnim(0, FName(TEXT("Nothing")), 1, 0, 0), "a movement that is not there");
	Expect(Instance->PlayAnim(0, Wave, 1, 0, 0) && Instance->IsAnimating(0), "a movement starts");
	Instance->SetAnimFrame(0, 0.75f);
	const FVector Raised = Bone(Instance, 2);
	Expect(Near(Raised.X, 10) && Near(Abs(Raised.Y), 10) && Near(Raised.Z, 30), "a bone goes with its parents");
	Instance->SetAnimFrame(0, 0.25f);
	Expect(Near(Bone(Instance, 0), FVector(0, 0, 10)), "the root by itself");

	// A second channel over the hand does not touch the bones before it.
	Expect(Instance->SetBlendParams(1, 1, 0, 0, FName(TEXT("Hand")), 0) && Instance->PlayAnim(1, Bend, 1, 0, 0), "a second channel");
	Instance->SetAnimFrame(1, 0.75f);
	Expect(Near(Bone(Instance, 0), FVector(0, 0, 10)), "the first channel still moves the root");
	const FCoords Hand = Instance->SpaceBases(2), Arm = Instance->SpaceBases(1);
	Expect(Near(Arm.XAxis | FVector(1, 0, 0), appCos(PI / 6)), "and the arm");
	Expect(Near(Hand.XAxis | Arm.XAxis, 0), "the hand is at a right angle to the arm");
	Instance->SetBlendAlpha(1, 0.5f);
	Bone(Instance, 2);
	Expect(Near(Instance->SpaceBases(2).XAxis | Instance->SpaceBases(1).XAxis, appCos(PI / 4)), "half of a channel");
	Instance->SetBlendAlpha(1, 0);

	Expect(Instance->PlayAnim(0, Wave, 1, 1, 0) && Instance->GetActiveAnimFrame(0) < 0, "a movement with a transition");
	Bone(Instance, 0);
	Instance->UpdateAnimation(0.5f);
	Expect(Near(Bone(Instance, 0).Z, 5, 0.2f), "half of the way");

	Instance->PlayAnim(0, Wave, 1, 0, 1);
	Instance->UpdateAnimation(1.25f);
	Expect(Instance->IsAnimating(0) && Near(Instance->GetActiveAnimFrame(0), 0.25f), "a loop starts again");
	Instance->PlayAnim(0, Wave, 1, 0, 0);
	Instance->UpdateAnimation(5);
	Expect(!Instance->IsAnimating(0) && Near(Bone(Instance, 0).Z, 30), "without one it ends at the last frame");
}

static void TestDirecting()
{
	USkeletalMeshInstance* const Instance = InstanceOf(MakeActor(MakeMesh()));
	const FName Arm(TEXT("Arm")), Hand(TEXT("Hand"));
	Expect(!Instance->SetBoneRotation(FName(TEXT("Tail")), FRotator(0, 0, 0), 0, 1), "a bone that is not there");
	Expect(Instance->SetBoneRotation(Arm, FRotator(0, 16384, 0), 0, 1) != 0, "a turn");
	const FVector Turned = Bone(Instance, 2);
	Expect(Near(Turned.X, 10) && Near(Abs(Turned.Y), 10), "takes the bones behind with it");
	Instance->SetBoneRotation(Arm, FRotator(0, 0, 0), 0, 0);
	Instance->SetBoneLocation(Hand, FVector(0, 0, 8), 0.5f);
	Expect(Near(Bone(Instance, 2), FVector(20, 0, 4)), "half of a shift");
	Instance->SetBoneLocation(Hand, FVector(0, 0, 0), 0);
	Instance->SetBoneScale(0, 2, Arm);
	Bone(Instance, 1);
	Expect(Near(Instance->SpaceBases(1).XAxis.Size(), 2) || Near(Instance->SpaceBases(1).XAxis.Size(), 0.5f), "another size");
	Instance->SetBoneScale(0, 1, Arm);
	Expect(Near(Bone(Instance, 2), FVector(20, 0, 0)), "and all of it back again");
}

static void TestSkin()
{
	USkeletalMeshInstance* const Instance = InstanceOf(MakeActor(MakeMesh()));
	FAnimMeshVertex Skin[3];
	Instance->SkinStream.Instance = Instance;
	Bone(Instance, 0);
	Expect(Instance->SkinStream.GetSize() == sizeof(Skin), "the size of the stream");
	Instance->SkinStream.GetStreamData(Skin);
	Expect(Near(Skin[0].Position, FVector(20, 0, 0)) && Near(Skin[1].Position, FVector(20, 0, 0)), "in the pose of the mesh");
	Expect(Near(Skin[0].Normal.SafeNormal(), FVector(0, 0, 1)), "a normal");

	Instance->PlayAnim(0, FName(TEXT("Wave")), 1, 0, 0);
	Instance->SetAnimFrame(0, 0.75f);
	const FVector Hand = Bone(Instance, 2);
	Instance->SkinStream.GetStreamData(Skin);
	Expect(Near(Skin[0].Position, Hand, 0.05f), "a vertex goes with its bone");
	Expect(Near(Skin[1].Position, (Hand + FVector(20, 0, 30)) / 2, 0.05f), "or between two of them");
	Expect(Near(Skin[2].Position, Skin[0].Position) && Skin[2].V == 1.f && Skin[0].V == 0.f, "a result is used again");
}

static void TestPackages()
{
	USkeletalMesh* const Mesh = MakeMesh();
	UMeshAnimation* const Old = Mesh->DefaultAnim;
	for (INT Move = 0; Move < 2; ++Move)
	{
		TArray<BYTE> Bytes, Again;
		FBufferWriter Writer(Bytes);
		Writer << Old->Moves(Move);
		FBytesReader Reader(Bytes);
		MotionChunk New;
		Reader << New;
		Expect(Reader.AtEnd() && New.BoneTracks.Num() == 4 && New.TrackTime == 4, "the movement without its keys");

		TArray<BYTE> Block, Sizes;
		FKeyBlock Filler(Block);
		Old->Moves(Move).Keys(Filler);
		FBufferWriter SizeWriter(Sizes);
		FKeyBlock Writing(Block, &SizeWriter);
		Old->Moves(Move).Keys(Writing);
		FBytesReader SizeReader(Sizes);
		FKeyBlock Reading(Block, &SizeReader);
		New.Keys(Reading);
		UBOOL bSame = 1;
		for (INT Track = 0; Track < 4; ++Track)
			for (FLOAT Time = 0; Time < 4; Time += 0.3f)
			{
				FQuat A, B;
				FVector P, Q;
				Old->Moves(Move).GetKey(Track, Time, FVector(1, 1, 1), A, P);
				New.GetKey(Track, Time, FVector(1, 1, 1), B, Q);
				bSame = bSame && Alike(A, B) && P == Q;
			}
		Expect(bSame, "keys come back from the block");
	}

	UBOOL bRefused = 0;
	TArray<BYTE> Bytes;
	const INT Unknown = 77;
	Bytes.Add(sizeof(INT));
	appMemcpy(&Bytes(0), &Unknown, sizeof(INT));
	FBytesReader Reader(Bytes);
	FBoneTrack Track;
	try { Reader << Track; }
	catch (const TCHAR*) { bRefused = 1; }
	Expect(bRefused, "an unknown kind of track");
}

static void TestCollision()
{
	USkeletalMesh* const Mesh = MakeMesh();
	AActor* const Actor = MakeActor(Mesh);
	USkeletalMeshInstance* const Instance = InstanceOf(Actor);
	Expect(Mesh->UseCylinderCollision(Actor), "without shapes the cylinder counts");
	Mesh->BoneCollisionSpheres.AddItem({ FName(TEXT("Hand")), FVector(0, 0, 0), 5 });
	Expect(!Mesh->UseCylinderCollision(Actor), "with shapes it does not");
	Expect(Mesh->FindBoneCollisionSphere(FName(TEXT("Hand"))) && !Mesh->FindBoneCollisionSphere(FName(TEXT("Arm"))), "a sphere by its bone");
	++GTicks;
	Instance->ForceUpdate();
	const FBox Box = Mesh->GetCollisionBoundingBox(Actor);
	Expect(Near(Box.Min, FVector(15, -5, -5), 0.1f) && Near(Box.Max, FVector(25, 5, 5), 0.1f), "the room around the sphere");
}

// A strip of squares along X. The first half goes with the root, the second one with the hand, the middle with both.
static void AddRawSkin(USkeletalMesh* Mesh, INT NumSquares)
{
	for (INT Column = 0; Column <= NumSquares; ++Column)
		for (INT Row = 0; Row < 2; ++Row)
		{
			const _WORD Point = Mesh->RawVerts.AddItem(FVector(Column, Row, 0));
			FMeshWedge& Wedge = Mesh->RawWedges(Mesh->RawWedges.AddZeroed());
			Wedge.iVertex = Point;
			Wedge.TexUV.U = Column;
			Wedge.TexUV.V = Row;
			const UBOOL bMiddle = Column * 2 == NumSquares;
			if (bMiddle)
				Mesh->RawInfluences.AddItem({ 0.25f, Point, 0 });
			Mesh->RawInfluences.AddItem({ bMiddle ? 0.75f : 1.f, Point, (_WORD)(Column * 2 < NumSquares ? 0 : 2) });
			// Each column can go to the one before it.
			Mesh->RawCollapseWedges.AddItem(Max(Point - 2, 0));
		}
	for (INT Column = 0; Column < NumSquares; ++Column)
	{
		const _WORD First = Column * 2;
		Mesh->RawFaces.AddItem({ { First, (_WORD)(First + 2), (_WORD)(First + 1) }, 0, 0, 1 });
		Mesh->RawFaces.AddItem({ { (_WORD)(First + 1), (_WORD)(First + 2), (_WORD)(First + 3) }, 0, 0, 1 });
		Mesh->RawFaceLevel.AddItem(First + 3);
		Mesh->RawFaceLevel.AddItem(First + 4);
	}
}

static void TestMaking()
{
	USkeletalMesh* const Mesh = MakeMesh();
	USkeletalMeshInstance* const Instance = InstanceOf(MakeActor(Mesh));
	AddRawSkin(Mesh, 8);
	Mesh->LODMinVerts = 4;
	Mesh->GenerateLodModel(0, 1.f, 1.f, 4, 1);
	const FStaticLODModel& Full = Mesh->LODModels(0);
	Expect(Full.Faces.Num() == 16 && Full.Points.Num() == 18 && Full.SmoothIndexBuffer.Indices.Num() == 48, "a model with all triangles");
	Expect(Full.SmoothSections.Num() == 1 && Full.SmoothSections(0).TotalFaces == 16 && Full.SmoothSections(0).TotalVerts == 18, "in one section");
	FLOAT Sum = 0;
	for (const FVertInfluence& Influence : Full.Influences)
		Sum += Influence.Weight;
	Expect(Near(Sum, 18) && Full.Influences.Num() == 20, "each point has the whole weight");

	TArray<FAnimMeshVertex> Skin;
	Skin.AddZeroed(18);
	Instance->SkinStream.Instance = Instance;
	Bone(Instance, 0);
	Expect(Instance->SkinStream.GetSize() == 18 * sizeof(FAnimMeshVertex), "the stream has all vertices");
	Instance->SkinStream.GetStreamData(&Skin(0));
	UBOOL bSame = 1;
	for (INT Index = 0; Index < 18; ++Index)
		bSame = bSame && Near(Skin(Index).Position, FVector(Skin(Index).U, Skin(Index).V, 0)) && Near(Abs(Skin(Index).Normal.SafeNormal().Z), 1);
	Expect(bSame, "each at its place");

	Mesh->GenerateLodModel(2, 0.5f, 0.5f, 1, 1);
	Expect(Mesh->LODModels.Num() == 3 && !Mesh->LODModels(1).Faces.Num(), "levels between are empty");
	const FStaticLODModel& Half = Mesh->LODModels(2);
	Expect(Half.Faces.Num() > 0 && Half.Faces.Num() < 16 && Half.Points.Num() <= 9 && Half.Influences.Num() == Half.Points.Num(), "fewer triangles and bones");
	Mesh->GenerateLodModel(2, 0, 0, 0, 1);
	Expect(Mesh->LODModels.Num() == 2, "the last level is taken away");
	Mesh->GenerateLodModel(9, 1, 1, 1, 1);
	Mesh->ExtractRigidParts(9, 0, 9, MSM_Mixed);
	Expect(Mesh->LODModels.Num() == 2, "a level that cannot be");

	Mesh->LODModels(0).ConstructGPUStream(Instance, GPUBONES_MAX);
	Expect(Full.GPUMultiBoneSections.Num() == 1 && !Full.GPUBoneChunks(0).ChunkBoneIndices.Num() && Full.GPUVertexStream.Vertices.Num() == 18, "all bones fit");
	Mesh->LODModels(0).ConstructGPUStream(Instance, 2);
	Expect(Full.GPUMultiBoneSections.Num() == 1 && Full.GPUBoneChunks(0).ChunkBoneIndices.Num() == 2, "only the used bones");
	Mesh->LODModels(0).ConstructGPUStream(Instance, 1);
	INT NumFaces = 0;
	for (const FSkelMeshSection& Section : Full.GPUMultiBoneSections)
		NumFaces += Section.TotalFaces;
	Expect(Full.GPUMultiBoneSections.Num() > 2 && NumFaces == 16, "cut into sections, no triangle is lost");

	Mesh->ExtractRigidParts(0, 0, 9, MSM_RigidOnly);
	Expect(Full.RigidSections.Num() == 2 && Full.RigidIndexBuffer.Indices.Num() == 36 && !Full.SmoothSections.Num(), "parts with one bone");
	Mesh->GenerateLodModel(0, 1.f, 1.f, 4, 1);
	Mesh->ExtractRigidParts(0, 0, 9, MSM_Mixed);
	Expect(Full.RigidSections.Num() == 2 && Full.SmoothSections.Num() == 1 && Full.SmoothSections(0).TotalFaces == 4 && Full.Faces.Num() == 16, "the rest stays smooth");
	Mesh->GenerateLodModel(0, 1.f, 1.f, 4, 1);
	Mesh->ExtractRigidParts(0, 0, 1, MSM_Mixed);
	Expect(!Full.RigidSections.Num() && Full.SmoothSections(0).TotalFaces == 16, "too many parts are left as they were");

	Instance->MeshBuildBounds();
	Expect(Mesh->BoundingBox.Min.X < 0 && Mesh->BoundingBox.Max.X > 8 && Mesh->BoundingSphere.W >= 4, "the room around the mesh");
}

static void TestSets()
{
	const FName Wave(TEXT("Wave")), Bend(TEXT("Bend"));
	UMeshAnimation* const Set = MakeMesh()->DefaultAnim;
	Expect(Set->SortSequencesByName() == 2 && Set->AnimSeqs(0).Name == Bend, "in the order of the names");
	Expect(Set->MoveSequenceByIndex(0, 1) == 1 && Set->AnimSeqs(1).Name == Bend && Set->MoveSequenceByIndex(1, 2) == INDEX_NONE, "one place on");
	const INT Before = Set->SequenceMemFootprint(Wave);
	Expect(Before > 0 && Set->MemFootprint() == Before + Set->SequenceMemFootprint(Bend) && !Set->SequenceMemFootprint(FName(TEXT("Nothing"))), "sizes");

	FQuat Rotation, Wanted;
	FVector Position;
	FCoords Shift = GMath.UnitCoords;
	Shift.Origin = FVector(1, 2, 3);
	Expect(!Set->AdjustMovement(FName(TEXT("Nothing")), Shift), "a movement that is not there");

	// The other set has the bones of the mesh in their order and a new one, but no tail.
	USkeletalMesh* const Mesh = MakeMesh();
	UMeshAnimation* const Other = Make<UMeshAnimation>();
	for (const TCHAR* Name : { TEXT("Root"), TEXT("Arm"), TEXT("Hand"), TEXT("Ear") })
		Other->RefBones(Other->RefBones.AddZeroed()).Name = FName(Name);
	Set->GetMovement(Wave)->GetKey(1, 2, FVector(0, 0, 0), Wanted, Position);
	Set->ConformBones(Other, Mesh);
	MotionChunk* const Move = Set->GetMovement(Wave);
	Expect(Set->RefBones.Num() == 5 && Set->RefBones(1).Name == FName(TEXT("Arm")) && Set->RefBones(4).Name == FName(TEXT("Tail")), "bones of both sets");
	Expect(Move->BoneTracks.Num() == 5, "a track for each");
	Move->GetKey(1, 2, FVector(0, 0, 0), Rotation, Position);
	Expect(Alike(Rotation, Wanted), "that goes with its bone");
	Move->GetKey(3, 2, FVector(4, 5, 6), Rotation, Position);
	Expect(Alike(Rotation, Turned(0)) && Position == FVector(4, 5, 6), "a new bone stands still");
	Move->GetKey(0, 2, FVector(0, 0, 0), Rotation, Position);
	const FVector Root = Position;
	Expect(Set->AdjustMovement(Wave, Shift), "a movement is shifted");
	Move->GetKey(0, 2, FVector(0, 0, 0), Rotation, Position);
	Expect(Near(Position, Root + Shift.Origin), "at its root");
	Other->Moves.AddItem(MotionChunk());
	Other->ConformMoves(Set, Mesh);
	Expect(Other->Moves(0).AnimTracks.Num() == 5, "missing tracks");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GMem.Init(65536);
	GEngineMem.Init(65536);
	GGlobalTempObjects = (UGlobalTempObjects*)UObject::StaticConstructObject(UGlobalTempObjects::StaticClass());
	Level = Make<ULevel>();
	Level->Engine = Make<UGameEngine>();
	Level->Model = new(Level) UModel(NULL, 1);
	ALevelInfo* const Info = Make<ALevelInfo>(Level);
	Info->Level = Info;
	Info->XLevel = Level;
	Info->Region.Zone = Info;
	Level->Actors.AddItem(Info);
	GTicks = 100;

	TestKeys();
	TestPlaying();
	TestDirecting();
	TestSkin();
	TestPackages();
	TestCollision();
	TestMaking();
	TestSets();
	fprintf(stderr, "SkeletalMeshTests: %i failures\n", Failures);
	fflush(NULL);
	_exit(Failures ? 1 : 0);
}
