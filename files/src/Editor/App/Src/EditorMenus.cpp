// What is in the menus.
#include "EditorMenus.h"
#include "imgui_internal.h"

#define CTRL	ImGuiMod_Ctrl
#define SHIFT	ImGuiMod_Shift

#define MENU_TABLE(Name, Entries)	const FMenuTable Name = { Entries, ARRAY_COUNT(Entries) }

#define PASTE_MENU \
	MENU_BEGIN("Paste"), \
		MENU_ITEM("To the Original Place", "EDIT PASTE TO=ORIGINAL", 0), \
		MENU_ITEM("Here", "EDIT PASTE TO=HERE", 0), \
		MENU_ITEM("At the Origin", "EDIT PASTE TO=ORIGIN", 0), \
	MENU_END

#define GRID_MENU \
	MENU_BEGIN("Grid"), \
		MENU_ITEM("1", "MAP GRID X=1 Y=1 Z=1", 0), \
		MENU_ITEM("2", "MAP GRID X=2 Y=2 Z=2", 0), \
		MENU_ITEM("4", "MAP GRID X=4 Y=4 Z=4", 0), \
		MENU_ITEM("8", "MAP GRID X=8 Y=8 Z=8", 0), \
		MENU_ITEM("16", "MAP GRID X=16 Y=16 Z=16", 0), \
		MENU_ITEM("32", "MAP GRID X=32 Y=32 Z=32", 0), \
		MENU_ITEM("64", "MAP GRID X=64 Y=64 Z=64", 0), \
		MENU_ITEM("128", "MAP GRID X=128 Y=128 Z=128", 0), \
		MENU_ITEM("256", "MAP GRID X=256 Y=256 Z=256", 0), \
		MENU_ITEM("512", "MAP GRID X=512 Y=512 Z=512", 0), \
		MENU_ITEM("1024", "MAP GRID X=1024 Y=1024 Z=1024", 0), \
		MENU_ITEM("2048", "MAP GRID X=2048 Y=2048 Z=2048", 0), \
		MENU_ITEM("4096", "MAP GRID X=4096 Y=4096 Z=4096", 0), \
	MENU_END

#define PIVOT_MENU \
	MENU_BEGIN("Pivot"), \
		MENU_ITEM("Place Here, on the Grid", "PIVOT SNAPPED", 0), \
		MENU_ITEM("Place Here", "PIVOT HERE", 0), \
	MENU_END

#define SURFACE_SELECTION(Keys) \
	MENU_BEGIN("Select Surfaces"), \
		MENU_ITEM("Matching Groups", "POLY SELECT MATCHING GROUPS", Keys(SHIFT | ImGuiKey_G)), \
		MENU_ITEM("Matching Items", "POLY SELECT MATCHING ITEMS", Keys(SHIFT | ImGuiKey_I)), \
		MENU_ITEM("Matching Brush", "POLY SELECT MATCHING BRUSH", Keys(SHIFT | ImGuiKey_B)), \
		MENU_ITEM("Matching Texture", "POLY SELECT MATCHING TEXTURE", Keys(SHIFT | ImGuiKey_T)), \
		MENU_LINE, \
		MENU_ITEM("All Adjacents", "POLY SELECT ADJACENT ALL", Keys(SHIFT | ImGuiKey_J)), \
		MENU_ITEM("Adjacent Coplanars", "POLY SELECT ADJACENT COPLANARS", Keys(SHIFT | ImGuiKey_C)), \
		MENU_ITEM("Adjacent Walls", "POLY SELECT ADJACENT WALLS", Keys(SHIFT | ImGuiKey_W)), \
		MENU_ITEM("Adjacent Floors and Ceilings", "POLY SELECT ADJACENT FLOORS", Keys(SHIFT | ImGuiKey_F)), \
		MENU_ITEM("Adjacent Slants", "POLY SELECT ADJACENT SLANTS", Keys(SHIFT | ImGuiKey_Y)), \
		MENU_LINE, \
		MENU_ITEM("Reverse", "POLY SELECT REVERSE", Keys(SHIFT | ImGuiKey_Q)), \
		MENU_ITEM("Memorize Set", "POLY SELECT MEMORY SET", Keys(SHIFT | ImGuiKey_M)), \
		MENU_ITEM("Recall Memory", "POLY SELECT MEMORY RECALL", Keys(SHIFT | ImGuiKey_R)), \
		MENU_ITEM("Or With Memory", "POLY SELECT MEMORY UNION", Keys(SHIFT | ImGuiKey_U)), \
		MENU_ITEM("And With Memory", "POLY SELECT MEMORY INTERSECT", Keys(SHIFT | ImGuiKey_O)), \
		MENU_ITEM("Xor With Memory", "POLY SELECT MEMORY XOR", Keys(SHIFT | ImGuiKey_X)), \
	MENU_END
