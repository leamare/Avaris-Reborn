// Commands that a viewport knows.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "UnMovieScreen.h"

// Returns whether that was all. Some do nothing in a network game and leave it to others.
struct FViewportCommand
{
	const TCHAR*	Name;
	UBOOL			(*Run)(UViewport* Viewport, const TCHAR* Text, FOutputDevice& Ar);
};

static UBOOL IsAlone(const UViewport* Viewport)
{
	return Viewport->Actor->Level->NetMode == NM_Standalone;
}

template<INT Count> static UBOOL FindCommand(const FViewportCommand (&List)[Count], UViewport* Viewport, const TCHAR* Text, FOutputDevice& Ar, UBOOL& bFound)
{
	for (const FViewportCommand& Command : List)
		if (ParseCommand(&Text, Command.Name))
		{
			bFound = 1;
			return Command.Run(Viewport, Text, Ar);
		}
	bFound = 0;
	return 0;
}

// ---- Questions of the scripts ----

static UBOOL IsFullscreen(UViewport* Viewport, const TCHAR*, FOutputDevice& Ar)
{
	Ar.Log(Viewport->IsFullscreen() ? TEXT("true") : TEXT("false"));
	return 1;
}

// For help with the aim, which a mouse does not need.
static UBOOL IsUsingGamepad(UViewport* Viewport, const TCHAR*, FOutputDevice& Ar)
{
	Ar.Log(Viewport->UsingGamepad ? TEXT("true") : TEXT("false"));
	return 1;
}

// For the console, which belongs to no player who could do it.
static UBOOL CopyText(UViewport*, const TCHAR* Text, FOutputDevice&)
{
	appClipboardCopy(Text);
	return 1;
}

// ---- Languages ----

static void ShowLanguages(const TArray<FString>& Found, FOutputDevice& Ar)
{
	FString List = TEXT("int");
	for (INT i = 0; i < Found.Num(); ++i)
		if (Found(i) != TEXT("int"))
			List = List + TEXT(" ") + Found(i);
	Ar.Log(*List);
}

// Those that the texts are there for.
static UBOOL GetLanguages(UViewport*, const TCHAR*, FOutputDevice& Ar)
{
	TArray<FString> Found = GFileManager->FindFiles(TEXT("Localization/???"), 0, 1);
	for (INT i = Found.Num() - 1; i >= 0; --i)
	{
		Found(i) = Found(i).Locs();
		if (GFileManager->FileSize(*FString::Printf(TEXT("Localization/%s/Core.%s"), *Found(i), *Found(i))) <= 0)
			Found.Remove(i);
	}
	ShowLanguages(Found, Ar);
	return 1;
}

// Those that the announcer speaks.
static UBOOL GetVoices(UViewport*, const TCHAR*, FOutputDevice& Ar)
{
	TArray<FString> Found = GFileManager->FindFiles(TEXT("../Sounds/A_Announcer_???.xwb"), 1, 0);
	for (INT i = 0; i < Found.Num(); ++i)
		Found(i) = Found(i).LeftChop(4).Right(3).Locs();
	ShowLanguages(Found, Ar);
	return 1;
}

// LANGUAGE tells the one of the texts, LANGUAGE deu changes it.
static UBOOL UseLanguage(UViewport*, const TCHAR* Text, FOutputDevice& Ar)
{
	const FString Language = ParseToken(Text, 0);
	if (Language.Len() == 3)
	{
		UObject::SetLanguage(*Language);
		GConfig->SetString(TEXT("Engine.Engine"), TEXT("Language"), *Language);
		GConfig->Flush(0);
		FMovieScreen::ChooseSubtitles();
	}
	Ar.Log(UObject::GetLanguage());
	return 1;
}

