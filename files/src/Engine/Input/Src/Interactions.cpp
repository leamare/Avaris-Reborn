// Menu, console and others that get the keys before the game does and draw on top of it.
#include "Engine.h"
#include "ScriptTrust.h"

IMPLEMENT_CLASS(UInteractions)
IMPLEMENT_CLASS(UInteraction)
IMPLEMENT_CLASS(UInteractionMaster)
IMPLEMENT_CLASS(UConsole)
IMPLEMENT_CLASS(UBaseGUIController)
IMPLEMENT_CLASS(UAbstractUIXInteraction)

/*-----------------------------------------------------------------------------
	One interaction.
-----------------------------------------------------------------------------*/

void UInteraction::Initialize()
{
	guard(UInteraction::Initialize);
	InitExecution();
	eventInitialized();
	unguard;
}

void UInteraction::execInitialize(FFrame& Stack, RESULT_DECL)
{
	guard(UInteraction::execInitialize);
	P_FINISH;
	Initialize();
	unguardexec;
}

void UInteraction::execConsoleCommand(FFrame& Stack, RESULT_DECL)
{
	guardSlow(UInteraction::execConsoleCommand);
	P_GET_STR(Command);
	P_FINISH;
	const FCommandsOfScript Limits(Stack);
	*(DWORD*)Result = 0;
	UPlayer* Output = ViewportOwner;
	if (!Output && Master && Master->Client && Master->Client->Viewports.Num())
		Output = Master->Client->Viewports(0);
	if (Master && Output)
		*(DWORD*)Result = Master->Exec(*Command, *Output);
	else
		warnf(TEXT("%s cannot run the command '%s' yet"), GetName(), *Command);
	unguardexecSlow;
}

/*-----------------------------------------------------------------------------
	All of them. Keys go from the first one to the last, pictures the other way round, so that the first one is on top.
-----------------------------------------------------------------------------*/

UBOOL UInteractionMaster::Exec(const TCHAR* Command, FOutputDevice& Ar)
{
	guardSlow(UInteractionMaster::Exec);
	return Client && Client->Viewports.Num() && Client->Viewports(0)->Exec(Command, Ar);
	unguardSlow;
}

void UInteractionMaster::execTravel(FFrame& Stack, RESULT_DECL)
{
	guardSlow(UInteractionMaster::execTravel);
	P_GET_STR(URL);
	P_FINISH;
	if (Client && Client->Viewports.Num())
	{
		UViewport* const Viewport = Client->Viewports(0);
		Viewport->TravelURL = URL;
		Viewport->TravelType = TRAVEL_Absolute;
		Viewport->bTravelItems = 0;
	}
	unguardexecSlow;
}

UBaseGUIController* UInteractionMaster::GetGUIController(UViewport*)
{
	guard(UInteractionMaster::GetGUIController);
	for (INT i = 0; i < GlobalInteractions.Num(); ++i)
		if (UBaseGUIController* const Controller = Cast<UBaseGUIController>(GlobalInteractions(i)))
			return Controller;
	return NULL;
	unguard;
}

INT UInteractionMaster::MasterProcessKeyType(EInputKey InKey, TCHAR Character)
{
	guard(UInteractionMaster::MasterProcessKeyType);
	BYTE Key = InKey;
	const FString Text = FString::Printf(TEXT("%c"), Character);
	if (eventProcess_KeyType(GlobalInteractions, Key, Text))
		return 1;
	for (INT i = 0; i < GlobalInteractions.Num(); ++i)
	{
		UInteraction* const One = GlobalInteractions(i);
		if (One->bNativeEvents && One->bActive && One->NativeKeyType(Key, Character))
			return 1;
	}
	for (INT i = 0; i < Client->Viewports.Num(); ++i)
		if (eventProcess_KeyType(Client->Viewports(i)->LocalInteractions, Key, Text))
			return 1;
	return 0;
	unguard;
}

