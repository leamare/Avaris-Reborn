// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The controller of the menus: keeps the stack of pages, lets them run and draws them, and answers to the scripts.
#include "Menus.h"
#include "FContentManager.h"

IMPLEMENT_CLASS(UGUIController);

/*-----------------------------------------------------------------------------
	Pages.
-----------------------------------------------------------------------------*/

// Closed pages live on until nothing of them is running any more.
void UGUIController::DeleteClosedMenus()
{
	if (DeleteStack.Num() > 0)
		eventClearDeleteStack();
}

void UGUIController::ClearCloseQueue(UBOOL bForce)
{
	guard(UGUIController::ClearCloseQueue);
	while (CloseQueue.Num() > 0)
	{
		const FCloseMenuItem Item = CloseQueue(0);
		const FOpenMenuParameters& Next = Item.ReplaceParams;
		if (Next.MenuClassName.Len() > 0)
			eventReplaceSpecificMenu(Item.Menu, Next.MenuClassName, Item.bCancelled, Next.Param1, Next.Param2);
		else
			eventRemoveMenu(Item.Menu, Item.bCancelled, bForce);
		// The scripts still find it in the queue until here.
		if (CloseQueue.Num() > 0)
			CloseQueue.Remove(0);
	}
	unguard;
}

void UGUIController::execClearCloseQueue(FFrame& Stack, RESULT_DECL)
{
	guard(UGUIController::execClearCloseQueue);
	P_GET_UBOOL_OPTX(bForce, 0);
	P_FINISH;
	ClearCloseQueue(bForce);
	unguardexec;
}

// Lets a value go back and forth between 0 and 255.
static void Swing(FLOAT& Value, INT& Direction, FLOAT Way)
{
	Value += Way * Direction;
	if (Value <= 0.f)
	{
		Value = 0.f;
		Direction = 1;
	}
	else if (Value >= 255.f)
	{
		Value = 255.f;
		Direction = -1;
	}
}

void UGUIController::NativeTick(FLOAT DeltaSeconds)
{
	guard(UGUIController::NativeTick);
	ClearCloseQueue();
	DeleteClosedMenus();
	if (!ViewportOwner || !ViewportOwner->Actor || !ViewportOwner->Actor->Level)
		return;

	// The menus do not slow down with the game.
	DeltaSeconds /= ViewportOwner->Actor->Level->TimeDilation;
	RenderDelta = Min(DeltaSeconds, 0.1f);
	if (TravelMenus.Num() > 0)
		eventRestoreTravelMenus();
	if (!bActive)
		return;

	if (bAttractEnabled)
		IdleSeconds += RenderDelta;
	Swing(CursorFade, CursorStep, 255.f * DeltaSeconds);
	Swing(FastCursorFade, FastCursorStep, 8192.f * DeltaSeconds);
	if (UViewport* Viewport = Window())
		Viewport->TypingInMenu = IsTextPage(ActivePage);

	for (INT Index = MenuStack.Num() - 1; Index >= 0; --Index)
	{
		UGUIPage* Page = MenuStack.IsValidIndex(Index) ? MenuStack(Index) : NULL;
		if (!Page)
			continue;
		Page->UpdateTimers(DeltaSeconds);
		if (Page->ControllerMask != 0)
			continue;
		const UViewport* Viewport = Cast<UViewport>(eventGetViewport(Page->ActiveViewportIndex));
		if (Viewport && Viewport->GamepadID != UViewport::INVALID_GAMEPAD_ID)
			Page->eventAssignControllerMask();
	}
	unguard;
}

void UGUIController::NativePreRender(UCanvas* Canvas)
{
	guard(UGUIController::NativePreRender);
	UViewport* Viewport = Window();
	if (!Viewport || !Canvas)
		return;

	FMenuPrompts Prompts;
	ResX = Canvas->SizeX;
	ResY = Canvas->SizeY;

	FCanvasUtil* Util = Canvas->GetCanvasUtil();
	if (Util && !Util->bMouseInitialized && Viewport->IsMouseRelative())
	{
		MouseX = LastMouseX = ResX * 0.5f;
		MouseY = LastMouseY = ResY * 0.5f;
		Util->bMouseInitialized = 1;
	}
	Viewport->bShowWindowsMouse = Viewport->bWindowsMouseAvailable;

	if (bCurMenuInitialized && ActivePage)
		ActivePage->MenuState = MSAT_Focused;
	for (INT Index = 0; Index < MenuStack.Num(); ++Index)
	{
		if (UGUIPage* Page = MenuStack(Index))
		{
			FitPrompts(Page);
			Page->Prepare(Canvas, 1);
		}
	}
	DeleteClosedMenus();
	unguard;
}

