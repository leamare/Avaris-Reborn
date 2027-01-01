// From one level to the next, and to servers.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "GameParts.h"

/*-----------------------------------------------------------------------------
	Servers.
-----------------------------------------------------------------------------*/

// The number that a server asks clients for.
INT UGameEngine::ChallengeResponse(INT Challenge)
{
	return (Challenge * 237) ^ 0x93fe92Ce ^ (Challenge >> 16) ^ (Challenge << 16);
}

static void CloseServerConnection(UNetDriver* Driver)
{
	if (Driver && Driver->ServerConnection && Driver->ServerConnection->Channels[0])
	{
		Driver->ServerConnection->Channels[0]->Close();
		Driver->ServerConnection->FlushNet();
	}
}

// So that the servers need not wait for a player who is gone.
void UGameEngine::CloseServerConnections()
{
	CloseServerConnection(GLevel ? GLevel->NetDriver : NULL);
	CloseServerConnection(GPendingLevel ? GPendingLevel->NetDriver : NULL);
}

void UGameEngine::CancelPending()
{
	guard(UGameEngine::CancelPending);
	if (!GPendingLevel)
		return;
	CloseServerConnection(GPendingLevel->NetDriver);
	delete GPendingLevel;
	GPendingLevel = NULL;
	unguard;
}