// Only the chat takes them. Names of players are also names of files, and there is nothing of the game to call that way.
UBOOL UInteractionMaster::TypeForeignLetter(const FString& Letter)
{
	guard(UInteractionMaster::TypeForeignLetter);
	const auto IsTakenBy = [&Letter](const TArray<UInteraction*>& Interactions)
	{
		for (INT i = 0; i < Interactions.Num(); ++i)
		{
			UInteraction* const One = Interactions(i);
			UFunction* const Function = One ? One->FindFunction(FName(TEXT("TypeForeignLetter"))) : NULL;
			if (!Function)
				continue;
			struct { FString Letter; BITFIELD bTaken; } Parms = { Letter, 0 };
			One->ProcessEvent(Function, &Parms);
			if (Parms.bTaken)
				return true;
		}
		return false;
	};
	if (IsTakenBy(GlobalInteractions))
		return 1;
	for (INT i = 0; i < Client->Viewports.Num(); ++i)
		if (IsTakenBy(Client->Viewports(i)->LocalInteractions))
			return 1;
	return 0;
	unguard;
}

INT UInteractionMaster::MasterProcessKeyEvent(EInputKey InKey, EInputAction InState, FLOAT Delta)
{
	guard(UInteractionMaster::MasterProcessKeyEvent);
	BYTE Key = InKey, State = InState;
	if (eventProcess_KeyEvent(GlobalInteractions, Key, State, Delta))
		return 1;
	for (INT i = 0; i < GlobalInteractions.Num(); ++i)
	{
		UInteraction* const One = GlobalInteractions(i);
		if (One->bNativeEvents && One->bActive && One->NativeKeyEvent(Key, State, Delta))
			return 1;
	}
	INT Used = 0;		// Each viewport gets it.
	for (INT i = 0; i < Client->Viewports.Num(); ++i)
		if (eventProcess_KeyEvent(Client->Viewports(i)->LocalInteractions, Key, State, Delta))
			Used = 1;
	return Used;
	unguard;
}

void UInteractionMaster::MasterProcessTick(FLOAT DeltaSeconds)
{
	guard(UInteractionMaster::MasterProcessTick);
	eventProcess_Tick(GlobalInteractions, DeltaSeconds);
	for (INT i = 0; i < GlobalInteractions.Num(); ++i)
	{
		UInteraction* const One = GlobalInteractions(i);
		if (One->bNativeEvents && One->bRequiresTick)
			One->NativeTick(DeltaSeconds);
	}
	for (INT i = 0; i < Client->Viewports.Num(); ++i)
		eventProcess_Tick(Client->Viewports(i)->LocalInteractions, DeltaSeconds);
	unguard;
}

void UInteractionMaster::MasterProcessMessage(const FString& Text, FLOAT Seconds)
{
	guard(UInteractionMaster::MasterProcessMessage);
	eventProcess_Message(Text, Seconds, GlobalInteractions);
	for (INT i = 0; i < Client->Viewports.Num(); ++i)
		eventProcess_Message(Text, Seconds, Client->Viewports(i)->LocalInteractions);
	for (INT i = 0; i < GlobalInteractions.Num(); ++i)
		if (GlobalInteractions(i)->bNativeEvents)
			GlobalInteractions(i)->NativeMessage(Text, Seconds);
	unguard;
}

static void DrawNatives(const TArray<UInteraction*>& Interactions, UCanvas* Canvas, void (UInteraction::*Draw)(UCanvas*))
{
	for (INT i = Interactions.Num() - 1; i >= 0; --i)
		if (Interactions.IsValidIndex(i) && Interactions(i)->bNativeEvents && Interactions(i)->bVisible)
			(Interactions(i)->*Draw)(Canvas);
}

// Menus are made for 640 x 480. What is drawn between these two is the HUD. On a split screen that of each player has
// its part of these.
void UInteractionMaster::MasterProcessPreRender(UViewport* Viewport)
{
	guard(UInteractionMaster::MasterProcessPreRender);
	UCanvas* const Canvas = Viewport->Canvas;
	FCanvasUtil* const Util = Canvas->GetCanvasUtil();
	if (!Viewport->bShowMenu)
	{
		if (Util)
		{
			if (Viewport->IsSmallScreen())
				Util->BeginScaledCanvas(Canvas, 640, 480);
			else
				Util->BeginScaledCanvas(Canvas, appRound(640.f * Viewport->ScaleX), appRound(480.f * Viewport->ScaleY));
			Util->bHudCanvas = 1;
		}
		return;
	}
	if (Util)
		Util->BeginScaledCanvas(Canvas, 640, 480);
	eventProcess_PreRender(Viewport->LocalInteractions, Canvas);
	DrawNatives(GlobalInteractions, Canvas, &UInteraction::NativePreRender);
	eventProcess_PreRender(GlobalInteractions, Canvas);
	if (Util)
		Util->bHudCanvas = 1;
	unguard;
}

