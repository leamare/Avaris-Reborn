// The bar with the menus, the keys, and what belongs to the file of the map.
#include "EditorLog.h"
#include "EditorMenus.h"
#include "EditorWindow.h"
#include "imgui_internal.h"

static const TCHAR* const Question = TEXT("Save the map?");

// Commands that the menus have and the engine does not.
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
		MapWindows.BuildAll();
	else if (ParseCommand(&Command, TEXT("IMPORT")))
		AskFile(ParseCommand(&Command, TEXT("BRUSH")) ? FILE_ImportBrush : FILE_ImportMap);
	else if (ParseCommand(&Command, TEXT("EXPORT")))
		AskFile(ParseCommand(&Command, TEXT("BRUSH")) ? FILE_ExportBrush : FILE_ExportMap);
	else if (ParseCommand(&Command, TEXT("OPENBRUSH")))
		AskFile(FILE_OpenBrush);
	else if (ParseCommand(&Command, TEXT("SAVEBRUSH")))
		AskFile(FILE_SaveBrush);
	else if (ParseCommand(&Command, TEXT("RESTARTPARTICLES")))
		RestartParticles();
	else if (ParseCommand(&Command, TEXT("RESETSURFACES")))
		ResetSurfaces();
	else if (ParseCommand(&Command, TEXT("ALIGNSURFACES")))
	{
		static const struct { const TCHAR* Name; ESurfaceAlign Kind; } Kinds[] =
		{
			{ TEXT("DEFAULT"), SURFACE_Default }, { TEXT("PLANAR"), SURFACE_Planar }, { TEXT("WALLS"), SURFACE_Walls },
			{ TEXT("FLOOR"), SURFACE_Floor }, { TEXT("BOX"), SURFACE_Box }, { TEXT("FACE"), SURFACE_Face },
		};
		for (const auto& Entry : Kinds)
			if (ParseCommand(&Command, Entry.Name))
				AlignSurfaces(Entry.Kind);
	}
	else if (MapWindows.Open(Command))
		return;
	else if (ParseCommand(&Command, TEXT("PLAY")))
		SDL_DestroyProcess(PlayMap());
	else if (ParseCommand(&Command, TEXT("MAXIMIZE")))
		bMaximizedView = !bMaximizedView;
	else if (ParseCommand(&Command, TEXT("NEWVIEW")))
		OpenView();
	else if (ParseCommand(&Command, TEXT("CLOSEVIEWS")))
	{
		bMaximizedView = 0;
		for (FMapView& MapView : Views)
			MapView.bOpen = 0;
	}
	else if (ParseCommand(&Command, TEXT("LAYOUT")))
		WantedLayout = Clamp(appAtoi(Command), 0, (INT)ARRAY_COUNT(GLayoutNames) - 1);
	else if (ParseCommand(&Command, TEXT("BACKGROUND")))
	{
		if (ParseCommand(&Command, TEXT("CLEAR")))
			SetBackground(TEXT(""));
		else if (ParseCommand(&Command, TEXT("CENTER")))
			BackgroundFitting = BACK_Center;
		else if (ParseCommand(&Command, TEXT("TILE")))
			BackgroundFitting = BACK_Tile;
		else if (ParseCommand(&Command, TEXT("STRETCH")))
			BackgroundFitting = BACK_Stretch;
		else
			AskFile(FILE_Background);
	}
	else if (ParseCommand(&Command, TEXT("SHAPES")))
		Shapes.Open();
	else if (ParseCommand(&Command, TEXT("TERRAIN")))
		Terrains.Open();
	else if (ParseCommand(&Command, TEXT("MATINEE")))
		Scenes.Open();
	else if (ParseCommand(&Command, TEXT("MATERIAL")))
		Materials.Open(NULL);
	else if (ParseCommand(&Command, TEXT("PARTICLES")))
		Particles.Open();
	else if (ParseCommand(&Command, TEXT("SHAPE")))
		BuildShape(Command);
	else if (ParseCommand(&Command, TEXT("PROPERTIES")))
		ShowActorProperties();
	else if (ParseCommand(&Command, TEXT("LEVELPROPERTIES")))
	{
		bShowLevelProperties = 1;
		WantedFocus = TEXT("Level Properties");
	}
	else if (ParseCommand(&Command, TEXT("ASSETS")))
	{
		Assets.Open(Command);
		WantedFocus = TEXT("Assets");
	}
	else if (ParseCommand(&Command, TEXT("SCRIPTS")))
	{
		Scripts.bOpen = 1;
		WantedFocus = TEXT("Scripts");
	}
	else if (ParseCommand(&Command, TEXT("SCRIPT")))
	{
		// Of a class with this name, or of the selected actor.
		UClass* Class = NULL;
		const AActor* const Actor = GUnrealEd->GetFirstSelected();
		INT Line = 0;
		Parse(Command, TEXT("LINE="), Line);
		if (ParseObject<UClass>(Command, TEXT("CLASS="), Class, ANY_PACKAGE) || Actor)
			Scripts.Open(Class ? Class : Actor->GetClass(), Line - 1);
		else
			debugf(NAME_Warning, TEXT("There is no such class, and no actor is selected"));
	}
	else if (ParseCommand(&Command, TEXT("DEBUGGER")))
	{
		Debugger.bOpen = 1;
		WantedFocus = TEXT("Debugger");
		if (ParseCommand(&Command, TEXT("START")))
			Debugger.Start();
		else if (ParseCommand(&Command, TEXT("STOP")))
			Debugger.Stop();
	}
	else if (ParseCommand(&Command, TEXT("COMPILE")))
		Scripts.Compile(ParseCommand(&Command, TEXT("ALL")));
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

