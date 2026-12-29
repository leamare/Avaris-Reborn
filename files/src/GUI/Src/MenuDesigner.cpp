// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// A tool for those who write menus. With bModAuthor in the configuration, Ctrl+Alt+D switches it on in any menu: it
// shows what is under the pointer and what has the focus, and moves and resizes components. F1 lists its keys.
#include "Menus.h"

void UGUIController::SetMoveControl(UGUIComponent* Control)
{
	MoveControl = Control;
}
SCRIPT_BODY(UGUIController, SetMoveControl)

// There is no window with the properties of a component that would have to be closed.
void UGUIController::ResetDesigner()
{
	Designer = 0;
}
SCRIPT_BODY(UGUIController, ResetDesigner)

/*-----------------------------------------------------------------------------
	Keys.
-----------------------------------------------------------------------------*/

UBOOL UGUIController::DesignKey(BYTE Key, BYTE State, FLOAT Delta)
{
	guard(UGUIController::DesignKey);
	if (Key == IK_D && State == IST_Release && CtrlPressed && AltPressed)
	{
		bDesignMode = !bDesignMode;
		SaveConfig();
		SetMoveControl(bDesignMode ? ActivePage : NULL);
		ResetInput();
		return 1;
	}
	if (!bDesignMode || !ActivePage || !(bInteractiveMode || CtrlPressed))
		return 0;

	if (State == IST_Release && DesignKeyReleased(Key))
		return 1;
	if (State == IST_Press && DesignKeyPressed(Key))
		return 1;
	if (State == IST_Axis && MoveControl && DesignPointer(Key, Delta))
		return 1;

	// The menu itself does not get these meanwhile.
	switch (Key)
	{
	case IK_LeftMouse: case IK_RightMouse: case IK_MouseWheelUp: case IK_MouseWheelDown:
	case IK_Tab: case IK_Left: case IK_Right: case IK_Up: case IK_Down:
		return 1;
	}
	return 0;
	unguard;
}

UBOOL UGUIController::DesignKeyReleased(BYTE Key)
{
	// Selects the next component, or none after the last one.
	auto SelectNext = [this](UGUIComponent* Top, UBOOL bAnywhere)
	{
		const UGUIComponent* Before = MoveControl;
		if (!Top->SpecialHit(bAnywhere) || MoveControl == Before)
			SetMoveControl(NULL);
	};

	switch (Key)
	{
	case IK_H:
		bHighlightCurrent = !bHighlightCurrent;
		SaveConfig();
		return 1;
	case IK_P:
		bDrawFullPaths = !bDrawFullPaths;
		SaveConfig();
		return 1;
	case IK_F:
		bDrawActualValues = !bDrawActualValues;
		SaveConfig();
		return 1;
	case IK_I:
		bInteractiveMode = !bInteractiveMode;
		return 1;
	case IK_T:
		// Tab only goes through the parts of the top control.
		if (!TopControl)
			TopControl = MoveControl;
		else if (TopControl == MoveControl)
			TopControl = NULL;
		else
			SetMoveControl(TopControl);
		return 1;
	case IK_Tab:
		if (!AltPressed)
			SelectNext(TopControl ? TopControl : ActivePage, 1);
		return 1;
	case IK_LeftMouse:
		if (CtrlPressed || !bIgnoreNextRelease)
		{
			if (MoveControl && !MoveControl->WithinBounds(MouseX, MouseY))
				SetMoveControl(ActiveControl);
			else
				SelectNext(ActivePage, 0);
		}
		bIgnoreNextRelease = 0;
		return 1;
	case IK_R:
		ResetInput();
		return 1;
	}
	return 0;
}