#define WITH_KEYS(Keys)	(Keys)

static const FMenuEntry FileEntries[] =
{
	MENU_ITEM("New", "EDITOR NEW", CTRL | ImGuiKey_N),
	MENU_ITEM("Open...", "EDITOR OPEN", CTRL | ImGuiKey_O),
	MENU_LINE,
	MENU_ITEM("Save", "EDITOR SAVE", CTRL | ImGuiKey_S),
	MENU_ITEM("Save As...", "EDITOR SAVEAS", CTRL | SHIFT | ImGuiKey_S),
	MENU_LINE,
	MENU_ITEM("Import...", "EDITOR IMPORT MAP", 0),
	MENU_ITEM("Export...", "EDITOR EXPORT MAP", 0),
};
MENU_TABLE(GFileMenu, FileEntries);

static const FMenuEntry EditEntries[] =
{
	MENU_ITEM("Search for Actors...", "EDITOR SEARCH", CTRL | ImGuiKey_F),
	MENU_LINE,
	MENU_ITEM("Cut", "EDIT CUT", CTRL | ImGuiKey_X),
	MENU_ITEM("Copy", "EDIT COPY", CTRL | ImGuiKey_C),
	MENU_ITEM("Paste", "EDIT PASTE", CTRL | ImGuiKey_V),
	MENU_ITEM("Duplicate", "ACTOR DUPLICATE", CTRL | ImGuiKey_W),
	MENU_ITEM("Delete", "ACTOR DELETE", ImGuiKey_Delete),
	MENU_LINE,
	MENU_ITEM("Select None", "SELECT NONE", SHIFT | ImGuiKey_N),
	MENU_ITEM("Select All Actors", "ACTOR SELECT ALL", SHIFT | ImGuiKey_A),
	MENU_ITEM("Invert the Selection of Actors", "ACTOR SELECT INVERT", 0),
	MENU_ITEM("Select All Surfaces", "POLY SELECT ALL", SHIFT | ImGuiKey_S),
	SURFACE_SELECTION(WITH_KEYS),
	MENU_LINE,
	MENU_ITEM("Hide Selected Actors", "ACTOR HIDE SELECTED", 0),
	MENU_ITEM("Hide Unselected Actors", "ACTOR HIDE UNSELECTED", 0),
	MENU_ITEM("Show All Actors", "ACTOR UNHIDE ALL", 0),
};
MENU_TABLE(GEditMenu, EditEntries);

static const FMenuEntry ViewEntries[] =
{
	MENU_ITEM("Actor Properties", "EDITOR PROPERTIES", ImGuiKey_F4),
	MENU_ITEM("Surface Properties", "EDITOR SURFACES", ImGuiKey_F5),
	MENU_ITEM("Level Properties", "EDITOR LEVELPROPERTIES", ImGuiKey_F6),
	MENU_ITEM("Advanced Options", "EDITOR OPTIONS", ImGuiKey_F7),
	MENU_LINE,
	MENU_ITEM("Textures", "EDITOR ASSETS TEXTURES", 0),
	MENU_ITEM("Static Meshes", "EDITOR ASSETS STATICMESHES", 0),
	MENU_ITEM("Animations", "EDITOR ASSETS ANIMATIONS", 0),
	MENU_ITEM("Prefabs", "EDITOR ASSETS PREFABS", 0),
	MENU_ITEM("Actor Classes", "EDITOR ASSETS CLASSES", 0),
	MENU_ITEM("Groups", "EDITOR ASSETS GROUPS", 0),
	MENU_ITEM("Sounds", "EDITOR ASSETS SOUNDS", 0),
	MENU_ITEM("Music", "EDITOR ASSETS MUSIC", 0),
	MENU_LINE,
	MENU_ITEM("Maximize the Last Used View", "EDITOR MAXIMIZE", ImGuiKey_F11),
};
MENU_TABLE(GViewMenu, ViewEntries);