// The game runs beside the editor, with the map as it is now.
SDL_Process* FEditorWindow::PlayMap(const TArray<FString>& Options)
{
	guard(FEditorWindow::PlayMap);
	static const TCHAR* const Path = TEXT("../Maps/Autoplay.unr");
	{
		const FKeepChanged Keep;
		GUnrealEd->Exec(*FString::Printf(TEXT("MAP SAVE FILE=\"%s\""), Path));
	}
	if (!GFileManager->Exists(Path))
	{
		debugf(NAME_Error, TEXT("%s was not saved"), Path);
		return NULL;
	}
	for (const FMapView& MapView : Views)
		if (MapView.View->IsRealtime())
			MapView.View->Actor->ShowFlags &= ~SHOW_RealTime;
#ifdef _WIN32
	TArray<FString> Words;
	Words.AddItem(TEXT("Avaris.exe"));
#else
	TArray<FString> Words;
	Words.AddItem(TEXT("./Avaris"));
#endif
	Words.AddItem(TEXT("Autoplay.unr"));
	Words.AddItem(TEXT("-windowed"));
	// The same settings and folders.
	const TCHAR* Own = appCmdLine();
	for (FString Word; ParseToken(Own, Word, 0); )
		for (const TCHAR* const Kept : { TEXT("-INI="), TEXT("-USERINI="), TEXT("-NOHOMEDIR") })
			if (!appStrnicmp(*Word, Kept, appStrlen(Kept)))
				Words.AddItem(Word);
	for (INT Index = 0; Index < Options.Num(); ++Index)
		Words.AddItem(Options(Index));
	std::vector<const char*> Arguments;
	for (INT Index = 0; Index < Words.Num(); ++Index)
		Arguments.push_back(appToAnsi(*Words(Index)));
	Arguments.push_back(NULL);
	const SDL_PropertiesID Settings = SDL_CreateProperties();
	SDL_SetPointerProperty(Settings, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)Arguments.data());
	SDL_SetBooleanProperty(Settings, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
	SDL_Process* const Process = SDL_CreateProcessWithProperties(Settings);
	SDL_DestroyProperties(Settings);
	if (!Process)
		debugf(NAME_Error, TEXT("The game does not start: %s"), appFromAnsi(SDL_GetError()));
	return Process;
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
	if (ParseCommand(&Rest, TEXT("SCRIPT")) && ParseCommand(&Rest, TEXT("MAKE")))
	{
		Scripts.Compile(ParseCommand(&Rest, TEXT("ALL")));
		return;
	}
	Rest = Command;
	// Much of what these do is not noted by the objects.
	static const TCHAR* const Changing[] = { TEXT("BRUSH"), TEXT("BSP"), TEXT("LIGHT"), TEXT("PATHS"), TEXT("POLY"), TEXT("MAP REBUILD"), TEXT("MAP SENDTO"), TEXT("MAP SETBRUSH"), TEXT("MAP BRUSH"), TEXT("MAP SCALE"), TEXT("FLUID") };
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

// Variables of a class cannot change while there are objects of it, so the map goes into a file and comes back.
UBOOL FEditorWindow::RunWithoutMap(const std::function<UBOOL()>& Task)
{
	guard(FEditorWindow::RunWithoutMap);
	static const TCHAR* const Path = TEXT("../Maps/AutoScripts.unr");
	const UBOOL bChanged = GUnrealEd->IsChanged();
	GUnrealEd->Exec(*FString::Printf(TEXT("MAP SAVE FILE=\"%s\""), Path));
	if (!GFileManager->Exists(Path))
	{
		debugf(NAME_Error, TEXT("The map cannot be put away for this, %s was not saved"), Path);
		return 0;
	}
	TArray<FVector> Places;
	TArray<FRotator> Directions;
	for (const FMapView& MapView : Views)
	{
		Places.AddItem(MapView.View->Actor->Location);
		Directions.AddItem(MapView.View->Actor->Rotation);
	}
	ObjectWindows.clear();
	GUnrealEd->Exec(TEXT("MAP NEW"));
	const UBOOL bDone = Task();
	GUnrealEd->Exec(*FString::Printf(TEXT("MAP LOAD FILE=\"%s\""), Path));
	for (INT Index = 0; Index < NUM_VIEWS; ++Index)
	{
		Views[Index].View->Actor->Location = Places(Index);
		Views[Index].View->Actor->Rotation = Directions(Index);
	}
	GUnrealEd->SetChanged(bChanged);
	GFileManager->Delete(Path);
	return bDone;
	unguard;
}

void FEditorWindow::SaveMap(UBOOL bAskName)
{
	if (MapPath.Len() && !bAskName)
	{
		SaveMapTo(*MapPath);
		return;
	}
	AskFile(FILE_SaveMap);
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
			AskFile(FILE_OpenMap);
			break;
		case AFTER_Import:
			GUnrealEd->Exec(*FString::Printf(TEXT("MAP IMPORT FILE=\"%s\""), *WaitingPath), *GLog);
			SetMapPath(TEXT(""));
			GUnrealEd->SetChanged(1);
			break;
		case AFTER_Load:
			LoadMap(*WaitingPath);
			break;
		case AFTER_Exit:
			if (Scripts.HasUnsaved())
				bAskScripts = 1;
			else
				appRequestExit(0);
			break;
		default:
			break;
	}
	unguard;
}

