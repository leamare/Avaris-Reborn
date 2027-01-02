// The bar at the top with what is needed all the time, and the one at the left with the modes and tools for brushes.
#include "EditorIcons.h"
#include "EditorMenus.h"
#include "EditorWindow.h"
#include "imgui_internal.h"

static const TCHAR* const Section = TEXT("AvarisEditor");

// The scripts of these make the builder brush. They live as long as the editor and keep their sizes.
TArray<UBrushBuilder*> GetShapes()
{
	TArray<UBrushBuilder*> Result;
	TArray<UObject*>& Tools = GUnrealEd->Tools;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (!It->IsChildOf(UBrushBuilder::StaticClass()) || (It->ClassFlags & CLASS_Abstract) || *It == UBrushBuilder::StaticClass())
			continue;
		UBrushBuilder* Shape = NULL;
		for (INT Index = 0; Index < Tools.Num() && !Shape; ++Index)
			if (Tools(Index)->GetClass() == *It)
				Shape = (UBrushBuilder*)Tools(Index);
		if (!Shape)
			Tools.AddItem(Shape = ConstructObject<UBrushBuilder>(*It));
		Result.AddItem(Shape);
	}
	return Result;
}

static const char* GetShapeIcon(const UBrushBuilder* Shape)
{
	static const struct { const TCHAR* Picture; const char* Icon; } Icons[] =
	{
		{ TEXT("BBCube"), ICON_Cube }, { TEXT("BBCone"), ICON_Cone }, { TEXT("BBCylinder"), ICON_Cylinder }, { TEXT("BBSphere"), ICON_Sphere },
		{ TEXT("BBSheet"), ICON_Sheet }, { TEXT("BBLinearStair"), ICON_Stairs }, { TEXT("BBCurvedStair"), ICON_StairsUp }, { TEXT("BBSpiralStair"), ICON_Spiral },
		{ TEXT("BBTerrain"), ICON_Dots }, { TEXT("BBVolumetric"), ICON_Asterisk },
	};
	for (const auto& Entry : Icons)
		if (Shape->BitmapFilename == Entry.Picture)
			return Entry.Icon;
	return ICON_Box;
}

static void SetHint(const char* Text, const TCHAR* Command = NULL)
{
	if (!ImGui::BeginItemTooltip())
		return;
	ImGui::TextUnformatted(Text, ImGui::FindRenderedTextEnd(Text));
	if (const ImGuiKeyChord Keys = Command ? FindKeys(Command) : 0)
	{
		ImGui::SameLine();
		ImGui::TextDisabled("%s", ImGui::GetKeyChordName(Keys));
	}
	ImGui::EndTooltip();
}

static UBOOL ShowIcon(const char* Icon, const char* Hint, const TCHAR* Command, UBOOL bOn = 0, UBOOL bEnabled = 1)
{
	ImGui::PushID(Hint);
	ImGui::BeginDisabled(!bEnabled);
	ImGui::PushStyleColor(ImGuiCol_Button, bOn ? ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive) : ImVec4(0, 0, 0, 0));
	const FLOAT Size = ImGui::GetFrameHeight() * 1.12f;
	ImGui::PushFont(NULL, ImGui::GetStyle().FontSizeBase * 1.25f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
	const UBOOL bPressed = ImGui::Button(Icon, ImVec2(Size, Size));
	ImGui::PopStyleVar();
	ImGui::PopFont();
	ImGui::PopStyleColor();
	ImGui::EndDisabled();
	SetHint(Hint, Command);
	ImGui::PopID();
	return bPressed;
}

/*-----------------------------------------------------------------------------
	The top.
-----------------------------------------------------------------------------*/

static void ShowGap()
{
	ImGui::SameLine(0.f, ImGui::GetFontSize() * 0.6f);
	ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
	ImGui::SameLine(0.f, ImGui::GetFontSize() * 0.6f);
}

