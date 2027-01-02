// The help about the editor and about making mods.
#include "EditorWindow.h"

static const char* const GHelpText = R"HELP(# Editor

## Windows
Four views (Top, Front, Side, Perspective), the log with a command line, and the Assets window with the pages Textures, Static Meshes, Animations, Prefabs, Classes, Groups, Sounds and Music. Characters of the game, put together from body and head, are the source "Characters" on the page Animations.

## Keys
- Ctrl+S save, Ctrl+Shift+S save as
- Ctrl+Z undo, Ctrl+Y or Ctrl+Shift+Z redo
- Ctrl+U subtract the builder brush, Ctrl+I intersect, Ctrl+B open a brush
- Ctrl+P play the map, F11 maximize the view, Ctrl+F search actors, F5 surface properties
- In a view: B builder brush on or off, O volumes on or off

## Camera
View > Modern Camera Controls (WASD), off by default. While only the right button is held: the mouse turns the camera, W A S D move it, Space goes up, Ctrl goes down, Shift is faster. Dragging with Ctrl moves to Ctrl+Alt.

## Asset preview
Play, step, loop and a slider are under an animation. A sequence of two equal frames is a pose, nothing moves in it. Drag with the middle button, or with Ctrl and the left button, to tilt the model; double click resets.

# Mods

A mod is a folder next to System. USER MODS in the main menu lists every folder with a UC2Mod.ini and starts the game again with -MOD=Name.

    [MOD]
    ModTitle=My Mod
    ModDesc=What the menu shows about it.
    ModLogo=MyModTex.Logo
    ModCmdLine=
    ModURL=https://example.com

- System/Default.ini and DefUser.ini of the mod change settings: Key= replaces, +Key= adds, -Key= removes. The result is written to Name.ini and NameUser.ini on the first start; delete them after changing the defaults.
- Maps need no entry. The folders System, Maps, Textures, Sounds, Music, StaticMeshes and Animations of the mod are searched before those of the game.
- Scripts are in Name/Package/Classes. Add +EditPackages=Package in [Editor.EditorEngine] and run in System: LD_LIBRARY_PATH=. ./UCC make -INI=Default.ini -USERINI=User.ini -nohomedir -MOD=Name

## Making game types, characters and mutators appear in the menus
Add lines to [Public] of an .int file of the mod. Fields of Description are separated by |.

Game type:
    Object=(Class=Class,MetaClass=Engine.GameInfo,Name=Package.Class,Description="PREFIX|Name|Hint|Picture")

Character:
    Object=(Class=Class,MetaClass=UCGameplay.UCPawn,Name=Package.Class,Description="Name|Health|Agility|RaceWeapon|MeleeWeapon|Combo1,Combo2,Combo3,Combo4,Combo5,Combo6,Combo7|Icon|Portrait|Hint|Biography")

Mutator:
    Object=(Class=Class,MetaClass=Engine.Mutator,Name=Package.Class,Description="Group|0|0")
  The game's own mutators have a fourth field, the unlock index. Without it the mutator is open.

Limits: the server browser and parts of the statistics menus know only the six game types of the game. Characters of mods cannot be picked as bots.
)HELP";

void FEditorWindow::ShowHelp()
{
	guard(FEditorWindow::ShowHelp);
	if (!bShowHelp)
		return;
	const FLOAT Em = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(Em * 44.f, Em * 34.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	bool bOpen = true;
	if (ImGui::Begin("Help", &bOpen))
	{
		ImGui::PushTextWrapPos(0.f);
		for (const char* Line = GHelpText; *Line; )
		{
			const char* End = Line;
			while (*End && *End != '\n')
				++End;
			if (End == Line)
				ImGui::Spacing();
			else if (Line[0] == '#')
			{
				const char* Title = Line;
				while (*Title == '#' || *Title == ' ')
					++Title;
				ImGui::SeparatorText(TCHAR_TO_ANSI(*FString(ANSI_TO_TCHAR(Title)).Left((INT)(End - Title))));
			}
			else
				ImGui::TextUnformatted(Line, End);
			Line = *End ? End + 1 : End;
		}
		ImGui::PopTextWrapPos();
	}
	ImGui::End();
	bShowHelp = bOpen;
	unguard;
}