static const FMenuEntry BrushEntries[] =
{
	MENU_BEGIN("Clip"),
		MENU_ITEM("Clip", "BRUSHCLIP", 0),
		MENU_ITEM("Split", "BRUSHCLIP SPLIT", 0),
		MENU_ITEM("Flip the Plane", "BRUSHCLIP FLIP", 0),
		MENU_ITEM("Delete the Markers", "BRUSHCLIP DELETE", 0),
	MENU_END,
	MENU_BEGIN("Reset"),
		MENU_ITEM("Builder Brush", "BRUSH RESET", 0),
		MENU_LINE,
		MENU_ITEM("Move to the Origin", "ACTOR RESET LOCATION", 0),
		MENU_ITEM("Pivot", "ACTOR RESET PIVOT", 0),
		MENU_ITEM("Rotation", "ACTOR RESET ROTATION", 0),
		MENU_ITEM("Scaling", "ACTOR RESET SCALE", 0),
		MENU_ITEM("All", "ACTOR RESET ALL", 0),
	MENU_END,
	MENU_ITEM("Scale...", "EDITOR SCALEBRUSH", 0),
	MENU_LINE,
	MENU_ITEM("Add", "BRUSH ADD", CTRL | ImGuiKey_A),
	MENU_ITEM("Subtract", "BRUSH SUBTRACT", CTRL | ImGuiKey_U),
	MENU_ITEM("Intersect", "BRUSH FROM INTERSECTION", CTRL | ImGuiKey_I),
	MENU_ITEM("Deintersect", "BRUSH FROM DEINTERSECTION", CTRL | ImGuiKey_D),
	MENU_LINE,
	MENU_ITEM("Add Mover", "BRUSH ADDMOVER", 0),
	MENU_ITEM("Add Antiportal", "BRUSH ADDANTIPORTAL", 0),
	MENU_LINE,
	MENU_ITEM("Open Brush...", "EDITOR OPENBRUSH", CTRL | ImGuiKey_B),
	MENU_ITEM("Save Brush As...", "EDITOR SAVEBRUSH", 0),
	MENU_ITEM("Import...", "EDITOR IMPORT BRUSH", 0),
	MENU_ITEM("Export...", "EDITOR EXPORT BRUSH", 0),
};
MENU_TABLE(GBrushMenu, BrushEntries);

static const FMenuEntry BuildEntries[] =
{
	MENU_ITEM("Geometry", "MAP REBUILD", 0),
	MENU_ITEM("BSP", "BSP REBUILD", 0),
	MENU_ITEM("Lighting", "LIGHT APPLY", 0),
	MENU_ITEM("Changed Lighting", "LIGHT APPLY CHANGED=1", ImGuiKey_F9),
	MENU_ITEM("Paths", "PATHS DEFINE", 0),
	MENU_LINE,
	MENU_ITEM("Build All", "EDITOR BUILDALL", ImGuiKey_F8),
	MENU_ITEM("Build Options...", "EDITOR BUILDOPTIONS", 0),
	MENU_LINE,
	MENU_ITEM("Play the Map", "EDITOR PLAY", CTRL | ImGuiKey_P),
};
MENU_TABLE(GBuildMenu, BuildEntries);

static const FMenuEntry ToolsEntries[] =
{
	MENU_ITEM("Check the Map for Errors", "MAP CHECK", 0),
	MENU_ITEM("Review Paths", "PATHS REVIEW", 0),
	MENU_LINE,
	MENU_ITEM("Shape Editor", "EDITOR SHAPES", 0),
	MENU_ITEM("Terrain", "EDITOR TERRAIN", 0),
	MENU_ITEM("Matinee", "EDITOR MATINEE", 0),
	MENU_ITEM("Particles", "EDITOR PARTICLES", 0),
	MENU_ITEM("Materials", "EDITOR MATERIAL", 0),
	MENU_ITEM("Array...", "EDITOR ARRAY", 0),
	MENU_ITEM("Rotate Actors...", "EDITOR ROTATEACTORS", 0),
	MENU_ITEM("Scale Map...", "EDITOR SCALEMAP", 0),
	MENU_ITEM("Scale Lights...", "EDITOR SCALELIGHTS", 0),
	MENU_LINE,
	MENU_ITEM("Restart the Selected Emitters", "EDITOR RESTARTPARTICLES", 0),
};
MENU_TABLE(GToolsMenu, ToolsEntries);

