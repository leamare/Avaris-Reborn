// Players: the connection between a window or a client and its pawn, the view, the options and the profile.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "NativeBinding.h"
#include "Controllers.h"
#include "ScriptTrust.h"

IMPLEMENT_CLASS(UCheatManager);
IMPLEMENT_CLASS(UPlayerInput);
IMPLEMENT_CLASS(APlayerController);

/*-----------------------------------------------------------------------------
	The list of all controllers.
-----------------------------------------------------------------------------*/

void AController::AddController()
{
	nextController = Level->ControllerList;
	Level->ControllerList = this;
}
SCRIPT_BODY(AController, AddController)

void AController::RemoveController()
{
	for (AController** Link = &Level->ControllerList; *Link; Link = &(*Link)->nextController)
		if (*Link == this)
		{
			*Link = nextController;
			break;
		}
}
SCRIPT_BODY(AController, RemoveController)

UBOOL AController::LocalPlayerController()
{
	return 0;
}

UBOOL APlayerController::LocalPlayerController()
{
	return GetViewport() != NULL;
}

UViewport* APlayerController::GetViewport() const
{
	return Cast<UViewport>(Player);
}

/*-----------------------------------------------------------------------------
	Coming and going.
-----------------------------------------------------------------------------*/

void APlayerController::SetPlayer(UPlayer* NewPlayer)
{
	guard(APlayerController::SetPlayer);
	check(NewPlayer);
	debugf(TEXT("%s got player %s"), GetName(), NewPlayer->GetName());
	ULevel* const Here = GetLevel();
	if (APlayerController* const Old = NewPlayer->Actor)
	{
		Old->Player = NULL;
		if (Old->GetLevel() == Here)
		{
			// Goes on where the last one was.
			FCheckResult Hit;
			Here->FarMoveActor(this, Old->Location);
			Here->MoveActor(this, FVector(0,0,0), Old->Rotation, Hit);
			Here->DestroyActor(Old);
		}
	}
	Player = NewPlayer;
	NewPlayer->Actor = this;

	UNetDriver* const Driver = Here->NetDriver;
	if (ClientCap > 1800 && Driver && Driver->ServerConnection)
		Player->CurrentNetSpeed = Driver->ServerConnection->CurrentNetSpeed = Clamp(ClientCap, 1800, Driver->MaxClientRate);
	if (GetViewport())
	{
		eventInitInputSystem();
		eventReceivedViewport();
	}
	unguard;
}

// The start page is no match.
UBOOL APlayerController::IsInMatch() const
{
	static const FName Entry(TEXT("Entry")), Menu(TEXT("Menu"));
	return Level && Level->GetOuter()->GetFName() != Entry && Level->GetOuter()->GetFName() != Menu;
}

void APlayerController::Destroy()
{
	guard(APlayerController::Destroy);
	UViewport* const Viewport = GetViewport();
	if (Viewport && IsInMatch())
	{
		if (Level->NetMode == NM_Standalone && Viewport->Profile)
		{
			if (Stats)
			{
				eventPrepareStatWrite();
				Viewport->Profile->MergeStats(Stats, 0);
			}
			if (!Viewport->Profile->SaveProfile())
				debugf(TEXT("Failed to save the statistics of the player for profile '%s'"), *Viewport->Profile->PlayerName);
		}
		else if (Level->NetMode == NM_Client || Level->NetMode == NM_ListenServer)
		{
			FString Options;
			if (GetPlayerURLOption(TEXT("MenuOptions"), Options) && Options.InStr(TEXT("disconnect")) != INDEX_NONE)
				eventCheckDisconnectFlag(1);
		}
	}
	delete Stats;
	Stats = NULL;
	Super::Destroy();
	unguard;
}

template<class T> static void DeleteObject(T*& Object)
{
	delete Object;
	Object = NULL;
}

void APlayerController::PostScriptDestroyed()
{
	guard(APlayerController::PostScriptDestroyed);
	DeleteObject(PlayerInput);
	DeleteObject(CheatManager);
	DeleteObject(WaveformManager);
	Super::PostScriptDestroyed();
	unguard;
}

/*-----------------------------------------------------------------------------
	The actor whose eyes the player looks through.
-----------------------------------------------------------------------------*/

AActor* AController::GetViewTarget()
{
	return Pawn ? (AActor*)Pawn : this;
}

