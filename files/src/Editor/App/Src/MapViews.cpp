// The panels with views of the map, and what the mouse and the keys do in them.
#include "EditorMenus.h"
#include "EditorWindow.h"
#include "GuiDrawing.h"
#include "imgui_internal.h"

const TCHAR* const GViewNames[FEditorWindow::NUM_VIEWS] = { TEXT("Top"), TEXT("Front"), TEXT("Perspective"), TEXT("Side"),
	TEXT("View 5"), TEXT("View 6"), TEXT("View 7"), TEXT("View 8") };

static const INT StartModes[FEditorWindow::NUM_VIEWS] = { REN_OrthXY, REN_OrthXZ, REN_DynLight, REN_OrthYZ, REN_DynLight, REN_DynLight, REN_DynLight, REN_DynLight };

const TCHAR* const GLayoutNames[4] = { TEXT("Four Views"), TEXT("Large View Below"), TEXT("Large View on the Left"), TEXT("Two Views") };

static const DWORD UsualFlags = SHOW_Frame | SHOW_MovingBrushes | SHOW_Volumes | SHOW_Actors | SHOW_Brush | SHOW_StaticMeshes | SHOW_Terrain | SHOW_Backdrop
	| SHOW_SelectionHighlight | SHOW_Coronas | SHOW_Particles | SHOW_BSP | SHOW_FluidSurfaces | SHOW_Projectors;

// With the keys of the old editor, together with Alt.
static const struct FViewMode
{
	INT				Mode;
	const char*		Name;
	ImGuiKey		Key;
} ViewModes[] =
{
	{ REN_OrthXY,			"Top",					ImGuiKey_7 },
	{ REN_OrthXZ,			"Front",				ImGuiKey_8 },
	{ REN_OrthYZ,			"Side",					ImGuiKey_9 },
	{ REN_Wire,				"Wireframe",			ImGuiKey_1 },
	{ REN_Zones,			"Zones and Portals",	ImGuiKey_2 },
	{ REN_Polys,			"Texture Usage",		ImGuiKey_3 },
	{ REN_PolyCuts,			"BSP Cuts",				ImGuiKey_4 },
	{ REN_DynLight,			"Dynamic Lighting",		ImGuiKey_5 },
	{ REN_PlainTex,			"Textured",				ImGuiKey_6 },
	{ REN_LightingOnly,		"Lighting Only",		ImGuiKey_0 },
	{ REN_DepthComplexity,	"Depth Complexity",		ImGuiKey_None },
};

static const struct FViewFlag
{
	DWORD			Flag;
	const char*		Name;
	ImGuiKey		Key;
} ViewFlags[] =
{
	{ SHOW_Actors,				"Actors",				ImGuiKey_H },
	{ SHOW_ActorIcons,			"Actors as Icons",		ImGuiKey_None },
	{ SHOW_ActorRadii,			"Radii",				ImGuiKey_None },
	{ SHOW_ActorInfo,			"Actor Info",			ImGuiKey_None },
	{ SHOW_Brush,				"Builder Brush",		ImGuiKey_B },
	{ SHOW_MovingBrushes,		"Moving Brushes",		ImGuiKey_None },
	{ SHOW_Volumes,				"Volumes",				ImGuiKey_O },
	{ SHOW_BSP,					"BSP",					ImGuiKey_None },
	{ SHOW_StaticMeshes,		"Static Meshes",		ImGuiKey_W },
	{ SHOW_Terrain,				"Terrain",				ImGuiKey_T },
	{ SHOW_FluidSurfaces,		"Fluids",				ImGuiKey_None },
	{ SHOW_Particles,			"Particles",			ImGuiKey_None },
	{ SHOW_Projectors,			"Projectors",			ImGuiKey_None },
	{ SHOW_Coronas,				"Coronas",				ImGuiKey_None },
	{ SHOW_Backdrop,			"Sky",					ImGuiKey_K },
	{ SHOW_DistanceFog,			"Distance Fog",			ImGuiKey_F },
	{ SHOW_Paths,				"Paths",				ImGuiKey_None },
	{ SHOW_EventLines,			"Event Lines",			ImGuiKey_E },
	{ (DWORD)SHOW_Collision,			"Collision",			ImGuiKey_None },
	{ SHOW_SelectionHighlight,	"Selection Highlight",	ImGuiKey_S },
	{ SHOW_Coords,				"Axes",					ImGuiKey_None },
	{ SHOW_Frame,				"World Bounds",			ImGuiKey_None },
};