static const FMenuEntry ActorEntries[] =
{
	MENU_ITEM("Properties", "EDITOR PROPERTIES", 0),
	MENU_ITEM("Defaults of the Class", "EDITOR DEFAULTS", 0),
	MENU_ITEM("Edit the Script", "EDITOR SCRIPT", 0),
	MENU_LINE,
	MENU_BEGIN("Edit"),
		MENU_ITEM("Cut", "EDIT CUT", 0),
		MENU_ITEM("Copy", "EDIT COPY", 0),
		PASTE_MENU,
	MENU_END,
	MENU_BEGIN("Mover"),
		MENU_ITEM("Key 0 (Base)", "ACTOR KEYFRAME NUM=0", 0),
		MENU_ITEM("Key 1", "ACTOR KEYFRAME NUM=1", 0),
		MENU_ITEM("Key 2", "ACTOR KEYFRAME NUM=2", 0),
		MENU_ITEM("Key 3", "ACTOR KEYFRAME NUM=3", 0),
		MENU_ITEM("Key 4", "ACTOR KEYFRAME NUM=4", 0),
		MENU_ITEM("Key 5", "ACTOR KEYFRAME NUM=5", 0),
		MENU_ITEM("Key 6", "ACTOR KEYFRAME NUM=6", 0),
		MENU_ITEM("Key 7", "ACTOR KEYFRAME NUM=7", 0),
	MENU_END,
	MENU_BEGIN("Reset"),
		MENU_ITEM("Move to the Origin", "ACTOR RESET LOCATION", 0),
		MENU_ITEM("Pivot", "ACTOR RESET PIVOT", 0),
		MENU_ITEM("Rotation", "ACTOR RESET ROTATION", 0),
		MENU_ITEM("Scaling", "ACTOR RESET SCALE", 0),
		MENU_ITEM("All", "ACTOR RESET ALL", 0),
	MENU_END,
	MENU_BEGIN("Transform"),
		MENU_ITEM("Mirror About X", "ACTOR MIRROR X=-1", 0),
		MENU_ITEM("Mirror About Y", "ACTOR MIRROR Y=-1", 0),
		MENU_ITEM("Mirror About Z (Vertical)", "ACTOR MIRROR Z=-1", 0),
		MENU_ITEM("Transform Permanently", "ACTOR APPLYTRANSFORM", 0),
	MENU_END,
	MENU_BEGIN("Order"),
		MENU_ITEM("To First", "MAP SENDTO FIRST", 0),
		MENU_ITEM("To Last", "MAP SENDTO LAST", 0),
		MENU_ITEM("Swap Order", "MAP SENDTO SWAP", 0),
	MENU_END,
	MENU_BEGIN("Polygons"),
		MENU_ITEM("To Brush", "MAP BRUSH GET", 0),
		MENU_ITEM("From Brush", "MAP BRUSH PUT", 0),
		MENU_ITEM("Merge", "BRUSH MERGEPOLYS", 0),
		MENU_ITEM("Separate", "BRUSH SEPARATEPOLYS", 0),
	MENU_END,
	MENU_BEGIN("CSG"),
		MENU_ITEM("Additive", "EDITOR BRUSH ADDITIVE", 0),
		MENU_ITEM("Subtractive", "EDITOR BRUSH SUBTRACTIVE", 0),
		MENU_LINE,
		MENU_ITEM("Solid", "EDITOR BRUSH SOLID", 0),
		MENU_ITEM("Semisolid", "EDITOR BRUSH SEMISOLID", 0),
		MENU_ITEM("Nonsolid", "EDITOR BRUSH NONSOLID", 0),
	MENU_END,
	MENU_BEGIN("Align"),
		MENU_ITEM("Snap to the Floor", "ACTOR ALIGN SNAPTOFLOOR ALIGN=0", 0),
		MENU_ITEM("Align to the Floor", "ACTOR ALIGN SNAPTOFLOOR ALIGN=1", 0),
		MENU_ITEM("Align to the Grid", "ACTOR ALIGN", 0),
		MENU_ITEM("Move to the Camera", "ACTOR SET LOCROTFROMCAMERA", 0),
	MENU_END,
	MENU_BEGIN("Convert"),
		MENU_ITEM("Static Mesh to the Builder Brush", "STATICMESH TO BRUSH", 0),
		MENU_ITEM("To a New Static Mesh...", "EDITOR ASSETS NEWMESH", 0),
		MENU_ITEM("To a New Prefab...", "EDITOR ASSETS NEWPREFAB", 0),
		MENU_ITEM("Save the Brush as Collision of the Static Mesh", "STATICMESH SAVEBRUSHASCOLLISION", 0),
	MENU_END,
	MENU_BEGIN("Select"),
		MENU_ITEM("All of This Class", "ACTOR SELECT MATCHINGCLASS", 0),
		MENU_ITEM("All in This Zone", "ACTOR SELECT MATCHINGZONE", 0),
		MENU_ITEM("Matching Static Meshes", "ACTOR SELECT MATCHINGSTATICMESH", 0),
		MENU_LINE,
		MENU_ITEM("All Actors", "ACTOR SELECT ALL", 0),
		MENU_ITEM("None", "SELECT NONE", 0),
		MENU_LINE,
		MENU_ITEM("Adds", "MAP SELECT ADDS", 0),
		MENU_ITEM("Subtracts", "MAP SELECT SUBTRACTS", 0),
		MENU_ITEM("Semisolids", "MAP SELECT SEMISOLIDS", 0),
		MENU_ITEM("Nonsolids", "MAP SELECT NONSOLIDS", 0),
	MENU_END,
	GRID_MENU,
	PIVOT_MENU,
	MENU_LINE,
	MENU_ITEM("Duplicate", "ACTOR DUPLICATE", SHIFT | ImGuiKey_D),
	MENU_ITEM("Delete", "ACTOR DELETE", 0),
	MENU_LINE,
	MENU_ITEM("Align Cameras", "CAMERA ALIGN", 0),
	MENU_ITEM("Toggle Lock Movement", "ACTOR TOGGLE LOCKMOVEMENT", 0),
	MENU_ITEM("Toggle Moving With the Terrain", "ACTOR TOGGLE AUTOALIGNTERRAIN", 0),
};
MENU_TABLE(GActorMenu, ActorEntries);