void FEditorWindow::ShowToolbar()
{
	guard(FEditorWindow::ShowToolbar);
	const FLOAT Height = ImGui::GetFrameHeight() * 1.12f + ImGui::GetStyle().WindowPadding.y * 1.2f;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, ImGui::GetStyle().WindowPadding.y * 0.6f));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.f, ImGui::GetStyle().ItemSpacing.y));
	const bool bShown = ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up, Height,
		ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNavFocus);
	if (bShown)
	{
		const TCHAR* Command = NULL;
		const auto Show = [&](const char* Icon, const char* Hint, const TCHAR* Runs, UBOOL bEnabled = 1)
		{
			if (ShowIcon(Icon, Hint, Runs, 0, bEnabled))
				Command = Runs;
			ImGui::SameLine();
		};
		Show(ICON_New, "New Map", TEXT("EDITOR NEW"));
		Show(ICON_Open, "Open Map", TEXT("EDITOR OPEN"));
		Show(ICON_Save, "Save Map", TEXT("EDITOR SAVE"));
		ShowGap();
		FString Undo = TEXT("Undo"), Redo = TEXT("Redo"), Step;
		const UBOOL bUndo = GUnrealEd->Trans->CanUndo(&Step);
		if (bUndo)
			Undo += TEXT(" ") + Step;
		const UBOOL bRedo = GUnrealEd->Trans->CanRedo(&Step);
		if (bRedo)
			Redo += TEXT(" ") + Step;
		Show(ICON_Find, "Search for Actors", TEXT("EDITOR SEARCH"));
		Show(ICON_Undo, *(Undo + TEXT("###undo")), TEXT("TRANSACTION UNDO"), bUndo);
		Show(ICON_Redo, *(Redo + TEXT("###redo")), TEXT("TRANSACTION REDO"), bRedo);
		ShowGap();
		Show(ICON_Properties, "Actor Properties", TEXT("EDITOR PROPERTIES"));
		Show(ICON_Surface, "Surface Properties", TEXT("EDITOR SURFACES"));
		Show(ICON_Table, "Level Properties", TEXT("EDITOR LEVELPROPERTIES"));
		Show(ICON_Settings, "Advanced Options", TEXT("EDITOR OPTIONS"));
		ShowGap();
		Show(ICON_Textures, "Textures", TEXT("EDITOR ASSETS TEXTURES"));
		Show(ICON_StaticMeshes, "Static Meshes", TEXT("EDITOR ASSETS STATICMESHES"));
		Show(ICON_Animations, "Animations", TEXT("EDITOR ASSETS ANIMATIONS"));
		Show(ICON_Prefabs, "Prefabs", TEXT("EDITOR ASSETS PREFABS"));
		Show(ICON_Classes, "Actor Classes", TEXT("EDITOR ASSETS CLASSES"));
		Show(ICON_Groups, "Groups", TEXT("EDITOR ASSETS GROUPS"));
		Show(ICON_Sounds, "Sounds", TEXT("EDITOR ASSETS SOUNDS"));
		Show(ICON_Music, "Music", TEXT("EDITOR ASSETS MUSIC"));
		ShowGap();
		Show(ICON_Code, "Scripts", TEXT("EDITOR SCRIPTS"));
		Show(ICON_Debug, "Debugger", TEXT("EDITOR DEBUGGER"));
		Show(ICON_Polygon, "Shape Editor", TEXT("EDITOR SHAPES"));
		Show(ICON_Mountain, "Terrain", TEXT("EDITOR TERRAIN"));
		Show(ICON_Movie, "Matinee", TEXT("EDITOR MATINEE"));
		Show(ICON_Sparkles, "Particles", TEXT("EDITOR PARTICLES"));
		Show(ICON_Brush, "Materials", TEXT("EDITOR MATERIAL"));
		Show(ICON_Wall, "Build Geometry", TEXT("MAP REBUILD"));
		Show(ICON_Bulb, "Build Lighting", TEXT("LIGHT APPLY"));
		Show(ICON_Route, "Build Paths", TEXT("PATHS DEFINE"));
		Show(ICON_Hammer, "Build All\nRight click: its options", TEXT("EDITOR BUILDALL"));
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
			Command = TEXT("EDITOR BUILDOPTIONS");
		ShowGap();
		Show(ICON_PlayFilled, "Play the Map", TEXT("EDITOR PLAY"));
		ShowGap();

		FEditorConstraints& Grid = GUnrealEd->Constraints;
		const FLOAT Width = ImGui::GetFontSize() * 4.5f;
		const auto ShowSwitch = [&](const char* Icon, const char* Hint, UBOOL bOn, const TCHAR* On, const TCHAR* Off)
		{
			if (ShowIcon(Icon, Hint, NULL, bOn))
				Command = bOn ? Off : On;
			ImGui::SameLine();
		};
		ShowSwitch(ICON_Grid, "Actors move from point to point of the grid", Grid.GridEnabled, TEXT("MODE GRID=1"), TEXT("MODE GRID=0"));
		ImGui::SetNextItemWidth(Width);
		FString Choice;
		if (ImGui::BeginCombo("##grid", *FString::Printf(TEXT("%g"), Grid.GridSize.X)))
		{
			for (INT Size = 1; Size <= 4096; Size *= 2)
				if (ImGui::Selectable(*FString::Printf(TEXT("%i"), Size), Grid.GridSize.X == Size))
					Choice = FString::Printf(TEXT("MAP GRID X=%i Y=%i Z=%i"), Size, Size, Size);
			ImGui::EndCombo();
		}
		ImGui::SetItemTooltip("Size of the grid");
		ShowGap();
		ShowSwitch(ICON_Angle, "Actors turn in steps", Grid.RotGridEnabled, TEXT("MODE ROTGRID=1"), TEXT("MODE ROTGRID=0"));
		ImGui::SetNextItemWidth(Width);
		const auto GetDegrees = [](INT Angle) { return FString::Printf(TEXT("%.3g\xc2\xb0"), Angle * 360.f / 65536.f); };
		if (ImGui::BeginCombo("##angles", *GetDegrees(Grid.RotGridSize.Yaw)))
		{
			for (INT Angle = 256; Angle <= 16384; Angle *= 2)
				if (ImGui::Selectable(*GetDegrees(Angle), Grid.RotGridSize.Yaw == Angle))
					Choice = FString::Printf(TEXT("MAP ROTGRID PITCH=%i YAW=%i ROLL=%i"), Angle / 256, Angle / 256, Angle / 256);
			ImGui::EndCombo();
		}
		ImGui::SetItemTooltip("Step of the angle");
		ShowGap();
		if (ShowIcon(ICON_Gauge, "Speed of cameras and actors: 1, 4 or 16", NULL))
			Choice = FString::Printf(TEXT("MODE SPEED=%i"), GUnrealEd->MovementSpeed < 4.f ? 4 : GUnrealEd->MovementSpeed < 16.f ? 16 : 1);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(Width);
		FLOAT& Speed = GUnrealEd->MovementSpeed;
		if (ImGui::SliderFloat("##speed", &Speed, 1.f, 64.f, "%.0f", ImGuiSliderFlags_Logarithmic))
			Speed = Clamp(Speed, 0.25f, 256.f);
		ImGui::SetItemTooltip("How fast the mouse moves cameras and actors");
		ShowGap();
		ShowSwitch(ICON_Lock, "Locks the selection: clicks do not change what is selected", GTools.bSelectionLocked, TEXT("MODE SELECTIONLOCK=1"), TEXT("MODE SELECTIONLOCK=0"));
		ShowSwitch(ICON_Maximize, "Only the last used view (F11)", bMaximizedView, TEXT("EDITOR MAXIMIZE"), TEXT("EDITOR MAXIMIZE"));
		if (Command)
			Run(Command);
		else if (Choice.Len())
			Run(*Choice);
	}
	ImGui::End();
	ImGui::PopStyleVar(2);
	unguard;
}