// MAPNAMES tells if the names of maps are translated, MAPNAMES True or False changes it.
static UBOOL TranslateMapNames(UViewport*, const TCHAR* Text, FOutputDevice& Ar)
{
	const FString Wanted = ParseToken(Text, 0);
	if (Wanted.Len())
	{
		// The scripts of the game write it in the language of the player.
		GConfig->SetBool(TEXT("Engine.Engine"), TEXT("TranslateMapNames"), Wanted == TEXT("True") || Wanted == GTrue);
		GConfig->Flush(0);
	}
	UBOOL Translated = 1;
	GConfig->GetBool(TEXT("Engine.Engine"), TEXT("TranslateMapNames"), Translated);
	Ar.Log(Translated ? TEXT("True") : TEXT("False"));
	return 1;
}

static UBOOL GetPing(UViewport*, const TCHAR*, FOutputDevice& Ar)
{
	Ar.Log(TEXT("0"));
	return 1;
}

// ---- Weapons ----

// UCPlayerController leaves PrevWeapon empty. This lets its NextWeapon walk the whole cycle within this frame and keeps
// the weapon before the one it started from.
static UBOOL CycleWeaponBack(UViewport* Viewport, const TCHAR*, FOutputDevice& Ar)
{
	const INT MaxWeapons = 16;
	APawn* const Pawn = Viewport->Actor->Pawn;
	if (!Pawn)
		return 1;
	AWeapon* const Start = Pawn->PendingWeapon ? Pawn->PendingWeapon : Pawn->Weapon;
	TArray<AWeapon*> Cycle;
	while (Cycle.Num() < MaxWeapons)
	{
		Viewport->Exec(TEXT("NextWeapon"), Ar);
		AWeapon* const Next = Pawn->PendingWeapon;
		if (!Next || Next == Start || Cycle.FindItemIndex(Next) != INDEX_NONE)
			break;
		Cycle.AddItem(Next);
	}
	if (!Cycle.Num())
		return 1;

	// The melee weapon is not carried in the inventory chain and has no place in the cycle; from there take what
	// NextWeapon takes.
	const AInventory* Item = Pawn->Inventory;
	while (Item && Item != Start)
		Item = Item->Inventory;
	Pawn->PendingWeapon = Item ? Cycle.Last() : Cycle(0);
	return 1;
}

// ---- Network ----

static UNetConnection* GetServer(UViewport* Viewport)
{
	UNetDriver* const Driver = Viewport->Actor->GetLevel()->NetDriver;
	return Driver ? Driver->ServerConnection : NULL;
}

// Sends a line to the server as it is.
static UBOOL Inject(UViewport* Viewport, const TCHAR* Text, FOutputDevice& Ar)
{
	if (UNetConnection* const Server = GetServer(Viewport))
	{
		Ar.Logf(TEXT("Injecting: %s"), Text);
		Server->Logf(Text);
	}
	return 1;
}

// Bytes per second, for the internet or a local network. Not too often, as the server has to follow.
static UBOOL SetSpeed(UViewport* Viewport, const TCHAR* Text, UBOOL bLan)
{
	const INT MinRate = 1800;
	const FLOAT Pause = 15.f;
	const INT Rate = appAtoi(Text);
	APlayerController* const Player = Viewport->Actor;
	const ALevelInfo* const Level = Player->Level;
	if (Rate < MinRate || Level->TimeSeconds <= Player->NextSpeedChange)
		return 1;
	if (Level->NetMode != NM_Standalone)
		Player->NextSpeedChange = Level->TimeSeconds + Pause;

	UPlayer* const Defaults = GetDefault<UPlayer>();
	(bLan ? Defaults->ConfiguredLanSpeed : Defaults->ConfiguredInternetSpeed) = Rate;
	Defaults->SaveConfig();
	UNetConnection* const Server = GetServer(Viewport);
	if (Server && !Server->URL.HasOption(TEXT("LAN")) == !bLan)
	{
		Viewport->CurrentNetSpeed = Server->CurrentNetSpeed = Clamp(Rate, MinRate, Server->Driver->MaxClientRate);
		Server->Logf(TEXT("NETSPEED %i"), Rate);
	}
	return 1;
}
static UBOOL NetSpeed(UViewport* Viewport, const TCHAR* Text, FOutputDevice&)	{ return SetSpeed(Viewport, Text, 0); }
static UBOOL LanSpeed(UViewport* Viewport, const TCHAR* Text, FOutputDevice&)	{ return SetSpeed(Viewport, Text, 1); }

