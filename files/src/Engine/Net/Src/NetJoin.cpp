// Started from the network code of OpenUT2k4 (Net/UE2NetJoin.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
//
// Joining a server. Both sides send texts:
//
//   player: HELLO                server: CHALLENGE, or UPGRADE if the versions do not fit
//   player: NETSPEED, LOGIN      server: USES for every package, DLMGR, LOAD for every class, WELCOME, or FAILURE
//   player: gets missing packages, loads the level, KEEPALIVE meanwhile, then JOIN
#include "Engine.h"
#include "UnNet.h"
#include "ULoadSaveManager.h"

IMPLEMENT_CLASS(UPendingLevel);
IMPLEMENT_CLASS(UNetPendingLevel);

static const FLOAT KeepAlivePeriod = 5.f;		// Seconds.

UNetPendingLevel::UNetPendingLevel(UEngine* InEngine, const FURL& InURL)
:	UPendingLevel(InEngine, InURL)
{
	Error = TEXT("");
	NetDriver = NULL;
	bPreloadedLevel = 0;
	KeepAliveCountdown = KeepAlivePeriod;

	// The driver can change the address, so compare it before.
	UGameEngine* GameEngine = Cast<UGameEngine>(InEngine);
	bSameHostAsLast = GameEngine && GameEngine->LastURL.Host == URL.Host;

	UClass* DriverClass = StaticLoadClass(UNetDriver::StaticClass(), NULL, TEXT("ini:Engine.Engine.NetworkDevice"), NULL, LOAD_NoFail, NULL);
	NetDriver = ConstructObject<UNetDriver>(DriverClass);
	if (NetDriver->InitConnect(this, URL, Error))
	{
		NetDriver->ServerConnection->Logf(TEXT("HELLO REVISION=0 MINVER=%i VER=%i"), ENGINE_MIN_NET_VERSION, ENGINE_VERSION);
		NetDriver->ServerConnection->FlushNet();
	}
	else
	{
		delete NetDriver;
		NetDriver = NULL;
	}
}

void UNetPendingLevel::GiveDriverToLevel(ULevel* Level)
{
	Level->NetDriver = NetDriver;
	NetDriver->Notify = Level;
	NetDriver = NULL;
}

void UNetPendingLevel::Destroy()
{
	if (bPreloadedLevel)
	{
		UGameEngine* GameEngine = Cast<UGameEngine>(Engine);
		if (NetDriver && GameEngine && GameEngine->GLevel)
			GiveDriverToLevel(GameEngine->GLevel);
		TempPCs.Empty();
	}
	Super::Destroy();
}

// When a server changes the level, it is likely that this works out. So load it before asking.
// If something is missing, the usual way tells what.
void UNetPendingLevel::TryPreloadingLevel(UGameEngine* GameEngine)
{
	if (!bSameHostAsLast)
		return;
	FString LoadError;
	GameEngine->LoadMap(URL, this, NULL, LoadError);
	if (LoadError.Len())
	{
		debugf(TEXT("Could not load the next level yet: %s"), *LoadError);
		return;
	}
	bPreloadedLevel = 1;
	GameEngine->GLevel->NetDriver = NULL;		// It gets it back when joining is done.
	NetDriver->Notify = this;
}

void UNetPendingLevel::Tick(FLOAT DeltaTime)
{
	check(NetDriver && NetDriver->ServerConnection);
	if (!Error.Len() && NetDriver->ServerConnection->State == USOCK_Closed)
		Error = LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine"));
	if (Error.Len())
		return;

	NetDriver->TickDispatch(DeltaTime);
	NetDriver->TickFlush();

	if (!bPreloadedLevel)
		return;
	for (INT i = 0; i < TempPCs.Num(); ++i)
		if (TempPCs(i))
			TempPCs(i)->Tick(DeltaTime, LEVELTICK_All);
	if (LoadClassNames.Num() && (KeepAliveCountdown -= DeltaTime) < 0.f)
	{
		KeepAliveCountdown += KeepAlivePeriod;
		SendKeepAlive(NetDriver->ServerConnection);
	}
}

// Loading takes long, and the server should not give up.
void UNetPendingLevel::SendKeepAlive(UNetConnection* Connection)
{
	Connection->Logf(TEXT("KEEPALIVE"));
	Connection->FlushNet();
}

void UNetPendingLevel::SendJoin()
{
	SentJoin = 1;
	debugf(TEXT("Joining the game"));
	NetDriver->ServerConnection->Logf(TEXT("JOIN"));
	NetDriver->ServerConnection->FlushNet();
	if (bPreloadedLevel)
		GiveDriverToLevel(CastChecked<UGameEngine>(Engine)->GLevel);
}