void FEditorWindow::AskFile(EFileTask Task)
{
	static const struct { const TCHAR* Title; const TCHAR* Start; const TCHAR* Extensions; UBOOL bSave; } Kinds[NUM_FILE_TASKS] =
	{
		{},
		{ TEXT("Open Map"),		TEXT("../Maps/"),				TEXT("unr"), 0 },
		{ TEXT("Save Map"),		TEXT("../Maps/Untitled.unr"),	TEXT("unr"), 1 },
		{ TEXT("Import Map"),	TEXT("../Maps/"),				TEXT("t3d"), 0 },
		{ TEXT("Export Map"),	TEXT("../Maps/Untitled.t3d"),	TEXT("t3d;stl;obj"), 1 },
		{ TEXT("Open Brush"),	TEXT("../Maps/"),				TEXT("u3d"), 0 },
		{ TEXT("Save Brush"),	TEXT("../Maps/Untitled.u3d"),	TEXT("u3d"), 1 },
		{ TEXT("Import Brush"),	TEXT("../Maps/"),				TEXT("t3d;dxf;asc;ase"), 0 },
		{ TEXT("Export Brush"),	TEXT("../Maps/Brush.t3d"),		TEXT("t3d;obj"), 1 },
		{ TEXT("Picture Behind the Panels"),	TEXT("../"),	TEXT("bmp;tga;pcx;dds"), 0 },
	};
	FileTask = Task;
	const FString& Path = Task == FILE_OpenMap || Task == FILE_SaveMap ? MapPath : FilePaths[Task];
	FileDialog.Open(Kinds[Task].Title, Path.Len() ? *Path : Kinds[Task].Start, Kinds[Task].Extensions, Kinds[Task].bSave);
}