static void SetRealtime(USDLViewport* View, UBOOL bRealtime)
{
	if (bRealtime)
	{
		View->Actor->ShowFlags |= SHOW_RealTime;
		GUnrealEd->Client->MakeCurrent(View);
	}
	else
		View->Actor->ShowFlags &= ~SHOW_RealTime;
}

void FEditorWindow::OpenViews()
{
	guard(FEditorWindow::OpenViews);
	for (INT Index = 0; Index < NUM_VIEWS; ++Index)
	{
		FMapView& MapView = Views[Index];
		USDLViewport* const View = MapView.View = CastChecked<USDLViewport>(GUnrealEd->Client->NewViewport(*FString::Printf(TEXT("MapView%i"), Index)));
		GUnrealEd->Level->SpawnViewActor(View);
		INT Mode = StartModes[Index], Flags = UsualFlags;
		GConfig->GetInt(TEXT("AvarisEditor"), *FString::Printf(TEXT("View%iMode"), Index), Mode);
		GConfig->GetInt(TEXT("AvarisEditor"), *FString::Printf(TEXT("View%iShow"), Index), Flags);
		UBOOL bOpen = Index < NUM_FIRST_VIEWS;
		GConfig->GetBool(TEXT("AvarisEditor"), *FString::Printf(TEXT("View%iOpen"), Index), bOpen);
		MapView.bOpen = bOpen;
		View->Actor->RendMap = Mode;
		View->Actor->ShowFlags = Flags & ~(SHOW_PlayerCtrl | SHOW_RealTime);
		View->Actor->OrthoZoom = 40000.f;
		View->Actor->FovAngle = View->Actor->DesiredFOV = 90.f;
		View->Input->Init(View);
		View->OpenWindow(0, 0, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE);
	}
	GUnrealEd->Client->MakeCurrent(Views[LastView].View);
	unguard;
}

void FEditorWindow::OpenView()
{
	guard(FEditorWindow::OpenView);
	for (INT Step = 0; Step < NUM_VIEWS; ++Step)
	{
		// The further ones come first, they have no place of their own.
		const INT Index = (Step + NUM_FIRST_VIEWS) % NUM_VIEWS;
		if (Views[Index].bOpen)
			continue;
		const APlayerController* const From = Views[LastView].View->Actor;
		APlayerController* const To = Views[Index].View->Actor;
		To->RendMap = From->RendMap;
		To->ShowFlags = From->ShowFlags & ~SHOW_RealTime;
		To->Location = From->Location;
		To->Rotation = From->Rotation;
		To->OrthoZoom = From->OrthoZoom;
		Views[Index].bOpen = 1;
		bMaximizedView = 0;
		LastView = Index;
		GUnrealEd->Client->MakeCurrent(Views[Index].View);
		WantedFocus = GViewNames[Index];
		return;
	}
	debugf(NAME_Warning, TEXT("All %i views are open already"), NUM_VIEWS);
	unguard;
}

