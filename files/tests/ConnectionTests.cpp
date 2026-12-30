// Two sides of a network game in one program: what arrives when packets get lost, come twice or in another order.
#include "Engine.h"
#include "UnNet.h"
#include "UnLinker.h"
#include "SystemMalloc.h"
#include "FConfigCacheIni.h"
#include "FFeedbackContextAnsi.h"
#ifdef _WIN32
#include "FFileManagerWindows.h"
#else
#include <errno.h>
#include "FFileManagerLinux.h"
#endif

#include <deque>
#include <functional>
#include <stdio.h>
#include <string>
#include <vector>

#undef GPackage
#define GPackage TEXT("ConnectionTests")

static INT Failures = 0;

static void Expect(bool Condition, const ANSICHAR* What)
{
	if (!Condition)
	{
		fprintf(stderr, "FAIL: %s\n", What);
		++Failures;
	}
}

// What would end the game ends the test.
class FTestError : public FOutputDeviceError
{
	void Serialize(const TCHAR* Text, EName)
	{
		fprintf(stderr, "FAIL: the game stops: %s\n", Text);
		_Exit(1);
	}
	void HandleError() {}
};

// The same numbers in every run and on every system.
static DWORD RandomState = 1;
static INT Random(INT Max)
{
	RandomState = RandomState * 1664525 + 1013904223;
	return (RandomState >> 8) % Max;
}

struct FHash
{
	DWORD Value = 2166136261u;
	void Add(const void* Data, INT Count)
	{
		for (INT Index = 0; Index < Count; ++Index)
			Value = (Value ^ ((const BYTE*)Data)[Index]) * 16777619u;
	}
};

static const EChannelType TestChannelType = (EChannelType)4;

class UTestChannel : public UChannel
{
	DECLARE_CLASS(UTestChannel, UChannel, CLASS_Transient, ConnectionTests);
	void StaticConstructor()
	{
		ChannelClasses[TestChannelType] = GetClass();
		GetDefault<UTestChannel>()->ChType = TestChannelType;
	}
	UTestChannel() {}
	virtual void ReceivedBunch(FInBunch& Bunch);
};

class UTestConnection : public UNetConnection
{
	DECLARE_CLASS(UTestConnection, UNetConnection, CLASS_Transient, ConnectionTests);
	UTestConnection() {}
	UTestConnection(UNetDriver* InDriver, EConnectionState InState) : UNetConnection(InDriver, FURL(NULL))
	{
		State = InState;
		MaxPacket = 512;
		PacketOverhead = 32;
		CurrentNetSpeed = 1000000;
		InitOut();
	}
	virtual FString LowLevelGetRemoteAddress()	{ return TEXT("test"); }
	virtual FString LowLevelDescribe()			{ return TEXT("test"); }
	virtual void LowLevelSend(void* Data, INT Count);
};

class UTestDriver : public UNetDriver
{
	DECLARE_CLASS(UTestDriver, UNetDriver, CLASS_Transient, ConnectionTests);
	UTestDriver()
	{
		InitialConnectTimeout = 150.f;
		ConnectionTimeout = 15.f;
		KeepAliveTime = 0.2f;
	}
	virtual void LowLevelDestroy()				{}
	virtual FString LowLevelGetNetworkNumber()	{ return TEXT("test"); }
};

IMPLEMENT_CLASS(UTestChannel);
IMPLEMENT_CLASS(UTestConnection);
IMPLEMENT_CLASS(UTestDriver);

struct FSide : public FNetworkNotify
{
	UTestDriver*		Driver = NULL;
	UTestConnection*	Connection = NULL;
	std::deque<std::vector<BYTE>> Arriving;
	std::vector<std::string> Texts;
	std::function<void(const std::string&)> OnText;
	INT					Sent = 0;
	FHash				SentBytes, ReceivedData;

	EAcceptConnection NotifyAcceptingConnection()		{ return ACCEPTC_Accept; }
	void NotifyAcceptedConnection(UNetConnection*)		{}
	UBOOL NotifyAcceptingChannel(UChannel*)				{ return 1; }
	ULevel* NotifyGetLevel()							{ return NULL; }
	UBOOL NotifySendingFile(UNetConnection*, FGuid)		{ return 1; }
	void NotifyReceivedFile(UNetConnection*, INT, const TCHAR*, UBOOL) {}
	void NotifyProgress(const TCHAR*, const TCHAR*, FLOAT) {}
	void NotifyStandbyHack(UBOOL)						{}
	void NotifyReceivedText(UNetConnection*, const TCHAR* Text)
	{
		Texts.push_back(Text);
		if (OnText)
			OnText(Texts.back());
	}
};

