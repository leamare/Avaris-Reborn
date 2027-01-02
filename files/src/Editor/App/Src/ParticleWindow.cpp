// The window for emitters of particles.
#include "ParticleWindow.h"

#include "AssetWindow.h"
#include "EditorIcons.h"
#include "GuiDrawing.h"
#include "GuiText.h"
#include "LineDrawing.h"
#include "SceneNodes.h"
#include "imgui_internal.h"

static const FLOAT ViewAngle = 60.f;

// "UCRibbonEmitter" is "UC Ribbon".
static FString GetKind(const UObject* Class)
{
	FString Name = Class->GetName();
	const INT End = Name.InStr(TEXT("Emitter"), 1);
	if (End > 0)
		Name = Name.Left(End);
	if (!appStrncmp(*Name, TEXT("UC"), 2))
		Name = Name.Mid(2);
	return Name;
}

/*-----------------------------------------------------------------------------
	What is chosen.
-----------------------------------------------------------------------------*/

void FParticleWindow::Choose(AEmitter* NewEmitter, UParticleEmitter* NewLayer)
{
	guard(FParticleWindow::Choose);
	if (NewEmitter != Emitter)
	{
		Distance = 0.f;
		Aside = FVector(0, 0, 0);
		DeadTime = 0.f;
		Problem = TEXT("");
	}
	if (NewLayer != Layer)
		Point = INDEX_NONE;
	bShowLayer |= NewLayer && !Layer;
	Emitter = NewEmitter;
	Layer = NewLayer;
	unguard;
}

// Follows the selection. Undo and the commands can take away what was chosen.
void FParticleWindow::FindChosen()
{
	guard(FParticleWindow::FindChosen);
	const std::vector<AEmitter*> Emitters = FindEmitters();
	AEmitter* Chosen = NULL;
	for (AEmitter* const Other : Emitters)
		if (Other == Emitter)
			Chosen = Other;
	AActor* const Selected = GUnrealEd->CountSelected() == 1 ? GUnrealEd->GetFirstSelected() : NULL;
	if (Selected != LastSelected && Cast<AEmitter>(Selected))
		Chosen = Cast<AEmitter>(Selected);
	LastSelected = Selected;
	if (!Chosen && !Emitters.empty())
		Chosen = Emitters[0];
	if (!Chosen)
	{
		Choose(NULL, NULL);
		return;
	}
	PrepareLayers(Chosen);
	const TArray<UParticleEmitter*>& Layers = Chosen->Emitters;
	Choose(Chosen, Layers.FindItemIndex(Layer) != INDEX_NONE ? Layer : Layers.Num() ? Layers(0) : NULL);
	unguard;
}

/*-----------------------------------------------------------------------------
	The picture.
-----------------------------------------------------------------------------*/

void FParticleWindow::Restart()
{
	guard(FParticleWindow::Restart);
	DeadTime = 0.f;
	if (Emitter)
		for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
			if (UParticleEmitter* const Part = Emitter->Emitters(Index))
			{
				Part->CleanUp();
				Part->Initialize(Part->MaxParticles);
			}
	unguard;
}

// The level moves the particles itself while one of its views runs.
static UBOOL DoesLevelRun()
{
	const TArray<UViewport*>& Views = GUnrealEd->Client->Viewports;
	for (INT Index = 0; Index < Views.Num(); ++Index)
		if (Views(Index)->Actor && Views(Index)->Current && Views(Index)->IsRealtime())
			return 1;
	return 0;
}

