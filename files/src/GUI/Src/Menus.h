// Starting point: UScriptGUI.h of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// What the parts of the controller of the menus share: MenuController, MenuInput, MenuPointer and MenuDesigner.
#pragma once

#include "Drawing.h"

// The buttons of the controller among the keys. PAD_A to PAD_RightThumb are in the order of XC_A to XC_RightThumb.
enum EPadKey
{
	PAD_A = IK_Joy1, PAD_B, PAD_X, PAD_Y, PAD_Black, PAD_White, PAD_LeftTrigger, PAD_RightTrigger,
	PAD_Up, PAD_Down, PAD_Left, PAD_Right, PAD_Start, PAD_Back, PAD_LeftThumb, PAD_RightThumb,
	PAD_RightStickX = IK_JoyU, PAD_RightStickY,
	PAD_Inserted, PAD_Removed,
	PAD_LeftStickX = IK_JoyX, PAD_LeftStickY,
};

// What the player has used last.
struct FMenuDevice
{
	static UBOOL bMouseOrKeyboard;	// Not a gamepad.
	static UBOOL bPointing;			// The mouse, and no key since.
};

// Asks the active page first, then the others from the last one, which lies on top, to the first. Returns whether one
// has answered. The scripts may close pages meanwhile.
template<class F> UBOOL UGUIController::AskPages(F Question)
{
	if (ActivePage && Question(ActivePage))
		return 1;
	for (INT Index = MenuStack.Num() - 1; Index >= 0; --Index)
	{
		UGUIPage* Page = MenuStack.IsValidIndex(Index) ? MenuStack(Index) : NULL;
		if (Page && Page != ActivePage && Question(Page))
			return 1;
	}
	return 0;
}

// The page with the keyboard of the console, on which one can type as well.
inline UBOOL IsTextPage(const UGUIPage* Page)
{
	return Page && Page->IsKindOf(TEXT("UC2Keyboard"));
}

inline FCanvasUtil* CanvasUtilOf(const UViewport* Viewport)
{
	return Viewport && Viewport->Canvas ? Viewport->Canvas->GetCanvasUtil() : NULL;
}

// The list under a point that has more items than it can show.
UGUIVertList* FindScrollableList(UGUIComponent* Root, FLOAT X, FLOAT Y);

// Makes room for what is drawn instead of the buttons of the original controller.
void FitPrompts(UGUIComponent* Root);
