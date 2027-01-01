// Loads a map and takes the old one away.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "PackageFiles.h"
#include "ScriptFixes.h"
#include "UnMovieScreen.h"
#include "GameParts.h"

static UBOOL IsMap(const FURL& URL, const TCHAR* Start)
{
	return appStrnicmp(*URL.Map, Start, appStrlen(Start)) == 0;
}

/*-----------------------------------------------------------------------------
	Leaving a level.
-----------------------------------------------------------------------------*/

void UGameEngine::NotifyLevelChange()
{
	guard(UGameEngine::NotifyLevelChange);
	if (GLevel && GLevel->GetLevelInfo())
		GLevel->GetLevelInfo()->bLevelChange = 1;
	if (Client)
	{
		for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
			if (Client->Viewports(Index))
				Client->Viewports(Index)->bRenderCinematics = 0;
		if (Client->Viewports.Num() && Client->InteractionMaster)
			Client->InteractionMaster->eventNotifyLevelChange();
	}
	if (Audio)
		Audio->NotifyLevelChange();
	if (Client)
		Client->GetSplitScreenMgr()->NotifyLevelChange();
	unguard;
}

// Players on this computer lose their controllers and pawns.
void UGameEngine::DissociateViewports()
{
	guard(UGameEngine::DissociateViewports);
	if (!Client)
		return;
	for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
	{
		UViewport* const Viewport = Client->Viewports(Index);
		if (APlayerController* const Controller = Viewport->Actor)
		{
			ULevel* const Level = Controller->GetLevel();
			Viewport->Actor = NULL;
			if (Controller->Pawn)
				Level->DestroyActor(Controller->Pawn);
			// It saves statistics of the player, so it needs them until then.
			Controller->ConditionalDestroy();
			Controller->Player = NULL;
			Level->DestroyActor(Controller);
		}
		if (Viewport->Profile)
			Viewport->Profile->eventSetPlayerOwner(NULL);
	}
	for (INT Index = 0; Index < GEntry->Actors.Num(); ++Index)
		if (APlayerController* const Controller = Cast<APlayerController>(GEntry->Actors(Index)))
			GEntry->DestroyActor(Controller);
	unguard;
}

// Only the entry level and what belongs to the engine is left afterwards.
void UGameEngine::UnloadMap(const TCHAR* SaveAs)
{
	guard(UGameEngine::UnloadMap);
	if (!GLevel || (Client && !GEntry))
		return;
	NotifyLevelChange();
	DissociateViewports();
	if (Client)
		GEntry->CleanupDestroyed(1);
	if (SaveAs)
	{
		GLevel->CleanupDestroyed(1);
		SavePackage(GLevel->GetOuter(), GLevel, 0, SaveAs, GLog);
	}

	ResetLoaders(GLevel->GetOuter(), 1, 0);
	delete GLevel->NetDriver;
	GLevel->NetDriver = NULL;
	delete GLevel->DemoRecDriver;
	GLevel->DemoRecDriver = NULL;

	// The graphics card forgets its copies before their objects go.
	Flush(0);

	TArray<UObject**>& Temporary = GGlobalTempObjects->GlobalObjectPtrs;
	for (INT Index = 0; Index < Temporary.Num(); ++Index)
		if (Temporary(Index) && *Temporary(Index))
			(*Temporary(Index))->SetFlags(RF_EliminateObject);
	GLevel->CleanupDestroyed(1);
	GLevel = GEntry;
	CollectGarbage(RF_Native);

	TPooledList<FParticle>::FreePool();
	FLightListPool::FreePool();
	FProjectorListPool::FreePool();
	unguard;
}

/*-----------------------------------------------------------------------------
	Loading.
-----------------------------------------------------------------------------*/

static ULevel* LoadLevel(const FURL& URL)
{
	guard(LoadLevel);
	UObject* const Package = UObject::LoadPackage(NULL, *URL.Map, LOAD_NoFail);
	check(Package);
	ULevel* const Level = FindObject<ULevel>(Package, TEXT("MyLevel"));
	check(Level);
	UObject::StaticExec(TEXT("EMPTYLOADS"));		// The list of late loads begins here.
	return Level;
	unguard;
}

