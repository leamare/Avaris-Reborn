// Actors: bases and owners, touching and blocking, sizes, what comes from the network and what goes there.
#include "Engine.h"
#include "ChangeList.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("ActorTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(const FVector& A, const FVector& B, FLOAT Range = 0.1f)
{
	return (A - B).Size() <= Range;
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

class ATestActor : public AActor
{
	DECLARE_CLASS(ATestActor, AActor, CLASS_Transient, ActorTests);
	ATestActor() {}
	void StaticConstructor()
	{
		new(GetClass(), TEXT("Count"), RF_Public) UIntProperty(CPP_PROPERTY(Count), TEXT("Test"), 0);
		new(GetClass(), TEXT("Setting"), RF_Public) UIntProperty(CPP_PROPERTY(Setting), TEXT("Test"), CPF_Config);
		new(GetClass(), TEXT("Title"), RF_Public) UStrProperty(CPP_PROPERTY(Title), TEXT("Test"), 0);
		(new(GetClass(), TEXT("Places"), RF_Public) UIntProperty(CPP_PROPERTY(Places), TEXT("Test"), 0))->ArrayDim = 3;
	}

	INT				Count;
	INT				Setting;
	FStringNoInit	Title;
	INT				Places[3];
};
IMPLEMENT_CLASS(ATestActor);

static ALevelInfo* Info;
static ULevel* Level;

static ATestActor* MakeActor(const FVector& Location, FLOAT Radius = 20, FLOAT Height = 20)
{
	ATestActor* const Actor = Make<ATestActor>(Level);
	Actor->Level = Info;
	Actor->XLevel = Level;
	Actor->Region = FPointRegion(Info);
	Actor->Location = Location;
	Actor->Role = ROLE_Authority;
	Actor->bMovable = 1;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->CollisionRadius = Radius;
	Actor->CollisionHeight = Height;
	Actor->bBlockNonZeroExtentTraces = 1;
	Actor->bBlockZeroExtentTraces = 1;
	Level->Actors.AddItem(Actor);
	return Actor;
}

static const FVector Up(0, 0, 1);

static void TestBases()
{
	ATestActor* const Lift = MakeActor(FVector(100, 0, 0));
	ATestActor* const Crate = MakeActor(FVector(100, 50, 40));
	ATestActor* const Lamp = MakeActor(FVector(100, 50, 80));
	Crate->bCollideActors = 1;
	Crate->SetBase(Lift, Up);
	Lamp->SetBase(Crate, Up);
	Expect(Lift->Attached.Num() == 1 && Lift->Attached(0) == Crate && Lift->NumAttachedWithCollision == 1, "the lift knows what it carries");
	Expect(Crate->Attached.Num() == 1 && Crate->NumAttachedWithCollision == 0, "the lamp does not collide");
	Expect(Near(Crate->RelativeLocation, FVector(0, 50, 40)), "distance to the base");
	Expect(Lamp->IsBasedOn(Lift) && Lamp->IsBasedOn(Lamp) && !Lift->IsBasedOn(Lamp), "over several bases");

	Lift->SetBase(Lamp, Up);
	Expect(!Lift->Base && Lamp->Attached.Num() == 0, "nobody carries itself");

	Crate->SetCollision(0, 0, 0);
	Expect(Lift->NumAttachedWithCollision == 0, "the crate collides no more");
	Crate->SetCollision(1, 0, 0);
	Expect(Lift->NumAttachedWithCollision == 1, "and again");
	Crate->SetBase(NULL, Up);
	Expect(!Crate->Base && Lift->Attached.Num() == 0 && Lift->NumAttachedWithCollision == 0, "the lift is empty");
	Crate->SetCollision(0, 0, 0);

	// A quarter turn to the left: what was in front of the base is then seen at its right side.
	Lift->Rotation = FRotator(0, 16384, 0);
	Lamp->SetBase(NULL, Up);
	Lamp->bHardAttach = 1;
	Lamp->Location = FVector(100, 50, 0);
	Lamp->SetBase(Lift, Up);
	Expect(Near(Lamp->RelativeLocation, FVector(50, 0, 0)) && Lift->NumAttachedWithHardAttach == 1, "a fixed part is seen in the turned base");
	Lamp->SetBase(NULL, Up);
	Expect(Lift->NumAttachedWithHardAttach == 0, "no fixed parts");

	Lamp->SetOwner(Crate);
	Crate->SetOwner(Lift);
	Expect(Lamp->IsOwnedBy(Lift) && Lamp->GetTopOwner() == Lift && !Lift->IsOwnedBy(Lamp), "owners");
	Lamp->SetOwner(NULL);
	Expect(!Lamp->IsOwnedBy(Lift) && Lamp->GetTopOwner() == Lamp, "no owner");
	Expect(!Lift->AttachToBone(Lamp, NAME_None) && !Lift->DetachFromBone(Lamp) && !Lift->AttachToBone(NULL, NAME_None), "no skeleton, no bones");
}

static void TestTouching()
{
	ATestActor* const Trigger = MakeActor(FVector(2000, 0, 0), 50, 50);
	ATestActor* const Guest = MakeActor(FVector(2030, 0, 0));
	ATestActor* const Far = MakeActor(FVector(2200, 0, 0));
	Trigger->SetCollision(1, 0, 0);
	Far->SetCollision(1, 0, 0);
	Expect(Trigger->Touching.Num() == 0, "alone");
	Guest->SetCollision(1, 0, 0);
	Expect(Trigger->Touching.Num() == 1 && Trigger->Touching(0) == Guest && Guest->Touching.Num() == 1, "both sides know about it");
	Expect(Trigger->IsOverlapping(Guest) && Guest->IsOverlapping(Trigger) && !Trigger->IsOverlapping(Far), "in the same place");
	Expect(!Trigger->IsOverlapping(Trigger), "not itself");
	Guest->bOnlyAffectPawns = 1;
	Expect(!Trigger->IsOverlapping(Guest), "only pawns count");
	Guest->bOnlyAffectPawns = 0;
	Guest->SetCollision(0, 0, 0);
	Expect(Trigger->Touching.Num() == 0 && Guest->Touching.Num() == 0, "nobody is left");

	// Who blocks each other does not touch.
	Trigger->SetCollision(1, 1, 1);
	Guest->SetCollision(1, 1, 1);
	Expect(Trigger->IsBlockedBy(Guest) && Guest->IsBlockedBy(Trigger) && Trigger->Touching.Num() == 0, "blocked");
	Guest->SetCollision(1, 0, 1);
	Expect(!Trigger->IsBlockedBy(Guest) && !Guest->IsBlockedBy(Trigger), "one side is not enough");
	for (ATestActor* Actor : { Trigger, Guest, Far })
		Actor->SetCollision(0, 0, 0);
	Expect(Trigger->Touching.Num() == 0 && Guest->Touching.Num() == 0, "over");
}

static bool IsFound(AActor* Actor, const FVector& Place)
{
	FMemMark Mark(GMem);
	bool bFound = false;
	for (FCheckResult* Hit = Level->Hash->ActorPointCheck(GMem, Place, FVector(1, 1, 1), TRACE_AllColliding, 0, 0); Hit; Hit = Hit->GetNext())
		bFound |= Hit->Actor == Actor;
	Mark.Pop();
	return bFound;
}

static void TestSizes()
{
	ATestActor* const Actor = MakeActor(FVector(4000, 0, 0), 10, 10);
	Actor->SetCollision(1, 0, 0);
	const FVector Beside(4040, 0, 0);
	Expect(!IsFound(Actor, Beside), "too small");
	const INT Revision = Actor->RenderRevision;
	Actor->SetCollisionSize(60, 10);
	Expect(IsFound(Actor, Beside), "found with the new size");
	Actor->SetCollisionSize(10, 10);
	Expect(!IsFound(Actor, Beside), "and not with the old one");
	Actor->SetDrawScale(2);
	Expect(Actor->DrawScale == 2 && Actor->RenderRevision != Revision, "drawn anew");

	Actor->Rotation = FRotator(0, 16384, 0);
	Actor->PrePivot = FVector(5, 0, 0);
	Actor->DrawScale3D = FVector(1, 3, 1);
	const FMatrix ToWorld = Actor->LocalToWorld();
	Expect(Near(ToWorld.TransformFVector(FVector(5, 0, 0)), Actor->Location), "the pivot is at the place of the actor");
	Expect(Near(ToWorld.TransformFVector(FVector(15, 0, 0)), Actor->Location + FVector(0, 20, 0)), "along the first axis");
	Expect(Near(ToWorld.TransformFVector(FVector(5, 10, 0)), Actor->Location + FVector(-60, 0, 0)), "along the second one");
	Actor->SetCollision(0, 0, 0);
}

static void TestReceiving()
{
	ATestActor* const Actor = MakeActor(FVector(6000, 0, 0));
	Actor->Role = ROLE_SimulatedProxy;
	Actor->SetCollision(1, 0, 0);
	const FVector NewPlace(6000, 500, 0);
	Actor->PreNetReceive();
	Actor->Location = NewPlace;
	Actor->CollisionRadius = 80;
	Actor->DrawScale = 3;
	Actor->PostNetReceive();
	Expect(Near(Actor->Location, NewPlace) && Actor->CollisionRadius == 80 && Actor->DrawScale == 3, "new values");
	Expect(IsFound(Actor, NewPlace + FVector(70, 0, 0)) && !IsFound(Actor, FVector(6000, 0, 0)), "found at the new place only");
	Actor->PreNetReceive();
	Actor->bCollideActors = 0;
	Actor->PostNetReceive();
	Expect(!Actor->bCollideActors && !IsFound(Actor, NewPlace), "found no more");
}

static void TestSending()
{
	ATestActor* const Actor = MakeActor(FVector(0, 0, 0));
	ATestActor* const Default = (ATestActor*)ATestActor::StaticClass()->GetDefaultActor();
	Default->Count = Actor->Count = 5;
	Default->Setting = Actor->Setting = 1;
	Default->Title = Actor->Title = TEXT("nobody");
	INT Number = 0;
	UProperty* const Properties[] = { LISTED(ATestActor, Count), LISTED(ATestActor, Setting), LISTED(ATestActor, Title), LISTED(ATestActor, Places) };
	UActorChannel* const Channel = Make<UActorChannel>();
	for (UProperty* Property : Properties)
	{
		Property->PropertyFlags |= CPF_Net;		// Not at once, or the scripts would have to name a condition.
		Property->RepIndex = Number;
		Number += Property->ArrayDim;
		Actor->AddToRecentMap(Property, (BYTE*)Default, Channel->RecentMap);
	}
	UPackageMap* const Map = Make<UPackageMap>();

	INT Changes[16];
	const auto Collect = [&]
	{
		FChangeList List(Actor, Map, Channel, Changes);
		List.Check(Properties[0], Actor->Count);
		List.Check(Properties[1], Actor->Setting);
		List.Check(Properties[2], Actor->Title);
		List.CheckArray(Properties[3], Actor->Places);
		return (INT)(List.End - Changes);
	};
	Expect(Collect() == 1 && Changes[0] == 1, "only the setting, because the client may have another one");
	{
		FChangeList List(Actor, Map, Channel, Changes);
		List.MarkSent(Properties[1], Actor->Setting);
	}
	Expect(Collect() == 0, "nothing new");
	Actor->Count = 6;
	Actor->Title = TEXT("somebody");
	Actor->Places[2] = 9;
	Expect(Collect() == 3 && Changes[0] == 0 && Changes[1] == 2 && Changes[2] == 5, "the number, the text and the third place");
}

static void TestRules()
{
	const TCHAR* const File = TEXT("ServerRules.ini");
	GConfig->SetString(TEXT("Modified"), TEXT("GameInfo.GoalScore"), TEXT("1-9,30"), File);
	GConfig->SetString(TEXT("Non-standard"), TEXT("GameInfo.GoalScore"), TEXT("0,100-"), File);
	GConfig->SetString(TEXT("Modified"), TEXT("Global.GoalScore"), TEXT("-15"), File);
	const AGameInfo* const Game = Make<AGameInfo>(Level);
	const auto Rate = [&](INT Value) { return Game->GetPropertyClassification(TEXT("GoalScore"), Value); };
	Expect(Rate(20) == VC_Pure && Rate(99) == VC_Pure, "a usual value");
	Expect(Rate(1) == VC_Modified && Rate(9) == VC_Modified && Rate(30) == VC_Modified, "a range and a single value");
	Expect(Rate(12) == VC_Modified, "a rule for all the game types");
	Expect(Rate(0) == VC_Nonstandard && Rate(100) == VC_Nonstandard && Rate(5000) == VC_Nonstandard, "a range without an end");
	Expect(Game->GetPropertyClassification(TEXT("TimeLimit"), 3) == VC_Pure, "no rule");

	TArray<FString> Names;
	new(Names) FString(TEXT("MutHarmless"));
	GConfig->SetArray(TEXT("Pure"), TEXT("Global.Mutators"), Names, File);
	Names(0) = TEXT("MutFast");
	GConfig->SetArray(TEXT("Modified"), TEXT("GameInfo.Mutators"), Names, File);
	Names(0) = TEXT("MutWild");
	GConfig->SetArray(TEXT("Non-standard"), TEXT("Global.Mutators"), Names, File);
	TArray<FString> Used;
	new(Used) FString(TEXT("mutharmless"));
	Expect(Game->GetMutatorClassification(Used) == VC_Pure && Used.Num() == 0, "a harmless mutator does not count");
	new(Used) FString(TEXT("MutFast"));
	new(Used) FString(TEXT("MutUnknown"));
	Expect(Game->GetMutatorClassification(Used) == VC_Modified && Used.Num() == 2, "a mutator that changes something");
	new(Used) FString(TEXT("MutWild"));
	Expect(Game->GetMutatorClassification(Used) == VC_Nonstandard && Used.Num() == 3, "the worst of them decides");
	GConfig->UnloadFile(File);
}

static void TestMovingVectors()
{
	FVector Place(0, 0, 0);
	const FVector Goal(100, 0, 0), Speed(50, 50, 50);
	Info->MoveVectorTo(Place, Place, Goal, Speed, 1.f, 0);
	Expect(Near(Place, FVector(50, 0, 0)), "half of the way");
	Info->MoveVectorTo(Place, Place, Goal, Speed, 3.f, 0);
	Expect(Near(Place, Goal), "not beyond the goal");
	Info->MoveVectorTo(Place, Place, Goal, Speed, 1.f, 0);
	Expect(Near(Place, Goal), "it stays there");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GEngineStats.Init();
	GMem.Init(65536);
	GEngineMem.Init(65536);
	Level = Make<ULevel>();
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Model->RootOutside = 1;
	UGameEngine* const Engine = Make<UGameEngine>();
	UEngine::GEngine = Engine;
	Level->Engine = Engine;
	Engine->Cylinder = Make<UPrimitive>();
	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = Level;
	Info->Region = FPointRegion(Info);
	Info->TimeDilation = 1;
	Info->NetMode = NM_DedicatedServer;
	Level->Actors.AddItem(Info);
	Level->SetActorCollision(1);
	((AActor*)ADefaultPhysicsVolume::StaticClass()->GetDefaultActor())->Role = ROLE_Authority;

	TestBases();
	TestTouching();
	TestSizes();
	TestReceiving();
	TestSending();
	TestRules();
	TestMovingVectors();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
