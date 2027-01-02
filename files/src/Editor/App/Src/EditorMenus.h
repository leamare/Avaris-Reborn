// The menus as tables: a text, the keys for it and the command that it runs. The same commands work in the log.
#pragma once

#include "EditorTools.h"
#include "imgui.h"

struct FMenuEntry
{
	enum EKind { Item, Separator, Submenu, EndSubmenu };

	EKind			Kind;
	const char*		Label;
	const TCHAR*	Command;
	ImGuiKeyChord	Keys;
};

#define MENU_ITEM(Label, Command, Keys)	{ FMenuEntry::Item, Label, TEXT(Command), Keys }
#define MENU_LINE						{ FMenuEntry::Separator, NULL, NULL, 0 }
#define MENU_BEGIN(Label)				{ FMenuEntry::Submenu, Label, NULL, 0 }
#define MENU_END						{ FMenuEntry::EndSubmenu, NULL, NULL, 0 }

struct FMenuTable
{
	const FMenuEntry*	Entries;
	INT					Count;
};

extern const FMenuTable GFileMenu, GEditMenu, GViewMenu, GBrushMenu, GBuildMenu, GToolsMenu, GActorMenu, GSurfaceMenu, GBackdropMenu, GWayMenu;

// Shows the entries in an open menu and returns the command of the one that was chosen, or NULL.
const TCHAR* ShowMenu(const FMenuTable& Menu);

// Returns the command whose keys went down, or NULL.
const TCHAR* FindShortcut(ImGuiKeyChord Keys);
ImGuiKeyChord FindKeys(const TCHAR* Command);		// 0 if it has none.
