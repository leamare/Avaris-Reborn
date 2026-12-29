// Started from the network code of OpenUT2k4 (Net/UE2ServerConnection.cpp and Net/UE2NetJoin.cpp, commit a3e35ed),
// MIT License, Copyright (c) 2026 OpenUT2k4 contributors. It has no demos; they were added here for Unreal Championship 2.
//
// The file is a row of records without a header:
//
//   FLOAT  seconds since the frame before
//   INT    number of the frame
//   INT    length of the packet, 0 if the record only tells that there was a frame
//   BYTE   the packet
#include "Engine.h"
#include "UnNet.h"

IMPLEMENT_CLASS(UDemoRecConnection);
IMPLEMENT_CLASS(UDemoRecDriver);
IMPLEMENT_CLASS(UDemoPlayPendingLevel);

static const INT DemoPacketSize = 512;
static const INT DemoNetSpeed = 1000000;
static const INT FrameHeaderSize = sizeof(FLOAT) + sizeof(INT);
static const FLOAT LongestFrame = 1.f;		// Seconds to wait for the next frame of a demo at most.

/*-----------------------------------------------------------------------------
	UDemoRecConnection.
-----------------------------------------------------------------------------*/

UDemoRecConnection::UDemoRecConnection(UNetDriver* InDriver, const FURL& InURL)
:	UNetConnection(InDriver, InURL)
{
	MaxPacket = DemoPacketSize;
	bInternalAck = true;		// Nothing gets lost in a file.
	CurrentNetSpeed = DemoNetSpeed;
}

void UDemoRecConnection::LowLevelSend(void* Data, INT Count)
{
	if (!GetDriver()->ServerConnection)
		GetDriver()->WritePacket(Data, Count);
}

// While a demo plays there is nobody to send to.
void UDemoRecConnection::FlushNet()
{
	if (!GetDriver()->ServerConnection)
		Super::FlushNet();
}

void UDemoRecConnection::HandleClientPlayer(APlayerController* PC)
{
	Super::HandleClientPlayer(PC);
	PC->bDemoOwner = 1;
}

/*-----------------------------------------------------------------------------
	UDemoRecDriver.
-----------------------------------------------------------------------------*/

void UDemoRecDriver::StaticConstructor()
{
	new(GetClass(), TEXT("DemoSpectatorClass"), RF_Public) UStrProperty(CPP_PROPERTY(DemoSpectatorClass), TEXT("Client"), CPF_Config);
}

void UDemoRecDriver::LowLevelDestroy()
{
	debugf(TEXT("Closing the demo %s"), *DemoFilename);
	delete FileAr;
	FileAr = NULL;
}

ULevel* UDemoRecDriver::GetLevel()
{
	ULevel* Level = Notify->NotifyGetLevel();
	check(Level);
	return Level;
}

UBOOL UDemoRecDriver::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (DemoEnded)
		return 0;
	if (ParseCommand(&Cmd, TEXT("DEMOREC")) || ParseCommand(&Cmd, TEXT("DEMOPLAY")))
	{
		Ar.Logf(ServerConnection ? TEXT("Demo playback currently active: %s") : TEXT("Demo recording currently active: %s"), *DemoFilename);
		return 1;
	}
	if (!ParseCommand(&Cmd, TEXT("STOPDEMO")))
		return 0;

	Ar.Logf(TEXT("Demo %s stopped at frame %d"), *DemoFilename, FrameNum);
	if (ServerConnection)
	{
		Loop = 0;
		DemoEnded = 1;
		ServerConnection->State = USOCK_Closed;
		return 1;
	}
	GetLevel()->DemoRecDriver = NULL;
	delete this;
	return 1;
}