void FEditorWindow::ArrangeViews(INT Layout, ImGuiID Place)
{
	guard(FEditorWindow::ArrangeViews);
	ImGuiID Places[NUM_FIRST_VIEWS] = {};
	ImGuiID &Top = Places[0], &Front = Places[1], &Large = Places[2], &Side = Places[3];
	switch (Layout)
	{
		case 1:
		{
			ImGuiID Above = 0;
			ImGui::DockBuilderSplitNode(Place, ImGuiDir_Up, 0.4f, &Above, &Large);
			ImGui::DockBuilderSplitNode(Above, ImGuiDir_Left, 0.4f, &Top, &Above);
			ImGui::DockBuilderSplitNode(Above, ImGuiDir_Left, 0.5f, &Front, &Side);
			break;
		}
		case 2:
		{
			ImGuiID Beside = 0;
			ImGui::DockBuilderSplitNode(Place, ImGuiDir_Left, 0.7f, &Large, &Beside);
			ImGui::DockBuilderSplitNode(Beside, ImGuiDir_Up, 0.4f, &Top, &Beside);
			ImGui::DockBuilderSplitNode(Beside, ImGuiDir_Up, 0.5f, &Front, &Side);
			break;
		}
		case 3:
			ImGui::DockBuilderSplitNode(Place, ImGuiDir_Up, 0.4f, &Top, &Large);
			break;
		default:
		{
			ImGuiID Left = 0, Right = 0;
			ImGui::DockBuilderSplitNode(Place, ImGuiDir_Left, 0.5f, &Left, &Right);
			ImGui::DockBuilderSplitNode(Left, ImGuiDir_Up, 0.5f, &Top, &Large);
			ImGui::DockBuilderSplitNode(Right, ImGuiDir_Up, 0.5f, &Front, &Side);
			break;
		}
	}
	for (INT Index = 0; Index < NUM_VIEWS; ++Index)
	{
		FMapView& MapView = Views[Index];
		const ImGuiID Own = Index < NUM_FIRST_VIEWS ? Places[Index] : 0;
		MapView.bOpen = Own != 0;
		if (!Own)
			continue;
		ImGui::DockBuilderDockWindow(GViewNames[Index], Own);
		MapView.View->Actor->RendMap = StartModes[Index];
	}
	LastView = 2;
	unguard;
}

// Hides the pointer, so that the mouse can go on and on.
void FEditorWindow::Capture(USDLViewport* View)
{
	if (Captured == View)
		return;
	Captured = View;
	SDL_SetWindowRelativeMouseMode(Host->Window, View != NULL);
}

static DWORD GetModifiers()
{
	const ImGuiIO& IO = ImGui::GetIO();
	return (IO.KeyCtrl ? MOUSE_Ctrl : 0) | (IO.KeyShift ? MOUSE_Shift : 0) | (IO.KeyAlt ? MOUSE_Alt : 0);
}

UBOOL FEditorWindow::IsFlying(const FMapView& MapView) const
{
	const ImGuiIO& IO = ImGui::GetIO();
	// Ctrl+Alt is left for moving actors.
	return bModernControls && MapView.bVisible && MapView.Buttons == MOUSE_Right && !MapView.View->IsOrtho() && !(IO.KeyCtrl && IO.KeyAlt);
}

UBOOL FEditorWindow::IsFlying() const
{
	for (const FMapView& MapView : Views)
		if (IsFlying(MapView))
			return 1;
	return 0;
}

void FEditorWindow::Fly(FMapView& MapView)
{
	guard(FEditorWindow::Fly);
	if (!IsFlying(MapView) || !MapView.View->Actor)
		return;
	const ImGuiIO& IO = ImGui::GetIO();
	FRotator Rotation = MapView.View->Actor->Rotation;
	FVector Way = Rotation.Vector() * (FLOAT)(ImGui::IsKeyDown(ImGuiKey_W) - ImGui::IsKeyDown(ImGuiKey_S))
		+ (GMath.UnitCoords / FRotator(0, Rotation.Yaw, 0)).YAxis * (FLOAT)(ImGui::IsKeyDown(ImGuiKey_D) - ImGui::IsKeyDown(ImGuiKey_A));
	Way.Z += (FLOAT)(ImGui::IsKeyDown(ImGuiKey_Space) - IO.KeyCtrl);
	if (Way.IsZero())
		return;
	// Units in a second at the slowest camera speed.
	const FLOAT Speed = 256.f * GUnrealEd->MovementSpeed * (IO.KeyShift ? 3.f : 1.f);
	GUnrealEd->Fly(MapView.View, Way.SafeNormal() * (Speed * Min(IO.DeltaTime, 0.1f)));
	unguard;
}