void UInteractionMaster::MasterProcessPostRender(UViewport* Viewport)
{
	guard(UInteractionMaster::MasterProcessPostRender);
	UCanvas* const Canvas = Viewport->Canvas;
	FCanvasUtil* const Util = Canvas->GetCanvasUtil();
	if (!Viewport->bShowMenu)
	{
		if (Util)
		{
			Util->Flush();
			Util->EndScaledCanvas(Canvas);
		}
		return;
	}
	if (Util)
	{
		Util->BeginScaledCanvas(Canvas, 640, 480);
		Util->bHudCanvas = 0;
	}
	DrawNatives(GlobalInteractions, Canvas, &UInteraction::NativePostRender);
	eventProcess_PostRender(GlobalInteractions, Canvas);
	eventProcess_PostRender(Viewport->LocalInteractions, Canvas);
	if (Util)
	{
		Util->Flush();
		Util->EndScaledCanvas(Canvas);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Menu.
-----------------------------------------------------------------------------*/

void UBaseGUIController::InitializeController()
{
	guard(UBaseGUIController::InitializeController);
	bIsConsole = 0;
	eventInitializeController();
	unguard;
}

// Does the player have this map, mutator or skin? The online service of the console had more of them.
UBOOL UBaseGUIController::HasContent(INT Type, const FString& Id)
{
	guard(UBaseGUIController::HasContent);
	if (!Id.Len())
		return 0;
	enum { ContentSkin = 0 };	// CONTENT_Skin of the scripts.
	if (Type == ContentSkin)
		return 1;				// All of them are on the disc.
	if (Type == UCONST_CONTENT_Mutator)
	{
		const INT Dot = Id.InStr(TEXT("."));
		const FString Package = Dot == INDEX_NONE ? FString(TEXT("Engine")) : Id.Left(Dot);
		if (Package == TEXT("Engine") || Package == TEXT("UCMutators"))
			return 1;
	}
	else if (Type == UCONST_CONTENT_Map)
	{
		TCHAR Filename[512];
		if (appFindPackageFile(*Id, NULL, Filename))
			return 1;
	}
	return 0;
	unguard;
}

void UBaseGUIController::execHasContent(FFrame& Stack, RESULT_DECL)
{
	guard(UBaseGUIController::execHasContent);
	P_GET_INT(Type);
	P_GET_STR(Id);
	P_FINISH;
	*(UBOOL*)Result = HasContent(Type, Id);
	unguardexec;
}

/*-----------------------------------------------------------------------------
	Friends and sessions of an online service. The class below this one in GUI does the work.
-----------------------------------------------------------------------------*/

UAbstractUIXInteraction* UAbstractUIXInteraction::UIXInteractionSingleton = NULL;

#define UIX_FUNCTION(Name, Parameters, Work) \
	void UAbstractUIXInteraction::exec##Name(FFrame& Stack, RESULT_DECL) \
	{ \
		guard(UAbstractUIXInteraction::exec##Name); \
		Parameters \
		P_FINISH; \
		Work; \
		unguardexec; \
	}

UIX_FUNCTION(GetUIXInteraction, , *(UAbstractUIXInteraction**)Result = UIXInteractionSingleton)
UIX_FUNCTION(Destroyed, , DestroyUIX())
UIX_FUNCTION(StartSignIn, P_GET_UBOOL_OPTX(Silent, 0);, StartSignIn(Silent))
UIX_FUNCTION(StartSignOut, , StartSignOut())
UIX_FUNCTION(SignedIn, , *(UBOOL*)Result = SignedIn())
UIX_FUNCTION(GetGamerTag, P_GET_INT(Controller);, GetGamerTag(Controller, *(FString*)Result))
UIX_FUNCTION(UpdateOnlineState, , UpdateOnlineState())
UIX_FUNCTION(RegisterSession, , RegisterSession())
UIX_FUNCTION(UpdateSession, , UpdateSession())
UIX_FUNCTION(EndSession, P_GET_UBOOL(Wait);, EndSession(Wait))
UIX_FUNCTION(ShowFriends, P_GET_INT(Controller);, ShowFriends(Controller))
UIX_FUNCTION(ShowPlayers, P_GET_INT(Controller);, ShowPlayers(Controller))
UIX_FUNCTION(IsPlayerTalking, P_GET_OBJECT(APlayerReplicationInfo, Player);, *(UBOOL*)Result = IsPlayerTalking(Player))
