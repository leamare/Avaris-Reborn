// The window for filmed scenes.
#include "MatineeWindow.h"

#include "AssetWindow.h"
#include "EditorIcons.h"
#include "GuiDrawing.h"
#include "SceneNodes.h"
#include "imgui_internal.h"

static const FLOAT PictureAspect = 16.f / 9.f, TelevisionAspect = 4.f / 3.f;

// "SubActionCameraShake" is "Camera Shake".
static FString GetPartName(const UObject* Class)
{
	const TCHAR* Name = Class->GetName();
	for (const TCHAR* const Prefix : { TEXT("SubAction"), TEXT("Action") })
		if (!appStrncmp(Name, Prefix, appStrlen(Prefix)))
		{
			Name += appStrlen(Prefix);
			break;
		}
	FString Result;
	for (const TCHAR* Letter = Name; *Letter; ++Letter)
	{
		if (Letter != Name && appIsUpper(*Letter) && !appIsUpper(Letter[-1]))
			Result += TEXT(" ");
		Result += FString::Printf(TEXT("%c"), *Letter);
	}
	return Result;
}

FLOAT FMatineeWindow::GetStart(const ASceneManager* Chosen, const UMatAction* Action) const
{
	FLOAT Start = 0.f;
	for (INT Index = 0; Index < Chosen->Actions.Num() && Chosen->Actions(Index) != Action; ++Index)
		if (Chosen->Actions(Index))
			Start += Chosen->Actions(Index)->Duration;
	return Start;
}

/*-----------------------------------------------------------------------------
	The picture.
-----------------------------------------------------------------------------*/

