// The bar with the menus, the toolbar, the keys, and what belongs to the file of the map.
#include "EditorLog.h"
#include "EditorMenus.h"
#include "EditorWindow.h"
#include "imgui_internal.h"

static const TCHAR* const Question = TEXT("Save the map?");

// Commands that the menus have and the engine does not.
// The scripts of these make the builder brush. They live as long as the editor and keep their sizes.
static TArray<UBrushBuilder*> GetShapes()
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

static void BuildShape(const TCHAR* Name)
{
	const TArray<UBrushBuilder*> Shapes = GetShapes();
	for (INT Index = 0; Index < Shapes.Num(); ++Index)
		if (!appStricmp(Shapes(Index)->GetClass()->GetName(), Name))
		{
			Shapes(Index)->eventBuild();
			return;
		}
	debugf(NAME_Warning, TEXT("No builder has the name %s"), Name);
}

void FEditorWindow::RunOwn(const TCHAR* Command)
{
	guard(FEditorWindow::RunOwn);
	if (ParseCommand(&Command, TEXT("NEW")))
		Begin(AFTER_New);
	else if (ParseCommand(&Command, TEXT("OPEN")))
		Begin(AFTER_Open);
	else if (ParseCommand(&Command, TEXT("SAVE")))
		SaveMap(0);
	else if (ParseCommand(&Command, TEXT("SAVEAS")))
		SaveMap(1);
	else if (ParseCommand(&Command, TEXT("BUILDALL")))
		for (const TCHAR* const Step : { TEXT("MAP REBUILD"), TEXT("BSP REBUILD"), TEXT("LIGHT APPLY"), TEXT("PATHS DEFINE") })
			Execute(Step);
	else if (ParseCommand(&Command, TEXT("SHAPE")))
		BuildShape(Command);
	else if (ParseCommand(&Command, TEXT("PROPERTIES")))
		ShowActorProperties();
	else if (ParseCommand(&Command, TEXT("LEVELPROPERTIES")))
	{
		bShowLevelProperties = 1;
		WantedFocus = TEXT("Level Properties");
	}
	else if (ParseCommand(&Command, TEXT("OPTIONS")))
	{
		bShowPreferences = 1;
		WantedFocus = TEXT("Advanced Options");
	}
	else if (ParseCommand(&Command, TEXT("DEFAULTS")))
	{
		// Of a class with this name, or of the selected actor.
		UClass* Class = NULL;
		if (ParseObject<UClass>(Command, TEXT("CLASS="), Class, ANY_PACKAGE))
			ShowClassDefaults(Class);
		else if (const AActor* const Actor = GUnrealEd->GetFirstSelected())
			ShowClassDefaults(Actor->GetClass());
	}
	else if (ParseCommand(&Command, TEXT("BRUSH")))
	{
		// Of the brushes in the map. The next build of the geometry sees it.
		if (ParseCommand(&Command, TEXT("ADDITIVE")))
			Execute(*FString::Printf(TEXT("MAP SETBRUSH CSGOPER=%i"), CSG_Add));
		else if (ParseCommand(&Command, TEXT("SUBTRACTIVE")))
			Execute(*FString::Printf(TEXT("MAP SETBRUSH CSGOPER=%i"), CSG_Subtract));
		else
		{
			const INT Flags = ParseCommand(&Command, TEXT("SEMISOLID")) ? PF_Semisolid : ParseCommand(&Command, TEXT("NONSOLID")) ? PF_NotSolid : 0;
			Execute(*FString::Printf(TEXT("MAP SETBRUSH CLEARFLAGS=%i SETFLAGS=%i"), PF_Semisolid | PF_NotSolid, Flags));
		}
	}
	unguard;
}

// Steps that only select something do not count.
static UBOOL IsSelection(const FString& Step)
{
	return Step.InStr(TEXT("Select")) != INDEX_NONE || Step.InStr(TEXT("Clicking")) != INDEX_NONE;
}

void FEditorWindow::Execute(const TCHAR* Command)
{
	guard(FEditorWindow::Execute);
	const TCHAR* Rest = Command;
	if (ParseCommand(&Rest, TEXT("EDITOR")))
	{
		RunOwn(Rest);
		return;
	}
	// Much of what these do is not noted by the objects.
	static const TCHAR* const Changing[] = { TEXT("BRUSH"), TEXT("BSP"), TEXT("LIGHT"), TEXT("PATHS"), TEXT("POLY"), TEXT("MAP REBUILD"), TEXT("MAP SENDTO"), TEXT("MAP SETBRUSH"), TEXT("MAP BRUSH") };
	UBOOL bChanges = 0;
	FString Step;
	if (ParseCommand(&Rest, TEXT("TRANSACTION")))
		bChanges = (ParseCommand(&Rest, TEXT("UNDO")) ? GUnrealEd->Trans->CanUndo(&Step) : GUnrealEd->Trans->CanRedo(&Step)) && !IsSelection(Step);
	else if (appStrnicmp(Command, TEXT("POLY SELECT"), 11))
		for (const TCHAR* const Word : Changing)
			bChanges |= !appStrnicmp(Command, Word, appStrlen(Word));
	if (!GUnrealEd->Exec(Command, *GLog))
		debugf(NAME_Warning, TEXT("This command did nothing: %s"), Command);
	if (bChanges)
		GUnrealEd->SetChanged(1);
	unguard;
}