// The same class has to look the same in C++ and in the scripts.
static void CheckClasses()
{
	guard(CheckClasses);
	UBOOL Mismatch = false;
	#define VERIFY_CLASS_SIZES
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name)
	#define AUTOGENERATE_FUNCTION(cls, idx, name)
	#include "EngineClasses.h"
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY
	#undef VERIFY_CLASS_SIZES
	if (Mismatch)
		appErrorf(TEXT("C++/ Script class size mismatch"));

	VERIFY_CLASS_OFFSET(A, Actor, Owner);
	VERIFY_CLASS_OFFSET(A, Actor, TimerCounter);
	VERIFY_CLASS_OFFSET(A, PlayerController, Player);
	VERIFY_CLASS_OFFSET(A, Pawn, Health);
	VERIFY_CLASS_SIZE(UCanvas);
	VERIFY_CLASS_SIZE(UCubemap);
	VERIFY_CLASS_SIZE(UEngine);
	VERIFY_CLASS_SIZE(UGameEngine);
	VERIFY_CLASS_SIZE(UPalette);
	VERIFY_CLASS_SIZE(UPlayer);
	VERIFY_CLASS_SIZE(UTexture);
	unguard;
}

// How many levels lie behind this one, for the way back.
static INT GetHubLevel(const FURL& URL, INT Saved, INT Old)
{
	return URL.HasOption(TEXT("load")) ? Saved
		: URL.HasOption(TEXT("push")) ? Old + 1
		: URL.HasOption(TEXT("pop")) ? Max(Old - 1, 0)
		: URL.HasOption(TEXT("peer")) ? Old : 0;
}

// The connection to the server goes from the pending level to the real one.
void UGameEngine::ActivatePending(UPendingLevel* Pending)
{
	guard(UGameEngine::ActivatePending);
	if (!Pending)
	{
		check(!GLevel->NetDriver);
		return;
	}
	check(Pending == GPendingLevel);
	GLevel->NetDriver = Pending->NetDriver;
	if (GLevel->NetDriver)
		GLevel->NetDriver->Notify = GLevel;
	GLevel->DemoRecDriver = Pending->DemoRecDriver;
	if (GLevel->DemoRecDriver)
		GLevel->DemoRecDriver->Notify = GLevel;
	GLevel->GetLevelInfo()->NetMode = NM_Client;
	unguard;
}

// Removes what the new level does not use, and actors in its package that are not in the level.
void UGameEngine::CollectOldLevel()
{
	guard(UGameEngine::CollectOldLevel);
	Flush(0);
	UViewport* const Listener = Audio ? Audio->GetViewport() : NULL;
	if (Audio)
		Audio->SetViewport(NULL);

	for (TObjectIterator<AActor> It; It; ++It)
		if (It->IsIn(GLevel->GetOuter()))
			It->SetFlags(RF_EliminateObject);
	for (INT Index = 0; Index < GLevel->Actors.Num(); ++Index)
		if (GLevel->Actors(Index))
			GLevel->Actors(Index)->ClearFlags(RF_EliminateObject);
	CollectGarbage(RF_Native);

	if (Audio)
		Audio->SetViewport(Listener);
	unguard;
}

static UClass* LoadGameClass(const TCHAR* Name)
{
	return UObject::StaticLoadClass(AGameInfo::StaticClass(), NULL, Name, NULL, LOAD_NoFail, NULL);
}

// The address decides about the game, then the map, then the settings.
void UGameEngine::CreateGame(const FString& GameClass)
{
	guard(UGameEngine::CreateGame);
	ALevelInfo* const Info = GLevel->GetLevelInfo();
	if (!GameClass.Len() && appStricmp(GLevel->GetOuter()->GetName(), TEXT("Entry")) == 0)
		Info->DefaultGameType = TEXT("Engine.MinimalGameInfo");

	UClass* Class = NULL;
	if (GameClass.Len())
		Class = LoadGameClass(*GameClass);
	else if (const TCHAR* const Usual = Client ? NULL : GetGameOfMap(GLevel->GetOuter()->GetName()))	// Menus choose it themselves.
		Class = LoadGameClass(Usual);
	if (!Class && Info->DefaultGameType.Len())
		Class = LoadGameClass(*Info->DefaultGameType);
	if (!Class)
		Class = LoadGameClass(Client ? TEXT("ini:Engine.Engine.DefaultGame") : TEXT("ini:Engine.Engine.DefaultServerGame"));
	if (!Class)
		Class = LoadGameClass(TEXT("Engine.GameInfo"));
	check(Class);
	debugf(NAME_Log, TEXT("Game class is '%s'"), Class->GetName());
	Info->Game = (AGameInfo*)GLevel->SpawnActor(Class);
	check(Info->Game);
	unguard;
}