static const FMenuEntry SurfaceEntries[] =
{
	MENU_BEGIN("Edit"),
		MENU_ITEM("Cut", "EDIT CUT", 0),
		MENU_ITEM("Copy", "EDIT COPY", 0),
		PASTE_MENU,
	MENU_END,
	MENU_ITEM("Add Light Here", "ACTOR ADD CLASS=LIGHT", 0),
	MENU_LINE,
	SURFACE_SELECTION(WITH_KEYS),
	MENU_ITEM("Select All Surfaces", "POLY SELECT ALL", 0),
	MENU_ITEM("Select None", "SELECT NONE", 0),
	MENU_LINE,
	MENU_BEGIN("Extrude"),
		MENU_ITEM("16", "POLY EXTRUDE DEPTH=16", 0),
		MENU_ITEM("32", "POLY EXTRUDE DEPTH=32", 0),
		MENU_ITEM("64", "POLY EXTRUDE DEPTH=64", 0),
		MENU_ITEM("128", "POLY EXTRUDE DEPTH=128", 0),
		MENU_ITEM("256", "POLY EXTRUDE DEPTH=256", 0),
		MENU_ITEM("Other...", "EDITOR EXTRUDE", 0),
	MENU_END,
	MENU_ITEM("Bevel...", "EDITOR BEVEL", 0),
	MENU_LINE,
	MENU_ITEM("Apply the Current Material", "POLY SETTEXTURE", 0),
	MENU_ITEM("Reset the Textures", "EDITOR RESETSURFACES", 0),
	MENU_BEGIN("Align the Textures"),
		MENU_ITEM("Default", "EDITOR ALIGNSURFACES DEFAULT", 0),
		MENU_ITEM("Planar", "EDITOR ALIGNSURFACES PLANAR", 0),
		MENU_ITEM("Planar, Walls", "EDITOR ALIGNSURFACES WALLS", 0),
		MENU_ITEM("Planar, Floor", "EDITOR ALIGNSURFACES FLOOR", 0),
		MENU_ITEM("Box", "EDITOR ALIGNSURFACES BOX", 0),
		MENU_ITEM("Face", "EDITOR ALIGNSURFACES FACE", 0),
	MENU_END,
	MENU_LINE,
	GRID_MENU,
	PIVOT_MENU,
};
MENU_TABLE(GSurfaceMenu, SurfaceEntries);

