// A material and the materials it is put together from, as a tree with a live picture.
#include "MaterialWindow.h"

#include <algorithm>

#include "AssetTools.h"
#include "AssetWindow.h"
#include "EditorIcons.h"
#include "GuiDrawing.h"

void FMaterialWindow::Open(UMaterial* Material)
{
	guard(FMaterialWindow::Open);
	bOpen = bFocus = 1;
	if (!Material && !Top)
		Material = GUnrealEd->CurrentMaterial;
	if (!Material || Material == Top)
		return;
	if (Top)
		Before.push_back(Top->GetPathName());
	Top = Material;
	Chosen = FMaterialSlot();
	Refused = TEXT("");
	unguard;
}

void FMaterialWindow::Choose(const FMaterialSlot& Slot)
{
	Chosen = Slot;
	Refused = TEXT("");
}

// Undo or the properties can have taken the chosen part away.
void FMaterialWindow::CheckChosen()
{
	guard(FMaterialWindow::CheckChosen);
	if (!Chosen.Owner)
		return;
	if (HasMaterialPart(Top, Chosen.Owner))
		for (const FMaterialSlot& Slot : FindMaterialSlots(Chosen.Owner))
			if (Slot == Chosen)
			{
				Chosen = Slot;
				return;
			}
	Chosen = FMaterialSlot();
	unguard;
}

void FMaterialWindow::Put(const FMaterialSlot& Slot, UMaterial* Part)
{
	Later([this, Slot, Part]
	{
		Refused = Part && HasMaterialPart(Part, Slot.Owner) ? TEXT("A material cannot be a part of itself")
			: SetMaterialPart(Slot, Part) || Slot.Material == Part ? TEXT("") : *FString::Printf(TEXT("%s cannot be used there"), Part ? Part->GetName() : TEXT("Nothing"));
	});
}

void FMaterialWindow::ShowClasses(const FMaterialSlot& Slot, UBOOL bWrap)
{
	guard(FMaterialWindow::ShowClasses);
	for (UClass* const Class : FindMaterialClasses())
	{
		if (bWrap && !Class->IsChildOf(UModifier::StaticClass()) && Class != UShader::StaticClass() && Class != UCombiner::StaticClass())
			continue;
		if (ImGui::MenuItem(Class->GetName()))
			Later([this, Slot, Class, bWrap]
			{
				Refused = TEXT("");
				if (UMaterial* const Made = MakeMaterialPart(Slot, Class, bWrap))
				{
					Chosen = Slot;
					Chosen.Material = Made;
				}
			});
	}
	unguard;
}

void FMaterialWindow::ShowPartMenu(const FMaterialSlot& Slot)
{
	guard(FMaterialWindow::ShowPartMenu);
	UMaterial* const Material = Slot.Owner ? Slot.Material : Top;
	if (Slot.Owner)
	{
		UMaterial* const Current = GUnrealEd->CurrentMaterial;
		if (ImGui::MenuItem(Current ? *FString::Printf(TEXT("Use %s"), Current->GetName()) : TEXT("Use the One From the Assets"), NULL, false, Current && Current != Material))
			Put(Slot, Current);
		if (ImGui::BeginMenu(Material ? "Replace With a New" : "New"))
		{
			ShowClasses(Slot, 0);
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("Put Inside a New", Material != NULL))
		{
			ShowClasses(Slot, 1);
			ImGui::EndMenu();
		}
		if (ImGui::MenuItem("Keep Only What Is Inside", NULL, false, Material && GetMainMaterialPart(Material)))
			Later([Slot] { UnwrapMaterialPart(Slot); });
		if (ImGui::MenuItem("Remove", NULL, false, Material != NULL))
			Put(Slot, NULL);
		ImGui::Separator();
		if (ImGui::MenuItem("Open by Itself", NULL, false, Material != NULL))
			Later([this, Material] { Open(Material); });
	}
	if (ImGui::MenuItem("Show in the Assets", NULL, false, Material != NULL))
		Later([this, Material] { ShowAsset(Material); });
	unguard;
}