void FEditorWindow::HandleMouse(FMapView& MapView, const ImVec2& Corner, UBOOL bHovered)
{
	guard(FEditorWindow::HandleMouse);
	static const DWORD Flags[] = { MOUSE_Left, MOUSE_Right, MOUSE_Middle }, Doubles[] = { MOUSE_LeftDouble, MOUSE_RightDouble, MOUSE_MiddleDouble };
	USDLViewport* const View = MapView.View;
	const ImGuiIO& IO = ImGui::GetIO();
	const FLOAT X = (IO.MousePos.x - Corner.x) * IO.DisplayFramebufferScale.x, Y = (IO.MousePos.y - Corner.y) * IO.DisplayFramebufferScale.y;
	View->MouseClientPos = FVector(X, Y, 0);
	// Ctrl and Shift steer the flight, so they do not turn the drag into one of actors.
	const auto Modifiers = [&]() -> DWORD { return IsFlying(MapView) ? GetModifiers() & ~(MOUSE_Ctrl | MOUSE_Shift) : GetModifiers(); };

	for (INT Button = 0; Button < ARRAY_COUNT(Flags); ++Button)
	{
		if (!ImGui::IsMouseClicked(Button) || !(bHovered || MapView.Buttons))
			continue;
		const DWORD First = MapView.Buttons ? 0 : MOUSE_FirstHit;
		if (First)
		{
			LastView = &MapView - Views;
			GUnrealEd->Client->MakeCurrent(View);
			MapView.DoubleClick = 0;
			MapView.WaitingX = MapView.WaitingY = 0.f;
			MapView.bDragging = 0;
		}
		MapView.Buttons |= Flags[Button];
		if (ImGui::IsMouseDoubleClicked(Button))
			MapView.DoubleClick |= Doubles[Button];
		GTools.bAddActor = ImGui::IsKeyDown(ImGuiKey_A);
		GTools.bAddLight = ImGui::IsKeyDown(ImGuiKey_L);
		GUnrealEd->Click(View, MapView.Buttons | First | Modifiers(), X, Y);
	}

	if (MapView.Buttons && (MotionX || MotionY))
	{
		MapView.WaitingX += MotionX;
		MapView.WaitingY += MotionY;
		const FLOAT Reach = 3.f * IO.DisplayFramebufferScale.x;
		if (!MapView.bDragging && Abs(MapView.WaitingX) + Abs(MapView.WaitingY) >= Reach)
		{
			MapView.bDragging = 1;
			if (GTools.Drag.Kind == DRAG_View)
				Capture(View);
		}
		if (MapView.bDragging)
		{
			GUnrealEd->MouseDelta(View, MapView.Buttons | Modifiers(), MapView.WaitingX, MapView.WaitingY);
			MapView.WaitingX = MapView.WaitingY = 0.f;
		}
	}
	Fly(MapView);
	if (bHovered && !MapView.Buttons && (MotionX || MotionY))
		GUnrealEd->MousePosition(View, GetModifiers(), X, Y);
	if (bHovered && !MapView.Buttons && IO.MouseWheel)
		GUnrealEd->MouseWheel(View, GetModifiers(), appRound(IO.MouseWheel * 120.f));

	for (INT Button = 0; Button < ARRAY_COUNT(Flags); ++Button)
	{
		if (!(MapView.Buttons & Flags[Button]) || ImGui::IsMouseDown(Button))
			continue;
		const DWORD Held = Modifiers();
		MapView.Buttons &= ~Flags[Button];
		if (MapView.Buttons)
			continue;
		Capture(NULL);
		GUnrealEd->UnClick(View, Flags[Button] | MapView.DoubleClick | MOUSE_LastRelease | Held, X, Y);
	}
	unguard;
}