void FEditorWindow::UseFile(EFileTask Task, const FString& Path)
{
	guard(FEditorWindow::UseFile);
	FilePaths[Task] = Path;
	const auto Write = [&](const TCHAR* Command)
	{
		GUnrealEd->Exec(*FString::Printf(TEXT("%s FILE=\"%s\""), Command, *Path), *GLog);
		if (GFileManager->FileSize(*Path) > 0)
			debugf(TEXT("Wrote %s"), *Path);
		else
			debugf(NAME_Error, TEXT("%s was not written"), *Path);
	};
	switch (Task)
	{
		case FILE_OpenMap:
			LoadMap(*Path);
			break;
		case FILE_SaveMap:
			SaveMapTo(*Path);
			break;
		case FILE_ImportMap:
			MapWindows.AskMapImport(*Path, [this, Path](UBOOL bAdd) { ImportMap(Path, bAdd); });
			break;
		case FILE_ExportMap:
			GUnrealEd->Exec(TEXT("BRUSHCLIP DELETE"));
			GUnrealEd->Exec(TEXT("POLYGON DELETE"));
			Write(TEXT("MAP EXPORT"));
			break;
		case FILE_OpenBrush:
			GUnrealEd->Exec(*FString::Printf(TEXT("BRUSH LOAD FILE=\"%s\""), *Path), *GLog);
			GUnrealEd->RedrawLevel(GUnrealEd->Level);
			break;
		case FILE_SaveBrush:
			Write(TEXT("BRUSH SAVE"));
			break;
		case FILE_ImportBrush:
			MapWindows.AskBrushImport(*Path);
			break;
		case FILE_ExportBrush:
			Write(TEXT("BRUSH EXPORT"));
			break;
		case FILE_Background:
			SetBackground(Path);
			break;
		default:
			break;
	}
	unguard;
}