// Follows another controller from one pawn to the next.
AActor* APlayerController::GetViewTarget()
{
	guard(APlayerController::GetViewTarget);
	if (RealViewTarget)
	{
		AActor* const Old = ViewTarget;
		if (APawn* const Other = RealViewTarget->Pawn)
			ViewTarget = Other->bDeleteMe ? (AActor*)RealViewTarget : Other;
		else if (RealViewTarget->IsAPlayerController() && ((APlayerController*)RealViewTarget)->ViewTarget)
			ViewTarget = ((APlayerController*)RealViewTarget)->ViewTarget;
		else if (!ViewTarget)
			ViewTarget = RealViewTarget;
		if (ViewTarget != Old && !LocalPlayerController())
			eventClientSetViewTarget(ViewTarget);
	}
	else if (!ViewTarget)
		ViewTarget = Pawn && !Pawn->bDeleteMe && !Pawn->bPendingDelete ? (AActor*)Pawn : this;
	return ViewTarget;
	unguard;
}

void APlayerController::SetViewTarget(AActor* NewViewTarget)
{
	guard(APlayerController::SetViewTarget);
	ViewTarget = NewViewTarget;
	RealViewTarget = ViewTarget == this ? NULL : Cast<AController>(ViewTarget);
	GetViewTarget();
	if (ViewTarget == this)
		RealViewTarget = NULL;
	unguard;
}
SCRIPT_BODY(APlayerController, SetViewTarget)

/*-----------------------------------------------------------------------------
	Screen and world.
-----------------------------------------------------------------------------*/

namespace
{

// The picture of a player as it is drawn now.
struct FPlayerPicture
{
	UViewport*			View;
	AActor*				ViewActor;
	FCameraSceneNode	Scene;
	FCanvasUtil			Canvas;

	explicit FPlayerPicture(APlayerController* Player)
	:	View(FindView(Player))
	,	ViewActor(FindCamera(Player))
	,	Scene(View, &View->RenderTarget, ViewActor, Player->Location, Player->Rotation, Player->FovAngle)
	,	Canvas(&View->RenderTarget, View->RI)
	{}

private:
	static UViewport* FindView(APlayerController* Player)
	{
		if (UViewport* const Own = Player->GetViewport())
			return Own;
		check(Player->XLevel && Player->XLevel->Engine && Player->XLevel->Engine->Client);
		return Player->XLevel->Engine->Client->Viewports(0);
	}
	static AActor* FindCamera(APlayerController* Player)
	{
		AActor* Camera = NULL;
		Player->eventPlayerCalcView(0.f, Camera, Player->Location, Player->Rotation, 0);
		return Camera;
	}
};

}

// Scale and Turn change the picture around its center.
FVector APlayerController::WorldToScreen(FVector InLocation, Script::Optional<FVector> Scale, Script::Optional<FRotator> Turn)
{
	guard(APlayerController::WorldToScreen);
	FPlayerPicture Picture(this);
	const FLOAT SizeX = Picture.View->SizeX, SizeY = Picture.View->SizeY;
	Picture.Canvas.CanvasToScreen = FRotationMatrix(Turn.Or(FRotator(0,0,0)))
		* FTranslationMatrix(FVector(-SizeX / 2.f - 0.5f, -SizeY / 2.f - 0.5f, 0.f))
		* FScaleMatrix(FVector(2.f / SizeX, -2.f / SizeY, 1.f) * Scale.Or(FVector(1,1,1)));
	Picture.Canvas.ScreenToCanvas = Picture.Canvas.CanvasToScreen.Inverse();
	FVector Place = Picture.Canvas.ScreenToCanvas.TransformFVector(Picture.Scene.Project(InLocation));

	// The HUD that asks is drawn on a canvas of 640x480 wherever the screen is larger.
	FCanvasUtil* const HudCanvas = Picture.View->Canvas ? Picture.View->Canvas->GetCanvasUtil() : NULL;
	if (HudCanvas && HudCanvas->bScaledCanvas)
		HudCanvas->MapToLogical(Place.X, Place.Y);
	return Place;
	unguard;
}
SCRIPT_BODY(APlayerController, WorldToScreen)

// Returns the direction from the camera to a point of the screen.
FVector APlayerController::ScreenToWorld(FVector InLocation)
{
	guard(APlayerController::ScreenToWorld);
	FPlayerPicture Picture(this);
	const FPlane Point(Picture.Canvas.CanvasToScreen.TransformFVector(InLocation), NEAR_CLIPPING_PLANE);
	return Picture.Scene.Deproject(Point) - Location;
	unguard;
}
SCRIPT_BODY(APlayerController, ScreenToWorld)