static const FMenuEntry BackdropEntries[] =
{
	MENU_ITEM("Add Light Here", "ACTOR ADD CLASS=LIGHT", 0),
	MENU_LINE,
	PASTE_MENU,
	GRID_MENU,
	PIVOT_MENU,
	MENU_LINE,
	MENU_ITEM("Level Properties", "EDITOR LEVELPROPERTIES", 0),
};
MENU_TABLE(GBackdropMenu, BackdropEntries);

// On the way of a camera.
static const FMenuEntry WayEntries[] =
{
	MENU_ITEM("Add Interpolation Point Here", "MATINEE SPLIT", 0),
	MENU_ITEM("Select the Point It Goes To", "MATINEE SELECTPOINT", 0),
	MENU_LINE,
	MENU_ITEM("Matinee", "EDITOR MATINEE", 0),
};
MENU_TABLE(GWayMenu, WayEntries);

const TCHAR* ShowMenu(const FMenuTable& Menu)
{
	const TCHAR* Chosen = NULL;
	INT Hidden = 0;			// How deep inside of a submenu that is not open.
	for (INT Index = 0; Index < Menu.Count; ++Index)
	{
		const FMenuEntry& Entry = Menu.Entries[Index];
		switch (Entry.Kind)
		{
			case FMenuEntry::Submenu:
				if (Hidden || !ImGui::BeginMenu(Entry.Label))
					++Hidden;
				break;
			case FMenuEntry::EndSubmenu:
				if (Hidden)
					--Hidden;
				else
					ImGui::EndMenu();
				break;
			case FMenuEntry::Separator:
				if (!Hidden)
					ImGui::Separator();
				break;
			default:
				if (!Hidden && ImGui::MenuItem(Entry.Label, Entry.Keys ? ImGui::GetKeyChordName(Entry.Keys) : NULL))
					Chosen = Entry.Command;
				break;
		}
	}
	return Chosen;
}

// Those of the old editor that are not in a menu.
static const FMenuEntry OtherEntries[] =
{
	MENU_ITEM("", "TRANSACTION UNDO", CTRL | ImGuiKey_Z),
	MENU_ITEM("", "TRANSACTION REDO", CTRL | ImGuiKey_Y),
	MENU_ITEM("", "TRANSACTION REDO", CTRL | SHIFT | ImGuiKey_Z),
	MENU_ITEM("", "EDITOR SAVE", CTRL | ImGuiKey_L),
	MENU_ITEM("", "EDITOR SAVEAS", CTRL | ImGuiKey_E),
	MENU_ITEM("", "SELECT NONE", SHIFT | ImGuiKey_Z),
};
static MENU_TABLE(OtherKeys, OtherEntries);
static const FMenuTable* const KeyTables[] = { &GFileMenu, &GEditMenu, &GViewMenu, &GBrushMenu, &GBuildMenu, &GToolsMenu, &GActorMenu, &OtherKeys };

const TCHAR* FindShortcut(ImGuiKeyChord Keys)
{
	for (const FMenuTable* const Menu : KeyTables)
		for (INT Index = 0; Index < Menu->Count; ++Index)
			if (Menu->Entries[Index].Keys && (ImGuiKeyChord)Menu->Entries[Index].Keys == Keys)
				return Menu->Entries[Index].Command;
	return NULL;
}

ImGuiKeyChord FindKeys(const TCHAR* Command)
{
	for (const FMenuTable* const Menu : KeyTables)
		for (INT Index = 0; Index < Menu->Count; ++Index)
			if (Menu->Entries[Index].Keys && !appStrcmp(Menu->Entries[Index].Command, Command))
				return Menu->Entries[Index].Keys;
	return 0;
}