UBOOL UDemoRecDriver::UpdateDemoTime(FLOAT* DeltaTime)
{
	const DOUBLE Now = appSeconds();
	ULevel* Level = Notify->NotifyGetLevel();
	if (ServerConnection)
	{
		++FrameNum;
		if (!InitialFrameStart && Level && Level->FinishedPrecaching)
		{
			PlaybackStartTime = Now;
			InitialFrameStart = FrameNum;
		}
		if (ServerConnection->State == USOCK_Open)
			WaitForNextFrame(*DeltaTime);
		LastDeltaTime = *DeltaTime;
		LastFrameTime = appSeconds();
		return 0;
	}

	// A player who records can have a much higher frame rate than a demo needs.
	DemoRecMultiFrameDeltaTime += *DeltaTime;
	if (GetLevel()->GetLevelInfo()->NetMode != NM_DedicatedServer && Now - LastClientRecordTime < 1.0 / NetServerMaxTickRate)
		return 0;
	++FrameNum;
	LastClientRecordTime = Now;
	LastDeltaTime = DemoRecMultiFrameDeltaTime;
	DemoRecMultiFrameDeltaTime = 0.f;
	WritePacket(NULL, 0);		// There may be nothing to send in this frame.
	return 1;
}

/*-----------------------------------------------------------------------------
	Recording.
-----------------------------------------------------------------------------*/

UBOOL UDemoRecDriver::InitListen(FNetworkNotify* InNotify, FURL& ListenURL, FString& Error)
{
	if (!Super::InitListen(InNotify, ListenURL, Error))
		return 0;
	DemoFilename = ListenURL.Map;
	FileAr = GFileManager->CreateFileWriter(*DemoFilename);
	if (!FileAr)
	{
		Error = FString::Printf(TEXT("Couldn't open demo file %s for writing"), *DemoFilename);
		return 0;
	}

	UDemoRecConnection* Connection = new UDemoRecConnection(this, ListenURL);
	Connection->State = USOCK_Open;
	Connection->InitOut();
	ClientConnections.AddItem(Connection);

	// The packages: those of the server, if this is a player on one.
	ULevel* Level = GetLevel();
	UGameEngine* GameEngine = CastChecked<UGameEngine>(Level->Engine);
	const BYTE NetMode = Level->GetLevelInfo()->NetMode;
	if (NetMode == NM_Client)
		MasterMap->CopyLinkers(Level->NetDriver->ServerConnection->PackageMap);
	else
		GameEngine->BuildServerMasterMap(this, Level);

	// The welcome tells who has recorded.
	Connection->CreateChannel(CHTYPE_Control, 1, 0);
	const TCHAR* Kind = NetMode == NM_Client ? TEXT("NETCLIENTDEMO") : NetMode == NM_Standalone ? TEXT("CLIENTDEMO") : TEXT("SERVERDEMO");
	const INT TickRate = NetMode == NM_DedicatedServer ? appRound(GameEngine->GetMaxTickRate()) : NetServerMaxTickRate;
	FString Extra = FString::Printf(TEXT("%s TICKRATE=%d"), Kind, TickRate);
	Level->WelcomePlayer(Connection, (TCHAR*)*Extra);

	if (NetMode == NM_Client)
		Level->NetDriver->ServerConnection->Actor->eventStartClientDemoRec();
	else
		SpawnDemoRecSpectator(Connection);
	return 1;
}

// Sees everything from the first place where players start.
void UDemoRecDriver::SpawnDemoRecSpectator(UNetConnection* Connection)
{
	ULevel* Level = GetLevel();
	UClass* Class = StaticLoadClass(AActor::StaticClass(), NULL, *DemoSpectatorClass, NULL, LOAD_NoFail, NULL);
	APlayerController* Spectator = CastChecked<APlayerController>(Level->SpawnActor(Class));
	for (INT i = 0; i < Level->Actors.Num(); ++i)
	{
		if (APlayerStart* Start = Cast<APlayerStart>(Level->Actors(i)))
		{
			Spectator->Location = Start->Location;
			Spectator->Rotation = Start->Rotation;
			break;
		}
	}
}

void UDemoRecDriver::WritePacket(const void* Data, INT Count)
{
	if (WriteFailed)
		return;
	*FileAr << LastDeltaTime << FrameNum << Count;
	if (Count)
		FileAr->Serialize(const_cast<void*>(Data), Count);
	if (FileAr->IsError())
	{
		WriteFailed = 1;
		debugf(NAME_Warning, TEXT("Cannot write the demo %s any more"), *DemoFilename);
	}
}