void FMaterialWindow::ShowPart(UMaterial* Material, const FMaterialSlot& Slot, std::vector<UMaterial*>& Way)
{
	guard(FMaterialWindow::ShowPart);
	const FLOAT Em = ImGui::GetFontSize(), Side = Material ? Em * 2.4f : Em * 1.2f;
	const ImGuiStyle& Style = ImGui::GetStyle();
	ImGui::PushID(Slot.Variable);
	ImGui::PushID(Slot.Member);
	ImGui::PushID(Slot.Index);

	const ImVec2 Corner = ImGui::GetCursorScreenPos();
	const bool bChosen = Slot == Chosen;
	if (ImGui::Selectable("##part", bChosen, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0.f, Side)))
	{
		Choose(Slot);
		if (Material && Slot.Owner && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			Later([this, Material] { Open(Material); });
	}
	if (Material && ImGui::BeginDragDropSource())
	{
		UObject* const Object = Material;
		ImGui::SetDragDropPayload("Asset", &Object, sizeof(Object));
		ImGui::TextUnformatted(Material->GetName());
		ImGui::EndDragDropSource();
	}
	if (Slot.Owner)
		if (UMaterial* const Dropped = Cast<UMaterial>(FAssetWindow::TakeDropped()))
			Put(Slot, Dropped);
	if (ImGui::BeginPopupContextItem("menu"))
	{
		if (ImGui::IsWindowAppearing())
			Choose(Slot);
		ShowPartMenu(Slot);
		ImGui::EndPopup();
	}

	ImDrawList* const Draw = ImGui::GetWindowDrawList();
	const ImU32 Bright = ImGui::GetColorU32(ImGuiCol_Text), Dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
	if (Material)
	{
		const ImVec2 End(Corner.x + Side, Corner.y + Side);
		if (const ImTextureID Picture = GuiPicture(Material))
			Draw->AddImage(Picture, Corner, End);
		const FLOAT Left = End.x + Style.ItemSpacing.x;
		Draw->AddText(ImVec2(Left, Corner.y), Bright, Material->GetName());
		const FString Kind = Slot.Owner ? Slot.Name + TEXT("   ") + Material->GetClass()->GetName() : FString(Material->GetClass()->GetName());
		Draw->AddText(ImVec2(Left, Corner.y + Em * 1.2f), Dim, *Kind);
	}
	else
		Draw->AddText(Corner, Dim, *(Slot.Name + TEXT("   empty")));

	if (Material && std::find(Way.begin(), Way.end(), Material) == Way.end())
	{
		Way.push_back(Material);
		ImGui::Indent(Em * 1.2f);
		for (const FMaterialSlot& Inside : FindMaterialSlots(Material))
			if (Inside.Material || bEmpty)
				ShowPart(Inside.Material, Inside, Way);
		ImGui::Unindent(Em * 1.2f);
		Way.pop_back();
	}
	ImGui::PopID();
	ImGui::PopID();
	ImGui::PopID();
	unguard;
}