/*-----------------------------------------------------------------------------
	Answers of the server.
-----------------------------------------------------------------------------*/

void UNetPendingLevel::NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text)
{
	check(Connection == NetDriver->ServerConnection);
	debugf(NAME_DevNet, TEXT("Server: %s"), Text);

	if (ParseCommand(&Text, TEXT("CHALLENGE")))
	{
		ReceivedChallenge(Connection, Text);
	}
	else if (ParseCommand(&Text, TEXT("USES")))
	{
		ReceivedPackage(Connection, Text);
	}
	else if (ParseCommand(&Text, TEXT("DLMGR")))
	{
		ReceivedDownloadManager(Connection, Text);
	}
	else if (ParseCommand(&Text, TEXT("USERFLAG")))
	{
		Connection->UserFlags = appAtoi(Text);
	}
	else if (ParseCommand(&Text, TEXT("LOAD")))
	{
		FString Name;
		Parse(Text, TEXT("CLASS="), Name);
		new(LoadClassNames) FString(Name);
		if (bPreloadedLevel)
			LoadContentOf(*Name);
	}
	else if (ParseCommand(&Text, TEXT("UNLOAD")))
	{
		FString Name;
		Parse(Text, TEXT("CLASS="), Name);
		const INT Index = LoadClassNames.FindItemIndex(Name);
		if (Index != INDEX_NONE)
			LoadClassNames.Remove(Index);
	}
	else if (ParseCommand(&Text, TEXT("WELCOME")))
	{
		ReceivedWelcome(Connection, Text);
	}
	else if (ParseCommand(&Text, TEXT("UPGRADE")))
	{
		ReceivedVersion(Text);
	}
	else if (ParseCommand(&Text, TEXT("FAILURE")))
	{
		ReceivedFailure(Connection, Text);
	}
}