/*-----------------------------------------------------------------------------
	The file of the map.
-----------------------------------------------------------------------------*/

void FEditorWindow::SetMapPath(const TCHAR* Path)
{
	MapPath = Path;
	if (MapPath.Len())
	{
		RecentMaps.RemoveItem(MapPath);
		RecentMaps.InsertZeroed(0);
		RecentMaps(0) = MapPath;
		if (RecentMaps.Num() > 8)
			RecentMaps.Remove(8, RecentMaps.Num() - 8);
		SaveSettings();
	}
	UpdateTitle();
}

void FEditorWindow::LoadMap(const TCHAR* Path)
{
	guard(FEditorWindow::LoadMap);
	if (!GFileManager->Exists(Path))
	{
		debugf(NAME_Warning, TEXT("There is no map %s"), Path);
		RecentMaps.RemoveItem(Path);
		return;
	}
	const DOUBLE Start = appSeconds();
	GUnrealEd->Exec(*FString::Printf(TEXT("MAP LOAD FILE=\"%s\""), Path));
	GUnrealEd->SetChanged(0);
	SetMapPath(Path);
	debugf(TEXT("Loaded %s in %.1f seconds"), Path, appSeconds() - Start);
	unguard;
}

void FEditorWindow::SaveMapTo(const TCHAR* Path)
{
	guard(FEditorWindow::SaveMapTo);
	GUnrealEd->Exec(*FString::Printf(TEXT("MAP SAVE FILE=\"%s\""), Path));
	if (!GFileManager->Exists(Path))
	{
		debugf(NAME_Error, TEXT("%s was not saved"), Path);
		AfterSaving = AFTER_Nothing;
		return;
	}
	GUnrealEd->SetChanged(0);
	SetMapPath(Path);
	Continue();
	unguard;
}

void FEditorWindow::SaveMap(UBOOL bAskName)
{
	if (MapPath.Len() && !bAskName)
	{
		SaveMapTo(*MapPath);
		return;
	}
	FileTask = FILE_SaveMap;
	FileDialog.Open(TEXT("Save Map"), MapPath.Len() ? *MapPath : TEXT("../Maps/Untitled.unr"), TEXT("unr"), 1);
}

// Does something that replaces the map, as soon as its changes may go.
void FEditorWindow::Begin(EAfterSaving Task)
{
	AfterSaving = Task;
	if (GUnrealEd->IsChanged())
		bAskSaving = 1;
	else
		Continue();
}

void FEditorWindow::Continue()
{
	guard(FEditorWindow::Continue);
	const EAfterSaving Task = AfterSaving;
	AfterSaving = AFTER_Nothing;
	switch (Task)
	{
		case AFTER_New:
			GUnrealEd->Exec(TEXT("MAP NEW"));
			for (const FMapView& MapView : Views)
			{
				MapView.View->Actor->Location = FVector(-500, -300, 300);
				MapView.View->Actor->Rotation = FRotator(0, 0, 0);
			}
			GUnrealEd->SetChanged(0);
			SetMapPath(TEXT(""));
			break;
		case AFTER_Open:
			FileTask = FILE_OpenMap;
			FileDialog.Open(TEXT("Open Map"), MapPath.Len() ? *MapPath : TEXT("../Maps/"), TEXT("unr"), 0);
			break;
		case AFTER_Load:
			LoadMap(*WaitingPath);
			break;
		case AFTER_Exit:
			appRequestExit(0);
			break;
		default:
			break;
	}
	unguard;
}