void FMaterialWindow::ShowBar()
{
	guard(FMaterialWindow::ShowBar);
	UMaterial* const Current = GUnrealEd->CurrentMaterial;
	if (AssetButton(ICON_New, "New Material..."))
		NewMaterial();
	if (AssetButton(ICON_Textures, Current ? *FString::Printf(TEXT("Open %s, which is chosen in the assets"), Current->GetName()) : TEXT("Open the one that is chosen in the assets"), Current && Current != Top))
		Later([this, Current] { Open(Current); });
	if (AssetButton(ICON_Undo, Before.empty() ? "Go back" : *(FString(TEXT("Go back to ")) + Before.back()), !Before.empty()))
		Later([this]
		{
			UMaterial* const Material = Before.empty() ? NULL : FindObject<UMaterial>(NULL, *Before.back());
			if (!Before.empty())
				Before.pop_back();
			if (!Material)
				return;
			Top = NULL;			// It is not one to come back to.
			Open(Material);
		});
	if (AssetButton(ICON_Eye, "Show empty places", true, bEmpty))
		bEmpty = !bEmpty;

	ImGui::SameLine(0.f, ImGui::GetFontSize() * 1.5f);
	const UBOOL bPlace = Top && Chosen.Owner;
	if (AssetButton(ICON_Plus, "New part here", bPlace))
		ImGui::OpenPopup("new");
	if (ImGui::BeginPopup("new"))
	{
		ShowClasses(Chosen, 0);
		ImGui::EndPopup();
	}
	if (AssetButton(ICON_BoxModel, "Put this part inside a new one", bPlace && Chosen.Material))
		ImGui::OpenPopup("wrap");
	if (ImGui::BeginPopup("wrap"))
	{
		ShowClasses(Chosen, 1);
		ImGui::EndPopup();
	}
	if (AssetButton(ICON_Left, "Use the one that is chosen in the assets", bPlace && Current && Current != Chosen.Material))
		Put(Chosen, Current);
	if (AssetButton(ICON_Trash, "Remove this part", bPlace && Chosen.Material))
		Put(Chosen, NULL);

	ImGui::SameLine(0.f, ImGui::GetFontSize() * 1.5f);
	static const struct { const char *Icon, *Hint; EShape Shape; } Shapes[] =
	{
		{ ICON_Sheet, "Flat", SHAPE_Flat }, { ICON_Cube, "On a cube", SHAPE_Cube }, { ICON_Sphere, "On a sphere", SHAPE_Sphere },
		{ ICON_StaticMeshes, "On the static mesh that is chosen in the assets", SHAPE_Mesh },
	};
	for (const auto& Entry : Shapes)
		if (AssetButton(Entry.Icon, Entry.Hint, Entry.Shape != SHAPE_Mesh || GUnrealEd->CurrentStaticMesh, Shape == Entry.Shape))
		{
			Shape = Entry.Shape;
			Mesh = Shape == SHAPE_Mesh ? GUnrealEd->CurrentStaticMesh : NULL;
			Look.Distance = 1.f;
			Look.Aside = FVector(0, 0, 0);
		}
	if (AssetButton(ICON_Dots, "Something behind it", true, bBackdrop))
		bBackdrop = !bBackdrop;
	if (AssetButton(ICON_Zoom, "Only the chosen part", true, bPart))
		bPart = !bPart;
	UTexture* const Texture = Cast<UTexture>(GetChosen());
	if (AssetButton(ICON_Refresh, "Begin again. For textures that change by themselves", Texture != NULL))
		Texture->Clear(TCLEAR_Temporal);
	ImGui::NewLine();
	unguard;
}

void FMaterialWindow::ShowTree()
{
	guard(FMaterialWindow::ShowTree);
	if (!ImGui::BeginChild("tree", ImVec2(0, 0), ImGuiChildFlags_Borders))
	{
		ImGui::EndChild();
		return;
	}
	std::vector<UMaterial*> Way;
	ShowPart(Top, FMaterialSlot(), Way);
	ImGui::EndChild();
	unguard;
}

void FMaterialWindow::ShowPicture(const ImVec2& Room)
{
	guard(FMaterialWindow::ShowPicture);
	UMaterial* const Shown = bPart && GetChosen() ? GetChosen() : Top;
	UMaterial* Where = NULL;
	const FString Problem = FindMaterialProblem(Top, Where);

	const FLOAT Side = Max(Min(Room.x, Room.y - ImGui::GetTextLineHeightWithSpacing() * 3.f), 32.f);
	Look.Skin = Shown;
	Look.Backdrop = bBackdrop ? GUnrealEd->MaterialBackdrop : NULL;
	Look.Mesh = Shape == SHAPE_Cube ? GUnrealEd->TexPropCube : Shape == SHAPE_Sphere ? GUnrealEd->TexPropSphere : Shape == SHAPE_Mesh ? Mesh : NULL;
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (Room.x - Side) * 0.5f);
	const ImVec2 Corner = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("picture", ImVec2(Side, Side), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	ImVec2 From = Corner, To(Corner.x + Side, Corner.y + Side);
	if (!Look.Mesh)
	{
		// As wide and high as the material is.
		const FLOAT U = Max(Shown->MaterialUSize(), 1), V = Max(Shown->MaterialVSize(), 1), Longest = Max(U, V);
		const FLOAT Wide = Side * U / Longest, High = Side * V / Longest;
		From = ImVec2(Corner.x + (Side - Wide) * 0.5f, Corner.y + (Side - High) * 0.5f);
		To = ImVec2(From.x + Wide, From.y + High);
	}
	ImGui::GetWindowDrawList()->AddImage(Pictures.GetLarge(Look, Side * ImGui::GetIO().DisplayFramebufferScale.x), From, To);
	const ImVec2 Delta = ImGui::GetIO().MouseDelta;
	if (ImGui::IsItemActive() && Look.Mesh)
	{
		if (ImGui::IsMouseDown(ImGuiMouseButton_Middle))
		{
			const FCoords Axes = GMath.UnitCoords / Look.Turn;
			Look.Aside += (Axes.ZAxis * Delta.y - Axes.YAxis * Delta.x) * (Look.Distance * 2.f / Side);
		}
		else
		{
			Look.Turn.Yaw += appRound(Delta.x * 120.f);
			Look.Turn.Pitch = Clamp(Look.Turn.Pitch - appRound(Delta.y * 120.f), -16000, 16000);
		}
	}
	if (ImGui::IsItemHovered())
	{
		ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
		if (ImGui::GetIO().MouseWheel)
			Look.Distance = Clamp(Look.Distance * appPow(0.88f, ImGui::GetIO().MouseWheel), 0.1f, 6.f);
		if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
		{
			Look.Distance = 1.f;
			Look.Aside = FVector(0, 0, 0);
		}
	}

	const INT Passes = Pictures.GetPasses();
	ImGui::TextDisabled("%i x %i   %i %s", Shown->MaterialUSize(), Shown->MaterialVSize(), Passes, Passes == 1 ? "pass" : "passes");
	const ImVec4 Red(1.f, 0.42f, 0.36f, 1.f);
	if (Refused.Len())
		ImGui::TextColored(Red, "%s", *Refused);
	else if (Problem.Len())
	{
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(Red, ICON_Warning " %s: %s", Where->GetName(), *Problem);
		ImGui::SameLine();
		if (ImGui::SmallButton("Show"))
		{
			// The first place that has it.
			Choose(FMaterialSlot());
			std::vector<UMaterial*> Seen;
			const std::function<bool(UMaterial*)> Find = [&](UMaterial* Material)
			{
				if (std::find(Seen.begin(), Seen.end(), Material) != Seen.end())
					return false;
				Seen.push_back(Material);
				for (const FMaterialSlot& Slot : FindMaterialSlots(Material))
				{
					if (Slot.Material == Where)
						Chosen = Slot;
					if (Slot.Material == Where || (Slot.Material && Find(Slot.Material)))
						return true;
				}
				return false;
			};
			if (Where != Top)
				Find(Top);
		}
	}
	unguard;
}