void FMatineeWindow::Close()
{
	guard(FMatineeWindow::Close);
	if (!GSceneMarks.bShown)
		return;
	Player.Stop();
	Scene = NULL;
	bPlay = bVisible = 0;
	GSceneMarks.bShown = 0;
	GSceneMarks.Handle = NULL;
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

// Brings the camera to the time that is wanted.
void FMatineeWindow::Update(ASceneManager* Chosen)
{
	guard(FMatineeWindow::Update);
	if (!View)
	{
		View = CastChecked<USDLViewport>(GUnrealEd->Client->NewViewport(TEXT("MatineeView")));
		if (!View->Actor)
			GUnrealEd->Level->SpawnViewActor(View);
		View->Input->Init(View);
		View->OpenWindow(0, 0, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE);
	}
	if (!View->Actor)
		return;
	View->Actor->bHiddenEd = 1;			// The marks show where it is.
	View->Actor->RendMap = REN_MatineePreview;
	View->Actor->ShowFlags = (SHOW_GameDefault & ~(SHOW_PlayerCtrl | SHOW_RealTime)) | SHOW_MovingBrushes;

	if (Chosen != Scene)
	{
		Scene = Chosen;
		Time = 0.f;
		bPlay = 0;
		GSceneMarks.bStale = 1;
	}
	if (GSceneMarks.bClicked)
	{
		const UMatAction* const Action = GMatineeTools.GetCurrentAction();
		Time = GetStart(Scene, Action) + (Action ? Action->Duration * GSceneMarks.ClickedShare : 0.f);
		GSceneMarks.bClicked = 0;
		bPlay = 0;
	}
	// The point of an action stands for it.
	AActor* const Selected = GUnrealEd->CountSelected() == 1 ? GUnrealEd->GetFirstSelected() : NULL;
	if (Selected != LastSelected && Selected && Selected->IsA(AInterpolationPoint::StaticClass()))
		for (INT Index = 0; Index < Scene->Actions.Num(); ++Index)
			if (Scene->Actions(Index) && Scene->Actions(Index)->IntPoint == Selected && GMatineeTools.GetCurrentAction()->IntPoint != Selected)
			{
				GMatineeTools.SetCurrentAction(Scene->Actions(Index));
				break;
			}
	LastSelected = Selected;

	const FLOAT Length = Scene->GetTotalSceneTime();
	// Commands for all views move this one as well.
	const UBOOL bMoved = View->Actor->Location != GSceneMarks.Place || View->Actor->Rotation != GSceneMarks.Direction;
	const UBOOL bChanged = GSceneMarks.bStale || Revision != GMatineeTools.Revision || bMoved;
	Time = Clamp(Time, 0.f, Length);
	if (bChanged && GSceneMarks.bDirections)
		Player.FindDirections(View, Scene);
	if (bChanged || Time != Player.GetTime())
		Player.Seek(View, Scene, Time);
	GSceneMarks.bStale = 0;
	Revision = GMatineeTools.Revision;
	if (bPlay)
	{
		Player.Advance(ImGui::GetIO().DeltaTime);
		if (Player.GetTime() >= Length)
		{
			bPlay = bLoop && Length > 0.f;
			if (bPlay)
				Player.Seek(View, Scene, 0.f);
		}
	}
	Time = Player.GetTime();
	GSceneMarks.Place = View->Actor->Location;
	GSceneMarks.Direction = View->Actor->Rotation;
	GSceneMarks.Angle = View->Actor->FovAngle;
	unguard;
}

// How high the picture is between the bars, as the game has it on a wide screen.
static FLOAT GetPictureHeight(const UViewport* View)
{
	return View->bRenderCinematics ? Clamp(PictureAspect / (TelevisionAspect * View->CinematicsRatio), 1.f / View->CinematicsRatio, 1.f) : 1.f;
}

void FMatineeWindow::Draw()
{
	guard(FMatineeWindow::Draw);
	if (!bVisible || !View || !View->Actor || PictureWidth < 16)
		return;
	const INT Width = PictureWidth, Height = appRound(Width / PictureAspect);
	if (!Picture || Picture->GetWidth() != Width)
		return;
	View->OffsetX = View->OffsetY = 0;
	View->SizeX = Width;
	View->SizeY = Height;
	if (!View->Lock())
		return;
	FRenderInterface* const RI = View->RI;
	APlayerController* const Camera = View->Actor;
	// A wide screen shows more at the sides than a television, for which the angles are made.
	FLOAT Angle = Camera->FovAngle;
	if (!View->bRenderCinematics)
		Angle = 2.f * appAtan(appTan(Clamp(Angle, 1.f, 170.f) * PI / 360.f) * PictureAspect / TelevisionAspect) * 180.f / PI;
	RI->PushState();
	View->Canvas->Update();
	if (RI->SetRenderTarget(Picture.get()))
	{
		RI->Clear(1, FColor(0, 0, 0), 1, 1.f, 1, 0);
		const FLOAT Part = Height * GetPictureHeight(View);
		RI->SetViewport(0, appFloor((Height - Part) / 2.f), Width, appFloor(Part));
		View->ScaleFOVY = View->bRenderCinematics ? 1.f / View->CinematicsRatio : 1.f;
		{
			FCameraSceneNode Node(View, Picture.get(), Camera, Camera->Location, Camera->Rotation, Angle);
			Node.Render(RI);
		}
		View->ScaleFOVY = 1.f;
		RI->ResetViewport();
	}
	RI->PopState();
	RI->ResetRenderTarget();
	View->Unlock();
	View->PendingFrame = 0;
	View->DirtyViewport = 0;
	unguard;
}

void FMatineeWindow::ShowPicture(ASceneManager* Chosen, const ImVec2& Size)
{
	guard(FMatineeWindow::ShowPicture);
	const ImVec2 Corner = ImGui::GetCursorScreenPos();
	PictureWidth = Clamp(appRound(Size.x * ImGui::GetIO().DisplayFramebufferScale.x), 32, 2048);
	const INT Height = appRound(PictureWidth / PictureAspect);
	if (!Picture || Picture->GetWidth() != PictureWidth)
		Picture = std::make_unique<FAuxRenderTarget>(PictureWidth, Height, TEXF_RGBA8);
	bVisible = 1;
	ImGui::Image(GuiPicture(Picture.get()), Size);
	const UScreenFlash* const Flash = View && View->Actor ? View->Actor->ScreenFlash : NULL;
	if (!Flash || Flash->FlashScale.X >= 1.f)
		return;
	const FLOAT Part = Size.y * GetPictureHeight(View), Top = Corner.y + (Size.y - Part) / 2.f;
	ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(Corner.x, Top), ImVec2(Corner.x + Size.x, Top + Part),
		ImGui::ColorConvertFloat4ToU32(ImVec4(Clamp(Flash->FlashFog.X, 0.f, 1.f), Clamp(Flash->FlashFog.Y, 0.f, 1.f), Clamp(Flash->FlashFog.Z, 0.f, 1.f), 1.f - Max(Flash->FlashScale.X, 0.f))));
	unguard;
}