// ---- What is to be seen ----

static UBOOL ShowAll(UViewport* Viewport, const TCHAR*, FOutputDevice&)
{
	const ULevel* const Level = Viewport->Actor->GetLevel();
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (AActor* const Actor = Level->Actors(Index))
			Actor->bHidden = 0;
	return 1;
}

static UBOOL ShowActors(UViewport* Viewport, const TCHAR*, FOutputDevice&)
{
	if (!IsAlone(Viewport))
		return 0;
	Viewport->Actor->ShowFlags |= SHOW_Actors;
	return 1;
}
static UBOOL HideActors(UViewport* Viewport, const TCHAR*, FOutputDevice&)
{
	if (!IsAlone(Viewport))
		return 0;
	Viewport->Actor->ShowFlags &= ~SHOW_Actors;
	return 1;
}

static UBOOL SetMode(UViewport* Viewport, const TCHAR* Text, FOutputDevice&)
{
	if (!IsAlone(Viewport))
		return 0;
	const INT Mode = appAtoi(Text);
	if (Mode > REN_None)
		Viewport->Actor->RendMap = Mode;
	return 1;
}

// REND BONE: turns on or off what helps to look into the drawing.
static UBOOL ShowDetail(UViewport* Viewport, const TCHAR* Text, FOutputDevice&)
{
	static const struct { const TCHAR* Name; UBOOL UViewport::* Switch; } Details[] =
	{
		{ TEXT("BLEND"),		&UViewport::bShowNormals },
		{ TEXT("NORMALS"),		&UViewport::bShowNormals },
		{ TEXT("BONE"),			&UViewport::bShowBones },
		{ TEXT("SKIN"),			&UViewport::bHideSkin },
		{ TEXT("BOUND"),		&UViewport::bShowBounds },
		{ TEXT("PROJECTOR"),	&UViewport::bShowProjectorHulls },
	};
	if (!IsAlone(Viewport))
		return 0;
	for (const auto& Detail : Details)
		if (ParseCommand(&Text, Detail.Name))
		{
			Viewport->*Detail.Switch = !(Viewport->*Detail.Switch);
			return 1;
		}
	if (!ParseCommand(&Text, TEXT("DEFAULT")) && !ParseCommand(&Text, TEXT("RESET")))
		return 0;
	for (const auto& Detail : Details)
		Viewport->*Detail.Switch = 0;
	return 1;
}

// SHOW FOG: turns on or off a part of the picture.
static UBOOL ShowPart(UViewport* Viewport, const TCHAR* Text, FOutputDevice&)
{
	static const struct { const TCHAR* Name; DWORD Flag; } Parts[] =
	{
		{ TEXT("ACTORS"),		SHOW_Actors },
		{ TEXT("ACTORINFO"),	SHOW_ActorInfo },
		{ TEXT("STATICMESHES"),	SHOW_StaticMeshes },
		{ TEXT("TERRAIN"),		SHOW_Terrain },
		{ TEXT("FOG"),			SHOW_DistanceFog },
		{ TEXT("SKY"),			SHOW_Backdrop },
		{ TEXT("CORONAS"),		SHOW_Coronas },
		{ TEXT("PARTICLES"),	SHOW_Particles },
		{ TEXT("BSP"),			SHOW_BSP },
		{ TEXT("RADII"),		SHOW_ActorRadii },
		{ TEXT("FLUID"),		SHOW_FluidSurfaces },
		{ TEXT("PROJECTORS"),	SHOW_Projectors },
		{ TEXT("COLLISION"),	(DWORD)SHOW_Collision },
	};
	if (ParseCommand(&Text, TEXT("WEATHER")))
	{
		Viewport->bShowWeather = !Viewport->bShowWeather;
		return 1;
	}
	DWORD Flag = 0;
	for (const auto& Part : Parts)
		if (!Flag && ParseCommand(&Text, Part.Name))
			Flag = Part.Flag;
	APlayerController* const Player = Viewport->Actor;
	Player->ShowFlags ^= Flag;
	if (Flag == SHOW_Projectors)
	{
		// They leave the walls too, so that they cost nothing.
		UClient* const Client = Viewport->GetOuterUClient();
		Client->Projectors = !Client->Projectors;
		for (TObjectIterator<AProjector> It; It; ++It)
			if (Client->Projectors)
				It->Attach();
			else
				It->Detach(1);
	}

	// Which of them are to be drawn is known from the last picture.
	if (!GIsEditor)
		for (INT Index = 0; Index < Player->XLevel->Actors.Num(); ++Index)
		{
			AActor* const Actor = Player->XLevel->Actors(Index);
			if (Actor && Actor->bStatic)
				Actor->StaticFilterState = FS_Maybe;
		}
	return 1;
}

