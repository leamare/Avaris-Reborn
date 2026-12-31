// The actors that a window or a connection plays with or looks through.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"

IMPLEMENT_CLASS(AChaseCameraController);

/*-----------------------------------------------------------------------------
	Cameras.
-----------------------------------------------------------------------------*/

// A camera belongs to its window alone: it is neither saved for the game nor can its creation be undone.
static void MakePrivate(AActor* Camera)
{
	Camera->SetFlags(RF_NotForClient | RF_NotForServer);
	Camera->ClearFlags(RF_Transactional);
}

// For a window of the editor: the camera with the name of the window, or a new one.
void ULevel::SpawnViewActor(UViewport* Viewport)
{
	guard(ULevel::SpawnViewActor);
	check(Engine->Client);
	check(!Viewport->Actor);

	ACamera* Camera = NULL;
	for (INT Index = 0; Index < Actors.Num() && !Camera; ++Index)
	{
		Camera = Cast<ACamera>(Actors(Index));
		if (Camera && (Camera->Player || Camera->Tag != Viewport->GetFName()))
			Camera = NULL;
	}
	if (!Camera)
	{
		Camera = (ACamera*)SpawnActor(ACamera::StaticClass(), NAME_None, FVector(-500, -300, 300), FRotator(0, 0, 0), NULL, IGNORE_SPAWN_Collision);
		check(Camera);
		Camera->ViewTarget = Camera;
		Camera->Tag = Viewport->GetFName();
	}
	Viewport->Actor = Camera;

	if (!Camera->PlayerInput)
		Camera->eventInitInputSystem();
	if (!Camera->PlayerInput)
		Camera->PlayerInput = Cast<UPlayerInput>(StaticConstructObject(UPlayerInput::StaticClass(), Camera));
	MakePrivate(Camera);
	Camera->Player = Viewport;
	Camera->ShowFlags = SHOW_Frame | SHOW_MovingBrushes | SHOW_Volumes | SHOW_Actors | SHOW_Brush | SHOW_StaticMeshes | SHOW_Terrain | SHOW_Backdrop
		| SHOW_SelectionHighlight | SHOW_Coronas | SHOW_Particles | SHOW_BSP | SHOW_FluidSurfaces | SHOW_Projectors;
	Camera->RendMap = REN_DynLight;
	Camera->SetZone(0, 1);
	unguard;
}

// For a window that watches somebody.
APlayerController* ULevel::SpawnChaseCameraActor(AActor* TargetActor, UViewport* Viewport, ENetRole RemoteRole)
{
	guard(ULevel::SpawnChaseCameraActor);
	check(TargetActor && Viewport);
	APlayerController* const Camera = (APlayerController*)SpawnActor(AChaseCameraController::StaticClass(), NAME_None, FVector(0, 0, 0), FRotator(0, 0, 0), NULL, IGNORE_SPAWN_Collision);
	check(Camera);
	Camera->SetPlayer(Viewport);
	Camera->ShowFlags = SHOW_GameDefault;
	Camera->RendMap = REN_DynLight;

	// Controllers stand nowhere, their pawns do.
	const AController* const Controller = Cast<AController>(TargetActor);
	if (Controller)
		Camera->bBehindView = 1;
	Camera->ViewTarget = Controller ? Controller->Pawn : TargetActor;
	return Camera;
	unguard;
}

// For the window that lies over all parts of a split screen.
APlayerController* ULevel::SpawnOverlayCameraActor(UViewport* Viewport, ENetRole RemoteRole)
{
	guard(ULevel::SpawnOverlayCameraActor);
	check(Viewport && Engine->Client);
	UClass* CameraClass = Cast<UClass>(StaticLoadObject(UClass::StaticClass(), NULL, TEXT("ini:Engine.Engine.OverlayCameraClass"), NULL, LOAD_NoWarn | LOAD_Quiet, NULL));
	if (!CameraClass)
	{
		debugf(NAME_DevSplitScreen, TEXT("Invalid overlay camera class. Using default camera."));
		CameraClass = ACamera::StaticClass();
	}

	const APlayerController* const First = Engine->Client->Viewports(0)->Actor;
	check(First);
	APlayerController* const Camera = Cast<APlayerController>(SpawnActor(CameraClass, NAME_None, First->Location, First->Rotation, NULL, IGNORE_SPAWN_Collision));
	if (!Camera)
	{
		debugf(NAME_DevSplitScreen, TEXT("Could not spawn overlay camera [%s] for viewport [%s]"), CameraClass->GetFullName(), Viewport->GetFullName());
		return NULL;
	}
	Camera->SetPlayer(Viewport);
	MakePrivate(Camera);
	Camera->ShowFlags = SHOW_GameDefault;
	Camera->RendMap = REN_DynLight;
	Camera->Role = ROLE_Authority;
	Camera->RemoteRole = RemoteRole;
	return Camera;
	unguard;
}