void FEditorWindow::HandleViewKey(ImGuiKeyChord Keys)
{
	USDLViewport* const View = Views[LastView].View;
	if (bViewHasKeys && View->IsOrtho())
	{
		const INT Right = (Keys == ImGuiKey_RightArrow) - (Keys == ImGuiKey_LeftArrow), Up = (Keys == ImGuiKey_UpArrow) - (Keys == ImGuiKey_DownArrow);
		if (Right || Up)
			Later([View, Right, Up] { GUnrealEd->Bump(View, Right, Up); });
	}
	for (const FViewMode& Mode : ViewModes)
		if (Mode.Key != ImGuiKey_None && Keys == (ImGuiMod_Alt | Mode.Key))
			View->Actor->RendMap = Mode.Mode;
	for (const FViewFlag& Flag : ViewFlags)
		if (Flag.Key != ImGuiKey_None && Keys == Flag.Key)
			View->Actor->ShowFlags ^= Flag.Flag;
	if (Keys == ImGuiKey_P)
		SetRealtime(View, !View->IsRealtime());
}

// A row of small buttons over the picture.
void FEditorWindow::ShowViewBar(FMapView& MapView)
{
	guard(FEditorWindow::ShowViewBar);
	USDLViewport* const View = MapView.View;
	const char* Current = "Mode";
	for (const FViewMode& Mode : ViewModes)
		if (Mode.Mode == View->Actor->RendMap)
			Current = Mode.Name;
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6, 2));
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.06f, 0.085f, 0.085f, 0.8f));
	if (ImGui::Button(*(FString(Current) + TEXT("###mode"))))
		ImGui::OpenPopup("modes");
	ImGui::SameLine(0.f, 2.f);
	if (ImGui::Button("Show"))
		ImGui::OpenPopup("flags");
	if (!View->IsOrtho())
	{
		ImGui::SameLine(0.f, 2.f);
		const UBOOL bRealtime = View->IsRealtime();
		if (bRealtime)
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		if (ImGui::Button("Realtime"))
			SetRealtime(View, !bRealtime);
		if (bRealtime)
			ImGui::PopStyleColor();
		ImGui::SetItemTooltip("Lets the level move (P)");
	}
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();

	if (ImGui::BeginPopup("modes"))
	{
		for (const FViewMode& Mode : ViewModes)
		{
			if (Mode.Mode == REN_Wire)
				ImGui::Separator();
			if (ImGui::MenuItem(Mode.Name, Mode.Key != ImGuiKey_None ? ImGui::GetKeyChordName(ImGuiMod_Alt | Mode.Key) : NULL, Mode.Mode == View->Actor->RendMap))
				View->Actor->RendMap = Mode.Mode;
		}
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("flags"))
	{
		ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
		for (const FViewFlag& Flag : ViewFlags)
			if (ImGui::MenuItem(Flag.Name, Flag.Key != ImGuiKey_None ? ImGui::GetKeyName(Flag.Key) : NULL, (View->Actor->ShowFlags & Flag.Flag) != 0))
				View->Actor->ShowFlags ^= Flag.Flag;
		ImGui::Separator();
		if (ImGui::MenuItem("Large Corners", NULL, View->bShowLargeVertices != 0))
			View->bShowLargeVertices = !View->bShowLargeVertices;
		ImGui::SetItemTooltip("Of the selected brushes");
		if (!View->IsOrtho())
		{
			if (ImGui::MenuItem("Lock to the Selected Actor", NULL, View->bLockOnSelectedActors != 0))
			{
				View->bLockOnSelectedActors = !View->bLockOnSelectedActors;
				Later([] { GUnrealEd->LockViews(); });
			}
			ImGui::SetItemTooltip("The camera goes where the actor is, and the actor goes and turns with the camera");
		}
		ImGui::PopItemFlag();
		ImGui::Separator();
		if (ImGui::MenuItem("As Usual"))
			View->Actor->ShowFlags = UsualFlags | (View->Actor->ShowFlags & SHOW_RealTime);
		ImGui::EndPopup();
	}
	unguard;
}