// Compares all packages with those of the server. If one is another, the connection goes back to Pending.
UBOOL UGameEngine::VerifyPackages(const FURL& URL, UPendingLevel* Pending, FString& Error)
{
	guard(UGameEngine::VerifyPackages);
	enum { FLAGS = LOAD_Verify | LOAD_Throw | LOAD_NoWarn };
	UNetConnection* const Server = Pending ? Pending->GetDriver()->ServerConnection : NULL;
	TArray<FPackageInfo>* const Packages = Server ? Server->PackageMap->List : NULL;
	try
	{
		BeginLoad();
		UObject* Parent = NULL;
		if (Packages)
		{
			for (INT Index = 0; Index < Packages->Num(); ++Index)
			{
				FPackageInfo& Info = (*Packages)(Index);
				Info.Linker = GetPackageLinker(Info.Parent, NULL, FLAGS | LOAD_NoVerify, NULL, &Info.Guid);
			}
			for (INT Index = 0; Index < Packages->Num(); ++Index)
				VerifyLinker((*Packages)(Index).Linker);
			if (Packages->Num())
				Parent = (*Packages)(0).Parent;
		}
		LoadObject<ULevel>(Parent, TEXT("MyLevel"), *URL.Map, FLAGS, NULL);
		EndLoad();
	}
	catch (const TCHAR* Reason)
	{
		Error = Reason;
		EndLoad();
		if (GLevel->NetDriver)
			GLevel->NetDriver->Notify = Pending;
		if (GLevel->DemoRecDriver)
			GLevel->DemoRecDriver->Notify = NULL;
		GLevel->NetDriver = NULL;
		GLevel->DemoRecDriver = NULL;
		return 0;
	}

	// The server has to know which of its objects are missing in an older package here.
	if (Packages)
	{
		Server->PackageMap->Compute();
		for (INT Index = 0; Index < Packages->Num(); ++Index)
		{
			const FPackageInfo& Info = (*Packages)(Index);
			if (Info.LocalGeneration != Info.RemoteGeneration)
				Server->Logf(TEXT("HAVE GUID=%s GEN=%i"), Info.Guid.String(), Info.LocalGeneration);
		}
	}
	return 1;
	unguard;
}

void UGameEngine::BuildServerMasterMap(UNetDriver* NetDriver, ULevel* InLevel)
{
	guard(UGameEngine::BuildServerMasterMap);
	check(NetDriver && InLevel && InLevel->GetLinker());
	ALevelInfo* const Info = InLevel->GetLevelInfo();
	check(Info && Info->Game && Info->Game->GetClass()->GetLinker());

	BeginLoad();
	NetDriver->MasterMap->AddLinker(InLevel->GetLinker());
	for (INT Index = 0; Index < ServerPackages.Num(); ++Index)
	{
		debugf(TEXT("Server Package: %s"), *ServerPackages(Index));
		if (NetDriver->MasterMap->AddLinker(GetPackageLinker(NULL, *ServerPackages(Index), LOAD_NoFail, NULL, NULL)) == INDEX_NONE)
			debugf(TEXT("   (server-side only)"));
	}
	NetDriver->MasterMap->AddLinker(Info->Game->GetClass()->GetLinker());
	NetDriver->MasterMap->Compute();
	EndLoad();
	unguard;
}

void UGameEngine::Listen()
{
	guard(UGameEngine::Listen);
	delete GPendingLevel;
	GPendingLevel = NULL;
	FString Error;
	if (!GLevel->Listen(Error))
		appErrorf(LocalizeError(TEXT("ServerListen"), TEXT("Engine")), *Error);
	unguard;
}