/*-----------------------------------------------------------------------------
	What a player brings along from the level before. UGameEngine writes it as text:
	Class=... Name=..., then the values of its variables, one on each line, between { and }.
-----------------------------------------------------------------------------*/

struct FTraveller
{
	AActor*			Actor;
	FString			Name;		// In the level before.
	TArray<FString>	Values;

	FTraveller(AActor* InActor, const TCHAR* InName) : Actor(InActor), Name(InName) {}
};

static AActor* SpawnTraveller(ULevel* Level, APawn* Pawn, const TCHAR* ClassName, UPackageMap* PackageMap)
{
	debugf(TEXT("Incoming travelling actor of class %s"), ClassName);
	UClass* const Class = UObject::StaticLoadClass(AActor::StaticClass(), NULL, ClassName, NULL, LOAD_NoWarn | LOAD_AllowDll, PackageMap);
	if (!Class)
	{
		debugf(NAME_Log, TEXT("SpawnPlayActor: Cannot accept travelling class '%s'"), ClassName);
		return NULL;
	}
	// The pawn is there already.
	if (Class->IsChildOf(APawn::StaticClass()))
		return Pawn;
	AActor* const Actor = Level->SpawnActor(Class, NAME_None, Pawn->Location, Pawn->Rotation, NULL, IGNORE_SPAWN_Collision, 0, Pawn);
	debugf(NAME_Log, Actor ? TEXT("SpawnPlayActor: Spawned travelling actor '%s'") : TEXT("SpawnPlayActor: Failed to spawn travelling class '%s'"), ClassName);
	return Actor;
}

static void ReadTravellers(ULevel* Level, APawn* Pawn, const TCHAR* Text, UPackageMap* PackageMap, TArray<FTraveller>& Travellers)
{
	TCHAR ClassName[256], ActorName[256];
	while (Text && Parse(Text, TEXT("CLASS="), ClassName, ARRAY_COUNT(ClassName)) && Parse(Text, TEXT("NAME="), ActorName, ARRAY_COUNT(ActorName)))
	{
		FTraveller* Traveller = NULL;
		if (AActor* const Actor = SpawnTraveller(Level, Pawn, ClassName, PackageMap))
			Traveller = new(Travellers) FTraveller(Actor, ActorName);

		FString Line;
		ParseLine(&Text, Line, 1);		// Class and name
		ParseLine(&Text, Line, 1);		// {
		while (ParseLine(&Text, Line, 1) && appStrcmp(*Line, TEXT("}")) != 0)
			if (Traveller)
				new(Traveller->Values) FString(Line);
	}
}

// Name=Value or Name[Index]=Value
static void SetTravelValue(FTraveller& Traveller, const TCHAR* Text, const TArray<FTraveller>& All)
{
	while (*Text == ' ')
		++Text;
	const TCHAR* const NameStart = Text;
	while (appIsAlnum(*Text) || *Text == '_')
		++Text;
	const FString Name = FString(NameStart).Left(Text - NameStart);

	INT Element = 0;
	if (*Text == '[')
	{
		Element = appAtoi(++Text);
		while (appIsDigit(*Text))
			++Text;
		if (*Text++ != ']')
			return;
	}
	if (*Text++ != '=')
		return;

	for (TFieldIterator<UProperty,CLASS_IsAUProperty> It(Traveller.Actor->GetClass()); It; ++It)
	{
		if (!(It->PropertyFlags & CPF_Travel) || appStricmp(It->GetName(), *Name) != 0 || Element < 0 || Element >= It->ArrayDim)
			continue;
		BYTE* const Data = (BYTE*)Traveller.Actor + It->Offset + Element * It->ElementSize;
		const UObjectProperty* const Reference = Cast<UObjectProperty>(*It);
		if (!Reference || !Reference->PropertyClass->IsChildOf(AActor::StaticClass()))
		{
			It->ImportText(Text, Data, 0);
			continue;
		}
		// Other actors have new names here.
		for (INT Index = 0; Index < All.Num(); ++Index)
			if (All(Index).Name == Text)
			{
				*(UObject**)Data = All(Index).Actor;
				break;
			}
	}
}