UBOOL UGUIController::DesignKeyPressed(BYTE Key)
{
	if (Key == IK_LeftMouse && !IsPointerInside())
	{
		ResetInput();
		return 1;
	}
	UGUIComponent* Control = MoveControl;
	if (!Control)
		return 0;

	static const struct { BYTE Key; INT Left, Top, Width, Height; } Steps[] =
	{
		{ IK_Left, -1, 0, 0, 0 }, { IK_Right, 1, 0, 0, 0 }, { IK_Up, 0, -1, 0, 0 }, { IK_Down, 0, 1, 0, 0 },
		{ IK_GreyPlus, 0, 0, 1, 0 }, { IK_GreyMinus, 0, 0, -1, 0 }, { IK_Equals, 0, 0, 0, 1 }, { IK_Minus, 0, 0, 0, -1 },
	};
	for (const auto& Step : Steps)
	{
		if (Step.Key != Key)
			continue;
		eventMoveFocused(Control, Step.Left, Step.Top, Step.Width, Step.Height, ResX, ResY, AltPressed ? 5.f : 1.f);
		return 1;
	}

	switch (Key)
	{
	case IK_MouseWheelUp:
		SetMoveControl(Control == ActivePage ? ActiveControl : Control->MenuOwner);
		return 1;
	case IK_MouseWheelDown:
	{
		UGUIComponent* Inner = Control->eventGetFocusedControl();
		SetMoveControl(Inner ? Inner : eventGetFocusedControl());
		return 1;
	}
	case IK_L:
		for (const UGUIComponent* Owner = Control; Owner; Owner = Owner->MenuOwner)
		{
			debugf(TEXT("Links of %s"), Owner->GetName());
			for (INT Direction = 0; Direction < 4; ++Direction)
				debugf(TEXT("  %i: %s"), Direction, Owner->Links[Direction] ? Owner->Links[Direction]->GetName() : TEXT("None"));
		}
		return 1;
	case IK_C:
	case IK_X:
		break;
	default:
		return 0;
	}

	// Copies the place or all properties, the way they are written in a script. The numbers become shares first.
	const FArea Place = Control->Area();
	if (AltPressed)
		Control->BoundingType = SCALE_All;
	if (ShiftPressed)
		Control->bConvertBoundX = Control->bConvertBoundY = 0;
	Control->SetDims(Control->RelativeWidth(Place.W), Control->RelativeHeight(Place.H),
		Control->RelativeLeft(Place.X), Control->RelativeTop(Place.Y));
	if (Key == IK_C)
	{
		appClipboardCopy(*FString::Printf(
			TEXT("\t\tWinWidth=%f%s\t\tWinHeight=%f%s\t\tWinLeft=%f%s\t\tWinTop=%f%s"), Control->WinWidth, LINE_TERMINATOR,
			Control->WinHeight, LINE_TERMINATOR, Control->WinLeft, LINE_TERMINATOR, Control->WinTop, LINE_TERMINATOR));
		return 1;
	}

	// The objects with this flag are written as a part of the component.
	for (FObjectIterator It; It; ++It)
		It->ClearFlags(RF_TagImp | RF_TagExp);
	Control->SetFlags(RF_TagImp);
	TArray<UObject*> Parts;
	Control->GetReferencedObjects(Parts);
	for (INT Index = 0; Index < Parts.Num(); ++Index)
		Parts(Index)->SetFlags(RF_TagImp);

	UClass* Class = Control->GetClass();
	FStringOutputDevice Text;
	UObject::ExportProperties(Text, Class, (BYTE*)Control, 4, Class, (BYTE*)Class->GetDefaultObject());
	appClipboardCopy(*Text);
	return 1;
}

// The left button moves the component and the right one resizes it. Without the interactive mode it is Ctrl+Alt.
UBOOL UGUIController::DesignPointer(BYTE Key, FLOAT Delta)
{
	bForceMouseCheck = 0;
	if (Key != IK_MouseX && Key != IK_MouseY)
		return 0;

	UViewport* Viewport = Window();
	const UBOOL bMove = bInteractiveMode ? KeyDown(Viewport, IK_LeftMouse) : (UBOOL)AltPressed;
	if (!bMove && !(bInteractiveMode && KeyDown(Viewport, IK_RightMouse)))
		return 0;

	const FLOAT Way = Delta * (ViewportOwner->bShowWindowsMouse ? 1.f : MenuMouseSens);
	const INT Across = Key == IK_MouseX ? 1 : 0, Down = Key == IK_MouseY ? -1 : 0;
	if (Across)
		MouseX += Delta * MenuMouseSens;
	else
		MouseY -= Delta * MenuMouseSens;
	if (bMove)
	{
		eventMoveFocused(MoveControl, Across, Down, 0, 0, ResX, ResY, Way);
		bIgnoreNextRelease = 1;
	}
	else
		eventMoveFocused(MoveControl, 0, 0, Across, Down, ResX, ResY, Way);
	return 1;
}

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

// Writes white text on black bars.
class FNotes
{
public:
	FNotes(UCanvas* InCanvas, UMaterial* InPen) : Canvas(InCanvas), Pen(InPen), LineHeight(0.f)
	{
		FLOAT Width = 0.f;
		Canvas->ClippedStrLen(Canvas->Font, 1.f, 1.f, Width, LineHeight, TALL_TEXT);
	}

	FLOAT Height() const		{ return LineHeight; }

	void Line(FLOAT Y, BYTE Align, const TCHAR* Text, FLOAT Indent = 0.f)
	{
		Bar(0.f, Y, Canvas->SizeX);
		Canvas->DrawTextJustified(Align, Indent, Y, Canvas->SizeX, Y + LineHeight, 1.f, 1.f, TEXT("%s"), Text);
	}

	// A bar no longer than the text, at the left or right edge.
	void Corner(BYTE Align, const TCHAR* Text)
	{
		FLOAT Width = 0.f, Unused = 0.f;
		Canvas->ClippedStrLen(Canvas->Font, 1.f, 1.f, Width, Unused, Text);
		Bar(Align == TXTA_Left ? 0.f : Canvas->SizeX - Width, 0.f, Width);
		Canvas->DrawTextJustified(Align, 0.f, 0.f, Canvas->SizeX, LineHeight, 1.f, 1.f, TEXT("%s"), Text);
	}