// Every player on this computer gets a controller. Split screen looks after its own.
void UGameEngine::MatchViewportsToActors(ULevel* Level, const FURL& URL)
{
	guard(UGameEngine::MatchViewportsToActors);
	USplitScreenMgr* const SplitScreen = Client->GetSplitScreenMgr();
	for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
	{
		UViewport* const Viewport = Client->Viewports(Index);
		if (!Viewport || (Index > 0 && SplitScreen && (SplitScreen->IsSplitScreenViewport(Viewport) || SplitScreen->IsOverlayViewport(Viewport))))
			continue;
		debugf(NAME_Log, TEXT("Spawning new actor for Viewport %s"), Viewport->GetName());
		FString Error;
		if (!Level->SpawnPlayActor(Viewport, ROLE_SimulatedProxy, URL, Error))
			appErrorf(TEXT("%s"), *Error);
	}
	if (SplitScreen)
		SplitScreen->MatchSplitViewportsToActors();
	unguard;
}

void UGameEngine::StartLevel(const FURL& URL, const FString& Options)
{
	guard(UGameEngine::StartLevel);
	ALevelInfo* const Info = GLevel->GetLevelInfo();
	GLevel->iFirstDynamicActor = 0;
	if (Info->bBegunPlay)
		GLevel->TimeSeconds = Info->TimeSeconds;		// A saved game goes on.
	else
	{
		FixMap(GLevel);
		if (!IsMap(URL, TEXT("entry")))
			ApplyScriptFixes();
		BeginPlay(GLevel, URL, Options);
	}
	SortActors(GLevel);
	unguard;
}