// CINEMATICS [0/1]
static UBOOL Cinematics(UViewport* Viewport, const TCHAR* Text, FOutputDevice&)
{
	Viewport->bRenderCinematics = *Text ? appAtoi(Text) != 0 : !Viewport->bRenderCinematics;
	return 1;
}
static UBOOL CinematicsRatio(UViewport* Viewport, const TCHAR* Text, FOutputDevice&)
{
	Viewport->CinematicsRatio = appAtof(Text);
	return 1;
}

// From now on only what is visible from here is drawn, wherever the player goes.
static UBOOL FixVisibility(UViewport* Viewport, const TCHAR*, FOutputDevice&)
{
	if (!IsAlone(Viewport))
		return 0;
	APlayerController* const Player = Viewport->Actor;
	Player->UseFixedVisibility = !Player->UseFixedVisibility;
	if (Player->UseFixedVisibility)
	{
		AActor* CameraActor = Player;
		Player->FixedLocation = Player->Location;
		Player->FixedRotation = Player->Rotation;
		Player->eventPlayerCalcView(0.f, CameraActor, Player->FixedLocation, Player->FixedRotation, 0);
	}
	return 1;
}

// ---- For those who test the game ----

// Puts into the clipboard where the player is.
static UBOOL Report(UViewport* Viewport, const TCHAR*, FOutputDevice&)
{
	const APlayerController* const Player = Viewport->Actor;
	const AGameInfo* const Game = Player->Level->Game;
	FString Text = TEXT("Report:\r\n");
	Text += FString::Printf(TEXT("   Player class: %s\r\n"), Player->GetClass()->GetName());
	Text += FString::Printf(TEXT("   URL: %s\r\n"), *Player->XLevel->URL.String());
	Text += FString::Printf(TEXT("   Location: %i %i %i\r\n"), (INT)Player->Location.X, (INT)Player->Location.Y, (INT)Player->Location.Z);
	if (Game)
		Text += FString::Printf(TEXT("   Game class: %s\r\n   Difficulty: %i\r\n"), Game->GetClass()->GetName(), (INT)Game->GameDifficulty);
	else
		Text += TEXT("   Network client\r\n");
	appClipboardCopy(*Text);
	return 1;
}

// A picture of this view: Shot00000.bmp and so on.
static UBOOL Shot(UViewport* Viewport, const TCHAR*, FOutputDevice& Ar)
{
	if (!Viewport->RenDev || Viewport->SizeX <= 0 || Viewport->SizeY <= 0)
		return 1;
	TArray<FColor> Pixels;
	Pixels.AddZeroed(Viewport->SizeX * Viewport->SizeY);
	Viewport->RenDev->ReadPixels(Viewport, &Pixels(0));
	if (!appCreateBitmap(TEXT("Shot"), Viewport->SizeX, Viewport->SizeY, (DWORD*)&Pixels(0), GFileManager))
		Ar.Log(TEXT("The picture cannot be saved"));
	return 1;
}

static UBOOL RunFile(UViewport* Viewport, const TCHAR* Text, FOutputDevice& Ar)
{
	FString Filename;
	if (ParseToken(Text, Filename, 0))
		Viewport->ExecMacro(*Filename, Ar);
	return 1;
}