// Waits for the server's answer, then loads its map and joins.
void UGameEngine::TickPending(FLOAT DeltaSeconds)
{
	guard(UGameEngine::TickPending);
	if (!GPendingLevel)
		return;
	GPendingLevel->Tick(DeltaSeconds);

	if (GPendingLevel->Error.Len())
	{
		const FString Reason = GPendingLevel->Error, Address = GPendingLevel->URL.String();
		debugf(NAME_Log, LocalizeError(TEXT("Pending"), TEXT("Engine")), *Address, *Reason);
		if (UViewport* const Viewport = GetMainViewport())
		{
			FString Error;
			if (Viewport->Actor)
				Viewport->Actor->eventClientOpenMenu(TEXT("UCMenu.ConnectionFailureMenu"), 0, Reason, Address);
			else
				Browse(FURL(&GPendingLevel->URL, TEXT("?failed"), TRAVEL_Absolute), NULL, Error);		// Makes a new player.
		}
		CancelPending();
		return;
	}

	const ALevelInfo* const Info = GLevel ? GLevel->GetLevelInfo() : NULL;
	if (!GPendingLevel->Success || GPendingLevel->FilesNeeded || GPendingLevel->SentJoin
		|| (Info && Info->LoadingXPRs.Num() + Info->DynamicLoadList.Num() > 0))
		return;

	FString Error;
	const UNetPendingLevel* const Joining = Cast<UNetPendingLevel>(GPendingLevel);
	if (!Joining || !Joining->bPreloadedLevel)
		LoadMap(GPendingLevel->URL, GPendingLevel, NULL, Error);
	if (Error.Len())
		SetProgress(LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine")), *Error, 4.f);
	else if (!GPendingLevel->LonePlayer)
	{
		// One frame with the message, all pictures are loaded meanwhile.
		GLevel->GetLevelInfo()->LevelAction = LEVACT_Connecting;
		GEntry->GetLevelInfo()->LevelAction = LEVACT_Connecting;
		if (Client)
			Client->Tick(DeltaSeconds);
		GPendingLevel->SendJoin();
		GPendingLevel->NetDriver = NULL;
		GPendingLevel->DemoRecDriver = NULL;
	}
	delete GPendingLevel;
	GPendingLevel = NULL;
	unguard;
}

/*-----------------------------------------------------------------------------
	Addresses.
-----------------------------------------------------------------------------*/

// "?failed": back to the menu, after a lost connection or because the player wants to.
UBOOL UGameEngine::BrowseFailed(const FURL& URL, FString& Error)
{
	guard(UGameEngine::BrowseFailed);
	debugf(NAME_Log, LocalizeError(TEXT("AbortToEntry"), TEXT("Engine")));
	CancelPending();

	UViewport* const Viewport = GetMainViewport();
	const FString Reason = URL.GetOption(TEXT("failmsg="), TEXT(""));
	// The page with the reason goes to the menu itself. But a player who still is in the entry level would not see it.
	if (!Reason.Len() || !Viewport || !Viewport->Actor || Viewport->Actor->XLevel != GLevel)
	{
		FURL Menu(*FURL::DefaultLocalMap);
		const TCHAR* const MenuOptions = URL.GetOption(TEXT("MenuOptions="), TEXT(""));
		if (!URL.HasOption(TEXT("disconnect")))
		{
			if (Viewport && Viewport->GUIController)
				Viewport->GUIController->bLostConnection = 1;
		}
		else if (*MenuOptions)
			Menu.AddOption(*(FString(TEXT("MenuOptions=")) + MenuOptions));
		if (!LoadMap(Menu, NULL, NULL, Error))
		{
			debugf(NAME_Error, LocalizeError(TEXT("FailedBrowse"), TEXT("Engine")), *FURL::DefaultLocalMap, *Error);
			return 0;
		}
	}
	if (Reason.Len() && Viewport && Viewport->Actor)
		Viewport->Actor->eventClientOpenMenu(TEXT("UCMenu.ConnectionFailureMenu"), 0, Reason, URL.String());
	return 1;
	unguard;
}

UBOOL UGameEngine::BrowseSaved(INT Position, FString& Error)
{
	guard(UGameEngine::BrowseSaved);
	if (!LoadMap(FURL(&LastURL, *(GetSavedGame(Position) + TEXT("?load")), TRAVEL_Partial), NULL, NULL, Error))
		return 0;
	LoadHubMaps(Position, GLevel->GetLevelInfo()->HubStackLevel);
	LastURL = GLevel->URL;
	return 1;
	unguard;
}

UBOOL UGameEngine::BrowseServer(const FURL& URL)
{
	guard(UGameEngine::BrowseServer);
	CancelPending();
	UNetPendingLevel* const Joining = new UNetPendingLevel(this, URL);
	GPendingLevel = Joining;
	if (Joining->NetDriver)
		Joining->TryPreloadingLevel(this);			// Saves time if the server goes to its next map.
	else
	{
		SetProgress(TEXT("Networking Failed"), *Joining->Error, 6.f);
		CancelPending();
	}
	return 0;
	unguard;
}

// A file that only names another address.
static UBOOL ReadLink(FURL& URL)
{
	const FString Extension = TEXT(".unreal");
	if (URL.Map.Right(Extension.Len()) != Extension)
		return 1;
	debugf(TEXT("Link: %s"), *URL.Map);
	FString Target;
	if (!GConfig->GetString(TEXT("Link"), TEXT("Server"), Target, *URL.Map))
		return 0;
	URL = FURL(NULL, *Target, TRAVEL_Absolute);
	return 1;
}

UBOOL UGameEngine::Browse(FURL URL, const TMap<FString, FString>* TravelInfo, FString& Error)
{
	guard(UGameEngine::Browse);
	Error = TEXT("");
	if (!ReadLink(URL))
	{
		Error = FString::Printf(LocalizeError(TEXT("InvalidLink"), TEXT("Engine")), *URL.Map);
		return 0;
	}
	if (!URL.Valid)
	{
		Error = FString::Printf(LocalizeError(TEXT("InvalidUrl"), TEXT("Engine")), *URL.String());
		return 0;
	}

	if (URL.HasOption(TEXT("failed")))
		return BrowseFailed(URL, Error);
	if (URL.HasOption(TEXT("pop")))
	{
		const INT HubLevel = GLevel ? GLevel->GetLevelInfo()->HubStackLevel : 0;
		if (HubLevel <= 0)
			return 0;
		const FURL From = URL;
		URL = FURL(&From, *GetHubMap(HubLevel - 1), TRAVEL_Partial);
		URL.Portal = From.Portal;
	}
	else if (URL.HasOption(TEXT("restart")))
	{
		// The level knows best what is played, but not on which server.
		URL = GLevel ? GLevel->URL : LastURL;
		URL.Host = LastURL.Host;
	}
	else if (const TCHAR* const Position = URL.GetOption(TEXT("load="), NULL))
		return BrowseSaved(appAtoi(Position), Error);

	UViewport* const Viewport = GetMainViewport();
	if (URL.IsLocalInternal() || (URL.IsInternal() && GIsClient))
		if (Viewport && Viewport->TravelType != TRAVEL_Absolute)
			Viewport->InitializeURL(URL);			// Options of the player. An absolute address has all that it wants.

	if (URL.IsLocalInternal())
	{
		// A disc may lack single maps, say so instead of an error that ends the game.
		TCHAR MapFile[1024];
		if (Viewport && Viewport->Actor && GLevel && Viewport->Actor->XLevel == GLevel && !appFindPackageFile(*URL.Map, NULL, MapFile))
		{
			Error = FString::Printf(LocalizeError(TEXT("FailedLoadPackage"), TEXT("Core")), *URL.Map);
			debugf(NAME_Warning, TEXT("%s"), *Error);
			Viewport->Actor->eventClientOpenMenu(TEXT("UCRevivedPatch.RevivedMissingMap"), 0, URL.Map, TEXT(""));
			return 0;
		}
		return LoadMap(URL, NULL, TravelInfo, Error) != NULL;
	}
	if (URL.IsInternal())
	{
		if (GIsClient)
			return BrowseServer(URL);
		Error = LocalizeError(TEXT("ServerOpen"), TEXT("Engine"));
		return 0;
	}
	if (GLevel && GLevel->GetLevelInfo()->NetMode == NM_Client)
	{
		// It can be the server that wants it.
		debugf(NAME_Warning, TEXT("No page is opened during a match on a server: %s"), *URL.String());
		return 0;
	}
	appLaunchURL(*URL.String(), TEXT(""), &Error);
	return 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	Travel.
-----------------------------------------------------------------------------*/

void UGameEngine::SetClientTravel(UPlayer* Player, const TCHAR* NextURL, UBOOL bItems, ETravelType TravelType)
{
	guard(UGameEngine::SetClientTravel);
	check(Player);
	if (Player->Actor)
	{
		// The gamepad would go on shaking.
		delete Player->Actor->WaveformManager;
		Player->Actor->WaveformManager = NULL;
	}
	CastChecked<UViewport>(Player)->SetClientTravel(NextURL, bItems, TravelType);
	unguard;
}

// What an actor takes along: a text with all variables that scripts mark with "travel". ULevel::SpawnPlayActor reads it.
static void ExportTravel(FOutputDevice& Out, AActor* Actor)
{
	guard(ExportTravel);
	if (!Actor->bTravel)
		return;
	Out.Logf(TEXT("Class=%s Name=%s\r\n{\r\n"), Actor->GetClass()->GetPathName(), Actor->GetName());
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Actor->GetClass()); It; ++It)
	{
		if (!(It->PropertyFlags & CPF_Travel))
			continue;
		const UObjectProperty* const Reference = Cast<UObjectProperty>(*It);
		const UBOOL bIsActor = Reference && Reference->PropertyClass->IsChildOf(AActor::StaticClass());
		for (INT Index = 0; Index < It->ArrayDim; ++Index)
		{
			TCHAR Value[4096];
			if (!It->ExportText(Index, Value, (BYTE*)Actor, Actor->GetClass()->GetDefaultsSafe(0), 0))
				continue;
			Out.Log(It->GetName());
			if (It->ArrayDim != 1)
				Out.Logf(TEXT("[%i]"), Index);
			if (bIsActor)
			{
				// By its name only, it is spawned anew.
				const UObject* const Object = *(UObject**)((BYTE*)Actor + It->Offset + Index * It->ElementSize);
				appStrcpy(Value, Object ? Object->GetName() : TEXT("None"));
			}
			Out.Log(TEXT("="));
			Out.Log(Value);
			Out.Log(TEXT("\r\n"));
		}
	}
	Out.Log(TEXT("}\r\n"));
	unguard;
}