void FParticleWindow::Run()
{
	guard(FParticleWindow::Run);
	if (!bPlay)
		return;
	const FLOAT Seconds = Min(ImGui::GetIO().DeltaTime, 0.1f) * Speed;
	if (!DoesLevelRun())
		Emitter->Tick(Seconds, LEVELTICK_ViewportsOnly);
	if (!bAgain)
		return;
	// Some have an end.
	UBOOL bAlive = 0, bAny = 0;
	for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
		if (const UParticleEmitter* const Part = Emitter->Emitters(Index))
			if (!Part->Disabled)
			{
				bAny = 1;
				bAlive |= !Part->AllParticlesDead || Part->InitialDelay > 0.f;
			}
	DeadTime = bAny && !bAlive ? DeadTime + Seconds : 0.f;
	if (DeadTime > 0.5f)
		Restart();
	unguard;
}

// Where the camera is.
void FParticleWindow::Place(FVector& Location)
{
	guard(FParticleWindow::Place);
	if (Distance <= 0.f)
	{
		// Before it has run there is nothing that could be measured.
		const FBox& Box = Emitter->BoundingBox;
		const FLOAT Radius = Box.IsValid() ? Max((Box.GetCenter() - Emitter->Location).Size() + Box.GetExtent().Size(), 16.f) : 128.f;
		Location = Emitter->Location - Turn.Vector() * (Clamp(Radius, 16.f, 4000.f) * 1.8f);
		return;
	}
	Location = Emitter->Location + Aside - Turn.Vector() * Distance;
	unguard;
}

void FParticleWindow::Draw()
{
	guard(FParticleWindow::Draw);
	if (!Emitter)
		return;
	Side.Draw([this](FRenderInterface* RI, FAuxRenderTarget* Target, INT Width, INT Height)
	{
		UViewport* const View = Side.View;
		APlayerController* const Camera = View->Actor;
		// The list may have changed since the window was shown.
		FindChosen();
		if (!Emitter)
			return;
		FVector Location;
		Place(Location);
		Camera->Location = Location;
		Camera->Rotation = Turn;
		Camera->FovAngle = ViewAngle;
		RI->Clear(1, bInMap ? FColor(0, 0, 0) : FColor(FPlane(Background[0], Background[1], Background[2], 1.f)), 1, 1.f, 1, 0);
		RI->SetViewport(0, 0, Width, Height);
		if (bInMap)
		{
			FCameraSceneNode Node(View, Target, Camera, Location, Turn, ViewAngle);
			Node.Render(RI);
			return;
		}
		FActorSceneNode Node(View, Target, Emitter, Camera, Location, Turn, ViewAngle);
		if (bGround)
		{
			// Squares of a size that fits to the distance.
			FLOAT Step = 16.f;
			while (Step * 8.f < (Location - Emitter->Location).Size())
				Step *= 4.f;
			RI->PushState();
			RI->EnableLighting(0, 1);
			RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
			RI->SetTransform(TT_WorldToCamera, Node.WorldToCamera);
			RI->SetTransform(TT_CameraToScreen, Node.CameraToScreen);
			{
				FLineBatcher Lines(RI);
				const FVector& Middle = Emitter->Location;
				const INT Count = 8;
				for (INT Index = -Count; Index <= Count; ++Index)
				{
					const FColor Color = Index ? FColor(70, 78, 80) : FColor(110, 124, 126);
					Lines.DrawLine(Middle + FVector(Index * Step, -Count * Step, 0), Middle + FVector(Index * Step, Count * Step, 0), Color);
					Lines.DrawLine(Middle + FVector(-Count * Step, Index * Step, 0), Middle + FVector(Count * Step, Index * Step, 0), Color);
				}
				const FCoords Axes = GMath.UnitCoords / Emitter->Rotation;
				Lines.DrawLine(Middle, Middle + Axes.XAxis * Step, FColor(230, 70, 60));
				Lines.DrawLine(Middle, Middle + Axes.YAxis * Step, FColor(90, 210, 80));
				Lines.DrawLine(Middle, Middle + Axes.ZAxis * Step, FColor(80, 130, 240));
			}
			RI->PopState();
		}
		Node.Render(RI);
	});
	unguard;
}

