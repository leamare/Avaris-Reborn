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
}

static void TestClient()
{
	NetDriver->ServerConnection = Connect();
	Expect(!Level->IsServer() && Level->NotifyAcceptingConnection() == ACCEPTC_Reject, "client refuses connections");
	Expect(!Level->NotifySendingFile(NetDriver->ServerConnection, FGuid(0,0,0,0)), "client sends no files");
	UChannel* const Channel = NetDriver->ServerConnection->CreateChannel(CHTYPE_Control, 1, 0);
	Expect(!Level->NotifyAcceptingChannel(Channel), "server opens only channels for actors");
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
	AddRole(TEXT("Role"));
	AddRole(TEXT("RemoteRole"));
	NetDriver = new UListDriver;

	Info = Make<ALevelInfo>();
	Info->TimeDilation = 1;
	Level = Make<ULevel>();
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Actors.AddItem(Info);
	TestList();
	TestServer();
	TestClient();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