// Client and server. Filter tells what happens to a packet: how many times it arrives.
struct FPair
{
	FSide Client, Server;
	std::function<INT(bool FromClient, INT Number)> Filter;
	bool Reorder = false;
	bool Damage = false;

	FPair()
	{
		for (FSide* Side : { &Client, &Server })
		{
			Side->Driver = new UTestDriver;
			Side->Driver->Notify = Side;
			Side->Connection = new UTestConnection(Side->Driver, Side == &Client ? USOCK_Pending : USOCK_Open);
		}
		Client.Driver->ServerConnection = Client.Connection;
		Server.Driver->ClientConnections.AddItem(Server.Connection);
		Client.Connection->CreateChannel(CHTYPE_Control, 1, 0);
	}
	~FPair()
	{
		Filter = nullptr;
		delete Client.Driver;
		delete Server.Driver;
	}

	void Deliver(FSide& Side)
	{
		while (!Side.Arriving.empty() && Side.Connection->State != USOCK_Closed)
		{
			std::vector<BYTE> Packet = Side.Arriving.front();
			Side.Arriving.pop_front();
			Side.Connection->ReceivedRawPacket(Packet.data(), (INT)Packet.size());
		}
	}
	void Tick(FLOAT Seconds = 0.02f)
	{
		Client.Driver->Time += Seconds;
		Server.Driver->Time += Seconds;
		Deliver(Server);
		Server.Connection->Tick();
		Deliver(Client);
		Client.Connection->Tick();
	}
	void Send(void* Data, INT Count, UNetConnection* From)
	{
		const bool FromClient = From == Client.Connection;
		FSide& Sender = FromClient ? Client : Server;
		FSide& Receiver = FromClient ? Server : Client;
		Sender.SentBytes.Add(Data, Count);
		const INT Copies = Filter ? Filter(FromClient, Sender.Sent) : 1;
		++Sender.Sent;
		for (INT Copy = 0; Copy < Copies; ++Copy)
		{
			std::vector<BYTE> Packet((BYTE*)Data, (BYTE*)Data + Count);
			if (Damage && Random(4) == 0)
				for (INT Bits = 1 + Random(8); Bits > 0; --Bits)
					Packet[Random(Count)] ^= 1 << Random(8);
			if (Reorder && !Receiver.Arriving.empty() && Random(4) == 0)
				Receiver.Arriving.insert(Receiver.Arriving.end() - 1, Packet);
			else
				Receiver.Arriving.push_back(Packet);
		}
	}
};

static FPair* Pair = NULL;

void UTestConnection::LowLevelSend(void* Data, INT Count)
{
	Pair->Send(Data, Count, this);
}

void UTestChannel::ReceivedBunch(FInBunch& Bunch)
{
	FSide& Side = Connection == Pair->Client.Connection ? Pair->Client : Pair->Server;
	const INT Header[3] = { ChIndex, Bunch.GetNumBits(), Bunch.GetbReliable() };
	Side.ReceivedData.Add(Header, sizeof(Header));
	Side.ReceivedData.Add(Bunch.GetData(), Bunch.GetNumBytes());
}

static std::string Number(const char* Name, INT Value)
{
	return std::string(Name) + " " + std::to_string(Value);
}

static bool InOrder(const std::vector<std::string>& Texts, const char* Name, INT Count)
{
	if ((INT)Texts.size() != Count)
	{
		fprintf(stderr, "%d of %d messages arrived\n", (INT)Texts.size(), Count);
		return false;
	}
	for (INT Index = 0; Index < Count; ++Index)
		if (Texts[Index] != Number(Name, Index))
			return false;
	return true;
}

