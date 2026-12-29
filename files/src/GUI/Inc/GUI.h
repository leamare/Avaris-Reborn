// Starting point: UScriptGUI.h of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The native part of the menus: pages and their components, input, the pointer.
#pragma once

#ifndef GUI_API
	#define GUI_API DLL_IMPORT
#endif

#include "Engine.h"

// A rectangle on the logical screen of the menus.
struct FArea
{
	FLOAT X, Y, W, H;

	FArea(FLOAT InX, FLOAT InY, FLOAT InW, FLOAT InH) : X(InX), Y(InY), W(InW), H(InH)	{}
	explicit FArea(const FLOAT Edges[4]) : X(Edges[0]), Y(Edges[1]), W(Edges[2] - Edges[0]), H(Edges[3] - Edges[1])	{}

	FLOAT Right() const			{ return X + W; }
	FLOAT Bottom() const		{ return Y + H; }
};

#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

// A row of a list. The names of the members are those of the scripts.
struct FGUIListElem
{
	FString		item;
	UObject*	ExtraData;
	FString		ExtraStrData;
};

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif

#include "GUIClasses.h"
