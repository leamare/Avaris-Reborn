// Skeletal meshes: packed keys, movements on channels, bones that something else turns, and the skin over them.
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
	fprintf(stderr, "SkeletalMeshTests: %i failures\n", Failures);
	fflush(NULL);
	_exit(Failures ? 1 : 0);
}