	// As many lines as it takes, the last one above Bottom. Returns where the first one begins.
	FLOAT Paragraph(FLOAT Bottom, BYTE Align, const FString& Text)
	{
		TArray<FString> Lines;
		Canvas->WrapStringToArray(*Text, &Lines, Canvas->SizeX);
		for (INT Index = Lines.Num() - 1; Index >= 0; --Index)
			Line(Bottom -= LineHeight, Align, *Lines(Index));
		return Bottom;
	}

private:
	UCanvas*	Canvas;
	UMaterial*	Pen;
	FLOAT		LineHeight;

	void Bar(FLOAT X, FLOAT Y, FLOAT Width)
	{
		Canvas->DrawTile(Pen, X, Y, Width, LineHeight, 0, 0, 32, 32, 0.f, FColor(0, 0, 0, 255).Plane());
	}
};

void UGUIController::DrawDesigner(UCanvas* Canvas)
{
	guard(UGUIController::DrawDesigner);
	UGUIFont* MenuFont = GetMenuFont(TEXT("Sui12pt"));
	UFont* Font = MenuFont ? MenuFont->GetFont(640) : NULL;
	if (!Font || !ActivePage)
		return;

	FKeepCanvas Keep(ActivePage, Canvas);
	Canvas->CurX = Canvas->CurY = 0.f;
	Canvas->Font = Font;
	FNotes Notes(Canvas, DefaultPens[0]);

	if (KeyDown(Master->Client->Viewports(0), IK_F1))
	{
		for (INT Index = 0; Index < DesignModeHints.Num(); ++Index)
			Notes.Line(Index * Notes.Height(), TXTA_Left, *(DesignModeHints(Index).Key + DesignModeHints(Index).Description));
	}
	else
		Notes.Corner(TXTA_Left, *FString::Printf(TEXT("I:%i  H:%i  P:%i"), (INT)bInteractiveMode, (INT)bHighlightCurrent, (INT)bDrawFullPaths));
	Notes.Corner(TXTA_Right, *FString::Printf(TEXT("X:%.2f Y:%.2f"), MouseX, MouseY));

	auto NameOf = [this](const UGUIComponent* Control)
	{
		return bDrawFullPaths ? Control->GetMenuPath() : FString(Control->GetName());
	};
	auto StateOf = [&](const TCHAR* Title, const UGUIComponent* Control)
	{
		if (!Control)
			return FString(Title) + TEXT(" - None");
		const FArea Place = Control->Area();
		return FString::Printf(TEXT("%s - State:%i Capture:%i TabOrder:%i (%.2f, %.2f, %.2f, %.2f) %s"), Title,
			(INT)Control->MenuState, (INT)Control->bCaptureMouse, Control->bTabStop ? Control->TabOrder : -1,
			Place.X, Place.Y, Place.W, Place.H, *NameOf(Control));
	};

	if (bHighlightCurrent && !ShiftPressed)
	{
		FLOAT Bottom = Canvas->ClipY;
		Bottom = Notes.Paragraph(Bottom, TXTA_Left, StateOf(TEXT("Focused"), eventGetFocusedControl()));
		Bottom = Notes.Paragraph(Bottom, TXTA_Left, StateOf(TEXT("Active"), ActiveControl));
		if (MoveControl)
		{
			const FArea Actual = MoveControl->Area();
			const FArea Set(MoveControl->WinLeft, MoveControl->WinTop, MoveControl->WinWidth, MoveControl->WinHeight);
			const FArea& Place = bDrawActualValues ? Actual : Set;
			Notes.Paragraph(Bottom, TXTA_Right, FString::Printf(TEXT("%s State:%i (%.2f %.2f %.2f %.2f) :Move"),
				*NameOf(MoveControl), (INT)MoveControl->MenuState, Place.X, Place.Y, Place.W, Place.H));
		}
	}
	if (bHighlightCurrent && CtrlPressed && AltPressed)
	{
		// From the page to the control that has the focus.
		INT Depth = 0;
		for (UGUIComponent* Control = ActivePage; Control; Control = Control->eventGetFocusedControl(), ++Depth)
			Notes.Line(Depth * Notes.Height(), TXTA_Left, *FString::Printf(TEXT("%s TabOrder:%i State:%i Visible:%i Style:%s"),
				*NameOf(Control), Control->bTabStop ? Control->TabOrder : -1, (INT)Control->MenuState, (INT)Control->bVisible,
				Control->Style ? Control->Style->GetName() : TEXT("None")), Depth * 5.f);
	}

	auto Outline = [&](const UGUIComponent* Control, FColor Color)
	{
		if (!Control || ShiftPressed)
			return;
		const FArea Place = Control->Frame();
		Canvas->Color = Color;
		Canvas->DrawTileStretched(WhiteBorder, Place.X, Place.Y, Place.W, Place.H);
	};
	Outline(MoveControl, FColor(255, 0, 0, 255));
	Outline(TopControl, FColor(0, 0, 255, 255));
	unguard;
}