/*-----------------------------------------------------------------------------
	Players.
-----------------------------------------------------------------------------*/

// Logs a player in: the scripts of the game make the controller and the pawn. Returns NULL with a reason in Error if they refuse.
APlayerController* ULevel::SpawnPlayActor(UPlayer* Player, ENetRole RemoteRole, const FURL& URL, FString& Error)
{
	guard(ULevel::SpawnPlayActor);
	Error = TEXT("");
	AGameInfo* const Game = GetLevelInfo()->Game;
	FString Options;
	for (INT Index = 0; Index < URL.Op.Num(); ++Index)
		Options += FString(TEXT("?")) + URL.Op(Index);

	const INT ActorsBefore = Actors.Num();
	APlayerController* const Controller = Game->eventLogin(URL.Portal, Options, Error);
	if (!Controller)
	{
		debugf(NAME_Warning, TEXT("Login failed: %s"), *Error);
		return NULL;
	}
	// Somebody who only came back to an old pawn has everything already.
	const UBOOL bIsNew = Actors.Num() != ActorsBefore;

	Controller->GamepadID = appAtoi(URL.GetOption(TEXT("GAMEPADID="), appItoa(Controller->GamepadID)));
	Controller->NetGamepadID = appAtoi(URL.GetOption(TEXT("NETGAMEPADID="), appItoa(Controller->NetGamepadID)));
	if (Player)
		Controller->SetPlayer(Player);
	Controller->Role = ROLE_Authority;
	Controller->RemoteRole = RemoteRole;
	Controller->ShowFlags = SHOW_GameDefault;
	Controller->RendMap = REN_DynLight;
	Game->eventPostLogin(Controller);

	if (Controller->Pawn)
	{
		Controller->eventTravelPreAccept();
		Controller->Pawn->eventTravelPreAccept();

		const FString* Belongings = NULL;
		if (bIsNew)
		{
			if (const TCHAR* const Name = URL.GetOption(TEXT("NAME="), *FURL::DefaultName))
				Belongings = TravelInfo.Find(Name);
			if (!Belongings && GetLevelInfo()->NetMode == NM_Standalone)
			{
				TMap<FString,FString>::TIterator First(TravelInfo);
				if (First)
					Belongings = &First.Value();
			}
		}
		TArray<FTraveller> Travellers;
		if (Belongings)
		{
			const UNetConnection* const Connection = Cast<UNetConnection>(Player);
			ReadTravellers(this, Controller->Pawn, **Belongings, Connection ? Connection->PackageMap : NULL, Travellers);
		}
		for (INT Index = 0; Index < Travellers.Num(); ++Index)
			for (INT Value = 0; Value < Travellers(Index).Values.Num(); ++Value)
				SetTravelValue(Travellers(Index), *Travellers(Index).Values(Value), Travellers);

		// Backwards: each one is put in front of the inventory.
		for (INT Index = Travellers.Num() - 1; Index >= 0; --Index)
			Travellers(Index).Actor->eventTravelPreAccept();
		Game->eventAcceptInventory(Controller->Pawn);
		for (INT Index = Travellers.Num() - 1; Index >= 0; --Index)
			Travellers(Index).Actor->eventTravelPostAccept();
		Controller->eventTravelPostAccept();
	}

	// The first gamepad, until the split screen gives another one.
	if (UViewport* const Viewport = Cast<UViewport>(Player))
		Viewport->SetGamepadID(0);
	return Controller;
	unguard;
}