// The first packets of a player that joins. Either side can lose one.
static void TestJoin(INT LostFromClient, INT LostFromServer, const ANSICHAR* What)
{
	FPair Game;
	Pair = &Game;
	bool Welcome = false;
	Game.Filter = [&](bool FromClient, INT Number) { return Number == (FromClient ? LostFromClient : LostFromServer) ? 0 : 1; };
	Game.Server.OnText = [&](const std::string& Text)
	{
		if (Text == "HELLO")
			Game.Server.Connection->Logf(TEXT("CHALLENGE"));
		if (Text == "LOGIN")
			Game.Server.Connection->Logf(TEXT("WELCOME"));
		Game.Server.Connection->FlushNet();
	};
	Game.Client.OnText = [&](const std::string& Text)
	{
		if (Text == "CHALLENGE")
			Game.Client.Connection->Logf(TEXT("LOGIN"));
		if (Text == "WELCOME")
			Welcome = true;
	};
	Game.Client.Connection->Logf(TEXT("HELLO"));
	Game.Client.Connection->FlushNet();
	for (INT Frame = 0; Frame < 500 && !Welcome; ++Frame)
		Game.Tick();
	Expect(Welcome, What);
}

// A second player on the machine of the client has a connection object too, which goes with its parent.
static void TestSecondPlayer()
{
	FPair Game;
	Pair = &Game;
	UNetConnection* Parent = Game.Server.Connection;
	UObject* Child = Parent->Driver->CreateChild(Parent);
	Expect(Child->GetClass() == UChildConnection::StaticClass() && UObject::GetIndexedObject(Child->GetIndex()) == Child,
		"the connection of a second player is a known object");
	Expect(Child->ConditionalDestroy() != 0, "the connection of a second player ends");
}

// One message in every packet, every tenth packet of the server is lost.
static void TestLong(INT Count, INT LostFrom, const ANSICHAR* What)
{
	FPair Game;
	Pair = &Game;
	Game.Client.Connection->Logf(TEXT("HELLO"));
	Game.Client.Connection->FlushNet();
	for (INT Frame = 0; Frame < 10; ++Frame)
		Game.Tick();
	Game.Filter = [&](bool FromClient, INT Number) { return !FromClient && Number >= LostFrom && Number % 10 == 0 ? 0 : 1; };
	for (INT Index = 0; Index < Count; ++Index)
	{
		for (INT Wait = 0; Wait < 2000 && !Game.Server.Connection->Channels[0]->IsNetReady(1); ++Wait)
			Game.Tick();
		Game.Server.Connection->Logf(TEXT("message %i"), Index);
		Game.Server.Connection->FlushNet();
		Game.Tick(0.001f);
	}
	for (INT Frame = 0; Frame < 300; ++Frame)
		Game.Tick();
	Expect(InOrder(Game.Client.Texts, "message", Count), What);
}

// Everything at once: texts both ways, channels that open and close, data that may get lost.
static void TestMixed(bool Loss, DWORD ClientBytes, DWORD ServerBytes, DWORD ClientData, const ANSICHAR* What)
{
	RandomState = 20040510;
	FPair Game;
	Pair = &Game;
	Game.Reorder = Loss;
	Game.Filter = [&](bool FromClient, INT Number)
	{
		if (!Loss || Number < 2)
			return 1;
		const INT Chance = Random(100);
		return Chance < 8 ? 0 : Chance < 12 ? 2 : 1;
	};
	Game.Client.Connection->Logf(TEXT("text 0"));
	INT ClientTexts = 1, ServerTexts = 0;
	UNetConnection* Server = Game.Server.Connection;
	for (INT Frame = 0; Frame < 4000; ++Frame)
	{
		Game.Tick();
		if (!Server->Channels[0] || Frame > 3500)
			continue;
		if (Random(3) == 0 && Game.Client.Connection->Channels[0]->IsNetReady(1))
			Game.Client.Connection->Logf(TEXT("text %i"), ClientTexts++);
		for (INT Texts = Random(4); Texts > 0 && Server->Channels[0]->IsNetReady(1); --Texts)
			Server->Logf(TEXT("text %i"), ServerTexts++);
		if (Random(5) == 0)
			if (UChannel* Channel = Server->CreateChannel(TestChannelType, 1))
			{
				// A channel that is opened and closed by one bunch needs no answer, all others are reliable at first.
				const UBOOL Temporary = Random(3) == 0;
				FOutBunch Bunch(Channel, Temporary);
				Bunch.SetbReliable(!Temporary);
				INT Value = Random(1 << 20);
				Bunch << Value;
				Channel->SendBunch(&Bunch, 1);
			}
		for (INT Index = Server->OpenChannels.Num() - 1; Index >= 0; --Index)
		{
			UChannel* Channel = Server->OpenChannels(Index);
			if (Channel->ChType != TestChannelType || Channel->bClosing || Channel->bOpenTemporary || !Channel->IsNetReady(1))
				continue;
			const INT Action = Random(20);
			if (Action == 0)
				Channel->Close();
			else if (Action < 8)
			{
				FOutBunch Bunch(Channel, 0);
				Bunch.SetbReliable(Action < 4);
				for (INT Bits = Random(200); Bits > 0; --Bits)
					Bunch.WriteBit(Random(2));
				if (Bunch.GetNumBits())
					Channel->SendBunch(&Bunch, Random(2));
			}
		}
	}
	Expect(InOrder(Game.Client.Texts, "text", ServerTexts) && InOrder(Game.Server.Texts, "text", ClientTexts), What);
	const bool Same = Game.Client.SentBytes.Value == ClientBytes && Game.Server.SentBytes.Value == ServerBytes && Game.Client.ReceivedData.Value == ClientData;
	if (!Same)
		fprintf(stderr, "packets %d %d: 0x%08x, 0x%08x, 0x%08x\n", Game.Client.Sent, Game.Server.Sent,
			(DWORD)Game.Client.SentBytes.Value, (DWORD)Game.Server.SentBytes.Value, (DWORD)Game.Client.ReceivedData.Value);
	Expect(Same, "the packets are those of the original game");
}