/*-----------------------------------------------------------------------------
	Playing.
-----------------------------------------------------------------------------*/

UBOOL UDemoRecDriver::InitConnect(FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error)
{
	if (!Super::InitConnect(InNotify, ConnectURL, Error))
		return 0;
	DemoFilename = ConnectURL.Map;
	FileAr = GFileManager->CreateFileReader(*DemoFilename);
	if (!FileAr)
	{
		Error = FString::Printf(TEXT("Couldn't open demo file %s for reading"), *DemoFilename);
		return 0;
	}
	ServerConnection = new UDemoRecConnection(this, ConnectURL);
	ServerConnection->State = USOCK_Pending;
	LoopURL = ConnectURL;
	NoFrameCap = ConnectURL.HasOption(TEXT("timedemo"));
	Loop = ConnectURL.HasOption(TEXT("loop"));
	LastFrameTime = appSeconds();
	return 1;
}

void UDemoRecDriver::WaitForNextFrame(FLOAT& DeltaTime)
{
	if (FileAr->TotalSize() - FileAr->Tell() < FrameHeaderSize || FileAr->IsError())
		return;
	FLOAT NextDelta;
	INT NextFrame;
	*FileAr << NextDelta << NextFrame;
	FileAr->Seek(FileAr->Tell() - FrameHeaderSize);
	if (!(NextDelta >= 0.f && NextDelta < 3600.f))
		return;		// No time at all. The file is damaged.

	const DOUBLE End = LastFrameTime + ::Min(NextDelta, LongestFrame);
	for (DOUBLE Left = End - appSeconds(); !NoFrameCap && Left > 0.0; Left = End - appSeconds())
		appSleep(Left > 0.002 ? Left - 0.001 : 0.f);
	DeltaTime = NextDelta;
}

void UDemoRecDriver::TickDispatch(FLOAT DeltaTime)
{
	Super::TickDispatch(DeltaTime);
	while (ServerConnection && (ServerConnection->State == USOCK_Pending || ServerConnection->State == USOCK_Open))
		if (!PlayPacket())
			break;

	// Whoever recorded has left. That is the last packet of a demo.
	if (ServerConnection && ServerConnection->State == USOCK_Closed && !DemoEnded)
		EndPlayback();
}

// Returns false when that is all for this frame.
bool UDemoRecDriver::PlayPacket()
{
	FLOAT RecordedDelta;
	INT RecordedFrame, Count;
	if (FileAr->TotalSize() - FileAr->Tell() < FrameHeaderSize + (INT)sizeof(Count))
	{
		EndPlayback();
		return false;
	}
	*FileAr << RecordedDelta << RecordedFrame;
	if (RecordedFrame > FrameNum)
	{
		FileAr->Seek(FileAr->Tell() - FrameHeaderSize);
		return false;
	}
	*FileAr << Count;

	BYTE Packet[DemoPacketSize];
	if (Count < 0 || Count > (INT)sizeof(Packet) || Count > FileAr->TotalSize() - FileAr->Tell())
	{
		debugf(NAME_Warning, TEXT("The demo %s is damaged in frame %d"), *DemoFilename, RecordedFrame);
		EndPlayback();
		return false;
	}
	if (Count)
	{
		FileAr->Serialize(Packet, Count);
		if (FileAr->IsError())
		{
			EndPlayback();
			return false;
		}
		UpdateLastReceiveTime();
		ServerConnection->ReceivedRawPacket(Packet, Count);
	}

	// One packet in a frame until the level is there, like the talk with a real server.
	if (ServerConnection->State != USOCK_Pending)
		return true;
	FrameNum = RecordedFrame;
	return false;
}