/*-----------------------------------------------------------------------------
	Scenes and their variables.
-----------------------------------------------------------------------------*/

static FString DescribeScene(const ASceneManager* Scene)
{
	return FString::Printf(TEXT("%s (%s)"), *Scene->Tag, Scene->GetName());
}

void FMatineeWindow::ShowScenes(ASceneManager* Chosen)
{
	guard(FMatineeWindow::ShowScenes);
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20.f);
	if (ImGui::BeginCombo("##scenes", Chosen ? *DescribeScene(Chosen) : "No scene"))
	{
		for (ASceneManager* const Other : FindScenes())
		{
			ImGui::PushID(Other);
			if (ImGui::Selectable(*DescribeScene(Other), Other == Chosen))
				Later([Other] { ChooseScene(Other); });
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	if (AssetButton(ICON_New, "New scene at the camera"))
		Later(AddScene);
	if (AssetButton(ICON_Copy, "Duplicate the scene with its actions", Chosen != NULL))
		Later(CopyScene);
	if (AssetButton(ICON_Trash, "Delete the scene. Its points stay.", Chosen != NULL))
		Later(DeleteScene);
	ImGui::Dummy(ImVec2(ImGui::GetFontSize(), 0.f));
	ImGui::SameLine();
	if (AssetButton(ICON_Camera, "Add a move to the place of the camera: a point there, and an action that goes to it", Chosen != NULL))
		Later(AddMoveToCamera);
	const UMatAction* const Action = Chosen ? GMatineeTools.GetCurrentAction() : NULL;
	if (AssetButton(ICON_Picker, "Bring the point of the chosen action to the camera", Action && Action->IntPoint))
		Later(TakePointToCamera);
	if (AssetButton(ICON_Plus, "Add an interpolation point at the camera"))
		Run(TEXT("MATINEE ADDPOINT"));
	if (AssetButton(ICON_Eye, "Add a target to look at, at the camera"))
		Run(TEXT("MATINEE ADDTARGET"));
	ImGui::Dummy(ImVec2(ImGui::GetFontSize(), 0.f));
	ImGui::SameLine();
	if (AssetButton(ICON_Route, "Show the ways in the views", true, GSceneMarks.bWays != 0))
		GSceneMarks.bWays = !GSceneMarks.bWays;
	if (AssetButton(ICON_Angle, "Show where the camera looks along the ways", true, GSceneMarks.bDirections != 0))
	{
		GSceneMarks.bDirections = !GSceneMarks.bDirections;
		GSceneMarks.bStale = 1;
	}
	ImGui::NewLine();
	unguard;
}

void FMatineeWindow::ShowProperties(ASceneManager* Chosen)
{
	guard(FMatineeWindow::ShowProperties);
	if (!ImGui::BeginTabBar("parts", ImGuiTabBarFlags_DrawSelectedOverline))
		return;
	const struct
	{
		const char*		Title;
		UObject*		Part;
		FPropertyPanel&	Panel;
		const char*		Missing;
	} Tabs[] =
	{
		{ "Scene",	Chosen,									ScenePanel,		"" },
		{ "Action",	GMatineeTools.GetCurrentAction(),		ActionPanel,	"The scene has no action yet" },
		{ "Step",	GMatineeTools.GetCurrentSubAction(),	StepPanel,		"The action has no steps" },
	};
	for (INT Index = 0; Index < ARRAY_COUNT(Tabs); ++Index)
	{
		if (!ImGui::BeginTabItem(Tabs[Index].Title, NULL, WantedTab == Index ? ImGuiTabItemFlags_SetSelected : 0))
			continue;
		if (WantedTab == INDEX_NONE || WantedTab == Index)
		{
			if (UObject* const Part = Tabs[Index].Part)
			{
				if (Part != Chosen)
					ImGui::TextDisabled("%s", *GetPartName(Part->GetClass()));
				static FEditedObjects Edited[ARRAY_COUNT(Tabs)];
				Edited[Index].Empty();
				Edited[Index].Add(Part);
				Tabs[Index].Panel.Show(Edited[Index]);
			}
			else
				ImGui::TextDisabled("%s", Tabs[Index].Missing);
		}
		ImGui::EndTabItem();
	}
	WantedTab = INDEX_NONE;
	ImGui::EndTabBar();
	unguard;
}

/*-----------------------------------------------------------------------------
	Time.
-----------------------------------------------------------------------------*/

void FMatineeWindow::ShowControls(ASceneManager* Chosen)
{
	guard(FMatineeWindow::ShowControls);
	const FLOAT Length = Chosen->GetTotalSceneTime();
	if (AssetButton(ICON_Left, "To the beginning"))
		Time = 0.f;
	if (AssetButton(bPlay ? ICON_Pause : ICON_PlayFilled, bPlay ? "Pause" : "Play", Length > 0.f, bPlay != 0))
	{
		bPlay = !bPlay;
		if (bPlay && Time >= Length)
			Time = 0.f;
	}
	if (AssetButton(ICON_Refresh, "Again and again", true, bLoop != 0))
		bLoop = !bLoop;
	ImGui::AlignTextToFramePadding();
	ImGui::Text("%.2f / %.2f s", Time, Length);

	const auto ShowParts = [this, Chosen](UBOOL bStep)
	{
		UObject* const Part = bStep ? (UObject*)GMatineeTools.GetCurrentSubAction() : GMatineeTools.GetCurrentAction();
		const UMatAction* const Action = GMatineeTools.GetCurrentAction();
		ImGui::PushID(bStep);
		ImGui::SameLine(0.f, ImGui::GetFontSize() * 2.f);
		ImGui::TextDisabled(bStep ? "Step" : "Action");
		ImGui::SameLine();
		if (AssetButton(ICON_Plus, bStep ? "New step, at this time" : "New action after the chosen one. A selected point is where it goes.", !bStep || Action))
			ImGui::OpenPopup("kinds");
		if (ImGui::BeginPopup("kinds"))
		{
			for (UClass* const Class : FindPartClasses(bStep ? UMatSubAction::StaticClass() : UMatAction::StaticClass()))
				if (ImGui::MenuItem(*GetPartName(Class)))
				{
					const FLOAT Delay = Time - GetStart(Chosen, Action);
					Later([bStep, Class, Delay] { if (bStep) AddStep(Class, Delay); else AddAction(Class); });
					WantedTab = bStep ? 2 : 1;
				}
			ImGui::EndPopup();
		}
		if (AssetButton(ICON_Copy, "Duplicate", Part != NULL))
			Later([bStep] { CopyPart(bStep); });
		if (AssetButton(ICON_Trash, "Delete", Part != NULL))
			Later([bStep] { DeletePart(bStep); });
		if (!bStep)
		{
			const INT Place = GMatineeTools.GetActionIdx(Chosen, GMatineeTools.GetCurrentAction());
			if (AssetButton(ICON_Left, "Earlier", Place > 0))
				Later([] { MovePart(0, -1); });
			if (AssetButton(ICON_Right, "Later", Part && Place < Chosen->Actions.Num() - 1))
				Later([] { MovePart(0, 1); });
		}
		ImGui::PopID();
	};
	ShowParts(0);
	ShowParts(1);
	ImGui::NewLine();
	unguard;
}

// The last item is pulled to the side. The way of the mouse goes into the number, on tenths of a second unless Alt is held.
void FMatineeWindow::DragNumber(UObject* Part, FLOAT& Number, FLOAT SecondsPerPixel)
{
	guard(FMatineeWindow::DragNumber);
	if (ImGui::IsItemHovered() || ImGui::IsItemActive())
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
	if (!ImGui::IsItemActive() || !ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.f))
		return;
	if (!Dragged)
	{
		Dragged = &Number;
		DraggedPart = Part;
		DragStart = Number;
		GUnrealEd->Trans->Begin(TEXT("Change Time"));
		Part->Modify();
	}
	if (Dragged != &Number)
		return;
	FLOAT Value = Max(DragStart + ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 3.f).x * SecondsPerPixel, 0.f);
	if (!ImGui::GetIO().KeyAlt)
		Value = appRound(Value * 10.f) / 10.f;
	if (Value == Number)
		return;
	Number = Value;
	Part->PostEditChange();
	GUnrealEd->SetChanged(1);
	unguard;
}

