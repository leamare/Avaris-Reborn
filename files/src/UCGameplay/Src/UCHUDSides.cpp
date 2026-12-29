// Starting point: ArenaHUDWidgets.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// Where the parts of the head-up display go in a window that is wider than a television. The scripts of the game place
// everything on a picture of 640x480; here each of their drawing functions gets the side of the window it belongs to.
// The scripts stay as they are: a native function is put around the ones that draw.
#include "UCGameplay.h"

namespace
{
	// What is at the left of this in the original picture was not made for its right side.
	const FLOAT RIGHT_PART = 400.f;

	enum EPlace
	{
		PLACE_Left,
		PLACE_Middle,
		PLACE_Right,
		PLACE_Leaderboard,	// Stands at the right, or in the middle on a split screen.
		PLACE_Announcement,	// Ends at the right, or stands in the middle on a split screen.
		PLACE_Compass,		// Stands in the middle, or at the right if a game type needs the middle.
		PLACE_Training,		// All in the middle but the task, which stands at the right.
	};

	struct FDrawFunction
	{
		const TCHAR*	Owner;		// Only the function of this class, or that of any class if NULL.
		const TCHAR*	Name;
		EPlace			Place;
	};

	// The first line that fits counts.
	const FDrawFunction DrawFunctions[] =
	{
		{ TEXT("UCHUD_Overflow"),	TEXT("DrawHUD"),				PLACE_Right },	// The radiation bar.
		{ TEXT("UCHUD_Survival"),	TEXT("DrawSpectatingHUD"),		PLACE_Right },	// The call to get ready.
		{ NULL,						TEXT("DrawHUD"),				PLACE_Middle },
		{ NULL,						TEXT("DrawSpectatingHUD"),		PLACE_Middle },
		{ NULL,						TEXT("DrawSpread"),				PLACE_Middle },
		{ NULL,						TEXT("DrawBasicLeaderBoard"),	PLACE_Middle },
		{ NULL,						TEXT("DrawLeaderboard"),		PLACE_Leaderboard },
		{ NULL,						TEXT("DrawCompass"),			PLACE_Compass },
		{ NULL,						TEXT("DrawLockonInfo"),			PLACE_Right },
		{ NULL,						TEXT("DrawAnnouncement"),		PLACE_Announcement },
		{ TEXT("UCHUD"),			TEXT("DrawMessage"),			PLACE_Left },	// The name of a weapon or pickup.
		{ TEXT("UCHUD_Training"),	TEXT("PostRender"),				PLACE_Training },
		{ TEXT("RevivedConsole"),	TEXT("DrawMessages"),			PLACE_Right },	// Chat.
	};

	const FDrawFunction* FindDrawFunction(const UObject* Function)
	{
		for (const FDrawFunction& Entry : DrawFunctions)
			if (!appStricmp(Function->GetName(), Entry.Name) && (!Entry.Owner || !appStricmp(Function->GetOuter()->GetName(), Entry.Owner)))
				return &Entry;
		return NULL;
	}

	void Watch(UClass* Class)
	{
		for (TFieldIterator<UFunction> It(Class); It; ++It)
			if (!(It->FunctionFlags & FUNC_Native) && FindDrawFunction(*It))
				It->Func = (Native)&AUCHUD::execDrawAtSide;
	}

	// The scripts of this project draw some things in their own way. Without them the original way stays.
	UFunction* FindOwnDrawing(const TCHAR* Name)
	{
		UClass* const Class = FindObject<UClass>(ANY_PACKAGE, TEXT("RevivedAnnouncement"));
		return Class ? Class->GetDefaultObject()->FindFunction(FName(Name)) : NULL;
	}

	UBOOL DrawOwn(const TCHAR* Name, UCanvas* Canvas, AUCHUD* Display)
	{
		UFunction* const Function = FindOwnDrawing(Name);
		if (!Function)
			return 0;
		struct { UCanvas* Canvas; AUCHUD* Display; } Parameters = { Canvas, Display };
		CastChecked<UClass>(Function->GetOuter())->GetDefaultObject()->ProcessEvent(Function, &Parameters);
		return 1;
	}
}

INT AUCHUD::GetCompassSide() const
{
	return pos_CompassBorder.X >= RIGHT_PART ? HUD_Right : HUD_Middle;
}

INT AUCHUD::GetLeaderboardSide() const
{
	return pos_LeaderBoard.Num() && pos_LeaderBoard(0).X >= RIGHT_PART ? HUD_Right : HUD_Middle;
}

UBOOL AUCHUD::IsSplit() const
{
	return SplitScaleY != ((AUCHUD*)GetClass()->GetDefaultActor())->SplitScaleY;
}

// Runs instead of the script functions of the list, with their object and parameters. The canvas is always the first.
void AUCHUD::execDrawAtSide(FFrame& Stack, RESULT_DECL)
{
	const FDrawFunction* const Entry = FindDrawFunction(Stack.Node);
	AUCHUD* const Display = Cast<AUCHUD>((UObject*)this);
	INT Side = HUD_Middle;
	switch (Entry ? Entry->Place : PLACE_Middle)
	{
		case PLACE_Left:		Side = HUD_Left; break;
		case PLACE_Right:		Side = HUD_Right; break;
		case PLACE_Leaderboard:	Side = Display ? Display->GetLeaderboardSide() : HUD_Middle; break;
		case PLACE_Announcement:Side = Display && !Display->IsSplit() ? HUD_Right : HUD_Middle; break;
		case PLACE_Compass:		Side = Display ? Display->GetCompassSide() : HUD_Middle; break;
		default:				break;
	}
	UCanvas* const Canvas = *(UCanvas**)Stack.Locals;
	UStrProperty* const Task = Entry && Entry->Place == PLACE_Training && Display && FindOwnDrawing(TEXT("DrawGoal"))
		? FindField<UStrProperty>(Display->GetClass(), TEXT("GoalText")) : NULL;
	if (Task)
	{
		// The original draws all but the task.
		FString& Text = *(FString*)((BYTE*)Display + Task->Offset);
		const FString Goal = Text;
		Text = TEXT("");
		ProcessInternal(Stack, Result);
		Text = Goal;
		const FHudSide Move(Canvas, HUD_Right);
		DrawOwn(TEXT("DrawGoal"), Canvas, Display);
		return;
	}
	const FHudSide Move(Canvas, Side);
	if (!(Entry && Entry->Place == PLACE_Announcement && Display && !Display->IsSplit() && DrawOwn(TEXT("Draw"), Canvas, Display)))
		ProcessInternal(Stack, Result);
}

void AUCHUD::Spawned()
{
	Super::Spawned();
	Watch(GetClass());

	const APlayerController* const Viewer = Cast<APlayerController>(Owner);
	if (Viewer && Viewer->Player && Viewer->Player->Console)
		Watch(Viewer->Player->Console->GetClass());
}