void UGUIController::NativePostRender(UCanvas* Canvas)
{
	guard(UGUIController::NativePostRender);
	if (!Canvas || !Window())
		return;

	FMenuPrompts Prompts;
	Canvas->CurX = 0;
	Canvas->Style = STY_Normal;

	// From the top down to the first page that hides what is below it. Pages can make those below them darker.
	TArray<UGUIPage*> Visible;
	TArray<FLOAT> Shares;
	FLOAT Share = 1.f;
	UBOOL bHidden = 0;
	for (INT Index = MenuStack.Num() - 1; Index >= 0; --Index)
	{
		UGUIPage* Page = MenuStack(Index);
		if (!Page)
			continue;
		if (!bHidden || Page->bAlwaysRender)
		{
			Visible.AddItem(Page);
			Shares.AddItem(Page->bAlwaysRender ? 1.f : Share);
			FLOAT ShareBelow = OverlayFadePercent;
			if (Page->eventShouldFadeParent(ShareBelow))
				Share *= ShareBelow;
		}
		bHidden = bHidden || !Page->bRenderWorld;
	}
	for (INT Index = Visible.Num() - 1; Index >= 0; --Index)
	{
		FFade Fade(Canvas, Shares(Index));
		Visible(Index)->Render(Canvas);
	}

	DrawPromptUnderPointer(Canvas);
	if (bDesignMode)
		DrawDesigner(Canvas);
	FollowPointer(Canvas);
	DeleteClosedMenus();
	unguard;
}

/*-----------------------------------------------------------------------------
	Functions of the scripts: windows and players.
-----------------------------------------------------------------------------*/

INT UGUIController::FindViewportIndex(UPlayer* Viewport, UBOOL bRequireValid)
{
	for (INT Index = 0; Index < ChildViewports.Num(); ++Index)
		if (ChildViewports(Index) == Viewport)
			return Index;
	return bRequireValid ? INDEX_NONE : 0;
}

void UGUIController::execFindViewportIndex(FFrame& Stack, RESULT_DECL)
{
	guard(UGUIController::execFindViewportIndex);
	P_GET_OBJECT(UPlayer, Viewport);
	P_GET_UBOOL_OPTX(bRequireValid, 0);
	P_FINISH;
	*(INT*)Result = FindViewportIndex(Viewport, bRequireValid);
	unguardexec;
}

// The window of the player with this controller, by default the one who has pressed something last.
INT UGUIController::FindControllerPortIndex(BYTE ControllerPortId)
{
	if (ControllerPortId == UViewport::INVALID_GAMEPAD_ID)
	{
		const UBOOL bForAll = ActivePage && ActivePage->delegateGetMenuInputMode() == MIM_Cooperative;
		ControllerPortId = bForAll ? 0 : ControllerId;
	}
	if (ControllerMask == 255 && ActiveChildViewport)
		ControllerPortId = ActiveChildViewport->GamepadID;

	for (INT Index = 0; Index < ChildViewports.Num(); ++Index)
		if (ChildViewports(Index) && ChildViewports(Index)->GamepadID == ControllerPortId)
			return Index;
	return ChildViewports.Num() > 0 ? INDEX_NONE : 0;
}
SCRIPT_BODY(UGUIController, FindControllerPortIndex)

// Not possible as long as a menu belongs to another player than the first one.
UBOOL UGUIController::ResetSplitScreen()
{
	UClient* Client = Master ? Master->Client : NULL;
	if (!Client || Client->Viewports.Num() == 0)
		return 0;

	for (INT Index = 0; Index < MenuStack.Num(); ++Index)
	{
		const UGUIPage* Page = MenuStack(Index);
		if (Page && ChildViewports.IsValidIndex(Page->ActiveViewportIndex)
			&& ChildViewports(Page->ActiveViewportIndex) != Client->Viewports(0))
		{
			debugf(NAME_DevUI, TEXT("The menu %s still belongs to another part of the split screen"), Page->GetName());
			return 0;
		}
	}
	USplitScreenMgr* Manager = Client->GetSplitScreenMgr();
	if (Manager)
		Manager->ResetState();
	return Manager != NULL;
}
SCRIPT_BODY(UGUIController, ResetSplitScreen)