/*-----------------------------------------------------------------------------
	The left side.
-----------------------------------------------------------------------------*/

struct FToolButton
{
	const char*		Icon;
	const char*		Hint;
	const TCHAR*	Command;
	INT				Mode;			// The button is for a mode, or 0.
};

static const FToolButton ModeButtons[] =
{
	{ ICON_Move,			"Move: the camera, and with Ctrl the selected actors",							TEXT("MODE CAMERAMOVE"),	EM_ViewportMove },
	{ ICON_Rotate,			"Rotate Actors: Ctrl with left is the pitch, right the yaw, both the roll",		TEXT("MODE ACTORROTATE"),	EM_ActorRotate },
	{ ICON_Resize,			"Scale Actors: Ctrl and drag, with Shift the same for all sides",				TEXT("MODE ACTORSNAP"),		EM_ActorSnapScale },
	{ ICON_Vertex,			"Edit Corners: a click selects, Ctrl adds, Ctrl and drag moves them",			TEXT("MODE VERTEXEDIT"),	EM_VertexEdit },
	{ ICON_Stretch,			"Drag Faces: Ctrl and drag beside a selected brush moves the faces on that side",	TEXT("MODE FACEDRAG"),	EM_FaceDrag },
	{ ICON_Scissors,		"Cut Brushes: Ctrl and right click puts markers for the plane",					TEXT("MODE BRUSHCLIP"),		EM_BrushClip },
	{ ICON_Polygon,			"Draw a Polygon: Ctrl and right click puts its corners",						TEXT("MODE POLYGON"),		EM_Polygon },
	{ ICON_Hand,			"Pan Textures: Ctrl with left is U, right is V, both the size",					TEXT("MODE TEXTUREPAN"),	EM_TexturePan },
	{ ICON_RotateSquare,	"Rotate Textures: Ctrl and drag",												TEXT("MODE TEXTUREROTATE"),	EM_TextureRotate },
	{ ICON_Mountain,		"Edit Terrains: Ctrl and drag uses the brush of the window Terrain",			TEXT("MODE TERRAINEDIT"),	EM_TerrainEdit },
};