void FMatineeWindow::ShowTimeline(ASceneManager* Chosen)
{
	guard(FMatineeWindow::ShowTimeline);
	if (Dragged && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		GUnrealEd->Trans->End();
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
		Dragged = NULL;
		DraggedPart = NULL;
	}
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
	const bool bShown = ImGui::BeginChild("timeline", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleColor();
	if (!bShown)
	{
		ImGui::EndChild();
		return;
	}
	const FLOAT Font = ImGui::GetFontSize(), Length = Chosen->GetTotalSceneTime();
	const FLOAT Room = ImGui::GetContentRegionAvail().x;
	if (!Dragged)
		DragSeconds = Max(Length, 1.f) * 1.06f;		// So that the end can be pulled.
	const FLOAT Seconds = DragSeconds;
	FLOAT Scale = Room * Zoom / Seconds;
	if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel && !ImGui::GetIO().KeyShift)
	{
		// The time under the pointer stays there.
		const FLOAT Pointer = ImGui::GetMousePos().x - ImGui::GetWindowPos().x, Under = (Pointer + ImGui::GetScrollX()) / Scale;
		Zoom = Clamp(Zoom * appPow(1.2f, ImGui::GetIO().MouseWheel), 1.f, 50.f);
		Scale = Room * Zoom / Seconds;
		ImGui::SetScrollX(Max(Under * Scale - Pointer, 0.f));
	}
	else if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel)
		ImGui::SetScrollX(ImGui::GetScrollX() - ImGui::GetIO().MouseWheel * Font * 5.f);
	const ImVec2 Corner = ImGui::GetCursorScreenPos();
	const FLOAT RulerHeight = Font * 1.5f, ActionTop = Corner.y + RulerHeight + 2.f, ActionHeight = Font * 2.4f, StepHeight = Font * 1.6f;
	const FLOAT StepTop = ActionTop + ActionHeight + 4.f;
	const auto GetX = [&](FLOAT At) { return Corner.x + At * Scale; };
	ImDrawList* const List = ImGui::GetWindowDrawList();
	const ImU32 TextColor = ImGui::GetColorU32(ImGuiCol_Text), DimColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
	const ImU32 Chosen1 = ImGui::GetColorU32(ImGuiCol_CheckMark);

	// The ruler.
	static const FLOAT Steps[] = { 0.1f, 0.2f, 0.5f, 1.f, 2.f, 5.f, 10.f, 20.f, 30.f, 60.f, 120.f, 300.f };
	FLOAT Tick = Steps[ARRAY_COUNT(Steps) - 1];
	for (INT Index = ARRAY_COUNT(Steps) - 1; Index >= 0 && Steps[Index] * Scale >= Font * 3.5f; --Index)
		Tick = Steps[Index];
	for (INT Index = 0; Index * Tick <= Seconds; ++Index)
	{
		const FLOAT X = GetX(Index * Tick);
		List->AddLine(ImVec2(X, Corner.y + RulerHeight * 0.6f), ImVec2(X, Corner.y + RulerHeight), DimColor);
		List->AddText(ImVec2(X + 3.f, Corner.y), DimColor, *FString::Printf(Tick < 1.f ? TEXT("%.1f") : TEXT("%.0f"), Index * Tick));
	}
	ImGui::InvisibleButton("ruler", ImVec2(Max(Seconds * Scale, 1.f), RulerHeight));
	if (ImGui::IsItemActive())
	{
		Time = Clamp((ImGui::GetMousePos().x - Corner.x) / Scale, 0.f, Length);
		bPlay = 0;
	}

	// Actions. Those that take no time are a mark at their moment, over the others.
	for (const UBOOL bCut : { 0, 1 })
	{
		FLOAT Start = 0.f;
		for (INT Index = 0; Index < Chosen->Actions.Num(); ++Index)
		{
			UMatAction* const Action = Chosen->Actions(Index);
			if (!Action)
				continue;
			if ((Action->Duration * Scale < 2.f) != (bCut != 0))
			{
				Start += Action->Duration;
				continue;
			}
			ImGui::PushID(Action);
			const UBOOL bNow = Action == GMatineeTools.GetCurrentAction();
			const FLOAT Left = GetX(Start), Right = bCut ? Left + Font * 0.6f : GetX(Start + Action->Duration);
			const ImVec2 From(Left, ActionTop), To(Right, ActionTop + ActionHeight);
			const UBOOL bMoves = Action->IsA(UActionMoveCamera::StaticClass());
			ImGui::SetCursorScreenPos(From);
			ImGui::SetNextItemAllowOverlap();
			ImGui::InvisibleButton("action", ImVec2(Max(Right - Left, 1.f), ActionHeight));
			if (ImGui::IsItemActivated())
			{
				GMatineeTools.SetCurrentAction(Action);
				WantedTab = 1;
			}
			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
				Run(TEXT("MATINEE SELECTPOINT"));
			ImGui::SetItemTooltip("%s, %g s\n%s%s\nDouble click: select its point", *GetPartName(Action->GetClass()), Action->Duration,
				Action->IntPoint ? Action->IntPoint->GetName() : "No point", Action->Comment.Len() ? *(FString(TEXT("\n")) + Action->Comment) : "");
			const ImU32 Fill = bCut ? IM_COL32(150, 50, 150, 255) : bMoves ? (Index % 2 ? IM_COL32(34, 92, 84, 255) : IM_COL32(28, 74, 72, 255)) : IM_COL32(70, 78, 58, 255);
			List->AddRectFilled(From, To, Fill, 3.f);
			List->AddRect(From, To, bNow ? Chosen1 : IM_COL32(0, 0, 0, 120), 3.f, 0, bNow ? 2.f : 1.f);
			if (!bCut)
			{
				List->PushClipRect(From, ImVec2(Right - 4.f, To.y), true);
				const FString Title = Action->Comment.Len() ? Action->Comment : GetPartName(Action->GetClass());
				List->AddText(ImVec2(Left + 6.f, From.y + 2.f), TextColor, *Title);
				List->AddText(ImVec2(Left + 6.f, From.y + 2.f + Font), Action->IntPoint ? DimColor : IM_COL32(235, 120, 70, 255), Action->IntPoint ? Action->IntPoint->GetName() : "No point");
				List->PopClipRect();
			}
			if (!Action->bConstantPathVelocity)
			{
				ImGui::SetCursorScreenPos(ImVec2(Right - 4.f, ActionTop));
				ImGui::SetNextItemAllowOverlap();
				ImGui::InvisibleButton("end", ImVec2(8.f, ActionHeight));
				DragNumber(Action, Action->Duration, 1.f / Scale);
			}
			Start += Action->Duration;
			ImGui::PopID();
		}
	}

	// Steps, each in the first row where there is room.
	std::vector<FLOAT> Rows;
	FLOAT Start = 0.f;
	for (INT Index = 0; Index < Chosen->Actions.Num(); ++Index)
	{
		UMatAction* const Action = Chosen->Actions(Index);
		if (!Action)
			continue;
		for (INT Part = 0; Part < Action->SubActions.Num(); ++Part)
		{
			UMatSubAction* const Step = Action->SubActions(Part);
			if (!Step)
				continue;
			ImGui::PushID(Step);
			const FLOAT Left = GetX(Start + Step->Delay), Right = Max(GetX(Start + Step->Delay + Step->Duration), Left + StepHeight);
			const FString Title = GetPartName(Step->GetClass());
			size_t Row = 0;
			while (Row < Rows.size() && Rows[Row] > Left)
				++Row;
			if (Row == Rows.size())
				Rows.push_back(0.f);
			// The name goes on beside a short one.
			Rows[Row] = Max(Right, Left + StepHeight + ImGui::CalcTextSize(*Title).x) + 6.f;
			const FLOAT Top = StepTop + Row * (StepHeight + 2.f);
			const UBOOL bNow = Step == GMatineeTools.GetCurrentSubAction(), bMine = Action == GMatineeTools.GetCurrentAction();
			ImGui::SetCursorScreenPos(ImVec2(Left, Top));
			ImGui::SetNextItemAllowOverlap();
			ImGui::InvisibleButton("step", ImVec2(Right - Left, StepHeight));
			if (ImGui::IsItemActivated())
			{
				GMatineeTools.SetCurrentAction(Action);
				GMatineeTools.SetCurrentSubAction(Step);
				WantedTab = 2;
			}
			DragNumber(Step, Step->Delay, 1.f / Scale);
			if (!Dragged)
				ImGui::SetItemTooltip("%s: after %g s, %g s long", *Title, Step->Delay, Step->Duration);
			List->AddRectFilled(ImVec2(Left, Top), ImVec2(Right, Top + StepHeight), bMine ? IM_COL32(44, 84, 120, 255) : IM_COL32(40, 52, 62, 255), 3.f);
			List->AddRect(ImVec2(Left, Top), ImVec2(Right, Top + StepHeight), bNow ? Chosen1 : IM_COL32(0, 0, 0, 120), 3.f, 0, bNow ? 2.f : 1.f);
			if (Step->Icon)
				List->AddImage(GuiPicture(Step->Icon), ImVec2(Left + 2.f, Top + 2.f), ImVec2(Left + StepHeight - 2.f, Top + StepHeight - 2.f));
			List->AddText(ImVec2(Left + StepHeight + 3.f, Top + (StepHeight - Font) / 2.f), bMine ? TextColor : DimColor, *Title);
			if (Step->Duration > 0.f)
			{
				ImGui::SetCursorScreenPos(ImVec2(Right - 4.f, Top));
				ImGui::SetNextItemAllowOverlap();
				ImGui::InvisibleButton("end", ImVec2(8.f, StepHeight));
				DragNumber(Step, Step->Duration, 1.f / Scale);
			}
			ImGui::PopID();
		}
		Start += Action->Duration;
	}

	const FLOAT X = GetX(Time), Bottom = StepTop + Max((INT)Rows.size(), 1) * (StepHeight + 2.f);
	List->AddLine(ImVec2(X, Corner.y), ImVec2(X, Max(Bottom, ImGui::GetWindowPos().y + ImGui::GetWindowHeight())), IM_COL32(255, 220, 90, 255), 1.5f);
	List->AddTriangleFilled(ImVec2(X - 5.f, Corner.y), ImVec2(X + 5.f, Corner.y), ImVec2(X, Corner.y + 8.f), IM_COL32(255, 220, 90, 255));
	ImGui::SetCursorScreenPos(ImVec2(Corner.x, Bottom));
	ImGui::Dummy(ImVec2(Seconds * Scale, 1.f));
	ImGui::EndChild();
	unguard;
}