void FEditorWindow::ShowFileWindows()
{
	guard(FEditorWindow::ShowFileWindows);
	if (bAskSaving)
		ImGui::OpenPopup(Question);
	bAskSaving = 0;
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal(Question, NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
	{
		ImGui::Text("%s has changes that are not saved.", MapPath.Len() ? *MapPath : "The new map");
		ImGui::Spacing();
		const ImVec2 Button(ImGui::GetFontSize() * 7.f, 0);
		const UBOOL bSave = ImGui::Button("Save", Button);
		ImGui::SameLine();
		const UBOOL bDiscard = ImGui::Button("Discard", Button);
		ImGui::SameLine();
		const UBOOL bCancel = ImGui::Button("Cancel", Button) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
		if (bSave || bDiscard || bCancel)
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		if (bSave)
			Later([this] { SaveMap(0); });
		else if (bDiscard)
			Later([this] { Continue(); });
		else if (bCancel)
			AfterSaving = AFTER_Nothing;
	}

	if (FileTask == FILE_None)
		return;
	FString Path;
	const FFileDialog::EResult Result = FileDialog.Show(Path);
	if (Result == FFileDialog::Nothing)
		return;
	const EFileTask Task = FileTask;
	FileTask = FILE_None;
	if (Result == FFileDialog::Cancelled)
		AfterSaving = AFTER_Nothing;
	else if (Task == FILE_OpenMap)
		Later([this, Path] { LoadMap(*Path); });
	else
		Later([this, Path] { SaveMapTo(*Path); });
	unguard;
}

/*-----------------------------------------------------------------------------
	Menus and toolbar.
-----------------------------------------------------------------------------*/

void FEditorWindow::ShowMenuBar()
{
	guard(FEditorWindow::ShowMenuBar);
	if (!ImGui::BeginMainMenuBar())
		return;
	const TCHAR* Command = NULL;
	const auto Show = [&](const char* Name, const FMenuTable& Menu, auto Before, auto After)
	{
		if (!ImGui::BeginMenu(Name))
			return;
		Before();
		if (const TCHAR* const Chosen = ShowMenu(Menu))
			Command = Chosen;
		After();
		ImGui::EndMenu();
	};
	const auto Nothing = [] {};
	Show("File", GFileMenu, Nothing, [&]
	{
		ImGui::Separator();
		if (ImGui::BeginMenu("Recent Maps", RecentMaps.Num() > 0))
		{
			for (INT Index = 0; Index < RecentMaps.Num(); ++Index)
				if (ImGui::MenuItem(*RecentMaps(Index)))
				{
					WaitingPath = RecentMaps(Index);
					Later([this] { Begin(AFTER_Load); });
					break;
				}
			ImGui::EndMenu();
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Exit"))
			Later([this] { Begin(AFTER_Exit); });
	});
	Show("Edit", GEditMenu, [&]
	{
		FString Step;
		const UBOOL bUndo = GUnrealEd->Trans->CanUndo(&Step);
		if (ImGui::MenuItem(bUndo ? *(FString(TEXT("Undo ")) + Step + TEXT("###undo")) : "Undo###undo", "Ctrl+Z", false, bUndo))
			Command = TEXT("TRANSACTION UNDO");
		const UBOOL bRedo = GUnrealEd->Trans->CanRedo(&Step);
		if (ImGui::MenuItem(bRedo ? *(FString(TEXT("Redo ")) + Step + TEXT("###redo")) : "Redo###redo", "Ctrl+Y", false, bRedo))
			Command = TEXT("TRANSACTION REDO");
		ImGui::Separator();
	}, Nothing);
	if (ImGui::BeginMenu("View"))
	{
		for (INT Index = 0; Index < NUM_VIEWS; ++Index)
			if (ImGui::MenuItem(GViewNames[Index], NULL, Views[Index].bOpen != 0))
				Views[Index].bOpen = !Views[Index].bOpen;
		ImGui::Separator();
		if (ImGui::MenuItem("Log", NULL, bShowLog != 0))
			bShowLog = !bShowLog;
		ImGui::Separator();
		if (const TCHAR* const Chosen = ShowMenu(GViewMenu))
			Command = Chosen;
		ImGui::Separator();
		if (ImGui::MenuItem("Reset the Layout"))
			bResetLayout = 1;
		ImGui::EndMenu();
	}
	FString Shape;
	Show("Brush", GBrushMenu, [&]
	{
		if (!ImGui::BeginMenu("Shape"))
			return;
		const TArray<UBrushBuilder*> Shapes = GetShapes();
		for (INT Index = 0; Index < Shapes.Num(); ++Index)
			if (ImGui::MenuItem(*Shapes(Index)->ToolTip))
				Shape = FString(TEXT("EDITOR SHAPE ")) + Shapes(Index)->GetClass()->GetName();
		ImGui::EndMenu();
	}, Nothing);
	if (Shape.Len())
		Command = *Shape;
	Show("Build", GBuildMenu, Nothing, Nothing);
	ImGui::EndMainMenuBar();
	if (Command)
		Run(Command);
	unguard;
}

static UBOOL ShowToggle(const char* Label, UBOOL bOn, const char* Help)
{
	if (bOn)
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
	const UBOOL bPressed = ImGui::Button(Label);
	if (bOn)
		ImGui::PopStyleColor();
	ImGui::SetItemTooltip("%s", Help);
	return bPressed;
}

static void ShowGap()
{
	ImGui::SameLine(0.f, ImGui::GetFontSize() * 1.2f);
}

void FEditorWindow::ShowToolbar()
{
	guard(FEditorWindow::ShowToolbar);
	const FLOAT Height = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 1.2f;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, ImGui::GetStyle().WindowPadding.y * 0.6f));
	const bool bShown = ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up, Height,
		ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNavFocus);
	ImGui::PopStyleVar();
	if (bShown)
	{
		const TCHAR* Command = NULL;
		const auto Show = [&](const char* Label, const TCHAR* Runs, bool bEnabled = true)
		{
			ImGui::BeginDisabled(!bEnabled);
			if (ImGui::Button(Label))
				Command = Runs;
			ImGui::EndDisabled();
		};
		Show("New", TEXT("EDITOR NEW"));
		ImGui::SameLine();
		Show("Open", TEXT("EDITOR OPEN"));
		ImGui::SameLine();
		Show("Save", TEXT("EDITOR SAVE"));
		ShowGap();
		Show("Undo", TEXT("TRANSACTION UNDO"), GUnrealEd->Trans->CanUndo() != 0);
		ImGui::SameLine();
		Show("Redo", TEXT("TRANSACTION REDO"), GUnrealEd->Trans->CanRedo() != 0);
		ShowGap();

		FEditorConstraints& Grid = GUnrealEd->Constraints;
		const FLOAT Width = ImGui::GetFontSize() * 5.5f;
		if (ShowToggle("Grid", Grid.GridEnabled, "Actors move from point to point of the grid"))
			Command = Grid.GridEnabled ? TEXT("MODE GRID=0") : TEXT("MODE GRID=1");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(Width);
		FString Choice;
		if (ImGui::BeginCombo("##grid", *FString::Printf(TEXT("%g"), Grid.GridSize.X)))
		{
			for (INT Size = 1; Size <= 4096; Size *= 2)
				if (ImGui::Selectable(*FString::Printf(TEXT("%i"), Size), Grid.GridSize.X == Size))
					Choice = FString::Printf(TEXT("MAP GRID X=%i Y=%i Z=%i"), Size, Size, Size);
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		if (ShowToggle("Angles", Grid.RotGridEnabled, "Actors turn in steps"))
			Command = Grid.RotGridEnabled ? TEXT("MODE ROTGRID=0") : TEXT("MODE ROTGRID=1");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(Width);
		const auto GetDegrees = [](INT Angle) { return FString::Printf(TEXT("%.3g\xc2\xb0"), Angle * 360.f / 65536.f); };
		if (ImGui::BeginCombo("##angles", *GetDegrees(Grid.RotGridSize.Yaw)))
		{
			for (INT Angle = 256; Angle <= 16384; Angle *= 2)
				if (ImGui::Selectable(*GetDegrees(Angle), Grid.RotGridSize.Yaw == Angle))
					Choice = FString::Printf(TEXT("MAP ROTGRID PITCH=%i YAW=%i ROLL=%i"), Angle / 256, Angle / 256, Angle / 256);
			ImGui::EndCombo();
		}
		ShowGap();
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Speed");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(Width);
		FLOAT& Speed = GUnrealEd->MovementSpeed;
		if (ImGui::SliderFloat("##speed", &Speed, 1.f, 64.f, "%.0f", ImGuiSliderFlags_Logarithmic))
			Speed = Clamp(Speed, 0.25f, 256.f);
		ImGui::SetItemTooltip("How fast the mouse moves cameras and actors");
		ShowGap();
		if (ShowToggle("Lock Selection", GTools.bSelectionLocked, "Clicks do not change what is selected"))
			Command = GTools.bSelectionLocked ? TEXT("MODE SELECTIONLOCK=0") : TEXT("MODE SELECTIONLOCK=1");
		if (Command)
			Run(Command);
		else if (Choice.Len())
			Run(*Choice);
	}
	ImGui::End();
	unguard;
}

// The keys come from the events themselves. ImGui can spread a short press over two frames and lose Ctrl in between.
void FEditorWindow::HandleShortcut(ImGuiKeyChord Keys)
{
	const INT Key = Keys & ~ImGuiMod_Mask_;
	const UBOOL bTyping = (ImGui::GetIO().WantTextInput || TypingFrames > 0) && !(Key >= ImGuiKey_F1 && Key <= ImGuiKey_F12);
	if (bTyping || Captured || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
		return;
	if (const TCHAR* const Command = FindShortcut(Keys))
		Run(Command);
	else
		HandleViewKey(Keys);
}