// Anybody can send anything to a server.
static void TestGarbage()
{
	RandomState = 7;
	FPair Game;
	Pair = &Game;
	Game.Client.Connection->Logf(TEXT("HELLO"));
	Game.Client.Connection->FlushNet();
	for (INT Frame = 0; Frame < 10; ++Frame)
		Game.Tick();
	for (INT Index = 0; Index < 20000; ++Index)
	{
		BYTE Data[600];
		const INT Count = Random(Index & 1 ? 12 : 600);
		for (INT Byte = 0; Byte < Count; ++Byte)
			Data[Byte] = Random(256);
		if (Count && Random(8) == 0)
			Data[Count - 1] = 0;
		Game.Server.Connection->State = USOCK_Open;
		Game.Server.Connection->ReceivedRawPacket(Data, Count);
	}
	Expect(true, "a server survives broken packets");
}

// Texts with a length that nobody writes. The scripts and the files send them.
static void TestBrokenTexts()
{
	static BYTE Longest[] = { 0, 0, 0, 0x80, 'a' };				// 0x80000000, its negative is the same.
	static BYTE Negative[] = { 0xfd, 0xff, 0xff, 0xff, 'a', 0, 'b', 0, 'c', 0 };	// Three characters of 16 bits.
	static BYTE Endless[] = { 3, 0, 0, 0, 'a', 'b', 'c' };				// Without a zero at the end.
	FBitReader First(Longest, sizeof(Longest) * 8);
	FString Text;
	First << Text;
	Expect(First.IsError() && Text.Len() == 0, "a text of an impossible length is an error");
	Text += TEXT("still usable");
	Expect(Text == TEXT("still usable"), "and leaves nothing behind");

	for (FBitReader Reader : { FBitReader(Negative, sizeof(Negative) * 8), FBitReader(Endless, sizeof(Endless) * 8) })
	{
		FString Short;
		Reader << Short;
		Expect(!Reader.IsError() && strlen(*Short) == 2 && Short.Len() == 2, "a text ends where its length says");
	}
}

static ULinkerLoad* MakePackage(const TCHAR* Name)
{
	const FString File = FString::Printf(TEXT("ConnectionTests-%s.u"), Name);
	UPackage* Package = UObject::CreatePackage(NULL, Name);
	const std::string Text(100000, 'x');
	new(Package, FName(*FString::Printf(TEXT("%sText"), Name)), RF_Public | RF_Standalone) UTextBuffer(Text.c_str());
	UObject::SavePackage(Package, NULL, RF_Standalone, *File);
	UObject::BeginLoad();
	ULinkerLoad* Linker = UObject::GetPackageLinker(Package, *File, LOAD_NoWarn, NULL, NULL);
	UObject::EndLoad();
	return Linker;
}