static void ExportPlayer(const APlayerController* Player, TMap<FString, FString>& TravelInfo)
{
	if (!Player || !Player->Pawn || !Player->PlayerReplicationInfo)
		return;
	FStringOutputDevice Belongings;
	ExportTravel(Belongings, Player->Pawn);
	for (AInventory* Item = Player->Pawn->Inventory; Item; Item = Item->Inventory)
		ExportTravel(Belongings, Item);
	TravelInfo.Set(*Player->PlayerReplicationInfo->PlayerName, *Belongings);
}

// The game goes to its next map, and all players with it.
UBOOL UGameEngine::TravelServer(FLOAT DeltaSeconds)
{
	guard(UGameEngine::TravelServer);
	ALevelInfo* const Info = GLevel ? GLevel->GetLevelInfo() : NULL;
	if (!Info || !Info->NextURL.Len() || (Info->NextSwitchCountdown -= DeltaSeconds) > 0.f)
		return 0;

	TMap<FString, FString> TravelInfo;
	const UBOOL bRestart = Info->NextURL == TEXT("?RESTART");
	if (bRestart || Info->bNextItems)
		TravelInfo = GLevel->TravelInfo;
	if (!bRestart && Info->bNextItems)
		for (INT Index = 0; Index < GLevel->Actors.Num(); ++Index)
		{
			const APlayerController* const Player = Cast<APlayerController>(GLevel->Actors(Index));
			if (Player && Player->Player)
				ExportPlayer(Player, TravelInfo);
		}

	// Players on this computer come along by themselves.
	if (Client)
		for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
			if (Client->Viewports(Index))
				Client->Viewports(Index)->TravelURL = TEXT("");

	const FString NextURL = Info->NextURL;
	Info->NextURL = TEXT("");
	GLevel->URL.Host = TEXT("");
	debugf(TEXT("Server switch level: %s"), *NextURL);
	FString Error;
	Browse(FURL(&GLevel->URL, *NextURL, TRAVEL_Relative), &TravelInfo, Error);
	return 1;
	unguard;
}

// The player goes somewhere else.
UBOOL UGameEngine::TravelClient()
{
	guard(UGameEngine::TravelClient);
	UViewport* const Viewport = GetMainViewport();
	if (!Viewport || !Viewport->TravelURL.Len() || (GLevel && GLevel->GetLevelInfo()->NextURL.Len()))
		return 0;

	TMap<FString, FString> TravelInfo;
	if (Viewport->TravelURL == TEXT("?RESTART"))
		TravelInfo = GLevel->TravelInfo;
	else if (Viewport->bTravelItems)
		ExportPlayer(Viewport->Actor, TravelInfo);
	FString Error;
	Browse(FURL(&LastURL, *Viewport->TravelURL, Viewport->TravelType), &TravelInfo, Error);
	Viewport->TravelURL = TEXT("");
	return 1;
	unguard;
}