static const FToolButton ClipButtons[] =
{
	{ ICON_Slice,			"Cut the Selected Brushes",			TEXT("BRUSHCLIP") },
	{ ICON_Split,			"Split the Selected Brushes",		TEXT("BRUSHCLIP SPLIT") },
	{ ICON_Flip,			"Keep the Other Side",				TEXT("BRUSHCLIP FLIP") },
	{ ICON_Trash,			"Delete the Markers",				TEXT("BRUSHCLIP DELETE") },
};

static const FToolButton MiscButtons[] =
{
	{ ICON_EyeCheck,		"Show Only Selected Actors",		TEXT("ACTOR HIDE UNSELECTED") },
	{ ICON_EyeOff,			"Hide Selected Actors",				TEXT("ACTOR HIDE SELECTED") },
	{ ICON_Eye,				"Show All Actors",					TEXT("ACTOR UNHIDE ALL") },
	{ ICON_Invert,			"Invert the Selection",				TEXT("ACTOR SELECT INVERT") },
	{ ICON_Camera,			"Bring All Cameras to the Selected Actors",	TEXT("CAMERA ALIGN") },
	{ ICON_Info,			"Snap to the Floor",				TEXT("ACTOR ALIGN SNAPTOFLOOR ALIGN=0") },
};

// Name=command, as the user has added them.
static TArray<FString> UserButtons, ClosedGroups;

void FEditorWindow::LoadToolSettings()
{
	GConfig->GetArray(Section, TEXT("UserButtons"), UserButtons);
	GConfig->GetArray(Section, TEXT("ClosedGroups"), ClosedGroups);
}

void FEditorWindow::SaveToolSettings()
{
	GConfig->SetArray(Section, TEXT("UserButtons"), UserButtons);
	GConfig->SetArray(Section, TEXT("ClosedGroups"), ClosedGroups);
}

static UBOOL BeginGroup(const char* Name)
{
	const UBOOL bWasOpen = ClosedGroups.FindItemIndex(FString(Name)) == INDEX_NONE;
	ImGui::SetNextItemOpen(bWasOpen != 0);
	ImGui::PushFont(NULL, ImGui::GetStyle().FontSizeBase * 0.8f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.f, 2.f));
	const UBOOL bOpen = ImGui::TreeNodeEx(Name, ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth);
	ImGui::PopStyleVar();
	ImGui::PopFont();
	if (bOpen && !bWasOpen)
		ClosedGroups.RemoveItem(FString(Name));
	else if (!bOpen && bWasOpen)
		ClosedGroups.AddItem(FString(Name));
	return bOpen;
}

// All classes of a kind that can be put into a level, by name. Volumes are made with a brush and so are not placeable themselves.
static FString ShowClassList(UClass* Base, const TCHAR* Command)
{
	FString Result;
	TArray<FString> Names;
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsChildOf(Base) && !(It->ClassFlags & (CLASS_Abstract | CLASS_Transient)) && *It != ADefaultPhysicsVolume::StaticClass()
			&& ((It->ClassFlags & CLASS_Placeable) || Base == AVolume::StaticClass()))
			Names.AddItem(It->GetName());
	SortNames(Names);
	for (INT Index = 0; Index < Names.Num(); ++Index)
		if (ImGui::MenuItem(*Names(Index)))
			Result = FString::Printf(TEXT("%s CLASS=%s"), Command, *Names(Index));
	return Result;
}