// Where a stair begins or ends: how high the ground is halfway to the next wall, and close to it.
INT APlayerController::StairPitch() const
{
	guard(APlayerController::StairPitch);
	const FVector Ahead = FRotator(0, Rotation.Yaw, Rotation.Roll).Vector(), Eyes = Pawns::Eyes(Pawn);
	const FLOAT Height = Pawn->CollisionHeight + Pawn->BaseEyeHeight, Depth = 3 * Height;
	const FVector Slice(Pawn->CollisionRadius, Pawn->CollisionRadius, 1.f);
	AActor* const Asking = const_cast<APlayerController*>(this);
	FCheckResult Hit(1.f);

	Movement::Trace(Asking, Hit, Eyes, Eyes + 2 * Height * Ahead, TRACE_World, Slice);
	const FLOAT Free = 2 * Height * Hit.Time;
	if (Free <= 0.8 * Height)
		return 0;
	auto DepthAt = [&](const FVector& Place)
	{
		Movement::Trace(Asking, Hit, Place, Place - FVector(0, 0, Depth), TRACE_World, Slice);
		return Depth * Hit.Time;
	};
	const FLOAT Near = DepthAt(Eyes + 0.5 * Free * Ahead);
	if (Hit.Time == 1.f)
		return 0;
	if (Near < 0.7f * Height - 6.f)
		return DepthAt(Eyes + Free * Ahead) < Near - 10 ? 3600 : Max(0, Rotation.Pitch);
	if (Near > 0.7f * Height + 6.f && Pawns::IsFree(Asking, Pawn->Location, Pawn->Location + 0.9 * Free * Ahead))
		return DepthAt(Eyes + Free * Ahead) > Near + 10 ? -4000 : 0;
	return 0;
	unguard;
}

// The pitch for a view that follows the ground, for those who play without a mouse. Turns slowly.
INT APlayerController::FindStairRotation(FLOAT DeltaTime)
{
	guard(APlayerController::FindStairRotation);
	if (!Pawn || DeltaTime > 0.33)
		return Rotation.Pitch;
	if (Rotation.Pitch > 32768)
		Rotation.Pitch = (Rotation.Pitch & 65535) - 65536;

	const INT Wanted = StairPitch(), Difference = Abs(Rotation.Pitch - Wanted);
	if (Difference > 0 && Level->TimeSeconds - GroundPitchTime > 0.25)
	{
		const FLOAT Rate = Min(1.f, FLOAT(Difference < 1000 ? 4000 / Difference : 4) * DeltaTime);
		return appRound(FLOAT(Rotation.Pitch) * (1 - Rate) + FLOAT(Wanted) * Rate);
	}
	if (Difference < 10 && Abs(Wanted) < 10)
		GroundPitchTime = Level->TimeSeconds;
	return Rotation.Pitch;
	unguard;
}
SCRIPT_BODY(APlayerController, FindStairRotation)

/*-----------------------------------------------------------------------------
	The window.
-----------------------------------------------------------------------------*/

UBOOL APlayerController::GetSplitscreenLayout(INT& ViewportIndex, INT& TotalViewports)
{
	ViewportIndex = TotalViewports = 0;
	UViewport* const Viewport = GetViewport();
	UClient* const Client = Viewport && GetLevel()->Engine ? GetLevel()->Engine->Client : NULL;
	if (!Client || !Client->Viewports.Num())
		return 0;
	TotalViewports = Viewport->IsSmallScreen() ? 1 : Client->Viewports.Num();		// It decides which HUD there is.
	ViewportIndex = Client->Viewports.FindItemIndex(Viewport);
	return 1;
}
SCRIPT_BODY(APlayerController, GetSplitscreenLayout)

UBOOL APlayerController::IsSplitScreen()
{
	UViewport* const Viewport = GetViewport();
	UClient* const Client = Viewport && GetLevel()->Engine ? GetLevel()->Engine->Client : NULL;
	USplitScreenMgr* const Manager = Client ? Client->GetSplitScreenMgr() : NULL;
	return Manager && Manager->IsSplitScreenViewport(Viewport);
}
SCRIPT_BODY(APlayerController, IsSplitScreen)

UObject* APlayerController::GetRawInputObject()
{
	UViewport* const Viewport = GetViewport();
	return Viewport ? Viewport->Input : NULL;
}
SCRIPT_BODY(APlayerController, GetRawInputObject)