// The directions of X, Y and Z in the lower left corner.
static void DrawAxes(const USDLViewport* View, const ImVec2& Corner, const ImVec2& Size)
{
	static const ImU32 Colors[] = { IM_COL32(230, 80, 70, 255), IM_COL32(110, 200, 80, 255), IM_COL32(90, 140, 240, 255) };
	static const char* const Names[] = { "X", "Y", "Z" };
	const FLOAT Length = ImGui::GetFontSize() * 1.6f;
	const ImVec2 Middle(Corner.x + Length * 1.5f, Corner.y + Size.y - Length * (View->IsOrtho() && FFlatAxes(View).DownSign > 0.f ? 2.2f : 1.5f));
	ImDrawList* const List = ImGui::GetWindowDrawList();
	const FCoords Camera = GMath.UnitCoords / View->Actor->Rotation;
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		FLOAT X = Camera.YAxis.Component(Axis), Y = -Camera.ZAxis.Component(Axis);
		if (View->IsOrtho())
		{
			const FFlatAxes Axes(View);
			if (Axis == Axes.Depth)
				continue;
			X = Axis == Axes.Across;
			Y = Axis == Axes.Down ? Axes.DownSign : 0.f;
		}
		const ImVec2 End(Middle.x + X * Length, Middle.y + Y * Length), Half = ImGui::CalcTextSize(Names[Axis]);
		List->AddLine(Middle, End, Colors[Axis], 1.5f);
		List->AddText(ImVec2(Middle.x + X * Length * 1.35f - Half.x / 2.f, Middle.y + Y * Length * 1.35f - Half.y / 2.f), Colors[Axis], Names[Axis]);
	}
}