void UNetPendingLevel::ReceivedVersion(const TCHAR* Text)
{
	INT MinVersion = 0;
	Parse(Text, TEXT("MINVER="), MinVersion);
	if (ENGINE_VERSION < MinVersion)
		Engine->SetProgress(TEXT(""), TEXT(""), -1.f);
	else
		Engine->SetProgress(LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine")), LocalizeError(TEXT("ServerOutdated"), TEXT("Engine")), 6.f);
}

void UNetPendingLevel::ReceivedFailure(UNetConnection* Connection, const TCHAR* Text)
{
	Engine->SetProgress(TEXT("Rejected By Server"), Text, 10.f);

	// The server has ended the match, so nobody ran away.
	if (ParseCommand(&Text, TEXT("FORCED")))
		if (ULoadSaveManager* Manager = Cast<ULoadSaveManager>(GLoadSaveManager))
			Manager->SetDisconnectFlag(0, 0);

	if (!Parse(Text, TEXT("?failmsg="), Error))
		Error = Text;
	Connection->State = USOCK_Closed;
}

void UNetPendingLevel::ReceivedPackage(UNetConnection* Connection, const TCHAR* Text)
{
	TCHAR Name[NAME_SIZE] = TEXT("");
	Parse(Text, TEXT("PKG="), Name, ARRAY_COUNT(Name));

	FPackageInfo& Info = *new(*Connection->PackageMap->List) FPackageInfo(NULL);
	Parse(Text, TEXT("GUID="), Info.Guid);
	Parse(Text, TEXT("GEN="), Info.RemoteGeneration);
	Parse(Text, TEXT("SIZE="), Info.FileSize);
	Parse(Text, TEXT("FLAGS="), Info.PackageFlags);
	Parse(Text, TEXT("FNAME="), Info.URL);
	Info.DownloadSize = Info.FileSize;
	Info.Parent = CreatePackage(NULL, Name);
}

void UNetPendingLevel::ReceivedChallenge(UNetConnection* Connection, const TCHAR* Text)
{
	Parse(Text, TEXT("VER="), Connection->NegotiatedVer);
	Parse(Text, TEXT("CHALLENGE="), Connection->Challenge);

	FURL Login(URL);
	Login.Host = TEXT("");
	for (INT i = URL.Op.Num() - 1; i >= 0; --i)
		if (URL.Op(i).Left(5) == TEXT("game="))
			URL.Op.Remove(i);

	// How many play on this machine?
	UClient* Client = UEngine::GEngine->Client;
	if (Client && Client->SplitScreenMgr)
	{
		INT NumPlayers = 0;
		for (INT i = 0; i < Client->Viewports.Num(); ++i)
			if (Client->Viewports(i) && !Client->SplitScreenMgr->IsOverlayViewport(Client->Viewports(i)))
				++NumPlayers;
		Login.AddOption(*FString::Printf(TEXT("NumClients=%i"), NumPlayers));
	}

	Connection->Logf(TEXT("NETSPEED %i"), Connection->CurrentNetSpeed);
	Connection->Logf(TEXT("LOGIN RESPONSE=%i URL=%s"), Engine->ChallengeResponse(Connection->Challenge), *Login.String());
	Connection->FlushNet();
}

void UNetPendingLevel::ReceivedDownloadManager(UNetConnection* Connection, const TCHAR* Text)
{
	const INT Index = Connection->DownloadInfo.AddZeroed();
	FDownloadInfo& Info = Connection->DownloadInfo(Index);
	Parse(Text, TEXT("CLASS="), Info.ClassName);
	Parse(Text, TEXT("PARAMS="), Info.Params);
	ParseUBOOL(Text, TEXT("COMPRESSION="), Info.Compression);
	Info.Class = StaticLoadClass(UDownload::StaticClass(), NULL, *Info.ClassName, NULL, LOAD_NoWarn | LOAD_Quiet, NULL);
	if (!Info.Class || (Info.Class->ClassFlags & CLASS_Abstract))
		Connection->DownloadInfo.Remove(Index);
}

void UNetPendingLevel::ReceivedWelcome(UNetConnection* Connection, const TCHAR* Text)
{
	FString GameName;
	Parse(Text, TEXT("LEVEL="), URL.Map);
	ParseUBOOL(Text, TEXT("LONE="), LonePlayer);
	Parse(Text, TEXT("CHALLENGE="), Connection->Challenge);
	Parse(Text, TEXT("GAME="), GameName);
	URL.AddOption(*FString::Printf(TEXT("GAME=%s"), *GameName));

	if (bPreloadedLevel)
	{
		UClass* GameClass = StaticLoadClass(AGameInfo::StaticClass(), NULL, *GameName, NULL, LOAD_NoFail, NULL);
		if (GameClass)
			CastChecked<UGameEngine>(Engine)->GLevel->GetLevelInfo()->bPendingNetTeamGame = GameClass->GetDefaultObject<AGameInfo>()->bTeamGame;
	}

	if (!FindMissingPackages(Connection))
	{
		Connection->State = USOCK_Closed;
		return;
	}
	ReceiveNextFile(Connection);
	Success = 1;
}

// Returns false if one of them cannot be downloaded.
bool UNetPendingLevel::FindMissingPackages(UNetConnection* Connection)
{
	TArray<FPackageInfo>& Packages = *Connection->PackageMap->List;
	for (INT i = 0; i < Packages.Num(); ++i)
	{
		FPackageInfo& Info = Packages(i);
		TCHAR Filename[256];
		if (appFindPackageFile(Info.Parent->GetName(), &Info.Guid, Filename))
			continue;
		if (GFileManager->FileSize(*FString::Printf(TEXT("%s%s"), Info.Parent->GetName(), DLLEXT)) > 0)
			continue;		// It is only code.

		++FilesNeeded;
		Info.PackageFlags |= PKG_Need;
		if (!NetDriver->AllowDownloads || !(Info.PackageFlags & PKG_AllowDownload))
		{
			Error = FString::Printf(TEXT("Downloading '%s' not allowed"), Info.Parent->GetName());
			return false;
		}
	}
	return true;
}

/*-----------------------------------------------------------------------------
	Files and content.
-----------------------------------------------------------------------------*/

UBOOL UNetPendingLevel::TrySkipFile()
{
	UDownload* Download = NetDriver->ServerConnection->Download;
	return Download && Download->TrySkipFile();
}

UBOOL UNetPendingLevel::NotifySendingFile(UNetConnection* Connection, FGuid Guid)
{
	// A server has no business asking for files.
	debugf(NAME_DevNet, LocalizeError(TEXT("RequestDenied"), TEXT("Engine")));
	return 0;
}

void UNetPendingLevel::NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* InError, UBOOL Skipped)
{
	TArray<FPackageInfo>& Packages = *Connection->PackageMap->List;
	check(Packages.IsValidIndex(PackageIndex));
	FPackageInfo& Info = Packages(PackageIndex);

	if (*InError)
	{
		if (Connection->DownloadInfo.Num() <= 1)
		{
			if (!Error.Len())
				Error = FString::Printf(LocalizeError(TEXT("DownloadFailed"), TEXT("Engine")), Info.Parent->GetName(), InError);
			return;
		}
		Connection->DownloadInfo.Remove(0);		// Try the next way to download.
	}
	else
	{
		Info.PackageFlags &= ~PKG_Need;
		--FilesNeeded;
		if (Skipped)
			Packages.Remove(PackageIndex);
	}
	ReceiveNextFile(Connection);
}