void UDemoRecDriver::EndPlayback()
{
	ServerConnection->State = USOCK_Closed;
	DemoEnded = 1;

	const INT Frames = FrameNum - InitialFrameStart;
	const DOUBLE Seconds = InitialFrameStart ? appSeconds() - PlaybackStartTime : 0.0;
	FString Message = FString::Printf(TEXT("Demo %s ended: %d frames in %.2f seconds"), *DemoFilename, Frames, Seconds);
	if (NoFrameCap && Seconds > 0.0)
		Message += FString::Printf(TEXT(" (%.3f fps)"), Frames / Seconds);
	debugf(TEXT("%s"), *Message);
	if (ServerConnection->Actor)
		ServerConnection->Actor->eventClientMessage(Message, NAME_None);

	if (Loop && Notify->NotifyGetLevel())
		GetLevel()->Exec(*(FString(TEXT("DEMOPLAY ")) + LoopURL.String()), *GLog);
}

/*-----------------------------------------------------------------------------
	UDemoPlayPendingLevel.
-----------------------------------------------------------------------------*/

UDemoPlayPendingLevel::UDemoPlayPendingLevel(UEngine* InEngine, const FURL& InURL)
:	UPendingLevel(InEngine, InURL)
{
	UClass* Class = StaticLoadClass(UDemoRecDriver::StaticClass(), NULL, TEXT("ini:Engine.Engine.DemoRecordingDevice"), NULL, LOAD_NoFail, NULL);
	DemoRecDriver = ConstructObject<UDemoRecDriver>(Class);
	if (!DemoRecDriver->InitConnect(this, URL, Error))
	{
		delete DemoRecDriver;
		DemoRecDriver = NULL;
	}
}

void UDemoPlayPendingLevel::Tick(FLOAT DeltaTime)
{
	check(DemoRecDriver && DemoRecDriver->ServerConnection);
	DemoRecDriver->UpdateDemoTime(&DeltaTime);
	DemoRecDriver->TickDispatch(DeltaTime);
	DemoRecDriver->TickFlush();
	if (DemoRecDriver->DemoEnded && !Success && !Error.Len())
		Error = FString::Printf(TEXT("The demo %s does not name a level"), *DemoRecDriver->DemoFilename);
}

// The texts are those that a server sends to a player who joins.
void UDemoPlayPendingLevel::NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text)
{
	debugf(NAME_DevNet, TEXT("The demo says: %s"), Text);
	if (ParseCommand(&Text, TEXT("USES")))
	{
		TCHAR Name[NAME_SIZE] = TEXT("");
		Parse(Text, TEXT("PKG="), Name, ARRAY_COUNT(Name));
		FPackageInfo& Info = *new(*Connection->PackageMap->List) FPackageInfo(NULL);
		Parse(Text, TEXT("GUID="), Info.Guid);
		Parse(Text, TEXT("GEN="), Info.RemoteGeneration);
		Parse(Text, TEXT("SIZE="), Info.FileSize);
		Parse(Text, TEXT("FLAGS="), Info.PackageFlags);
		Info.DownloadSize = Info.FileSize;
		Info.Parent = CreatePackage(NULL, Name);
	}
	else if (ParseCommand(&Text, TEXT("WELCOME")))
	{
		// From here on the address is that of the level, no longer that of the file.
		Parse(Text, TEXT("LEVEL="), URL.Map);
		if (!HasAllPackages(Connection))
		{
			Connection->State = USOCK_Closed;
			return;
		}
		DemoRecDriver->Time = 0;
		Success = 1;
	}
}

// There is no server to download from. The first one that is missing is the error, the player sees all of them.
bool UDemoPlayPendingLevel::HasAllPackages(UNetConnection* Connection)
{
	const TArray<FPackageInfo>& Packages = *Connection->PackageMap->List;
	APlayerController* Player = Engine->Client && Engine->Client->Viewports.Num() ? Engine->Client->Viewports(0)->Actor : NULL;
	for (INT i = 0; i < Packages.Num(); ++i)
	{
		TCHAR Filename[256];
		FGuid Guid = Packages(i).Guid;
		if (appFindPackageFile(Packages(i).Parent->GetName(), &Guid, Filename))
			continue;
		const FString Message = FString::Printf(TEXT("Missing package '%s' for demo playback"), Packages(i).Parent->GetName());
		debugf(NAME_Warning, TEXT("%s"), *Message);
		if (Player)
			Player->eventClientMessage(Message, NAME_None);
		if (!Error.Len())
			Error = Message;
	}
	return !Error.Len();
}