FString APlayerController::ConsoleCommand(FString Command, Script::Optional<UBOOL> bWriteToLog, FFrame& Stack)
{
	guard(APlayerController::ConsoleCommand);
	const FCommandsOfScript Limits(Stack);
	FStringOutputDevice Answer;
	FOutputDevice& Output = bWriteToLog.Or(0) ? *GLog : (FOutputDevice&)Answer;
	if (Player)
		Player->Exec(*Command, Output);
	else
		GetLevel()->Engine->Exec(*Command, Output);
	return *Answer;
	unguard;
}
SCRIPT_BODY(APlayerController, ConsoleCommand)

/*-----------------------------------------------------------------------------
	Addresses and the connection.
-----------------------------------------------------------------------------*/

static FURL& AddressOf(APlayerController* Player)
{
	UViewport* const Viewport = Player->GetViewport();
	return Viewport ? Viewport->PlayerURL : Player->GetLevel()->URL;
}

static FString NameOfOption(const FString& Option)
{
	const INT Sign = Option.InStr(TEXT("="));
	return Sign == INDEX_NONE ? Option : Option.Left(Sign);
}

UBOOL APlayerController::GetPlayerURLOption(const FString& OptionName, FString& OptionValue)
{
	guard(APlayerController::GetPlayerURLOption);
	const TCHAR* const Missing = TEXT("NOT_FOUND");
	const FString Value = AddressOf(this).GetOption(*OptionName, Missing);
	const UBOOL bFound = Value != Missing;
	OptionValue = !bFound ? TEXT("") : Value.Left(1) == TEXT("=") ? *Value.Mid(1) : *Value;
	return bFound;
	unguard;
}

void APlayerController::UpdatePlayerURL(const FString& Option, const FString& Value)
{
	guard(APlayerController::UpdatePlayerURL);
	const FString NewOption = Value.Len() ? Option + TEXT("=") + Value : Option;
	FURL& Address = AddressOf(this);
	debugf(NAME_DevRon, TEXT("UpdatePlayerURL  NewValue '%s'  OldValue '%s'"), *NewOption, Address.GetOption(*Option, TEXT("")));
	Address.AddOption(*NewOption);
	unguard;
}

// Without a name all options go.
static void ClearOption(FURL& Address, const FString& Name)
{
	if (!Name.Len())
	{
		Address = FURL(*Address.Map);
		return;
	}
	for (INT Index = Address.Op.Num() - 1; Index >= 0; --Index)
		if (NameOfOption(Address.Op(Index)) == Name)
		{
			debugf(NAME_DevUI, TEXT("Removing commandline option %i '%s'"), Index, *Address.Op(Index));
			Address.Op.Remove(Index);
		}
}

void APlayerController::ClearPlayerURL(const FString& Option)
{
	guard(APlayerController::ClearPlayerURL);
	const FString Name = NameOfOption(Option);
	if (UViewport* const Viewport = GetViewport())
		ClearOption(Viewport->PlayerURL, Name);
	ClearOption(GetLevel()->URL, Name);
	ClearOption(((UGameEngine*)UEngine::GEngine)->LastURL, Name);
	unguard;
}

void APlayerController::UpdateURL(FString Option, FString Value, Script::Optional<UBOOL> bUpdateOnly)
{
	FString Old;
	if (!bUpdateOnly.Or(0) || GetPlayerURLOption(Option, Old))
		UpdatePlayerURL(Option, Value);
}
SCRIPT_BODY(APlayerController, UpdateURL)

void APlayerController::ClearURL(Script::Optional<FString> Option)
{
	ClearPlayerURL(Option.Or(TEXT("")));
}
SCRIPT_BODY(APlayerController, ClearURL)

UBOOL APlayerController::GetURLOption(FString OptionName, FString& OptionValue)
{
	return GetPlayerURLOption(OptionName, OptionValue);
}
SCRIPT_BODY(APlayerController, GetURLOption)

UBOOL APlayerController::ClientTravel(FString URL, BYTE TravelType, UBOOL bItems)
{
	guard(APlayerController::ClientTravel);
	if (!Player || !eventPreClientTravel(URL, TravelType, bItems))
		return 0;
	GetLevel()->Engine->SetClientTravel(Player, *URL, bItems, (ETravelType)TravelType);
	return 1;
	unguard;
}
SCRIPT_BODY(APlayerController, ClientTravel)

// For both ends of a connection.
void APlayerController::SetNetSpeed(INT NewSpeed)
{
	UNetDriver* const Driver = GetLevel()->NetDriver;
	if (!Player || NewSpeed <= 1800 || !Driver)
		return;
	Player->CurrentNetSpeed = Clamp(NewSpeed, 1800, Driver->MaxClientRate);
	if (Driver->ServerConnection)
		Driver->ServerConnection->CurrentNetSpeed = Player->CurrentNetSpeed;
}
SCRIPT_BODY(APlayerController, SetNetSpeed)