void FEditorWindow::ImportMap(const FString& Path, UBOOL bAdd)
{
	guard(FEditorWindow::ImportMap);
	if (bAdd)
	{
		GUnrealEd->Exec(*FString::Printf(TEXT("MAP IMPORTADD FILE=\"%s\""), *Path), *GLog);
		GUnrealEd->SetChanged(1);
		return;
	}
	WaitingPath = Path;
	Begin(AFTER_Import);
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

	static const TCHAR* const ScriptQuestion = TEXT("Save the scripts?");
	if (bAskScripts)
		ImGui::OpenPopup(ScriptQuestion);
	bAskScripts = 0;
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal(ScriptQuestion, NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
	{
		ImGui::TextUnformatted("There are scripts with changes that are not saved.");
		ImGui::Spacing();
		const ImVec2 Button(ImGui::GetFontSize() * 7.f, 0);
		const UBOOL bSave = ImGui::Button("Save All", Button);
		ImGui::SameLine();
		const UBOOL bDiscard = ImGui::Button("Discard", Button);
		ImGui::SameLine();
		if (ImGui::Button("Cancel", Button) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || bSave || bDiscard)
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		if (bSave)
			Later([this] { if (Scripts.SaveAll()) appRequestExit(0); });
		else if (bDiscard)
			appRequestExit(0);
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
	else
		Later([this, Task, Path] { UseFile(Task, Path); });
	unguard;
}

/*-----------------------------------------------------------------------------
	Menus.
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
			if ((Index < NUM_FIRST_VIEWS || Views[Index].bOpen) && ImGui::MenuItem(GViewNames[Index], NULL, Views[Index].bOpen != 0))
				Views[Index].bOpen = !Views[Index].bOpen;
		if (ImGui::MenuItem("New View"))
			Command = TEXT("EDITOR NEWVIEW");
		if (ImGui::MenuItem("Close All Views"))
			Command = TEXT("EDITOR CLOSEVIEWS");
		if (ImGui::BeginMenu("Layout"))
		{
			static const TCHAR* const Commands[] = { TEXT("EDITOR LAYOUT 0"), TEXT("EDITOR LAYOUT 1"), TEXT("EDITOR LAYOUT 2"), TEXT("EDITOR LAYOUT 3") };
			for (INT Index = 0; Index < ARRAY_COUNT(GLayoutNames); ++Index)
				if (ImGui::MenuItem(GLayoutNames[Index]))
					Command = Commands[Index];
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("Picture Behind the Panels"))
		{
			if (ImGui::MenuItem("Open..."))
				Command = TEXT("EDITOR BACKGROUND");
			if (ImGui::MenuItem("Clear", NULL, false, Background != NULL))
				Command = TEXT("EDITOR BACKGROUND CLEAR");
			ImGui::Separator();
			if (ImGui::MenuItem("Center", NULL, BackgroundFitting == BACK_Center))
				Command = TEXT("EDITOR BACKGROUND CENTER");
			if (ImGui::MenuItem("Tile", NULL, BackgroundFitting == BACK_Tile))
				Command = TEXT("EDITOR BACKGROUND TILE");
			if (ImGui::MenuItem("Stretch", NULL, BackgroundFitting == BACK_Stretch))
				Command = TEXT("EDITOR BACKGROUND STRETCH");
			ImGui::EndMenu();
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Scripts", NULL, Scripts.bOpen != 0))
			Scripts.bOpen = !Scripts.bOpen;
		if (ImGui::MenuItem("Debugger", NULL, Debugger.bOpen != 0))
			Debugger.bOpen = !Debugger.bOpen;
		if (ImGui::MenuItem("Log", NULL, bShowLog != 0))
			bShowLog = !bShowLog;
		ImGui::Separator();
		if (ImGui::MenuItem("Modern Camera Controls (WASD)", NULL, bModernControls != 0))
			bModernControls = !bModernControls;
		ImGui::SetItemTooltip("While the right button is held in a 3D view: W A S D fly, Space goes up, Ctrl down, Shift is faster.\n"
			"These keys do nothing else meanwhile. \n"
			"Ctrl drags with the right button (actors, terrain painting, the rotate, scale, texture, vertex and face modes) need Ctrl+Alt instead.");
		if (const TCHAR* const Chosen = ShowMenu(GViewMenu))
			Command = Chosen;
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
	Show("Tools", GToolsMenu, Nothing, Nothing);
	if (ImGui::BeginMenu("Help"))
	{
		if (ImGui::MenuItem("Editor and Mods"))
			bShowHelp = 1;
		ImGui::EndMenu();
	}
	ImGui::EndMainMenuBar();
	if (Command)
		Run(Command);
	unguard;
}

// The keys come from the events themselves. ImGui can spread a short press over two frames and lose Ctrl in between.
void FEditorWindow::HandleShortcut(ImGuiKeyChord Keys)
{
	// The keys that fly the camera do nothing else meanwhile.
	if (IsFlying())
		return;
	if (!Captured && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) && (Debugger.Key(Keys) || Scripts.Key(Keys) || Shapes.Key(Keys)))
		return;
	const INT Key = Keys & ~ImGuiMod_Mask_;
	const UBOOL bTyping = (ImGui::GetIO().WantTextInput || TypingFrames > 0) && !(Key >= ImGuiKey_F1 && Key <= ImGuiKey_F12);
	if (bTyping || Captured || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
		return;
	if (const TCHAR* const Command = FindShortcut(Keys))
		Run(Command);
	else
		HandleViewKey(Keys);
}