void FMaterialWindow::Show()
{
	guard(FMaterialWindow::Show);
	bVisible = 0;
	if (!bOpen)
		return;
	const FLOAT Em = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(Em * 74.f, Em * 42.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	if (bFocus)
		ImGui::SetNextWindowFocus();
	bFocus = 0;
	bool bStays = true;
	if (ImGui::Begin("Materials", &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		// Loading a map or deleting the package takes the material away, unless somebody says that it is in use.
		if (Top)
			CheckChosen();
		ShowBar();
		if (!Top)
			ImGui::TextWrapped("Choose a material in the assets and press the second button, or double click it there.");
		else
		{
			bVisible = 1;
			GTools.Kept.AddItem(Top);
			if (Mesh)
				GTools.Kept.AddItem(Mesh);
			const ImVec2 Room = ImGui::GetContentRegionAvail();
			const FLOAT Left = Max(Room.x * 0.27f, Em * 16.f), Right = Max(Room.x * 0.36f, Em * 20.f), Gap = ImGui::GetStyle().ItemSpacing.x;
			ImGui::BeginChild("parts", ImVec2(Left, 0));
			ShowTree();
			ImGui::EndChild();
			ImGui::SameLine();
			ImGui::BeginChild("middle", ImVec2(Max(Room.x - Left - Right - Gap * 2.f, 32.f), 0), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
			ShowPicture(ImGui::GetContentRegionAvail());
			ImGui::EndChild();
			ImGui::SameLine();
			ImGui::BeginChild("variables", ImVec2(0, 0));
			if (UMaterial* const Part = GetChosen())
			{
				ImGui::TextUnformatted(Part->GetPathName());
				if (Edited.Objects.Num() != 1 || Edited.Objects(0) != Part)
				{
					Edited.Empty();
					Edited.Add(Part);
					Part->SetFlags(RF_Transactional);
				}
				Panel.Show(Edited);
			}
			else
				ImGui::TextWrapped("%s is empty. Drag a material here from the assets, or make a new one with the plus button.", *Chosen.Name);
			ImGui::EndChild();
		}
	}
	ImGui::End();
	if (!bStays)
	{
		bOpen = 0;
		Top = NULL;				// Nobody keeps it from now on.
		Mesh = NULL;
		Shape = Shape == SHAPE_Mesh ? SHAPE_Flat : Shape;
		Chosen = FMaterialSlot();
		Edited.Empty();
	}
	unguard;
}