ULevel* UGameEngine::LoadMap(const FURL& URL, UPendingLevel* Pending, const TMap<FString, FString>* TravelInfo, FString& Error, UBOOL bQuiet)
{
	guard(UGameEngine::LoadMap);
	const DOUBLE StartTime = appSeconds();
	const UBOOL bIsEntry = IsMap(URL, TEXT("entry")), bShowLoading = !URL.HasOption(TEXT("quiet"));
	Error = TEXT("");

	// Movies need a window and a player who watches.
	UViewport* const MovieViewport = GetMainViewport() && GetMainViewport()->RenDev && !GIsEditor && !GIsBenchmarking && !bIsEntry ? GetMainViewport() : NULL;
	if (MovieViewport && GLevel && GLevel != GEntry && !Pending && !IsMap(LastURL, TEXT("menu")))
		FMovieScreen::PlayCinematic(MovieViewport, Audio, URL, TEXT("EndCinematic"));

	debugf(NAME_Log, TEXT("LoadMap: %s"), *URL.String());
	GInitRunaway();
	const INT OldHubLevel = GLevel ? GLevel->GetLevelInfo()->HubStackLevel : 0;
	if (MovieViewport && GLevel && bShowLoading)
		FMovieScreen::BeginLoading(MovieViewport);			// Before the player goes with the old map.

	UnloadMap(URL.HasOption(TEXT("push")) ? *GetHubMap(OldHubLevel) : NULL);
	LastURL = URL;

	if (GetMainViewport() && GLevel && bShowLoading)
	{
		ALevelInfo* const Entry = GLevel->GetLevelInfo();
		Entry->LevelAction = LEVACT_Loading;
		Entry->Pauser = NULL;
		if (!MovieViewport)
			PaintProgress();
		Entry->LevelAction = LEVACT_None;
	}

	if (bIsEntry && GEntry)
	{
		GLevel = GEntry;
		check(GetMainViewport());
		if (!GetMainViewport()->Actor)
			MatchViewportsToActors(GEntry, FURL(TEXT("entry")));
		return GLevel;
	}

	GLevel = LoadLevel(URL);
	CheckClasses();
	ALevelInfo* const Info = GLevel->GetLevelInfo();
	Info->ComputerName = appComputerName();
	Info->HubStackLevel = GetHubLevel(URL, Info->HubStackLevel, OldHubLevel);
	ActivatePending(Pending);
	if (!URL.GetOption(TEXT("load"), NULL))
		GLevel->URL = URL;
	Info->EngineVersion = FString::Printf(TEXT("%i"), ENGINE_VERSION);
	Info->MinNetVersion = FString::Printf(TEXT("%i"), ENGINE_MIN_NET_VERSION);
	GLevel->Engine = this;
	if (TravelInfo)
		GLevel->TravelInfo = *TravelInfo;

	if (!bIsEntry)
		CollectOldLevel();
	if (Audio)
		Audio->CleanUp();
	if (Info->PhysicsVolume && Info->PhysicsVolume->bDeleteMe)
		Info->PhysicsVolume = NULL;							// It makes a new one when it needs it.
	GLevel->SetActorCollision(1);
	GLevel->UpdateTime(Info);

	FString Options;
	TCHAR GameClass[256] = TEXT("");
	for (INT Index = 0; Index < URL.Op.Num(); ++Index)
	{
		Options += FString(TEXT("?")) + URL.Op(Index);
		Parse(*URL.Op(Index), TEXT("GAME="), GameClass, ARRAY_COUNT(GameClass));
	}
	if (GLevel->IsServer() && !Info->Game)
	{
		CreateGame(GameClass);
		if (!Client)											// The next map of the list is played in the same way.
			GLevel->URL.AddOption(*FString::Printf(TEXT("Game=%s"), Info->Game->GetClass()->GetPathName()));
	}

	// Scripts load what the map needs before it starts. They do not run without this flag.
	const UBOOL bBegunPlay = Info->bBegunPlay;
	Info->bBegunPlay = 1;
	Info->eventPrecacheMap(FString(GLevel->GetOuter()->GetName()));
	Info->bBegunPlay = bBegunPlay;

	InitAudio();
	if (Audio && GetMainViewport())
		Audio->SetViewport(GetMainViewport());
	Info->DetailMode = GetMainViewport() && GetMainViewport()->RenDev ? GetMainViewport()->RenDev->GetDetailMode() : DM_SuperHigh;
	GStatGraph.Reset();
	StartLevel(URL, Options);

	if (Info->Game)
		Info->Game->eventPostLinearLoad();
	else if (*GameClass)
		if (UClass* const Class = LoadGameClass(GameClass))
			Info->bPendingNetTeamGame = Class->GetDefaultObject<AGameInfo>()->bTeamGame;

	if (!bIsEntry && !VerifyPackages(URL, Pending, Error))
	{
		if (!bQuiet)
			SetProgress(LocalizeError(TEXT("UrlFailed"), TEXT("Core")), *Error, 6.f);
		return NULL;
	}
	if (!Client || URL.HasOption(TEXT("Listen")))
	{
		check(!Pending || Pending->LonePlayer);
		Listen();
	}

	if (Client)
	{
		MatchViewportsToActors(GLevel->IsServer() ? GLevel : GEntry, URL);
		for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
			Client->Viewports(Index)->Input->ResetInput();
	}
	GLevel->DetailChange((EDetailMode)Info->DetailMode);

	if (GIsClient)
	{
		static const TCHAR* const Remembered[] = { TEXT("Name"), TEXT("Team"), TEXT("Class"), TEXT("Skin"), TEXT("Face"), TEXT("Voice"),
			TEXT("EnergyWeapon"), TEXT("ExplosiveWeapon"), TEXT("PlayerHandicap"), TEXT("OverrideClass") };
		for (const TCHAR* Option : Remembered)
			URL.SaveURLConfig(TEXT("DefaultPlayer"), Option, TEXT("User"));
	}
	debugf(TEXT("Loading of %s took %f seconds"), *URL.Map, appSeconds() - StartTime);

	if (MovieViewport)
	{
		const UBOOL bHasIntro = !Pending && URL.GetOption(TEXT("StartCinematic"), NULL) != NULL;
		FMovieScreen::EndLoading(MovieViewport, !bHasIntro && GIsRunning);
		if (bHasIntro)
			FMovieScreen::PlayCinematic(MovieViewport, Audio, URL, TEXT("StartCinematic"));
		// They belong to this travel only, the next one starts from this URL.
		FMovieScreen::ForgetCinematics(LastURL);
		FMovieScreen::ForgetCinematics(GLevel->URL);
	}

	FixStartedMap(GLevel, GameClass);
	if (!bIsEntry)
		ApplyScriptFixes();									// Packages that came with the game and its mutators.
	return GLevel;
	unguard;
}