// A player skips a file that is on the way. That is no reason to take it from the others.
static void TestSkip(INT NetSpeed, bool bOnTheWay)
{
	ULinkerLoad* Linkers[2] = { MakePackage(TEXT("SkipFirst")), MakePackage(TEXT("SkipSecond")) };
	{
		FPair Game;
		Pair = &Game;
		UPackageMap* Master = Game.Server.Driver->MasterMap;
		Game.Server.Driver->AllowDownloads = 1;
		Game.Server.Connection->CurrentNetSpeed = NetSpeed;
		Game.Server.OnText = [&](const std::string& Text)
		{
			FGuid Guid(0, 0, 0, 0);
			if (Text.compare(0, 5, "SKIP ") == 0 && Parse(Text.c_str(), TEXT("GUID="), Guid))	// As a level does it.
				Game.Server.Connection->PackageMap->RemovePackage(Guid);
		};
		for (ULinkerLoad* Linker : Linkers)
		{
			Master->AddLinker(Linker);
			FPackageInfo& Info = *new(*Game.Client.Connection->PackageMap->List) FPackageInfo(NULL);
			Info.Parent = Linker->LinkerRoot;
			Info.Guid = Linker->Summary.Guid;
			Info.FileSize = Info.DownloadSize = Linker->Loader->TotalSize();
			Info.PackageFlags = PKG_AllowDownload | PKG_ClientOptional;
		}
		Master->Compute();
		Game.Server.Connection->PackageMap->Copy(Master);
		const INT Objects = Master->GetMaxObjectIndex();

		Game.Client.Connection->Logf(TEXT("HELLO"));
		Game.Client.Connection->FlushNet();
		for (INT Frame = 0; Frame < 5; ++Frame)
			Game.Tick();
		Game.Client.Connection->ReceiveFile(0);
		for (INT Frame = 0; Frame < 3; ++Frame)
			Game.Tick();
		if (bOnTheWay)
			for (INT Frame = 0; Frame < 5; ++Frame)
				Game.Tick();
		UDownload* Download = Game.Client.Connection->Download;
		Expect(Download && Download->Transfered > 0 && Download->Transfered < (*Master->List)(0).FileSize, "a file is on the way");
		Expect(Download && Download->TrySkipFile() != 0, "it can be skipped");
		for (INT Frame = 0; Frame < 20; ++Frame)
			Game.Tick();
		Expect(Master->List->Num() == 2 && Master->GetMaxObjectIndex() == Objects, "a file that one player skips stays in the list of the server");
		UPackageMap* Own = Game.Server.Connection->PackageMap;
		Expect(Own->List->Num() == 1 && Own->GetMaxObjectIndex() == Linkers[1]->ExportMap.Num(), "and leaves the list of the player");
	}
	UObject::ResetLoaders(NULL, 0, 1);
	GFileManager->Delete(TEXT("ConnectionTests-SkipFirst.u"));
	GFileManager->Delete(TEXT("ConnectionTests-SkipSecond.u"));
}

// While a demo plays there is nobody to answer, however much there is to say.
static void TestDemoAnswers()
{
	UDemoRecDriver* Driver = new UDemoRecDriver;
	FSide Side;
	Driver->Notify = &Side;
	Driver->ServerConnection = new UDemoRecConnection(Driver, FURL(NULL));
	Driver->ServerConnection->State = USOCK_Open;
	Driver->ServerConnection->CreateChannel(CHTYPE_Control, 1, 0);
	for (INT i = 0; i < 100; ++i)
		Driver->ServerConnection->Logf(TEXT("HAVE GUID=00000000000000000000000000000000 GEN=%i"), i);
	Expect(true, "a demo with many other versions of packages plays");
	delete Driver;
}