void FParticleWindow::ShowPicture(const ImVec2& Size)
{
	guard(FParticleWindow::ShowPicture);
	const ImVec2 Corner = ImGui::GetCursorScreenPos();
	Side.Show(Size);
	ImGui::SetCursorScreenPos(Corner);
	ImGui::InvisibleButton("view", Size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
	const ImGuiIO& IO = ImGui::GetIO();
	FVector Location;
	Place(Location);
	const auto Hold = [&]
	{
		// From now on it is the user who says where the camera is.
		if (Distance <= 0.f)
			Distance = (Location - Emitter->Location).Size();
	};
	if (ImGui::IsItemActive() && (IO.MouseDelta.x || IO.MouseDelta.y))
	{
		if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || (ImGui::IsMouseDown(ImGuiMouseButton_Left) && IO.KeyShift))
		{
			Hold();
			const FCoords Axes = GMath.UnitCoords / Turn;
			const FLOAT Scale = 2.f * Distance * appTan(ViewAngle * PI / 360.f) / Max(Size.x, 1.f);
			Aside += (Axes.ZAxis * IO.MouseDelta.y - Axes.YAxis * IO.MouseDelta.x) * Scale;
		}
		else
		{
			Turn.Yaw += appRound(IO.MouseDelta.x * 120.f);
			Turn.Pitch = Clamp(Turn.Pitch - appRound(IO.MouseDelta.y * 120.f), -16000, 16000);
		}
	}
	if (ImGui::IsItemHovered() && IO.MouseWheel)
	{
		Hold();
		Distance = Clamp(Distance * appPow(0.85f, IO.MouseWheel), 4.f, 30000.f);
	}
	if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
	{
		Distance = 0.f;
		Aside = FVector(0, 0, 0);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Lists.
-----------------------------------------------------------------------------*/

void FParticleWindow::ShowEmitters()
{
	guard(FParticleWindow::ShowEmitters);
	const FLOAT Font = ImGui::GetFontSize();
	const auto Describe = [](const AEmitter* Shown) { return FString::Printf(TEXT("%s (%s)"), *Shown->Tag, Shown->GetName()); };
	ImGui::SetNextItemWidth(Font * 17.f);
	if (ImGui::BeginCombo("##emitters", Emitter ? *Describe(Emitter) : "No emitter"))
	{
		for (AEmitter* const Other : FindEmitters())
		{
			ImGui::PushID(Other);
			if (ImGui::Selectable(*Describe(Other), Other == Emitter))
				Later([this, Other]
				{
					Choose(Other, NULL);
					GUnrealEd->SelectNone(GUnrealEd->Level, 0);
					GUnrealEd->SelectActor(GUnrealEd->Level, Other);
				});
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	if (AssetButton(ICON_New, "New emitter in front of the camera"))
		Later([this]
		{
			if (AEmitter* const Added = AddEmitter())
				Choose(Added, NULL);
		});
	if (AssetButton(ICON_FileCode, "Write a class with these layers, for scripts", Emitter && Emitter->Emitters.Num()))
	{
		appStrncpy(ClassName, *(FString(TEXT("My")) + Emitter->GetName()), ARRAY_COUNT(ClassName));
		// The compiler warns about names that end in a digit.
		for (INT End = appStrlen(ClassName); End && appIsDigit(ClassName[End - 1]); )
			ClassName[--End] = 0;
		Question = ASK_Script;
		ScriptPath = Problem = TEXT("");
	}
	ImGui::Dummy(ImVec2(Font, 0.f));
	ImGui::SameLine();
	if (AssetButton(ICON_Left, "From the beginning", Emitter != NULL))
		Restart();
	if (AssetButton(bPlay ? ICON_Pause : ICON_PlayFilled, bPlay ? "Pause" : "Play", Emitter != NULL, bPlay != 0))
		bPlay = !bPlay;
	if (AssetButton(ICON_Refresh, "Begin again when all particles are gone", true, bAgain != 0))
		bAgain = !bAgain;
	if (AssetButton(ICON_Sparkles, "Trigger it, as an event in the game does", Emitter != NULL))
		for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
			Emitter->Emitters(Index)->Trigger();
	ImGui::SetNextItemWidth(Font * 6.f);
	ImGui::SliderFloat("##speed", &Speed, 0.05f, 3.f, "%.2f x", ImGuiSliderFlags_Logarithmic);
	ImGui::SetItemTooltip("How fast it runs here. Ctrl+click: type a number");
	ImGui::SameLine();
	ImGui::Dummy(ImVec2(Font, 0.f));
	ImGui::SameLine();
	if (AssetButton(ICON_Cube, "Show the map around it", true, bInMap != 0))
		bInMap = !bInMap;
	if (AssetButton(ICON_Grid, "Show the ground", !bInMap, bGround != 0))
		bGround = !bGround;
	if (AssetButton(ICON_Home, "Show all of it. So does a double click on the picture."))
	{
		Distance = 0.f;
		Aside = FVector(0, 0, 0);
	}
	if (!bInMap)
	{
		ImGui::ColorEdit3("##background", Background, ImGuiColorEditFlags_NoInputs);
		ImGui::SetItemTooltip("Color behind the particles");
	}
	else
		ImGui::NewLine();
	unguard;
}

void FParticleWindow::ShowLayers()
{
	guard(FParticleWindow::ShowLayers);
	const FLOAT Font = ImGui::GetFontSize();
	if (AssetButton(ICON_Plus, "New layer"))
	{
		New = FNewLayer();
		New.Kind = USpriteEmitter::StaticClass();
		Name[0] = 0;
		Question = ASK_Layer;
	}
	if (AssetButton(ICON_Copy, "Duplicate", Layer != NULL))
		Later([this] { Choose(Emitter, CopyLayer(Emitter, Layer)); });
	if (AssetButton(ICON_Trash, "Delete", Layer != NULL))
		Later([this] { DeleteLayer(Emitter, Layer); });
	const INT Chosen = Emitter->Emitters.FindItemIndex(Layer);
	// Those below are drawn over those above.
	if (AssetButton(ICON_Left, "Earlier. Later layers are drawn over it.", Chosen > 0))
		Later([this] { MoveLayer(Emitter, Layer, -1); });
	if (AssetButton(ICON_Right, "Later", Layer && Chosen < Emitter->Emitters.Num() - 1))
		Later([this] { MoveLayer(Emitter, Layer, 1); });
	if (AssetButton(ICON_Open, "Load a layer from a file"))
	{
		Dialog.Open(TEXT("Load Layer"), *Folder, TEXT("emt"), 0);
		FileTask = FILE_Load;
	}
	if (AssetButton(ICON_Save, "Save the layer to a file", Layer != NULL))
	{
		Dialog.Open(TEXT("Save Layer"), *(Folder + Layer->PEName + TEXT(".emt")), TEXT("emt"), 1);
		FileTask = FILE_Save;
	}
	ImGui::NewLine();

	INT Users = 1;
	for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
		Users = Max(Users, CountUsers(Emitter->Emitters(Index)));
	const FLOAT Below = Users > 1 ? Font * 6.5f : 0.f;
	if (ImGui::BeginChild("layers", ImVec2(0, -Below), ImGuiChildFlags_Borders))
	{
		if (!Emitter->Emitters.Num())
			ImGui::TextWrapped("An emitter without layers shows nothing. The first button adds one.");
		for (INT Index = 0; Index < Emitter->Emitters.Num(); ++Index)
		{
			UParticleEmitter* const Shown = Emitter->Emitters(Index);
			ImGui::PushID(Shown);
			bool bOn = !Shown->Disabled;
			if (ImGui::Checkbox("##on", &bOn))
				Later([this, Shown, bOn]
				{
					GUnrealEd->Trans->Begin(TEXT("Switch Particle Layer"));
					Shown->Modify();
					Shown->Disabled = !bOn;
					GUnrealEd->Trans->End();
					NoteChange();
				});
			ImGui::SetItemTooltip("Whether the layer is used, in the game as well");
			ImGui::SameLine();
			const ImVec2 At = ImGui::GetCursorScreenPos();
			if (ImGui::Selectable("##layer", Shown == Layer, 0, ImVec2(0, Font * 2.3f)))
				Choose(Emitter, Shown);
			ImGui::SetItemTooltip("%i: %s", Index, Shown->GetName());
			ImDrawList* const List = ImGui::GetWindowDrawList();
			List->AddText(ImVec2(At.x + Font * 0.3f, At.y), ImGui::GetColorU32(bOn ? ImGuiCol_Text : ImGuiCol_TextDisabled), ToUtf8(*Shown->PEName).c_str());
			const FString Kind = FString::Printf(TEXT("%i  %s, %i of %i"), Index, *GetKind(Shown->GetClass()), Shown->ActiveParticles, Shown->MaxParticles);
			List->AddText(ImVec2(At.x + Font * 0.3f, At.y + Font * 1.1f), ImGui::GetColorU32(ImGuiCol_TextDisabled), *Kind);
			ImGui::PopID();
		}
	}
	ImGui::EndChild();
	if (Users > 1)
	{
		ImGui::TextWrapped("%i emitters have the same layers together. Changes are for all of them.", Users);
		if (ImGui::Button("Make Own Layers", ImVec2(-1.f, 0)))
			Later([this]
			{
				const INT Place = Emitter->Emitters.FindItemIndex(Layer);
				SeparateLayers(Emitter);
				Choose(Emitter, Emitter->Emitters.IsValidIndex(Place) ? Emitter->Emitters(Place) : NULL);
			});
	}
	unguard;
}

void FParticleWindow::ShowProperties()
{
	guard(FParticleWindow::ShowProperties);
	if (!ImGui::BeginTabBar("parts", ImGuiTabBarFlags_DrawSelectedOverline))
		return;
	const ImGuiTabItemFlags LayerFlags = Layer && bShowLayer ? ImGuiTabItemFlags_SetSelected : 0;
	bShowLayer = 0;
	if (Layer && ImGui::BeginTabItem("Layer", NULL, LayerFlags))
	{
		char Text[64];
		appStrncpy(Text, ToUtf8(*Layer->PEName).c_str(), ARRAY_COUNT(Text));
		ImGui::SetNextItemWidth(-1.f);
		ImGui::PushID(Layer);
		ImGui::InputText("##name", Text, sizeof(Text));
		if (ImGui::IsItemDeactivatedAfterEdit() && *Text)
		{
			const FString NewName = FromUtf8(Text).c_str();
			Later([Shown = Layer, NewName] { RenameLayer(Shown, *NewName); });
		}
		ImGui::PopID();
		ImGui::SetItemTooltip("Name of the layer");
		EditedLayer.Empty();
		EditedLayer.Add(Layer);
		LayerPanel.Show(EditedLayer);
		ImGui::EndTabItem();
	}
	if (Layer && ImGui::BeginTabItem("Curves"))
	{
		if (ImGui::BeginChild("curves"))
			ShowCurves();
		ImGui::EndChild();
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Emitter"))
	{
		EditedEmitter.Empty();
		EditedEmitter.Add(Emitter);
		EmitterPanel.Show(EditedEmitter);
		ImGui::EndTabItem();
	}
	ImGui::EndTabBar();
	unguard;
}

/*-----------------------------------------------------------------------------
	Questions.
-----------------------------------------------------------------------------*/

static void Label(const char* Text)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Text);
	ImGui::SameLine(ImGui::GetFontSize() * 9.f);
	ImGui::SetNextItemWidth(-1.f);
}

// One of some words, each of which stands for a value.
template<class T, INT Count> static void ChooseWord(const char* Title, T& Value, const char* const (&Words)[Count], const T (&Values)[Count])
{
	Label(Title);
	INT Now = 0;
	for (INT Index = 0; Index < Count; ++Index)
		if (Values[Index] == Value)
			Now = Index;
	ImGui::PushID(Title);
	if (ImGui::BeginCombo("##word", Words[Now]))
	{
		for (INT Index = 0; Index < Count; ++Index)
			if (ImGui::Selectable(Words[Index], Index == Now))
				Value = Values[Index];
		ImGui::EndCombo();
	}
	ImGui::PopID();
}

static void Tick(const char* Title, UBOOL& Value)
{
	bool bValue = Value != 0;
	if (ImGui::Checkbox(Title, &bValue))
		Value = bValue;
}

void FParticleWindow::ShowNewLayer()
{
	guard(FParticleWindow::ShowNewLayer);
	const FLOAT Font = ImGui::GetFontSize();
	ImGui::BeginChild("choices", ImVec2(Font * 27.f, 0), ImGuiChildFlags_AutoResizeY);
	Label("Name");
	ImGui::InputTextWithHint("##name", "the name of the object", Name, sizeof(Name));
	Label("Kind");
	if (ImGui::BeginCombo("##kind", *GetKind(New.Kind)))
	{
		for (UClass* const Class : FindLayerClasses())
			if (ImGui::Selectable(*GetKind(Class), Class == New.Kind))
				New.Kind = Class;
		ImGui::EndCombo();
	}
	const UBOOL bMeshes = New.Kind->IsChildOf(UMeshEmitter::StaticClass()), bBeams = New.Kind->IsChildOf(UBeamEmitter::StaticClass());
	New.Texture = bMeshes ? NULL : GUnrealEd->CurrentMaterial;
	New.Mesh = bMeshes ? GUnrealEd->CurrentStaticMesh : NULL;
	UObject* const Looks = bMeshes ? (UObject*)New.Mesh : New.Texture;
	Label(bMeshes ? "Mesh" : "Texture");
	if (New.Texture)
	{
		ImGui::Image(GuiPicture(New.Texture), ImVec2(Font * 3.f, Font * 3.f));
		ImGui::SameLine();
	}
	if (Looks)
		ImGui::TextUnformatted(Looks->GetName());
	else
		ImGui::TextDisabled(bMeshes ? "nothing is chosen" : "the usual one");
	ImGui::SetItemTooltip("The one that is chosen in the window with the assets. It can be changed later.");

	ImGui::SeparatorText("Where and How Many");
	static const char* const Shapes[] = { "A point", "Box", "Sphere", "Flat, on the ground", "Flat, upright" };
	static const INT ShapeValues[] = { FNewLayer::SHAPE_Point, FNewLayer::SHAPE_Box, FNewLayer::SHAPE_Sphere, FNewLayer::SHAPE_Floor, FNewLayer::SHAPE_Wall };
	ChooseWord("Begins in", New.Shape, Shapes, ShapeValues);
	if (New.Shape != FNewLayer::SHAPE_Point)
	{
		// Beams are long enough themselves.
		Label("Half its size");
		ImGui::DragFloat("##extent", &New.Extent, 1.f, 0.f, 10000.f, "%.0f");
	}
	Label("Particles");
	ImGui::DragInt("##count", &New.Count, 0.2f, 1, 1000);
	static const char* const Sizes[] = { "Small", "Medium", "Large" };
	static const FLOAT SizeValues[] = { 0.1f, 0.5f, 1.f };
	ChooseWord("Size", New.Size, Sizes, SizeValues);

	ImGui::SeparatorText("Movement");
	static const char* const Speeds[] = { "Stands still", "Slow", "Medium", "Fast", "Very fast" };
	static const FLOAT SpeedValues[] = { 0.f, 20.f, 150.f, 500.f, 1600.f };
	ChooseWord("Speed", New.Speed, Speeds, SpeedValues);
	if (New.Speed > 0.f || New.Kind == UBeamEmitter::StaticClass())
	{
		static const char* const Spreads[] = { "Side by side", "Apart from each other", "Everywhere" };
		static const INT SpreadValues[] = { FNewLayer::SPREAD_None, FNewLayer::SPREAD_Some, FNewLayer::SPREAD_All };
		ChooseWord("Spread", New.Spread, Spreads, SpreadValues);
		if (New.Spread != FNewLayer::SPREAD_All)
		{
			static const char* const Directions[] = { "Up", "Ahead", "Down" };
			static const INT DirectionValues[] = { FNewLayer::DIRECTION_Up, FNewLayer::DIRECTION_Ahead, FNewLayer::DIRECTION_Down };
			ChooseWord("Direction", New.Direction, Directions, DirectionValues);
		}
	}
	static const char* const Weights[] = { "None", "Weak", "Normal", "Strong" };
	static const FLOAT WeightValues[] = { 0.f, 100.f, 1500.f, 5000.f };
	ChooseWord("Gravity", New.Gravity, Weights, WeightValues);
	static const char* const Turns[] = { "None", "Slow", "Fast" };
	static const FLOAT TurnValues[] = { 0.f, 0.1f, 1.f };
	ChooseWord("Turning", New.Turns.Max, Turns, TurnValues);
	New.Turns.Min = New.Turns.Max / 2.f;
	Tick("Each begins turned another way", New.bTurned);
	Tick("They hit walls", New.bCollide);

	ImGui::SeparatorText("Time");
	Label("Life in seconds");
	ImGui::DragFloat("##life", &New.Lifetime, 0.02f, 0.01f, 1000.f, "%.2f");
	Tick("New ones come when they are gone", New.bRespawn);
	Tick("All at once", New.bBurst);
	Tick("Fade in", New.bFadeIn);
	ImGui::SameLine();
	Tick("Fade out", New.bFadeOut);

	if (bBeams)
	{
		ImGui::SeparatorText("Beam");
		Label("Length");
		ImGui::DragFloat("##length", &New.BeamLength, 2.f, 1.f, 50000.f, "%.0f");
		static const char* const Noises[] = { "Straight", "A little", "Medium", "A lot" };
		static const FLOAT NoiseValues[] = { 0.f, 10.f, 50.f, 100.f };
		ChooseWord("Shaking", New.BeamNoise, Noises, NoiseValues);
	}
	ImGui::EndChild();
	ImGui::Spacing();
	if (ImGui::Button("Add"))
	{
		New.Name = FromUtf8(Name).c_str();
		Later([this] { Choose(Emitter, AddLayer(Emitter, New)); });
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel") || (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows | ImGuiFocusedFlags_NoPopupHierarchy) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)))
		ImGui::CloseCurrentPopup();
	unguard;
}

void FParticleWindow::ShowQuestion()
{
	guard(FParticleWindow::ShowQuestion);
	if (Question != ASK_None)
		ImGui::OpenPopup(Question == ASK_Layer ? "New Layer" : "Write a Class");
	Question = ASK_None;
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal("New Layer", NULL, ImGuiWindowFlags_AlwaysAutoResize))
	{
		if (Emitter)
			ShowNewLayer();
		else
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (ImGui::BeginPopupModal("Write a Class", NULL, ImGuiWindowFlags_AlwaysAutoResize))
	{
		const FLOAT Font = ImGui::GetFontSize();
		if (!ScriptPath.Len())
		{
			ImGui::BeginChild("fields", ImVec2(Font * 27.f, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_NavFlattened);
			Label("Class");
			ImGui::InputText("##class", ClassName, sizeof(ClassName), ImGuiInputTextFlags_CharsNoBlank);
			Label("Package");
			ImGui::InputText("##package", PackageName, sizeof(PackageName), ImGuiInputTextFlags_CharsNoBlank);
			ImGui::Checkbox("Goes away when all particles are gone", &bDestroy);
			ImGui::EndChild();
		}
		else
			ImGui::Text("%s is written.", *ScriptPath);
		if (Problem.Len())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(235, 120, 70, 255));
			ImGui::PushTextWrapPos(Font * 40.f);
			ImGui::TextUnformatted(*Problem);
			ImGui::PopTextWrapPos();
			ImGui::PopStyleColor();
		}
		ImGui::Spacing();
		if (!ScriptPath.Len())
		{
			ImGui::BeginDisabled(!*ClassName || !*PackageName || !Emitter);
			if (ImGui::Button("Write"))
			{
				Problem = TEXT("");
				ScriptPath = ExportEmitter(Emitter, PackageName, ClassName, bDestroy, Problem);
			}
			ImGui::EndDisabled();
		}
		else if (ImGui::Button("Open It"))
		{
			Later([this, Path = ScriptPath] { OpenScript(Path); });
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button(ScriptPath.Len() ? "Close" : "Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		{
			Problem = TEXT("");
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	unguard;
}

void FParticleWindow::ShowFiles()
{
	guard(FParticleWindow::ShowFiles);
	if (FileTask == FILE_None)
		return;
	FString Path;
	const FFileDialog::EResult Result = Dialog.Show(Path);
	if (Result == FFileDialog::Nothing)
		return;
	if (Result == FFileDialog::Chosen && Emitter)
	{
		Problem = TEXT("");
		INT End = Path.Len();
		while (End && Path[End - 1] != '/')
			--End;
		Folder = Path.Left(End);
		if (FileTask == FILE_Load)
			Later([this, Path]
			{
				if (UParticleEmitter* const Loaded = LoadLayer(Emitter, *Path, Problem))
					Choose(Emitter, Loaded);
			});
		else if (Layer && !SaveLayer(Layer, *Path))
			Problem = Path + TEXT(" cannot be written");
	}
	FileTask = FILE_None;
	unguard;
}

void FParticleWindow::Show()
{
	guard(FParticleWindow::Show);
	Side.Hide();
	if (!bOpen)
	{
		EndChange();
		return;
	}
	const FLOAT Font = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(Font * 82.f, Font * 46.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	if (bFocus)
		ImGui::SetNextWindowFocus();
	bFocus = 0;
	bool bStays = true;
	if (ImGui::Begin("Particles", &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		FindChosen();
		ShowEmitters();
		if (!Emitter)
			ImGui::TextWrapped("This map has no emitter yet. The first button puts one in front of the camera of a view.");
		else if (Side.Open(TEXT("ParticleView")))
		{
			Run();
			const ImVec2 Room = ImGui::GetContentRegionAvail();
			const FLOAT Left = Font * 16.f, Right = Max(Room.x * 0.36f, Font * 20.f);
			ImGui::BeginChild("list", ImVec2(Left, 0), 0, ImGuiWindowFlags_NoScrollbar);
			ShowLayers();
			ImGui::EndChild();
			ImGui::SameLine();
			ImGui::BeginChild("middle", ImVec2(Max(Room.x - Left - Right - ImGui::GetStyle().ItemSpacing.x * 2.f, 32.f), 0), 0, ImGuiWindowFlags_NoScrollbar);
			const FLOAT Below = Problem.Len() ? Font * 2.5f : 0.f;
			const ImVec2 Inside = ImGui::GetContentRegionAvail();
			ShowPicture(ImVec2(Max(Inside.x, 32.f), Max(Inside.y - Below, 32.f)));
			if (Problem.Len())
				ImGui::TextWrapped("%s", *Problem);
			ImGui::EndChild();
			ImGui::SameLine();
			ImGui::BeginChild("properties", ImVec2(0, 0), 0, ImGuiWindowFlags_NoScrollbar);
			ShowProperties();
			ImGui::EndChild();
		}
		ShowQuestion();
		ShowFiles();
	}
	ImGui::End();
	bOpen = bStays;
	unguard;
}