void FMatineeWindow::Show()
{
	guard(FMatineeWindow::Show);
	bVisible = 0;
	if (!bOpen)
	{
		Close();
		return;
	}
	const FLOAT Font = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(Font * 78.f, Font * 46.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	if (bFocus)
		ImGui::SetNextWindowFocus();
	bFocus = 0;
	bool bStays = true;
	const bool bShown = ImGui::Begin("Matinee", &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	GSceneMarks.bShown = 1;
	ASceneManager* const Chosen = GetCurrentScene();
	if (bShown)
		ShowScenes(Chosen);
	if (bShown && !Chosen)
		ImGui::TextWrapped("This map has no scene yet. A scene moves the camera, or an actor, from one point to the next when its event comes. "
			"Make one with the first button, go to where it is to begin with the camera of a view, and add a move there.");
	if (bShown && Chosen)
	{
		Update(Chosen);
		const ImVec2 Room = ImGui::GetContentRegionAvail();
		const FLOAT Below = Min(Font * 15.f, Room.y * 0.45f), Above = Room.y - Below;
		const FLOAT Width = Min(Above * PictureAspect, Room.x * 0.6f);
		ImGui::BeginChild("picture", ImVec2(Width, Above), 0, ImGuiWindowFlags_NoScrollbar);
		ShowPicture(Chosen, ImVec2(Width, Width / PictureAspect));
		ImGui::EndChild();
		ImGui::SameLine();
		ImGui::BeginChild("properties", ImVec2(0, Above), 0, ImGuiWindowFlags_NoScrollbar);
		ShowProperties(Chosen);
		ImGui::EndChild();
		ShowControls(Chosen);
		ShowTimeline(Chosen);
	}
	ImGui::End();
	bOpen = bStays;
	unguard;
}