// MENUTEST Class Param1 Param2
static UBOOL MenuTest(UViewport* Viewport, const TCHAR* Text, FOutputDevice& Ar)
{
	FString Class, First, Second;
	if (!Viewport->GUIController)
		Ar.Log(TEXT("MenuTest: There are no menus"));
	else if (!ParseToken(Text, Class, 1))
		Ar.Log(TEXT("MenuTest: Which class?"));
	else
	{
		if (ParseToken(Text, First, 1))
			ParseToken(Text, Second, 1);
		Viewport->GUIController->eventOpenMenu(Class, First, Second);
	}
	return 1;
}

// DUMPSTATS USEPROFILE=0: of this match and not of the profile.
static UBOOL DumpStats(UViewport* Viewport, const TCHAR* Text, FOutputDevice& Ar)
{
	UBOOL bUseProfile = 1;
	ParseUBOOL(Text, TEXT("USEPROFILE="), bUseProfile);
	UPlayerStats* const Stats = !bUseProfile ? Viewport->Actor->Stats : Viewport->Profile ? Viewport->Profile->Stats : NULL;
	if (Stats)
		Stats->LogNumbers();
	else
		Ar.Log(TEXT("DumpStats: This player has no statistics"));
	return 1;
}

// =====================================================================================================================

static const FViewportCommand Commands[] =
{
	{ TEXT("CYCLEWEAPONBACK"),	CycleWeaponBack },
	{ TEXT("ISFULLSCREEN"),		IsFullscreen },
	{ TEXT("USINGGAMEPAD"),		IsUsingGamepad },
	{ TEXT("COPYTEXT"),			CopyText },
	{ TEXT("LANGUAGES"),		GetLanguages },
	{ TEXT("VOICES"),			GetVoices },
	{ TEXT("LANGUAGE"),			UseLanguage },
	{ TEXT("MAPNAMES"),			TranslateMapNames },
	{ TEXT("GETPING"),			GetPing },
	{ TEXT("INJECT"),			Inject },
	{ TEXT("NETSPEED"),			NetSpeed },
	{ TEXT("LANSPEED"),			LanSpeed },
	{ TEXT("SHOWALL"),			ShowAll },
	{ TEXT("SHOWACTORS"),		ShowActors },
	{ TEXT("HIDEACTORS"),		HideActors },
	{ TEXT("RMODE"),			SetMode },
	{ TEXT("REND"),				ShowDetail },
	{ TEXT("SHOW"),				ShowPart },
	{ TEXT("CINEMATICS"),		Cinematics },
	{ TEXT("CINEMATICSRATIO"),	CinematicsRatio },
	{ TEXT("FIXEDVISIBILITY"),	FixVisibility },
	{ TEXT("REPORT"),			Report },
	{ TEXT("SHOT"),				Shot },
	{ TEXT("EXEC"),				RunFile },
	{ TEXT("MENUTEST"),			MenuTest },
	{ TEXT("DUMPSTATS"),		DumpStats },
};

UBOOL UViewport::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UViewport::Exec);
	check(Actor);
	if ((Input && Input->Exec(Cmd, Ar)) || (RenDev && RenDev->Exec(Cmd, Ar)))
		return 1;
	UBOOL bFound;
	const UBOOL bDone = FindCommand(Commands, this, Cmd, Ar, bFound);
	if (bFound)
		return bDone;
	return (Console && Console->ScriptConsoleExec(Cmd, Ar, Actor->Pawn)) || UPlayer::Exec(Cmd, Ar);
	unguard;
}

void UViewport::ExecMacro(const TCHAR* Filename, FOutputDevice& Ar)
{
	guard(UViewport::ExecMacro);
	FString Text, Line;
	if (!appLoadFileToString(Text, Filename))
	{
		Ar.Logf(NAME_ExecWarning, LocalizeError("FileNotFound", TEXT("Core")), Filename);
		return;
	}
	debugf(TEXT("Execing %s"), Filename);
	const TCHAR* Rest = *Text;
	while (ParseLine(&Rest, Line))
		Exec(*Line, Ar);
	unguard;
}