void FEditorWindow::ShowSpecialBrush()
{
	static const struct { const char* Name; DWORD Flag; } Flags[] =
	{
		{ "Zone Portal", PF_Portal }, { "Antiportal", PF_AntiPortal }, { "Invisible", PF_Invisible }, { "Two Sided", PF_TwoSided }, { "Mirror", PF_Mirrored },
	};
	static const struct { const char* Name; DWORD Flags; } Presets[] =
	{
		{ "Invisible Collision Hull", PF_Invisible | PF_Semisolid }, { "Zone Portal", PF_Portal | PF_Invisible | PF_NotSolid },
		{ "Antiportal", PF_AntiPortal | PF_Invisible | PF_NotSolid }, { "Regular Brush", 0 }, { "Semisolid Brush", PF_Semisolid }, { "Nonsolid Brush", PF_NotSolid },
	};
	ImGui::TextUnformatted("Add Special Brush");
	ImGui::Separator();
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.f);
	if (ImGui::BeginCombo("##preset", "As ..."))
	{
		for (const auto& Preset : Presets)
			if (ImGui::Selectable(Preset.Name))
				SpecialFlags = Preset.Flags;
		ImGui::EndCombo();
	}
	for (const auto& Entry : Flags)
		ImGui::CheckboxFlags(Entry.Name, (unsigned int*)&SpecialFlags, (unsigned int)Entry.Flag);
	ImGui::Separator();
	const DWORD Kinds = PF_Semisolid | PF_NotSolid;
	if (ImGui::RadioButton("Solid", !(SpecialFlags & Kinds)))
		SpecialFlags &= ~Kinds;
	ImGui::SameLine();
	if (ImGui::RadioButton("Semisolid", (SpecialFlags & Kinds) == PF_Semisolid))
		SpecialFlags = (SpecialFlags & ~Kinds) | PF_Semisolid;
	ImGui::SameLine();
	if (ImGui::RadioButton("Nonsolid", (SpecialFlags & Kinds) == PF_NotSolid))
		SpecialFlags = (SpecialFlags & ~Kinds) | PF_NotSolid;
	if (ImGui::Button("Add"))
	{
		Run(*FString::Printf(TEXT("BRUSH ADD FLAGS=%u"), SpecialFlags));
		ImGui::CloseCurrentPopup();
	}
}