// Asks for the next package that is missing. When there is none, the content is loaded.
void UNetPendingLevel::ReceiveNextFile(UNetConnection* Connection)
{
	TArray<FPackageInfo>& Packages = *Connection->PackageMap->List;
	for (INT i = 0; i < Packages.Num(); ++i)
	{
		if (Packages(i).PackageFlags & PKG_Need)
		{
			Connection->ReceiveFile(i);
			return;
		}
	}
	delete Connection->Download;

	// Loading the level did not know yet which packages the server has.
	if (bPreloadedLevel && !LinkPackages(Connection))
		return;

	const auto LoadGameClass = [this]
	{
		return CastChecked<UClass>(StaticLoadObject(UClass::StaticClass(), NULL, URL.GetOption(TEXT("GAME="), TEXT("Engine.GameInfo")), NULL, LOAD_NoWarn, NULL));
	};
	UClass* GameClass = LoadGameClass();
	if (!LoadClassNames.Num() && !GameClass->GetDefaultObject<AGameInfo>()->RequiredXPRs.Num())
		return;

	if (!bPreloadedLevel)
	{
		CastChecked<UGameEngine>(Engine)->LoadMap(URL, this, NULL, Error);
		if (Error.Len())
			return;
		bPreloadedLevel = 1;
		GameClass = LoadGameClass();		// Loading a level throws away what nobody uses.
	}
	LoadContent(Connection, GameClass);
}

bool UNetPendingLevel::LinkPackages(UNetConnection* Connection)
{
	TArray<FPackageInfo>& Packages = *Connection->PackageMap->List;
	try
	{
		BeginLoad();
		for (INT i = 0; i < Packages.Num(); ++i)
			Packages(i).Linker = GetPackageLinker(Packages(i).Parent, NULL, LOAD_Verify | LOAD_Throw | LOAD_NoWarn | LOAD_NoVerify, NULL, &Packages(i).Guid);
		for (INT i = 0; i < Packages.Num(); ++i)
			VerifyLinker(Packages(i).Linker);
		EndLoad();
		Connection->PackageMap->Compute();
	}
	catch (TCHAR* LoadError)
	{
		EndLoad();
		Error = LoadError;
		return false;
	}
	return true;
}

void UNetPendingLevel::LoadContentOf(const TCHAR* ClassName)
{
	UClass* Class = Cast<UClass>(StaticLoadObject(UClass::StaticClass(), NULL, ClassName, NULL, LOAD_NoWarn, NULL));
	if (Class && Class->IsChildOf(AActor::StaticClass()))
		CastChecked<UGameEngine>(Engine)->GLevel->GetLevelInfo()->eventDynamicLoadAssetsFor(Class);
}

void UNetPendingLevel::LoadContent(UNetConnection* Connection, UClass* GameClass)
{
	UGameEngine* GameEngine = CastChecked<UGameEngine>(Engine);
	SendKeepAlive(Connection);
	for (INT i = 0; i < LoadClassNames.Num(); ++i)
		LoadContentOf(*LoadClassNames(i));

	ALevelInfo* Info = GameEngine->GLevel->GetLevelInfo();
	if (Info->bForceDynamicLoadAll)
		LoadAllAtOnce(Info);
	else
		AddSpectators(GameEngine, GameClass);
}

void UNetPendingLevel::LoadAllAtOnce(ALevelInfo* Info)
{
	while (Info->RequiredXPRs.Num() || Info->DynamicLoadList.Num())
	{
		GInitRunaway();
		Info->eventTick(0.f);
	}
}

// Everybody can look around in the level until the content is there. The server's actors replace these.
void UNetPendingLevel::AddSpectators(UGameEngine* GameEngine, UClass* GameClass)
{
	USplitScreenMgr* SplitScreen = GameEngine->Client->GetSplitScreenMgr();
	for (INT i = 0; i < GameEngine->Client->Viewports.Num(); ++i)
	{
		UViewport* Viewport = GameEngine->Client->Viewports(i);
		if (!Viewport || (SplitScreen && SplitScreen->IsOverlayViewport(Viewport)))
			continue;
		APlayerController* PC = GameClass->GetDefaultObject<AGameInfo>()->eventSpawnNetSpectator(GameEngine->GLevel->GetLevelInfo());
		if (!PC)
			continue;
		PC->GamepadID = appAtoi(URL.GetOption(TEXT("GAMEPADID="), appItoa(PC->GamepadID)));
		PC->SetPlayer(Viewport);
		PC->Role = ROLE_Authority;
		PC->RemoteRole = ROLE_None;
		PC->ShowFlags = SHOW_GameDefault;
		PC->RendMap = REN_DynLight;
		TempPCs.AddItem(PC);
	}
}