void FEditorWindow::ShowView(FMapView& MapView)
{
	guard(FEditorWindow::ShowView);
	const INT Index = &MapView - Views;
	MapView.bVisible = 0;
	if (!MapView.bOpen || (bMaximizedView && Index != LastView))
		return;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	bool bOpen = true;
	ImGuiWindowFlags Place = 0;
	FString Title = GViewNames[Index];
	if (bMaximizedView)
	{
		// Instead of all panels, which keep their places. So this is another window.
		const ImGuiViewport* const Area = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(Area->WorkPos);
		ImGui::SetNextWindowSize(Area->WorkSize);
		Title += TEXT("##maximized");
		Place = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
	}
	else if (Index >= NUM_FIRST_VIEWS)
	{
		const FLOAT Font = ImGui::GetFontSize();
		const ImVec2 Middle = ImGui::GetMainViewport()->GetCenter();
		ImGui::SetNextWindowSize(ImVec2(Font * 36.f, Font * 26.f), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowPos(ImVec2(Middle.x + (Index - 6) * Font * 3.f, Middle.y + (Index - 6) * Font * 3.f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	}
	FocusNext(GViewNames[Index]);
	const bool bShown = ImGui::Begin(*Title, &bOpen, Place | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
		| ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoCollapse);
	ImGui::PopStyleVar();
	MapView.bOpen = bOpen;
	USDLViewport* const View = MapView.View;
	const ImVec2 Scale = ImGui::GetIO().DisplayFramebufferScale;
	ImVec2 Corner = ImGui::GetCursorScreenPos(), Size = ImGui::GetContentRegionAvail();
	// A window that floats can hang over the edge.
	const ImVec2 Hidden(Max(-Corner.x, 0.f), Max(-Corner.y, 0.f));
	Corner = ImVec2(Corner.x + Hidden.x, Corner.y + Hidden.y);
	Size = ImVec2(Min(Size.x - Hidden.x, Host->SizeX / Scale.x - Corner.x), Min(Size.y - Hidden.y, Host->SizeY / Scale.y - Corner.y));
	if (ImGui::IsWindowFocused())
	{
		// A click on its title is enough to choose a view.
		if (Index != LastView && ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			LastView = Index;
			GUnrealEd->Client->MakeCurrent(View);
		}
		bViewHasKeys |= Index == LastView;
	}
	// Panels that lie under it would hide what the engine draws under all of them.
	const ImGuiDockNode* const Node = ImGui::GetCurrentWindow()->DockNode;
	const UBOOL bFloats = !bMaximizedView && !(Node && ImGui::DockNodeGetRootNode(const_cast<ImGuiDockNode*>(Node))->ID == MainPlace);
	if (bShown && Size.x >= 8.f && Size.y >= 8.f)
	{
		// The picture of the engine lies under this panel.
		MapView.bVisible = 1;
		View->OffsetX = Max(appFloor(Corner.x * Scale.x), 0);
		View->OffsetY = Max(appFloor(Corner.y * Scale.y), 0);
		View->SizeX = Min(appFloor(Size.x * Scale.x), Host->SizeX - View->OffsetX);
		View->SizeY = Min(appFloor(Size.y * Scale.y), Host->SizeY - View->OffsetY);

		if (!bFloats)
			MapView.Picture.reset();
		else
		{
			if (!MapView.Picture || MapView.Picture->GetWidth() != View->SizeX || MapView.Picture->GetHeight() != View->SizeY)
				MapView.Picture = std::make_unique<FAuxRenderTarget>(View->SizeX, View->SizeY, TEXF_RGBA8);
			ImGui::GetWindowDrawList()->AddImage(GuiPicture(MapView.Picture.get()), Corner, ImVec2(Corner.x + Size.x, Corner.y + Size.y));
		}

		// The buttons come first, the pointer belongs to them.
		ImGui::SetCursorScreenPos(ImVec2(Corner.x + 6.f, Corner.y + 6.f));
		ShowViewBar(MapView);
		ImGui::SetCursorScreenPos(Corner);
		ImGui::InvisibleButton("picture", Size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
		if (UObject* const Dropped = FAssetWindow::TakeDropped())
		{
			const ImVec2 Mouse = ImGui::GetMousePos();
			Later([View, Dropped, X = appFloor((Mouse.x - Corner.x) * Scale.x), Y = appFloor((Mouse.y - Corner.y) * Scale.y)] { DropInView(View, X, Y, Dropped); });
		}
		HandleMouse(MapView, Corner, ImGui::IsItemHovered());
		DrawAxes(View, Corner, Size);
		if (Index == LastView)
			ImGui::GetWindowDrawList()->AddRect(Corner, ImVec2(Corner.x + Size.x, Corner.y + Size.y), ImGui::GetColorU32(ImGuiCol_TabDimmedSelectedOverline));
	}
	ImGui::End();
	if (!MapView.bVisible && MapView.Buttons)
	{
		MapView.Buttons = 0;
		Capture(NULL);
	}
	unguard;
}

void FEditorWindow::DrawPicture(FMapView& MapView)
{
	guard(FEditorWindow::DrawPicture);
	USDLViewport* const View = MapView.View;
	const INT X = View->OffsetX, Y = View->OffsetY;
	View->OffsetX = View->OffsetY = 0;
	GUnrealEd->DrawView(View, NULL, NULL, MapView.Picture.get());
	View->PendingFrame = 0;
	View->OffsetX = X;
	View->OffsetY = Y;
	unguard;
}

void FEditorWindow::SetBackground(const FString& Path)
{
	guard(FEditorWindow::SetBackground);
	UTexture* const Loaded = Path.Len() ? ImportObject<UTexture>(GUnrealEd->Level, UObject::GetTransientPackage(), TEXT("WindowBackground"), 0, *Path) : NULL;
	if (Path.Len() && !Loaded)
	{
		debugf(NAME_Warning, TEXT("%s cannot be read"), *Path);
		return;
	}
	if (Background && Background != Loaded)
		Background->RemoveFromRoot();
	if (Loaded)
		Loaded->AddToRoot();
	Background = Loaded;
	BackgroundPath = Path;
	unguard;
}

void FEditorWindow::DrawBackground()
{
	guard(FEditorWindow::DrawBackground);
	if (!Background)
		return;
	const ImGuiViewport* const Area = ImGui::GetMainViewport();
	const ImVec2 Scale = ImGui::GetIO().DisplayFramebufferScale;
	const FLOAT Left = Area->WorkPos.x * Scale.x, Top = Area->WorkPos.y * Scale.y, Right = Left + Area->WorkSize.x * Scale.x, Bottom = Top + Area->WorkSize.y * Scale.y;
	const FLOAT Width = Background->USize, Height = Background->VSize;
	FCanvasUtil Canvas(&Host->RenderTarget, Host->RI);
	const FColor White(255, 255, 255);
	if (BackgroundFitting == BACK_Center)
	{
		const FLOAT X = appFloor((Left + Right - Width) / 2.f), Y = appFloor((Top + Bottom - Height) / 2.f);
		Canvas.DrawTile(X, Y, X + Width, Y + Height, 0.f, 0.f, Width, Height, 1.f, Background, White);
	}
	else if (BackgroundFitting == BACK_Tile)
		Canvas.DrawTile(Left, Top, Right, Bottom, 0.f, 0.f, Right - Left, Bottom - Top, 1.f, Background, White);
	else
		Canvas.DrawTile(Left, Top, Right, Bottom, 0.f, 0.f, Width, Height, 1.f, Background, White);
	unguard;
}

void FEditorWindow::ShowViews()
{
	bViewHasKeys = 0;
	for (FMapView& MapView : Views)
		ShowView(MapView);
	ShowContextMenu();
}

// What the right button asks for, at the pointer.
void FEditorWindow::ShowContextMenu()
{
	guard(FEditorWindow::ShowContextMenu);
	if (WantedMenu)
	{
		ContextMenu = WantedMenu;
		WantedMenu = NULL;
		ImGui::OpenPopup("context");
	}
	if (!ImGui::BeginPopup("context"))
		return;
	const TCHAR* Command = NULL;
	FString Own;
	AActor* const First = GUnrealEd->GetFirstSelected();
	if (ContextMenu == &GActorMenu && First)
	{
		const INT Count = GUnrealEd->CountSelected();
		ImGui::PushFont(GTitleFont, ImGui::GetStyle().FontSizeBase * 0.8f);
		ImGui::TextDisabled("%s", Count == 1 ? First->GetName() : *FString::Printf(TEXT("%i actors"), Count));
		ImGui::PopFont();
		ImGui::Separator();
	}
	if (ContextMenu == &GSurfaceMenu)
	{
		const INT Count = SumUpSurfaces().Count;
		if (ImGui::MenuItem(*FString::Printf(TEXT("Surface Properties (%i selected)"), Count), ImGui::GetKeyChordName(ImGuiKey_F5)))
			Command = TEXT("EDITOR SURFACES");
		ImGui::Separator();
	}
	// What is chosen in the window of the assets.
	UClass* const Class = GUnrealEd->CurrentClass;
	UStaticMesh* const Mesh = GUnrealEd->CurrentStaticMesh;
	UObject* const Prefab = Assets.GetPrefab();
	if (Class && ImGui::MenuItem(*FString::Printf(TEXT("Add %s Here"), Class->GetName())))
		Own = FString::Printf(TEXT("ACTOR ADD CLASS=%s"), Class->GetName());
	if (ContextMenu != &GActorMenu)
	{
		if (Mesh && ImGui::MenuItem(*FString::Printf(TEXT("Add Static Mesh %s Here"), Mesh->GetName())))
			Later([Mesh] { AddStaticMesh(Mesh, GUnrealEd->ClickLocation, GUnrealEd->ClickPlane); });
		if (Prefab && ImGui::MenuItem(*FString::Printf(TEXT("Add Prefab %s Here"), Prefab->GetName())))
			Later([Prefab] { AddPrefab(Prefab, GUnrealEd->ClickLocation); });
	}
	if (Class || ContextMenu != &GActorMenu)
		ImGui::Separator();
	if (ContextMenu == &GActorMenu && First && ImGui::MenuItem(*FString::Printf(TEXT("Make %s Current"), First->GetClass()->GetName())))
		Own = FString::Printf(TEXT("SETCURRENTCLASS CLASS=%s"), First->GetClass()->GetName());
	if (const TCHAR* const Chosen = ShowMenu(*ContextMenu))
		Command = Chosen;
	ImGui::EndPopup();
	if (Command)
		Run(Command);
	else if (Own.Len())
		Run(*Own);
	unguard;
}