// A game goes on in which some packets are damaged on the way. Nothing has to arrive, but nobody may crash.
static void TestDamage(DWORD Seed)
{
	RandomState = Seed;
	FPair Game;
	Pair = &Game;
	Game.Damage = true;
	UNetConnection* Connections[2] = { Game.Client.Connection, Game.Server.Connection };
	for (INT Frame = 0; Frame < 3000; ++Frame)
	{
		for (UNetConnection* Connection : Connections)
			Connection->State = USOCK_Open;
		Game.Tick();
		for (UNetConnection* Connection : Connections)
		{
			if (Connection->Channels[0] && Connection->Channels[0]->IsNetReady(1))
				Connection->Logf(TEXT("text %i"), Frame);
			if (Random(3) == 0)
				if (UChannel* Channel = Connection->CreateChannel(TestChannelType, 1))
				{
					FOutBunch Bunch(Channel, Random(4) == 0);
					Bunch.SetbReliable(Random(2));
					Bunch << Frame;
					Channel->SendBunch(&Bunch, 1);
				}
			for (INT Index = Connection->OpenChannels.Num() - 1; Index >= 0; --Index)
			{
				UChannel* Channel = Connection->OpenChannels(Index);
				if (Channel->ChType == TestChannelType && Random(20) == 0)
					Channel->Close();
			}
		}
	}
	Expect(true, "both sides survive damaged packets");
}

// Data around the size of a packet: it arrives whole, or who sends is told that it does not fit.
static void TestLarge()
{
	FPair Game;
	Pair = &Game;
	Game.Client.Connection->Logf(TEXT("HELLO"));
	Game.Client.Connection->FlushNet();
	for (INT Frame = 0; Frame < 10; ++Frame)
		Game.Tick();
	std::vector<std::string> Sent;
	for (INT Size = 400; Size < 1100; ++Size)
	{
		const std::string Text(Size, 'a' + Size % 26);
		Game.Server.Connection->Logf(TEXT("%s"), Text.c_str());
		if (Size <= 497)
			Sent.push_back(Text);
		for (INT Frame = 0; Frame < 5; ++Frame)
			Game.Tick();
	}
	Expect(Game.Client.Texts == Sent, "texts that fit into a packet arrive, longer ones are left out");
}

static void AddRole(const TCHAR* Name)
{
	new(AActor::StaticClass(), Name, RF_Public)UByteProperty(EC_CppProperty, 0, TEXT(""), 0);
}

int main(int Count, char** Arguments)
{
	static FSystemMalloc Malloc;
	static FFeedbackContextAnsi Warn;
#ifdef _WIN32
	static FFileManagerWindows FileManager;
#else
	static FFileManagerLinux FileManager;
#endif
	GMalloc = &Malloc;
	GFileManager = &FileManager;
	GWarn = &Warn;
	static FTestError Error;
	GError = &Error;
	GLog = GNull;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	GMem.Init(65536);
	GIsClient = GIsServer = GIsEditor = 1;		// Objects for either are loaded.
	UObject::StaticInit();
	GSys = new USystem;
	GEngineStats.Init();
	AddRole(TEXT("Role"));
	AddRole(TEXT("RemoteRole"));

	const std::string Only = Count > 1 ? Arguments[1] : "";
	const auto Wanted = [&](const char* Name) { return Only.empty() || Only == Name; };
	if (Wanted("mixed"))
		TestMixed(false, 0x143ee36c, 0x4687ab6a, 0x03625689, "all messages arrive in order");
	if (Wanted("loss"))
		TestMixed(true, 0xd5220fc5, 0xad6ab9be, 0xa63c62f4, "all messages arrive in order although packets get lost");
	if (Wanted("join"))
	{
		TestJoin(-1, -1, "joining");
		TestJoin(0, -1, "joining when the first packet of the client is lost");
		TestJoin(-1, 0, "joining when the first packet of the server is lost");
		TestJoin(1, 1, "joining when the second packets are lost");
		TestSecondPlayer();
	}
	if (Wanted("long"))
		TestLong(20000, 17000, "messages are sent again after more than 16384 packets");
	if (Wanted("sequence"))
		TestLong(70000, 100000, "messages arrive after more than 65536 of them");
	if (Wanted("garbage"))
		TestGarbage();
	if (Wanted("texts"))
		TestBrokenTexts();
	if (Wanted("skip"))
	{
		TestSkip(100000, true);
		TestSkip(1000000, false);		// The server has sent everything already when it hears of it.
	}
	if (Wanted("demo"))
		TestDemoAnswers();
	if (Wanted("damage"))
		for (DWORD Seed = 1; Seed <= 5; ++Seed)
			TestDamage(Seed);
	if (Wanted("large"))
		TestLarge();
	fprintf(stderr, "%s\n", Failures ? "failed" : "passed");
	fflush(NULL);
	_Exit(Failures != 0);
}