/*-----------------------------------------------------------------------------
	Profiles and statistics.
-----------------------------------------------------------------------------*/

UObject* APlayerController::GetProfile()
{
	UViewport* const Viewport = GetViewport();
	return Viewport ? Viewport->Profile : NULL;
}
SCRIPT_BODY(APlayerController, GetProfile)

UBOOL APlayerController::LoadProfile(FString ProfileName, Script::Optional<UBOOL> bRebindProfile)
{
	guard(APlayerController::LoadProfile);
	UPlayerProfile* const Profile = GetViewport() ? GetViewport()->Profile : NULL;
	if (!Profile || !Profile->LoadProfile(ProfileName))
		return 0;
	if (bRebindProfile.Or(0))
	{
		Profile->eventSetProfileName(ProfileName);
		if (!Profile->eventSetPlayerOwner(this))
			Profile->eventInitialize();
	}
	return 1;
	unguard;
}
SCRIPT_BODY(APlayerController, LoadProfile)

// Only a won match of the tournament counts for the ladder.
void APlayerController::EndGame(FName, INT, INT, UBOOL bWonRung)
{
	guard(APlayerController::EndGame);
	UViewport* const Viewport = GetViewport();
	if (bWonRung && Level->NetMode == NM_Standalone && Viewport && Viewport->Profile && Stats && IsInMatch())
		Viewport->Profile->MergeStats(Stats, 1);
	unguard;
}
SCRIPT_BODY(APlayerController, EndGame)

void APlayerController::UpdateLocalStatsCache()
{
	if (Stats && PlayerReplicationInfo && PlayerReplicationInfo->StatCache)
		PlayerReplicationInfo->StatCache->Merge(*Stats, 0);
}
SCRIPT_BODY(APlayerController, UpdateLocalStatsCache)

/*-----------------------------------------------------------------------------
	Xbox Live is gone.
-----------------------------------------------------------------------------*/

void APlayerController::RegisterUIX()
{
}
SCRIPT_BODY(APlayerController, RegisterUIX)

void APlayerController::ServerNotifyVoiceSystem(BYTE, FString, FString)
{
}
SCRIPT_BODY(APlayerController, ServerNotifyVoiceSystem)

void APlayerController::ClientNotifyVoiceSystem(BYTE, FString, FString)
{
}
SCRIPT_BODY(APlayerController, ClientNotifyVoiceSystem)

void APlayerController::SetDisconnectFlagValue(UBOOL, UBOOL)
{
}
SCRIPT_BODY(APlayerController, SetDisconnectFlagValue)

UBOOL APlayerController::GetDisconnectFlagValue(BYTE&)
{
	return 0;
}
SCRIPT_BODY(APlayerController, GetDisconnectFlagValue)

/*-----------------------------------------------------------------------------
	Addresses and the clipboard.
-----------------------------------------------------------------------------*/

namespace Natives
{

static FString GetPlayerNetworkAddress(APlayerController* Player)
{
	UNetConnection* const Connection = Cast<UNetConnection>(Player->Player);
	return Connection ? Connection->LowLevelGetRemoteAddress() : FString();
}

static FString GetServerNetworkAddress(APlayerController* Player)
{
	UNetDriver* const Driver = Player->XLevel ? Player->XLevel->NetDriver : NULL;
	return Driver && Driver->ServerConnection ? Driver->ServerConnection->LowLevelGetRemoteAddress() : FString();
}

static void CopyToClipboard(APlayerController* Player, FString Text, FFrame& Stack)
{
	if (!IsScriptOfServer(Stack))
		appClipboardCopy(*Text);
}

static FString PasteFromClipboard(APlayerController* Player, FFrame& Stack)
{
	return IsScriptOfServer(Stack) ? FString(TEXT("")) : appClipboardPaste();
}

static FString GetBuildVersion(APlayerController* Player)
{
	return LocalizeGeneral(TEXT("BuildVersion"), TEXT("Core"));
}

} // namespace Natives

SCRIPT_CODE(APlayerController, GetPlayerNetworkAddress)
SCRIPT_CODE(APlayerController, GetServerNetworkAddress)
SCRIPT_CODE(APlayerController, CopyToClipboard)
SCRIPT_CODE(APlayerController, PasteFromClipboard)
SCRIPT_CODE(APlayerController, GetBuildVersion)