void FEditorWindow::ShowToolPanel()
{
	guard(FEditorWindow::ShowToolPanel);
	const FLOAT Button = ImGui::GetFrameHeight() * 1.12f, Gap = 2.f;
	const ImVec2 Padding(4.f, 4.f);
	const FLOAT Width = Button * 2.f + Gap + Padding.x * 2.f + ImGui::GetStyle().ScrollbarSize * 0.6f;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, Padding);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(Gap, Gap));
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, ImGui::GetStyle().ScrollbarSize * 0.6f);
	const bool bShown = ImGui::BeginViewportSideBar("##tools", ImGui::GetMainViewport(), ImGuiDir_Left, Width,
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNavFocus);
	if (bShown)
	{
		FString Command;
		INT Column = 0;
		const auto Show = [&](const char* Icon, const char* Hint, const TCHAR* Runs, UBOOL bOn = 0, UBOOL bEnabled = 1)
		{
			if (Column++ % 2)
				ImGui::SameLine();
			const UBOOL bPressed = ShowIcon(Icon, Hint, Runs, bOn, bEnabled);
			if (bPressed && Runs)
				Command = Runs;
			return bPressed;
		};
		const auto BeginTools = [&](const char* Name)
		{
			Column = 0;
			return BeginGroup(Name);
		};

		if (BeginTools("Modes"))
			for (const FToolButton& Entry : ModeButtons)
				Show(Entry.Icon, Entry.Hint, Entry.Command, GUnrealEd->Mode == Entry.Mode);
		if (GUnrealEd->Mode == EM_Polygon && BeginTools("Polygon"))
		{
			if (Show(ICON_CubePlus, "Make the Builder Brush of It", NULL))
				Command = FString::Printf(TEXT("POLYGON CREATE DEPTH=%i"), PolygonDepth);
			Show(ICON_Trash, "Delete the Markers of the Polygon", TEXT("POLYGON DELETE"));
			ImGui::SetNextItemWidth(Button * 2.f + Gap);
			ImGui::DragInt("##depth", &PolygonDepth, 4.f, 1, 65536);
			ImGui::SetItemTooltip("Depth of the brush");
		}
		if (BeginTools("Clipping"))
			for (const FToolButton& Entry : ClipButtons)
				Show(Entry.Icon, Entry.Hint, Entry.Command, 0, GUnrealEd->Mode == EM_BrushClip);
		if (BeginTools("Builders"))
		{
			const TArray<UBrushBuilder*> Shapes = GetShapes();
			for (INT Index = 0; Index < Shapes.Num(); ++Index)
			{
				UBrushBuilder* const Shape = Shapes(Index);
				if (Show(GetShapeIcon(Shape), *(Shape->ToolTip + TEXT("\nRight click: its sizes")), NULL))
					Command = FString(TEXT("EDITOR SHAPE ")) + Shape->GetClass()->GetName();
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
					ShowObject(Shape, *(Shape->ToolTip + TEXT(" Builder")));
			}
		}
		if (BeginTools("CSG"))
		{
			Show(ICON_Union, "Add", TEXT("BRUSH ADD"));
			Show(ICON_Subtract, "Subtract", TEXT("BRUSH SUBTRACT"));
			Show(ICON_Intersect, "Intersect", TEXT("BRUSH FROM INTERSECTION"));
			Show(ICON_Difference, "Deintersect", TEXT("BRUSH FROM DEINTERSECTION"));
			if (Show(ICON_Sparkles, "Add Special Brush", NULL))
				ImGui::OpenPopup("special");
			const UStaticMesh* const Mesh = GUnrealEd->CurrentStaticMesh;
			const FString AddMesh = Mesh ? FString::Printf(TEXT("STATICMESH ADD NAME=%s SNAP=1"), Mesh->GetPathName()) : FString();
			Show(ICON_StaticMeshes, *FString::Printf(TEXT("Add Static Mesh: %s###addmesh"), Mesh ? Mesh->GetPathName() : TEXT("none is chosen")), *AddMesh, 0, Mesh != NULL);
			Show(ICON_Door, *FString::Printf(TEXT("Add Mover: %s\nRight click: the other kinds###addmover"), Mesh ? Mesh->GetPathName() : TEXT("no static mesh is chosen")), TEXT("BRUSH ADDMOVER"), 0, Mesh != NULL);
			if (Mesh && ImGui::IsItemClicked(ImGuiMouseButton_Right))
				ImGui::OpenPopup("movers");
			Show(ICON_Shield, "Add Antiportal", TEXT("BRUSH ADDANTIPORTAL"));
			if (Show(ICON_BoxModel, "Add Volume", NULL) || ImGui::IsItemClicked(ImGuiMouseButton_Right))
				ImGui::OpenPopup("volumes");
		}
		if (BeginTools("Misc"))
			for (const FToolButton& Entry : MiscButtons)
				Show(Entry.Icon, Entry.Hint, Entry.Command);
		if (BeginTools("Own"))
		{
			for (INT Index = 0; Index < UserButtons.Num(); ++Index)
			{
				FString Name = UserButtons(Index), Runs;
				const INT Sign = Name.InStr(TEXT("="));
				Runs = Sign >= 0 ? Name.Mid(Sign + 1) : Name;
				Name = Sign >= 0 ? Name.Left(Sign) : Name;
				ImGui::PushID(Index);
				Show(*Name.Left(2), *(Name + TEXT(": ") + Runs + TEXT("\nRight click: take it away")), *Runs);
				ImGui::PopID();
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
				{
					UserButtons.Remove(Index--);
					SaveToolSettings();
				}
			}
			if (Show(ICON_Plus, "Add a Button for a Command", NULL))
			{
				NewButton[0] = NewButtonCommand[0] = 0;
				ImGui::OpenPopup("own");
			}
		}

		ImGui::PopStyleVar(3);
		if (ImGui::BeginPopup("special"))
		{
			ShowSpecialBrush();
			ImGui::EndPopup();
		}
		FString Chosen;
		if (ImGui::BeginPopup("movers"))
		{
			Chosen = ShowClassList(AMover::StaticClass(), TEXT("BRUSH ADDMOVER"));
			ImGui::EndPopup();
		}
		if (ImGui::BeginPopup("volumes"))
		{
			Chosen = ShowClassList(AVolume::StaticClass(), TEXT("BRUSH ADDVOLUME"));
			ImGui::EndPopup();
		}
		if (Chosen.Len())
			Command = Chosen;
		if (ImGui::BeginPopup("own"))
		{
			ImGui::InputTextWithHint("##name", "Name", NewButton, sizeof(NewButton));
			ImGui::InputTextWithHint("##command", "Command, as in the log", NewButtonCommand, sizeof(NewButtonCommand));
			ImGui::BeginDisabled(!NewButton[0] || !NewButtonCommand[0]);
			if (ImGui::Button("Add"))
			{
				UserButtons.AddItem(FString(NewButton) + TEXT("=") + FString(NewButtonCommand));
				SaveToolSettings();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndDisabled();
			ImGui::EndPopup();
		}
		if (Command.Len())
			Run(*Command);
	}
	else
		ImGui::PopStyleVar(3);
	ImGui::End();
	unguard;
}
