// The level object: its list of actors and what it answers as a server and as a client.
#include "Engine.h"
#include "UnNet.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("LevelTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Expected(bool Condition, const char* What)
{
	Expect(Condition, What);
	return Condition;
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static ALevelInfo* Info;
static ULevel* Level;

class UListConnection : public UNetConnection
{
	DECLARE_CLASS(UListConnection, UNetConnection, CLASS_Transient, LevelTests);
	UListConnection() {}
	UListConnection(UNetDriver* InDriver) : UNetConnection(InDriver, FURL(NULL))
	{
		State = USOCK_Open;
		MaxPacket = 512;
		PacketOverhead = 32;
		CurrentNetSpeed = 10000;
		InitOut();
	}
	virtual FString LowLevelGetRemoteAddress()		{ return TEXT("test"); }
	virtual FString LowLevelDescribe()				{ return TEXT("test"); }
	virtual void LowLevelSend(void* Data, INT Count) {}
};

class UListDriver : public UNetDriver
{
	DECLARE_CLASS(UListDriver, UNetDriver, CLASS_Transient, LevelTests);
	UListDriver()									{ MaxClientRate = 20000; }
	virtual void LowLevelDestroy()					{}
	virtual FString LowLevelGetNetworkNumber()		{ return TEXT("test"); }
};

// Without scripts nobody has a role.
class ALevelActor : public AActor
{
	DECLARE_CLASS(ALevelActor, AActor, CLASS_Transient, LevelTests);
	ALevelActor()									{ Role = ROLE_Authority; }
};

IMPLEMENT_CLASS(ALevelActor);
IMPLEMENT_CLASS(UListConnection);
IMPLEMENT_CLASS(UListDriver);

static UListDriver* NetDriver;

static void AddRole(const TCHAR* Name)
{
	new(AActor::StaticClass(), Name, RF_Public)UByteProperty(EC_CppProperty, 0, TEXT(""), 0);
}

static void TestList()
{
	Expect(!FStaticBrushIterator(Level), "no brushes");
	ABrush* const Builder = Make<ABrush>();
	ABrush* const Wall = Make<ABrush>();
	Wall->bStatic = 1;
	Level->Actors.AddItem(Builder);
	Level->Actors.AddItem(NULL);
	Level->Actors.AddItem(Wall);
	INT Found = 0;
	for (FStaticBrushIterator Brush(Level); Brush; ++Brush)
		Found += *Brush == Wall ? 1 : 100;
	Expect(Found == (Wall->IsStaticBrush() ? 1 : 0), "only brushes of the geometry");
	Expect(Level->GetActorIndex(Wall) == 3, "place in the list");
}

static UListConnection* Connect()
{
	UListConnection* const Connection = new UListConnection(NetDriver);
	NetDriver->ClientConnections.AddItem(Connection);
	return Connection;
}

static void TestServer()
{
	Level->NetDriver = NetDriver;
	Expect(Level->IsServer() && Level->NotifyAcceptingConnection() == ACCEPTC_Accept, "server accepts");
	Info->NextURL = TEXT("Other");
	Expect(Level->NotifyAcceptingConnection() == ACCEPTC_Ignore, "no answer while the level changes");
	Info->NextURL = TEXT("");

	UListConnection* Connection = Connect();
	UChannel* const Control = Connection->CreateChannel(CHTYPE_Control, 1, 0);
	Expect(Control && Level->NotifyAcceptingChannel(Control), "channel for control");
	Control->ChIndex = 5;
	Expect(!Level->NotifyAcceptingChannel(Control), "only one channel for control");
	Control->ChIndex = 0;
	Expect(Level->NotifySendingFile(Connection, FGuid(0,0,0,0)), "server sends files");

	Level->NotifyReceivedText(Connection, TEXT("NETSPEED 5000"));
	Expect(Connection->CurrentNetSpeed == 5000, "speed of a client");
	Level->NotifyReceivedText(Connection, TEXT("NETSPEED -7"));
	Expect(Connection->CurrentNetSpeed == 1800, "lowest speed");
	Level->NotifyReceivedText(Connection, TEXT("NETSPEED 99999999"));
	Expect(Connection->CurrentNetSpeed == 20000, "highest speed");
	Level->NotifyReceivedText(Connection, TEXT("USERFLAG 3"));
	Expect(Connection->UserFlags == 3, "flags of a client");
	Expect(Connection->State == USOCK_Open, "still connected");

	// Whoever leaves out the login could get past the password.
	Level->NotifyReceivedText(Connection, TEXT("JOIN"));
	Expect(Connection->State == USOCK_Closed && !Connection->Actor, "no joining without a login");
	Connection = Connect();
	Level->NotifyReceivedText(Connection, TEXT("JOINSPLIT GAMEPAD=1"));
	Expect(Connection->State == USOCK_Closed && Connection->Children.Num() == 0, "no second player without a login");
	Connection = Connect();
	Level->NotifyReceivedText(Connection, TEXT("HELLO MINVER=1 VER=1"));
	Expect(Connection->State == USOCK_Closed, "too old");

	// What follows a refusal in the same packet, and what comes out of its order.
	Level->NotifyReceivedText(Connection, TEXT("NETSPEED 5000"));
	Expect(Connection->CurrentNetSpeed == 10000, "nothing counts after a refusal");
	Connection = Connect();
	Level->NotifyReceivedText(Connection, TEXT("LOGIN RESPONSE=0 URL=?Name=Nobody"));
	Expect(Connection->State == USOCK_Closed && !Connection->bPassedChallenge, "no login without a challenge");
	Connection = Connect();
	Connection->bPassedChallenge = 1;
	Connection->Challenge = 7;
	Level->NotifyReceivedText(Connection, TEXT("HELLO MINVER=1 VER=1"));
	Level->NotifyReceivedText(Connection, TEXT("LOGIN RESPONSE=1 URL=?Name=Somebody"));
	Expect(Connection->State == USOCK_Open && Connection->Challenge == 7 && Connection->RequestURL == TEXT(""), "one login only");
	Level->NotifyReceivedText(Connection, TEXT("JOINSPLIT GAMEPAD=1"));
	Expect(Connection->State == USOCK_Closed && Connection->Children.Num() == 0, "no second player before the first");
	Connection = Connect();
	Connection->bPassedChallenge = 1;
	Connection->Actor = Make<APlayerController>();
	Level->NotifyReceivedText(Connection, TEXT("JOINSPLIT GAMEPAD=4"));
	Level->NotifyReceivedText(Connection, TEXT("JOINSPLIT"));
	Expect(Connection->State == USOCK_Open && Connection->Children.Num() == 0, "no player without one of the four gamepads");
	Connection->Actor = NULL;
}

static void TestClient()
{
	NetDriver->ServerConnection = Connect();
	Expect(!Level->IsServer() && Level->NotifyAcceptingConnection() == ACCEPTC_Reject, "client refuses connections");
	Expect(!Level->NotifySendingFile(NetDriver->ServerConnection, FGuid(0,0,0,0)), "client sends no files");
	UChannel* const Channel = NetDriver->ServerConnection->CreateChannel(CHTYPE_Control, 1, 0);
	Expect(!Level->NotifyAcceptingChannel(Channel), "server opens only channels for actors");
}

// Hits in the order that a test wants.
class FListHash : public FCollisionHashBase
{
public:
	TArray<FCheckResult>	Hits;
	INT						NumActors = 0;

	void Add(AActor* Actor, FLOAT Time)
	{
		FCheckResult Hit(Time);
		Hit.Actor = Actor;
		Hits.AddItem(Hit);
	}
	FCheckResult* List(FMemStack& Mem)
	{
		FCheckResult* First = NULL;
		for (INT Index = Hits.Num() - 1; Index >= 0; --Index)
		{
			FCheckResult* const Hit = new(Mem) FCheckResult(Hits(Index));
			Hit->GetNext() = First;
			First = Hit;
		}
		return First;
	}
	void AddActor(AActor* Actor)	{ ++NumActors; }
	void RemoveActor(AActor* Actor)	{ --NumActors; }
	FCheckResult* ActorLineCheck(FMemStack& Mem, const FVector&, const FVector&, const FVector&, DWORD, DWORD, AActor*)	{ return List(Mem); }
	FCheckResult* ActorPointCheck(FMemStack& Mem, const FVector&, const FVector&, DWORD TraceFlags, DWORD, UBOOL)		{ return TraceFlags == TRACE_Volumes ? NULL : List(Mem); }
	FCheckResult* ActorRadiusCheck(FMemStack&, const FVector&, FLOAT, DWORD)					{ return NULL; }
	FCheckResult* ActorEncroachmentCheck(FMemStack&, AActor*, FVector, FRotator, DWORD, DWORD)	{ return NULL; }
};

static void TestTraces()
{
	FListHash Hash;
	AActor* const A = Make<ABrush>();
	AActor* const B = Make<ABrush>();
	AActor* const C = Make<ABrush>();
	Hash.Add(A, 0.7f);
	Hash.Add(B, 0.2f);
	Hash.Add(C, 0.7f);
	Level->Hash = &Hash;
	FMemMark Mark(GMem);
	const FCheckResult* Hit = Level->MultiLineCheck(GMem, FVector(100,0,0), FVector(0,0,0), FVector(0,0,0), NULL, TRACE_Actors, NULL);
	Expect(Hit && Hit->Actor == B, "nearest hit first");
	Hit = (const FCheckResult*)Hit->Next;
	const FCheckResult* const Last = Hit ? (const FCheckResult*)Hit->Next : NULL;
	Expect(Hit && Hit->Actor == A && Last && Last->Actor == C && !Last->Next, "equal hits keep their order");

	FCheckResult Single(1.f);
	Expect(!Level->SingleLineCheck(Single, NULL, FVector(100,0,0), FVector(0,0,0), TRACE_Actors) && Single.Actor == B && Single.Time == 0.2f, "a single line finds the nearest");
	Expect(!Level->EncroachingWorldGeometry(Single, FVector(0,0,0), FVector(0,0,0), 0, NULL) == !Hash.Hits.Num(), "a box finds actors");

	// The geometry is not forgotten because of the actors.
	UModel* const Empty = Level->Model;
	Level->Model = new(Level) UModel(NULL, 0);
	INT NumHits = 0, NumLevel = 0;
	for (Hit = Level->MultiPointCheck(GMem, FVector(0,0,0), FVector(0,0,0), 0, Info, 1); Hit; Hit = (const FCheckResult*)Hit->Next)
	{
		++NumHits;
		NumLevel += Hit->Actor == Info;
	}
	Expect(NumHits == 4 && NumLevel == 1, "a box finds actors and geometry");
	Hash.Hits.Empty();
	Expect(!Level->SingleLineCheck(Single, NULL, FVector(100,0,0), FVector(0,0,0), TRACE_World | TRACE_ShadowCast) && Single.Actor == Info && !Single.Time,
		"a level without rooms is solid for light");
	Level->Model = Empty;
	Expect(Level->SingleLineCheck(Single, NULL, FVector(100,0,0), FVector(0,0,0), TRACE_Actors) && !Single.Actor && Single.Time == 1.f, "a free line");
	Mark.Pop();
	Level->Hash = NULL;
}

static void TestTimers()
{
	const FName Ring(TEXT("Ring")), Bell(TEXT("Bell"));
	AActor::StaticClass()->FuncMap.Set(Ring, new(AActor::StaticClass(), TEXT("Ring"), RF_Public) UFunction(NULL));
	AActor* const Actor = Make<ABrush>();
	Actor->XLevel = Level;
	Actor->Level = Info;
	Actor->SetFuncTimer(Bell, 1, 1, 0, 0, 0);
	Expect(Actor->FuncTimers.Num() == 0, "no timer without a function");
	if (!Actor->FindFunction(Ring))
	{
		Expect(false, "function of the test");
		return;
	}
	Expect(!Actor->FuncTimerIsActive(Ring) && Actor->GetFuncTimerCount(Ring) == -1.f && Actor->GetFuncTimerRate(Ring) == 0.f, "no timer yet");
	Actor->SetFuncTimer(Ring, 1, 1, 0, 0, 0);
	Actor->UpdateTimers(0.75f);
	Expect(Actor->FuncTimerIsActive(Ring) && Actor->GetFuncTimerCount(Ring) == 0.75f && Actor->GetFuncTimerRate(Ring) == 1.f, "running timer");
	Actor->UpdateTimers(0.75f);
	Expect(Actor->GetFuncTimerCount(Ring) == 0.5f, "a loop keeps the rest of the time");
	Actor->SetFuncTimer(Ring, 2, 0, 1, 0, 0);
	Expect(Actor->FuncTimers.Num() == 1 && Actor->GetFuncTimerRate(Ring) == 3.f && Actor->GetFuncTimerCount(Ring) == 0.5f, "a longer time");
	Actor->UpdateTimers(2.5f);
	Expect(!Actor->FuncTimerIsActive(Ring), "called once");

	Actor->SetFuncTimer(Ring, 1, 1, 0, 0, 2);
	Actor->UpdateTimers(1.5f);
	Expect(Actor->GetFuncTimerCount(Ring) == 0.f, "waits for its delay");
	Actor->SetFuncTimer(Ring, 5, 1, 0, 1, 0);
	Actor->SetFuncTimer(Ring, 6, 1, 0, 1, 0);
	Expect(Actor->FuncTimers.Num() == 3, "several timers");
	Actor->DisableFuncTimer(Ring, 0);
	Expect(Actor->FuncTimers.Num() == 2 && Actor->GetFuncTimerRate(Ring) == 5.f, "one timer less");
	Actor->DisableFuncTimer(Ring, 1);
	Expect(Actor->FuncTimers.Num() == 0, "no timer left");

	Actor->TimerRate = 1;
	Actor->bTimerLoop = 0;
	Actor->UpdateTimers(1.5f);
	Expect(Actor->TimerRate == 0.f, "timer of the actor ends");
}

static void TestLife()
{
	FListHash Hash;
	Level->Hash = &Hash;
	Level->iFirstDynamicActor = 1;
	Expect(!Level->SpawnActor(NULL) && !Level->SpawnActor(UObject::StaticClass()), "only classes of actors");
	APhysicsVolume* const Volume = Make<ADefaultPhysicsVolume>();
	Volume->XLevel = Level;
	Info->PhysicsVolume = Volume;

	const INT Before = Level->Actors.Num();
	AActor* const Owner = Level->SpawnActor(ALevelActor::StaticClass(), NAME_None, FVector(1,2,3));
	Expect(Owner && (Level->Actors.Num() == Before + 1 && Owner->Location == FVector(1,2,3) && Owner->Level == Info && Owner->Region.Zone == Info), "a new actor");
	AActor* const Base = Level->SpawnActor(ALevelActor::StaticClass());
	AActor* const Rider = Level->SpawnActor(ALevelActor::StaticClass(), NAME_None, FVector(0,0,0), FRotator(0,0,0), NULL, 0, 0, Base);
	if (!Expected(Base && Rider, "actors for the test"))
		return;
	Rider->SetBase(Base);
	Base->Touching.AddItem(Rider);
	Rider->Touching.AddItem(Base);
	Expect(Level->DestroyActor(Base) && Base->bDeleteMe && !Rider->Base && !Rider->Touching.Num() && !Base->Attached.Num(), "nobody holds a destroyed actor");
	Expect(Level->DestroyActor(Base) == 1, "destroyed only once");
	Level->CleanupDestroyed(0);
	Expect(Level->FirstDeleted == Base, "waits for more");
	Rider->Owner = NULL;		// The scripts' variables are cleaned by their properties, which are missing here.
	Level->CleanupDestroyed(1);
	Expect(!Level->FirstDeleted && Level->Actors.FindItemIndex(Rider) != INDEX_NONE && Level->Actors.FindItemIndex(NULL) == INDEX_NONE, "the list has no gaps");
	Rider->bNoDelete = 1;
	Expect(!Level->DestroyActor(Rider) && Level->DestroyActor(Rider, 0, 0, 1), "only by force");
	Level->Hash = NULL;
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	AddRole(TEXT("Role"));
	AddRole(TEXT("RemoteRole"));
	NetDriver = new UListDriver;

	Info = Make<ALevelInfo>();
	Info->TimeDilation = 1;
	Level = Make<ULevel>();
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Actors.AddItem(Info);
	Info->XLevel = Level;
	Info->Level = Info;
	Info->Region = FPointRegion(Info);
	GEngineMem.Init(65536);
	TestTraces();
	TestTimers();
	TestList();
	TestLife();
	TestServer();
	TestClient();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