FString UGUIController::GetCurrentRes()
{
	const UClient* Client = Master ? Master->Client : NULL;
	const UViewport* Viewport = Client && Client->Viewports.Num() > 0 ? Client->Viewports(0) : NULL;
	return Viewport ? FString::Printf(TEXT("%ix%i"), Viewport->SizeX, Viewport->SizeY) : FString();
}
SCRIPT_BODY(UGUIController, GetCurrentRes)

FString UGUIController::GetMainMenuClass()
{
	return CastChecked<UGameEngine>(Master->Client->Engine)->MainMenuClass;
}
SCRIPT_BODY(UGUIController, GetMainMenuClass)

/*-----------------------------------------------------------------------------
	Functions of the scripts: things with names.
-----------------------------------------------------------------------------*/

template<class T> static T* FindByKey(const TArray<T*>& Things, const FString& Name)
{
	for (INT Index = 0; Index < Things.Num(); ++Index)
		if (Things(Index) && Name == Things(Index)->KeyName)
			return Things(Index);
	return NULL;
}

UGUIFont* UGUIController::GetMenuFont(FString FontName)		{ return FindByKey(FontStack, FontName); }
UGUIStyles* UGUIController::GetStyle(FString StyleName)		{ return FindByKey(StyleStack, StyleName); }
SCRIPT_BODY(UGUIController, GetMenuFont)
SCRIPT_BODY(UGUIController, GetStyle)

static INT Compare(FString& A, FString& B)
{
	return appStricmp(*A, *B);
}
static INT Compare(FMutatorRecord& A, FMutatorRecord& B)
{
	return appStrcmp(*A.FriendlyName, *B.FriendlyName);
}

void UGUIController::SortMutatorList()
{
	if (Mutators.Num() > 0)
		Sort(&Mutators(0), Mutators.Num());
}
SCRIPT_BODY(UGUIController, SortMutatorList)

// Fills a list with the maps whose names start with a prefix. The names are shown without it.
void UGUIController::GetMapList(FString Prefix, UGUIListBase* List)
{
	if (!List)
		return;
	const FString Extension = FString(TEXT(".")) + *FURL::DefaultMapExt;
	const FString AnyMap = FString(TEXT("*")) + Extension;

	TArray<FString> Files;
	for (INT Disc = 0; Disc < (GCdPath[0] ? 2 : 1); ++Disc)
	{
		const FString Root = Disc ? FString(GCdPath) + TEXT("System") PATH_SEPARATOR : FString();
		for (INT Index = 0; Index < GSys->Paths.Num(); ++Index)
		{
			const INT Folder = GSys->Paths(Index).InStr(*AnyMap);
			if (Folder != INDEX_NONE)
				Files += GFileManager->FindFiles(*(Root + GSys->Paths(Index).Left(Folder) + Prefix + AnyMap), 1, 0);
		}
	}
	if (Files.Num() > 0)
		Sort(&Files(0), Files.Num());

	List->Elements.Empty();
	for (INT Index = 0; Index < Files.Num(); ++Index)
	{
		FGUIListElem& Row = List->Elements(List->Elements.AddZeroed());
		Row.ExtraStrData = Files(Index).LeftChop(Extension.Len());
		Row.item = Row.ExtraStrData.Mid(Row.ExtraStrData.InStr(TEXT("-")) + 1);
	}
}
SCRIPT_BODY(UGUIController, GetMapList)

UBOOL UGUIController::HasCorruptedContent()
{
	FContentManager* Content = FContentManager::GetInstance();
	return Content && Content->HasCorruptedContent();
}
SCRIPT_BODY(UGUIController, HasCorruptedContent)

void UGUIController::DeleteCorruptedContent()
{
	if (FContentManager* Content = FContentManager::GetInstance())
		Content->DeleteCorruptedContent();
}
SCRIPT_BODY(UGUIController, DeleteCorruptedContent)
