// The window for terrains.
#include "TerrainWindow.h"

#include "AssetWindow.h"
#include "EditorIcons.h"
#include "GuiDrawing.h"
#include "GuiText.h"
#include "imgui_internal.h"

enum { PREVIEW_SIZE = 64 };

static void Label(const char* Text)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Text);
	ImGui::SameLine(ImGui::GetFontSize() * 8.f);
	ImGui::SetNextItemWidth(-1.f);
}

// The number of the last layer that has something, and one more.
static INT CountLayers(const ATerrainInfo* Terrain)
{
	INT Count = ATerrainInfo::MAX_LAYERS;
	while (Count > 0 && !Terrain->Layers[Count - 1].Texture && !Terrain->Layers[Count - 1].AlphaMap)
		--Count;
	return Count;
}

static UTexture* GetChosenTexture()
{
	return Cast<UTexture>(GUnrealEd->CurrentMaterial);
}

static void Choose(INT Layer, UTexture* Picture)
{
	GTerrainTools.CurrentLayer = Layer;
	GTerrainTools.CurrentAlphaMap = Picture;
}

void FTerrainWindow::Change(const TCHAR* StepName, std::function<void(ATerrainInfo*)> Task)
{
	Later([StepName, Task]
	{
		if (ATerrainInfo* const Terrain = GetCurrentTerrain())
			ChangeTerrain(Terrain, StepName, [&] { Task(Terrain); });
	});
}

// How much there is of a layer, or how high the terrain is, in grey.
void FTerrainWindow::ShowPreview(INT Row, UTexture* Picture, FLOAT PreviewSize)
{
	guard(FTerrainWindow::ShowPreview);
	if (!Picture || !Picture->Mips.Num() || (Picture->Format != TEXF_RGBA8 && Picture->Format != TEXF_G16))
	{
		ImGui::Dummy(ImVec2(PreviewSize, PreviewSize));
		return;
	}
	UBOOL bNew = 0;
	while (Previews.Num() <= Row)
	{
		UTexture* const Preview = ConstructObject<UTexture>(UTexture::StaticClass());
		Preview->Format = TEXF_RGBA8;
		Preview->Init(PREVIEW_SIZE, PREVIEW_SIZE);
		Preview->PostLoad();
		Preview->Clear(TCLEAR_Temporal | TCLEAR_Bitmap);
		Preview->AddToRoot();
		Previews.AddItem(Preview);
		bNew = 1;
	}
	UTexture* const Preview = Previews(Row);
	if (bNew || bRefreshPreviews)
	{
		TArray<BYTE>& Source = Picture->Mips(0).DataArray;
		Picture->Mips(0).DataArray.Load();
		FColor* const Target = (FColor*)&Preview->Mips(0).DataArray(0);
		for (INT Y = 0; Y < PREVIEW_SIZE; ++Y)
			for (INT X = 0; X < PREVIEW_SIZE; ++X)
			{
				const INT Texel = X * Picture->USize / PREVIEW_SIZE + Y * Picture->VSize / PREVIEW_SIZE * Picture->USize;
				const BYTE Value = Picture->Format == TEXF_G16 ? ((const _WORD*)&Source(0))[Texel] >> 8 : ((const FColor*)&Source(0))[Texel].A;
				Target[X + Y * PREVIEW_SIZE] = FColor(Value, Value, Value, 255);
			}
		Preview->bRealtimeChanged = 1;
	}
	ImGui::Image(GuiPicture(Preview), ImVec2(PreviewSize, PreviewSize));
	unguard;
}

/*-----------------------------------------------------------------------------
	New pictures.
-----------------------------------------------------------------------------*/

void FTerrainWindow::Ask(EQuestion NewQuestion)
{
	static const struct { const TCHAR* Group; const TCHAR* Name; } Defaults[] =
	{
		{ TEXT("Heightmaps"),	TEXT("TerrainHeightmap") },
		{ TEXT("Alphamaps"),	TEXT("AlphaLayer") },
		{ TEXT("DecoLayers"),	TEXT("Density") },
		{ TEXT("DecoLayers"),	TEXT("Scale") },
		{ TEXT("DecoLayers"),	TEXT("Color") },
	};
	Question = NewQuestion;
	bAsk = 1;
	Problem = TEXT("");
	if (!*Package)
		appStrncpy(Package, TEXT("MyLevel"), ARRAY_COUNT(Package));
	appStrncpy(Group, Defaults[Question].Group, ARRAY_COUNT(Group));
	// The first name that is still free.
	FString Free = Defaults[Question].Name;
	for (INT Number = 1; UObject::StaticFindObject(UObject::StaticClass(), NULL, *FString::Printf(TEXT("%s.%s.%s"), Package, Group, *Free)); ++Number)
		Free = FString::Printf(TEXT("%s%i"), Defaults[Question].Name, Number);
	appStrncpy(Name, *Free, ARRAY_COUNT(Name));
	Fill = Question == ASK_Scale || Question == ASK_Color ? 255 : 0;
}

FString FTerrainWindow::Answer()
{
	guard(FTerrainWindow::Answer);
	FPicturePlan Plan;
	Plan.Package = Package;
	Plan.Group = Group;
	Plan.Name = Name;
	Plan.SizeX = Size[0];
	Plan.SizeY = Size[1];
	FString Wrong;
	if (Question == ASK_Terrain)
	{
		UViewport* const View = GUnrealEd->GetCurrentViewport();
		MakeTerrain(Plan, View && View->Actor ? View->Actor->Location : FVector(0, 0, 0), (_WORD)Height, Wrong);
		if (!Wrong.Len())
			GUnrealEd->SetMode(EM_TerrainEdit);
		return Wrong;
	}
	ATerrainInfo* const Terrain = GetCurrentTerrain();
	if (!Terrain)
		return TEXT("The terrain is gone");

	const INT Count = CountLayers(Terrain), Layer = GTerrainTools.CurrentLayer;
	if (Question == ASK_Layer && Count >= ATerrainInfo::MAX_LAYERS)
		return TEXT("There are as many layers as there can be");
	// The lowest layer covers everything, there is nothing below it.
	const BYTE Alpha = Question == ASK_Layer && !Count ? 255 : Fill;
	const FColor Texel(appRound(Color[0] * 255.f), appRound(Color[1] * 255.f), appRound(Color[2] * 255.f), Alpha);
	UTexture* const Picture = MakeLayerPicture(Plan, Texel, Wrong);
	if (!Picture)
		return Wrong;
	if (Question == ASK_Layer)
	{
		// Over the chosen one.
		const INT Place = Layer > 0 && Layer < Count ? Layer : Count;
		ChangeTerrain(Terrain, TEXT("New Terrain Layer"), [&]
		{
			for (INT Index = Count; Index > Place; --Index)
				Terrain->Layers[Index] = Terrain->Layers[Index - 1];
			FTerrainLayer& New = Terrain->Layers[Place];
			appMemzero(&New, sizeof(New));
			New.Texture = GUnrealEd->CurrentMaterial;
			New.AlphaMap = Picture;
			New.UScale = Tiles[0];
			New.VScale = Tiles[1];
		});
		Choose(Place + 1, Picture);
		return Wrong;
	}
	const INT Decoration = Layer - FIRST_DECORATION;
	if (Terrain->DecoLayers.IsValidIndex(Decoration))
	{
		ChangeTerrain(Terrain, TEXT("New Picture for Decorations"), [&]
		{
			FDecorationLayer& Chosen = Terrain->DecoLayers(Decoration);
			(Question == ASK_Density ? Chosen.DensityMap : Question == ASK_Scale ? Chosen.ScaleMap : Chosen.ColorMap) = Picture;
		});
		Choose(Layer, Picture);
	}
	return Wrong;
	unguard;
}

void FTerrainWindow::ShowQuestion()
{
	guard(FTerrainWindow::ShowQuestion);
	static const char* const Titles[] = { "New Terrain", "New Layer", "New Density Map", "New Scale Map", "New Color Map" };
	const FString Title = FString(Titles[Question]) + TEXT("###newpicture");
	if (bAsk)
	{
		ImGui::OpenPopup(*Title);
		bAsk = 0;
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26.f, 0.f));
	if (!ImGui::BeginPopupModal(*Title, NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
		return;
	Label("Package");
	ImGui::InputText("##package", Package, ARRAY_COUNT(Package));
	Label("Group");
	ImGui::InputText("##group", Group, ARRAY_COUNT(Group));
	Label("Name");
	ImGui::InputText("##name", Name, ARRAY_COUNT(Name));
	for (INT Axis = 0; Axis < 2; ++Axis)
	{
		ImGui::PushID(Axis);
		Label(Axis ? "Height" : "Width");
		if (ImGui::BeginCombo("##size", *FString::Printf(TEXT("%i"), Size[Axis])))
		{
			for (INT Side = 16; Side <= 1024; Side *= 2)
				if (ImGui::Selectable(*FString::Printf(TEXT("%i"), Side), Side == Size[Axis]))
					Size[Axis] = Side;
			ImGui::EndCombo();
		}
		ImGui::PopID();
	}
	if (Question == ASK_Terrain)
	{
		Label("Level");
		ImGui::SliderInt("##level", &Height, 0, MAXWORD, "%d", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("32768 is the place of the actor. It comes to the camera.");
	}
	else
	{
		Label("Strength");
		ImGui::SliderInt("##fill", &Fill, 0, 255, "%d", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("How much there is of it at first. The lowest layer covers everything.");
		Label("Color");
		ImGui::ColorEdit3("##color", Color);
	}
	if (Question == ASK_Layer)
	{
		Label("Tiles");
		ImGui::DragFloat2("##tiles", Tiles, 0.05f, 0.01f, 256.f, "%g", ImGuiSliderFlags_AlwaysClamp);
		Label("Texture");
		ImGui::TextDisabled("%s", GUnrealEd->CurrentMaterial ? GUnrealEd->CurrentMaterial->GetPathName() : "None is chosen");
	}
	if (Problem.Len())
	{
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(235, 120, 70, 255));
		ImGui::TextWrapped("%s", *Problem);
		ImGui::PopStyleColor();
	}
	ImGui::Spacing();
	const ImVec2 Wide(ImGui::GetFontSize() * 7.f, 0.f);
	if (ImGui::Button("Create", Wide))
	{
		Problem = Answer();
		bRefreshPreviews = 1;
		if (!Problem.Len())
			ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel", Wide) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && ImGui::IsWindowFocused()))
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
	unguard;
}

/*-----------------------------------------------------------------------------
	Terrains and brushes.
-----------------------------------------------------------------------------*/

void FTerrainWindow::ShowTerrains(ATerrainInfo* Terrain)
{
	guard(FTerrainWindow::ShowTerrains);
	const auto Describe = [](const ATerrainInfo* Info)
	{
		const UTexture* const Map = Info->TerrainMap;
		return FString::Printf(TEXT("%s (%s)"), Info->GetName(), Map ? *FString::Printf(TEXT("%s, %ix%i"), Map->GetName(), Map->USize, Map->VSize) : TEXT("no heights"));
	};
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 4.2f);
	if (ImGui::BeginCombo("##terrains", Terrain ? *Describe(Terrain) : "No terrain in this map"))
	{
		for (ATerrainInfo* const Info : FindTerrains())
			if (ImGui::Selectable(*Describe(Info), Info == Terrain))
				GTerrainTools.SetCurrentTerrainInfo(Info);
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	if (AssetButton(ICON_New, "New Terrain..."))
		Ask(ASK_Terrain);
	if (AssetButton(ICON_Properties, "Properties of the Terrain", Terrain != NULL))
		Later([this]
		{
			if (ATerrainInfo* const Chosen = GetCurrentTerrain())
			{
				GUnrealEd->SelectNone(GUnrealEd->Level, 0);
				GUnrealEd->SelectActor(GUnrealEd->Level, Chosen);
				ShowProperties();
			}
		});
	if (AssetButton(ICON_Mountain, "Edit Terrains in the Views", true, GUnrealEd->Mode == EM_TerrainEdit))
		Later([] { GUnrealEd->SetMode(GUnrealEd->Mode == EM_TerrainEdit ? EM_ViewportMove : EM_TerrainEdit); });
	ImGui::NewLine();
	if (Terrain && !IsDrawn(Terrain))
	{
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Not drawn: its zone does not allow it");
		ImGui::SameLine();
		if (ImGui::Button("Allow It"))
			Later([]
			{
				if (ATerrainInfo* const Chosen = GetCurrentTerrain())
					MakeTerrainZone(Chosen);
			});
		ImGui::SetItemTooltip("Puts a ZoneInfo there if the zone has none, and sets its bTerrainZone");
	}
	if (Terrain && Terrain->TerrainMap && Terrain->TerrainMap->Format != TEXF_G16)
	{
		ImGui::TextWrapped("The heights have only 8 bits.");
		ImGui::SameLine();
		if (ImGui::SmallButton("Convert to 16"))
			Later([]
			{
				if (ATerrainInfo* const Chosen = GetCurrentTerrain())
				{
					Chosen->ConvertHeightmapFormat();
					Chosen->PostEditChange();
					MarkChanged(Chosen->TerrainMap);
					GUnrealEd->SetChanged(1);
				}
			});
		ImGui::SetItemTooltip("Cannot be undone");
	}
	unguard;
}

static const struct { INT ID; const char* Icon; const char* Name; const char* Hint; } Brushes[] =
{
	{ TB_VertexEdit,	ICON_Vertex,		"Vertices",		"A click selects vertices, with Ctrl it adds them. Ctrl and drag moves them up and down." },
	{ TB_Paint,			ICON_Brush,			"Paint",		"Left adds, right takes away: heights, or what the chosen layer has" },
	{ TB_Smooth,		ICON_Spiral,		"Smooth",		"Evens out the heights or the chosen layer" },
	{ TB_Noise,			ICON_Sparkles,		"Noise",		"Changes each vertex by chance" },
	{ TB_Flatten,		ICON_Minus,			"Flatten",		"Brings everything to the height where the stroke began" },
	{ TB_Color,			ICON_Picker,		"Color",		"Paints the color into the picture of the chosen layer" },
	{ TB_Visibility,	ICON_Eye,			"Holes",		"Right makes holes, left closes them" },
	{ TB_EdgeTurn,		ICON_Flip,			"Turn Edges",	"Cuts a square along the other diagonal. Right takes it back." },
	{ TB_Select,		ICON_Sheet,			"Select",		"Draws the rectangle in which hills are made" },
	{ TB_TexturePan,	ICON_Hand,			"Move Texture",		"Of the chosen layer: left along U, right along V" },
	{ TB_TextureRotate,	ICON_RotateSquare,	"Turn Texture",		"Of the chosen layer" },
	{ TB_TextureScale,	ICON_Resize,		"Scale Texture",	"Of the chosen layer: left along U, right along V" },
};

void FTerrainWindow::ShowBrushes(ATerrainInfo* Terrain)
{
	guard(FTerrainWindow::ShowBrushes);
	FTerrainTools& Tools = GTerrainTools;
	const UBOOL bEditing = GUnrealEd->Mode == EM_TerrainEdit;
	const INT InRow = 3;
	const FLOAT Gap = 3.f, Width = (ImGui::GetContentRegionAvail().x - Gap * (InRow - 1)) / InRow;
	INT Column = 0;
	ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.05f, 0.5f));
	for (const auto& Entry : Brushes)
	{
		if (Column++ % InRow)
			ImGui::SameLine(0.f, Gap);
		const bool bOn = bEditing && Tools.CurrentBrush->ID == Entry.ID;
		if (bOn)
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		if (ImGui::Button(*(FString(Entry.Icon) + TEXT(" ") + Entry.Name), ImVec2(Width, 0)))
			Later([ID = Entry.ID]
			{
				GetCurrentTerrain();
				if (GUnrealEd->Mode != EM_TerrainEdit)
					GUnrealEd->SetMode(EM_TerrainEdit);
				GTerrainTools.SetCurrentBrush(ID);
				GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
			});
		if (bOn)
			ImGui::PopStyleColor();
		ImGui::SetItemTooltip("%s", Entry.Hint);
	}
	ImGui::PopStyleVar();

	FString Target = TEXT("the heights");
	const INT Layer = Tools.CurrentLayer;
	if (Layer >= FIRST_DECORATION)
	{
		const FDecorationLayer& Chosen = Terrain->DecoLayers(Layer - FIRST_DECORATION);
		const TCHAR* const Kind = !Tools.CurrentAlphaMap ? TEXT("nothing, without a picture") : Tools.CurrentAlphaMap == Chosen.DensityMap ? TEXT("the density") : Tools.CurrentAlphaMap == Chosen.ScaleMap ? TEXT("the size") : TEXT("the color");
		Target = FString::Printf(TEXT("%s of decoration %i"), Kind, Layer - FIRST_DECORATION + 1);
	}
	else if (Layer)
		Target = FString::Printf(Tools.CurrentAlphaMap ? TEXT("layer %i") : TEXT("nothing, layer %i has no picture"), Layer);
	ImGui::TextDisabled("Paints %s", *Target);

	UBOOL bChanged = 0;
	INT Inner = Tools.GetInnerRadius(), Outer = Tools.GetOuterRadius(), Strength = Tools.GetStrength(), Adjust = Tools.GetAdjust(), Mirror = Tools.GetMirrorAxis();
	const INT Distance = Outer - Inner, Farthest = 4000;
	const ImGuiSliderFlags Clamped = ImGuiSliderFlags_AlwaysClamp;
	Label("Inner Radius");
	if (ImGui::SliderInt("##inner", &Inner, 0, Farthest, "%d", Clamped))
	{
		Tools.SetInnerRadius(Inner);
		Tools.SetOuterRadius(Tools.bLockSliders ? Min<INT>(Inner + Distance, Farthest) : Max(Inner, Outer));
		bChanged = 1;
	}
	ImGui::SetItemTooltip("Up to here the brush has its full strength");
	Label("Outer Radius");
	if (ImGui::SliderInt("##outer", &Outer, 1, Farthest, "%d", Clamped))
	{
		Tools.SetOuterRadius(Outer);
		Tools.SetInnerRadius(Tools.bLockSliders ? Max(Outer - Distance, 0) : Min(Inner, Outer));
		bChanged = 1;
	}
	ImGui::SetItemTooltip("From here on it does nothing");
	Label("Strength");
	if (ImGui::SliderInt("##strength", &Strength, 1, 100, "%d%%", Clamped))
		Tools.SetStrength(Strength);
	Label("Step");
	if (ImGui::DragInt("##adjust", &Adjust, 1.f, 1, 4096, "%d", Clamped))
		Tools.SetAdjust(Adjust);
	ImGui::SetItemTooltip("How much one touch changes");
	Label("Mirror");
	if (ImGui::Combo("##mirror", &Mirror, "No\0Along X\0Along Y\0Along Both\0"))
		Tools.SetMirrorAxis(Mirror);
	FLOAT Mixed[3] = { Tools.Color.R / 255.f, Tools.Color.G / 255.f, Tools.Color.B / 255.f };
	Label("Color");
	if (ImGui::ColorEdit3("##paintcolor", Mixed))
		Tools.Color = FColor(appRound(Mixed[0] * 255.f), appRound(Mixed[1] * 255.f), appRound(Mixed[2] * 255.f));
	ImGui::SetItemTooltip("For the brush Color");

	static const struct { const char* Name; UBOOL FTerrainTools::*Value; const char* Hint; } Switches[] =
	{
		{ "Soft Selection",		&FTerrainTools::bAutoSoftSel,			"Vertices around the selected one come along, less and less" },
		{ "Lock the Radii",		&FTerrainTools::bLockSliders,			"Both change together" },
		{ "Each Brush Its Own",	&FTerrainTools::bPerTool,				"Every brush keeps its own numbers" },
		{ "Ignore Holes",		&FTerrainTools::bIgnoreInvisibleQuads,	"The mouse goes through holes. Without it they can be closed." },
		{ "Move Actors",		&FTerrainTools::bMoveActors,			"Those with bAutoAlignToTerrain stay as high above the terrain as they are" },
	};
	if (ImGui::BeginTable("##switches", 2))
	{
		for (const auto& Entry : Switches)
		{
			bool bOn = Tools.*Entry.Value != 0;
			ImGui::TableNextColumn();
			if (ImGui::Checkbox(Entry.Name, &bOn))
				Tools.*Entry.Value = bOn;
			ImGui::SetItemTooltip("%s", Entry.Hint);
		}
		ImGui::EndTable();
	}
	const INT Count = Terrain->SelectedVertices.Num();
	const auto Button = [&](const char* Text, const TCHAR* Command, const char* Hint)
	{
		if (ImGui::Button(Text))
			Later([Command]
			{
				GUnrealEd->Exec(Command);
				GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
			});
		ImGui::SetItemTooltip("%s", Hint);
		ImGui::SameLine(0.f, Gap);
	};
	ImGui::BeginDisabled(!Count || !bEditing || Tools.CurrentBrush->ID != TB_VertexEdit);
	Button("Select Around", TEXT("TERRAIN SOFTSELECT"), "Vertices in the radii around the selected ones");
	Button("Only the Full Ones", TEXT("TERRAIN SOFTDESELECT"), "Deselects all that are not fully selected");
	Button("None", TEXT("TERRAIN DESELECT"), "Deselects everything");
	Button("Reset", TEXT("TERRAIN RESETMOVE"), "Back to the heights when they were selected");
	ImGui::EndDisabled();
	ImGui::Text(" %i", Count);
	if (bChanged)
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	Layers.
-----------------------------------------------------------------------------*/

void FTerrainWindow::ShowLayers(ATerrainInfo* Terrain)
{
	guard(FTerrainWindow::ShowLayers);
	const FLOAT Row = ImGui::GetFontSize() * 2.2f;
	const INT Count = CountLayers(Terrain), Current = GTerrainTools.CurrentLayer, Chosen = Current > 0 && Current <= Count ? Current - 1 : INDEX_NONE;
	const auto Swap = [this, Chosen](INT Other)
	{
		Change(TEXT("Move Terrain Layer"), [Chosen, Other](ATerrainInfo* Info) { Exchange(Info->Layers[Chosen], Info->Layers[Other]); });
		GTerrainTools.CurrentLayer = Other + 1;
	};
	if (AssetButton(ICON_New, "New Layer Over the Chosen One...", Count < ATerrainInfo::MAX_LAYERS))
		Ask(ASK_Layer);
	if (AssetButton(ICON_Copy, "Duplicate", Chosen >= 0 && Count < ATerrainInfo::MAX_LAYERS))
	{
		Change(TEXT("Duplicate Terrain Layer"), [Chosen, Count](ATerrainInfo* Info)
		{
			for (INT Index = Count; Index > Chosen; --Index)
				Info->Layers[Index] = Info->Layers[Index - 1];
		});
		GTerrainTools.CurrentLayer = Chosen + 2;
	}
	if (AssetButton(ICON_Trash, "Delete", Chosen >= 0))
	{
		Change(TEXT("Delete Terrain Layer"), [Chosen](ATerrainInfo* Info)
		{
			for (INT Index = Chosen; Index + 1 < ATerrainInfo::MAX_LAYERS; ++Index)
				Info->Layers[Index] = Info->Layers[Index + 1];
			appMemzero(&Info->Layers[ATerrainInfo::MAX_LAYERS - 1], sizeof(FTerrainLayer));
		});
		GTerrainTools.CurrentLayer = Chosen;
	}
	ImGui::PushID("up");
	if (ImGui::ArrowButton("##up", ImGuiDir_Up) && Chosen > 0)
		Swap(Chosen - 1);
	ImGui::SetItemTooltip("Draw it earlier");
	ImGui::SameLine(0.f, 3.f);
	if (ImGui::ArrowButton("##down", ImGuiDir_Down) && Chosen >= 0 && Chosen + 1 < Count)
		Swap(Chosen + 1);
	ImGui::SetItemTooltip("Draw it later, over the others");
	ImGui::SameLine();
	ImGui::PopID();
	if (AssetButton(ICON_Grid, "Show the Triangles of All Layers", true, Terrain->ShowGrid != 0))
	{
		Terrain->ShowGrid = Terrain->ShowGrid ? 0 : -1;
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	ImGui::NewLine();

	// A row for the heights, then the layers from the lowest one.
	for (INT Index = 0; Index <= Count; ++Index)
	{
		ImGui::PushID(Index);
		const FTerrainLayer* const Layer = Index ? &Terrain->Layers[Index - 1] : NULL;
		const ImVec2 Corner = ImGui::GetCursorPos();
		if (ImGui::Selectable("##layer", Current == Index, ImGuiSelectableFlags_AllowOverlap, ImVec2(0, Row)))
			Choose(Index, Layer ? Layer->AlphaMap : NULL);
		ImGui::SetCursorPos(Corner);
		ShowPreview(Index, Layer ? Layer->AlphaMap : Terrain->TerrainMap, Row);
		ImGui::SameLine(0.f, 4.f);
		if (Layer && Layer->Texture)
			ImGui::Image(GuiPicture(Layer->Texture), ImVec2(Row, Row));
		else
			ImGui::Dummy(ImVec2(Row, Row));
		ImGui::SameLine();
		ImGui::BeginGroup();
		if (Layer)
		{
			ImGui::Text("%i  %s", Index, Layer->Texture ? Layer->Texture->GetName() : "No texture");
			ImGui::TextDisabled("%s", Layer->AlphaMap ? Layer->AlphaMap->GetName() : "No alpha map");
		}
		else
		{
			ImGui::TextUnformatted("Heights");
			ImGui::TextDisabled("%s", Terrain->TerrainMap ? Terrain->TerrainMap->GetName() : "No picture");
		}
		ImGui::EndGroup();
		if (Layer)
		{
			ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight() * 1.3f);
			const DWORD Bit = 1u << (Index - 1);
			if (AssetButton(ICON_Grid, "Show Its Triangles", true, (Terrain->ShowGrid & Bit) != 0))
			{
				Terrain->ShowGrid ^= Bit;
				GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
			}
		}
		ImGui::SetCursorPos(ImVec2(Corner.x, Corner.y + Row + ImGui::GetStyle().ItemSpacing.y));
		ImGui::Dummy(ImVec2(0, 0));
		ImGui::PopID();
	}
	if (Chosen >= 0)
		ShowLayer(Terrain, Chosen);
	unguard;
}

// Changes at once, and makes one step for undo of all of it.
bool FTerrainWindow::EditLayerNumber(ATerrainInfo* Terrain, const char* Text, FLOAT* Values, INT Count, FLOAT Speed, const char* Format)
{
	Label(Text);
	ImGui::PushID(Text);
	FLOAT New[2] = { Values[0], Count > 1 ? Values[1] : 0.f };
	const bool bChanged = ImGui::DragScalarN("##value", ImGuiDataType_Float, New, Count, Speed, NULL, NULL, Format);
	if (ImGui::IsItemActivated())
		Edit.reset(new FTerrainStroke(Terrain, NULL));
	if (bChanged)
	{
		for (INT Index = 0; Index < Count; ++Index)
			Values[Index] = New[Index];
		Terrain->CalcLayerTexCoords();
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	if (ImGui::IsItemDeactivated() && Edit)
	{
		Edit->Finish(TEXT("Change Terrain Layer"));
		Edit.reset();
	}
	ImGui::PopID();
	return bChanged;
}

void FTerrainWindow::ShowLayer(ATerrainInfo* Terrain, INT Index)
{
	guard(FTerrainWindow::ShowLayer);
	FTerrainLayer& Layer = Terrain->Layers[Index];
	ImGui::SeparatorText(*FString::Printf(TEXT("Layer %i"), Index + 1));
	UMaterial* const Material = GUnrealEd->CurrentMaterial;
	UTexture* const Texture = GetChosenTexture();
	ImGui::BeginDisabled(!Material);
	if (ImGui::Button("Use the Chosen Texture"))
		Change(TEXT("Texture of Terrain Layer"), [Index, Material](ATerrainInfo* Info) { Info->Layers[Index].Texture = Material; });
	ImGui::EndDisabled();
	if (Material)
		ImGui::SetItemTooltip("%s", Material->GetPathName());
	ImGui::SameLine(0.f, 3.f);
	ImGui::BeginDisabled(!Texture || Texture->Format != TEXF_RGBA8);
	if (ImGui::Button("Use It as the Alpha Map"))
		Change(TEXT("Alpha Map of Terrain Layer"), [Index, Texture](ATerrainInfo* Info) { Info->Layers[Index].AlphaMap = Texture; });
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("Only textures with the format RGBA8 can be painted on");

	EditLayerNumber(Terrain, "Tiles", &Layer.UScale, 2, 0.02f, "%.3g");
	EditLayerNumber(Terrain, "Place", &Layer.UPan, 2, 0.01f, "%.3f");
	FLOAT Degrees = Layer.TextureRotation * 360.f / 65536.f;
	if (EditLayerNumber(Terrain, "Rotation", &Degrees, 1, 0.5f, "%.1f\xc2\xb0"))
	{
		Layer.TextureRotation = Degrees * 65536.f / 360.f;
		Terrain->CalcLayerTexCoords();
	}
	INT Axis = Layer.TextureMapAxis;
	Label("Seen From");
	if (ImGui::Combo("##axis", &Axis, "Above\0Front\0Side\0"))
		Change(TEXT("Direction of Terrain Layer"), [Index, Axis](ATerrainInfo* Info) { Info->Layers[Index].TextureMapAxis = Axis; });
	unguard;
}

/*-----------------------------------------------------------------------------
	Decorations.
-----------------------------------------------------------------------------*/

void FTerrainWindow::ShowDecorations(ATerrainInfo* Terrain)
{
	guard(FTerrainWindow::ShowDecorations);
	const INT Count = Terrain->DecoLayers.Num(), Chosen = GTerrainTools.CurrentLayer >= FIRST_DECORATION ? GTerrainTools.CurrentLayer - FIRST_DECORATION : INDEX_NONE;
	if (AssetButton(ICON_New, "New Decoration"))
		Later([this, Place = Chosen >= 0 ? Chosen + 1 : Count]
		{
			ATerrainInfo* const Info = GetCurrentTerrain();
			if (!Info || Place > Info->DecoLayers.Num())
				return;
			ChangeTerrain(Info, TEXT("New Terrain Decoration"), [&]
			{
				Info->DecoLayers.InsertZeroed(Place);
				FDecorationLayer& Layer = Info->DecoLayers(Place);
				Layer.ShowOnTerrain = 1;
				Layer.DensityMultiplier = 0.1f;
				Layer.FadeoutRadius = FRange(4096.f, 6144.f);
				Layer.MaxPerQuad = 1;
				Layer.ScaleMultiplier = FVector(1, 1, 1);
				Layer.StaticMesh = GUnrealEd->CurrentStaticMesh;
			});
			Choose(FIRST_DECORATION + Place, NULL);
		});
	if (AssetButton(ICON_Copy, "Duplicate", Chosen >= 0))
	{
		Change(TEXT("Duplicate Terrain Decoration"), [Chosen](ATerrainInfo* Info)
		{
			const FDecorationLayer Copy = Info->DecoLayers(Chosen);
			Info->DecoLayers.InsertZeroed(Chosen + 1);
			Info->DecoLayers(Chosen + 1) = Copy;
		});
	}
	if (AssetButton(ICON_Trash, "Delete", Chosen >= 0))
	{
		Change(TEXT("Delete Terrain Decoration"), [Chosen](ATerrainInfo* Info) { Info->DecoLayers.Remove(Chosen); });
		Choose(0, NULL);
		ImGui::NewLine();
		return;
	}
	UBOOL bAnyShown = 0;
	for (INT Index = 0; Index < Count; ++Index)
		bAnyShown |= Terrain->DecoLayers(Index).ShowOnTerrain;
	if (AssetButton(ICON_Eye, bAnyShown ? "Hide All of Them" : "Show All of Them", Count > 0, bAnyShown != 0))
		Change(TEXT("Show Terrain Decorations"), [bAnyShown](ATerrainInfo* Info)
		{
			for (INT Index = 0; Index < Info->DecoLayers.Num(); ++Index)
				Info->DecoLayers(Index).ShowOnTerrain = !bAnyShown;
		});
	ImGui::NewLine();
	for (INT Index = 0; Index < Count; ++Index)
	{
		const FDecorationLayer& Layer = Terrain->DecoLayers(Index);
		ImGui::PushID(Index);
		const FLOAT Eye = ImGui::GetFrameHeight() * 1.3f;
		if (ImGui::Selectable(*FString::Printf(TEXT("%i  %s"), Index + 1, Layer.StaticMesh ? Layer.StaticMesh->GetName() : TEXT("No mesh")), Chosen == Index, ImGuiSelectableFlags_AllowOverlap, ImVec2(0, ImGui::GetFrameHeight())))
			Choose(FIRST_DECORATION + Index, Layer.DensityMap);
		ImGui::SameLine(ImGui::GetContentRegionMax().x - Eye);
		if (AssetButton(Layer.ShowOnTerrain ? ICON_Eye : ICON_EyeOff, "Show on the Terrain"))
			Change(TEXT("Show Terrain Decoration"), [Index](ATerrainInfo* Info) { Info->DecoLayers(Index).ShowOnTerrain = !Info->DecoLayers(Index).ShowOnTerrain; });
		ImGui::NewLine();
		ImGui::PopID();
	}
	if (Chosen >= 0)
		ShowDecoration(Terrain, Chosen);
	unguard;
}

void FTerrainWindow::ShowDecoration(ATerrainInfo* Terrain, INT Index)
{
	guard(FTerrainWindow::ShowDecoration);
	const FDecorationLayer& Layer = Terrain->DecoLayers(Index);
	ImGui::SeparatorText(*FString::Printf(TEXT("Decoration %i"), Index + 1));
	UStaticMesh* const Mesh = GUnrealEd->CurrentStaticMesh;
	ImGui::BeginDisabled(!Mesh);
	if (ImGui::Button("Use the Chosen Static Mesh"))
		Change(TEXT("Mesh of Terrain Decoration"), [Index, Mesh](ATerrainInfo* Info) { Info->DecoLayers(Index).StaticMesh = Mesh; });
	ImGui::EndDisabled();
	if (Mesh)
		ImGui::SetItemTooltip("%s", Mesh->GetPathName());

	static const struct { const char* Name; UTexture* FDecorationLayer::*Map; EQuestion Question; const char* Hint; } Maps[] =
	{
		{ "Density",	&FDecorationLayer::DensityMap,	ASK_Density,	"How many there are" },
		{ "Size",		&FDecorationLayer::ScaleMap,	ASK_Scale,		"How big they are" },
		{ "Color",		&FDecorationLayer::ColorMap,	ASK_Color,		"Which color they have" },
	};
	UTexture* const Texture = GetChosenTexture();
	for (const auto& Entry : Maps)
	{
		UTexture* const Map = Layer.*Entry.Map;
		ImGui::PushID(Entry.Name);
		ImGui::AlignTextToFramePadding();
		if (ImGui::RadioButton(Entry.Name, Map && GTerrainTools.CurrentAlphaMap == Map) && Map)
			GTerrainTools.CurrentAlphaMap = Map;
		ImGui::SetItemTooltip("%s. The brushes paint the one that is marked.", Entry.Hint);
		ImGui::SameLine(ImGui::GetFontSize() * 7.f);
		if (AssetButton(ICON_New, "New Picture..."))
			Ask(Entry.Question);
		if (AssetButton(ICON_Left, "Use the Chosen Texture", Texture && Texture->Format == TEXF_RGBA8))
			Change(TEXT("Picture of Terrain Decoration"), [Index, Texture, Member = Entry.Map](ATerrainInfo* Info) { Info->DecoLayers(Index).*Member = Texture; });
		if (AssetButton(ICON_Close, "None", Map != NULL))
			Change(TEXT("Picture of Terrain Decoration"), [Index, Member = Entry.Map](ATerrainInfo* Info) { Info->DecoLayers(Index).*Member = NULL; });
		ImGui::TextDisabled("%s", Map ? Map->GetName() : "None");
		ImGui::PopID();
	}
	// The change waits until the number is done, because all decorations are made anew.
	const FLOAT Known[3][2] =
	{
		{ Layer.DensityMultiplier.Min, Layer.DensityMultiplier.Max },
		{ Layer.ScaleMultiplier.X.Min, Layer.ScaleMultiplier.X.Max },
		{ Layer.FadeoutRadius.Min, Layer.FadeoutRadius.Max },
	};
	static const char* const RangeNames[] = { "Density", "Size", "Fade Out" };
	static const char* const RangeHints[] = { "The least and the most in a part of the terrain, by chance", "The smallest and the largest", "From which distance they get smaller and from which they are gone" };
	for (INT Kind = 0; Kind < 3; ++Kind)
	{
		FLOAT* const Values = Ranges[Kind];
		if (TypedRange != Kind)
			appMemcpy(Values, Known[Kind], sizeof(Known[Kind]));
		ImGui::PushID(Kind);
		Label(RangeNames[Kind]);
		ImGui::InputFloat2("##range", Values, "%g");
		if (ImGui::IsItemActive())
			TypedRange = Kind;
		else if (TypedRange == Kind)
			TypedRange = INDEX_NONE;
		if (ImGui::IsItemDeactivatedAfterEdit())
			Change(TEXT("Change Terrain Decoration"), [Index, Kind, Least = Max(Values[0], 0.f), Most = Max(Values[1], 0.f)](ATerrainInfo* Info)
			{
				FDecorationLayer& Changed = Info->DecoLayers(Index);
				const FRange New(Least, Most);
				if (Kind == 0)
					Changed.DensityMultiplier = New;
				else if (Kind == 1)
					Changed.ScaleMultiplier.X = Changed.ScaleMultiplier.Y = Changed.ScaleMultiplier.Z = New;
				else
					Changed.FadeoutRadius = New;
			});
		ImGui::SetItemTooltip("%s", RangeHints[Kind]);
		ImGui::PopID();
	}
	INT NewMost = Layer.MaxPerQuad;
	Label("Most in a Square");
	if (ImGui::InputInt("##most", &NewMost) && NewMost != Layer.MaxPerQuad)
		Change(TEXT("Number of Terrain Decorations"), [Index, New = Clamp(NewMost, 0, 64)](ATerrainInfo* Info) { Info->DecoLayers(Index).MaxPerQuad = New; });
	static const struct { const char* Name; UBOOL FDecorationLayer::*Value; } Switches[] =
	{
		{ "Follow the Slope",	&FDecorationLayer::AlignToTerrain },
		{ "Turn by Chance",		&FDecorationLayer::RandomYaw },
		{ "Also in Holes",		&FDecorationLayer::ShowOnInvisibleTerrain },
	};
	for (const auto& Entry : Switches)
	{
		bool bOn = Layer.*Entry.Value != 0;
		if (ImGui::Checkbox(Entry.Name, &bOn))
			Change(TEXT("Change Terrain Decoration"), [Index, bOn, Member = Entry.Value](ATerrainInfo* Info) { Info->DecoLayers(Index).*Member = bOn; });
	}
	ImGui::TextDisabled("The rest is in the properties of the terrain.");
	unguard;
}

/*-----------------------------------------------------------------------------
	All of it.
-----------------------------------------------------------------------------*/

void FTerrainWindow::ShowHills(ATerrainInfo* Terrain)
{
	Label("Number");
	ImGui::DragInt("##steps", &HillSteps, 0.1f, 1, 100, "%d", ImGuiSliderFlags_AlwaysClamp);
	ImGui::SetItemTooltip("Hills along the whole terrain");
	Label("Height");
	ImGui::DragFloat("##strength", &HillStrength, 1.f, 1.f, 2000.f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::Checkbox("In the whole terrain", &bAllHills);
	ImGui::SetItemTooltip("Instead of the heights that are there. Otherwise they are added in the rectangle of the brush Select.");
	const UBOOL bPossible = Terrain->TerrainMap && (bAllHills || GTerrainTools.CurrentBrush->ID == TB_Select);
	ImGui::BeginDisabled(!bPossible);
	if (ImGui::Button("Make Hills"))
		Later([this]
		{
			if (ATerrainInfo* const Chosen = GetCurrentTerrain())
				MakeHills(Chosen, HillSteps, HillStrength, bAllHills);
		});
	ImGui::EndDisabled();
	if (!bPossible)
	{
		ImGui::SameLine();
		ImGui::TextDisabled("Needs a rectangle of the brush Select");
	}
}

void FTerrainWindow::Show()
{
	guard(FTerrainWindow::Show);
	if (!bOpen)
		return;
	const FLOAT Em = ImGui::GetFontSize();
	const ImGuiViewport* const Screen = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(ImVec2(Em * 27.f, Screen->WorkSize.y * 0.84f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImVec2(Screen->WorkPos.x + Screen->WorkSize.x - Em, Screen->WorkPos.y + Em * 4.f), ImGuiCond_FirstUseEver, ImVec2(1.f, 0.f));
	if (bFocus)
		ImGui::SetNextWindowFocus();
	bFocus = 0;
	bool bStays = true;
	if (ImGui::Begin("Terrain", &bStays))
	{
		// Painting changes the pictures all the time.
		bRefreshPreviews |= appSeconds() - PreviewTime > 0.5;
		if (bRefreshPreviews)
			PreviewTime = appSeconds();
		ATerrainInfo* const Terrain = GetCurrentTerrain();
		ShowTerrains(Terrain);
		if (Terrain)
		{
			if (ImGui::CollapsingHeader("Brushes", ImGuiTreeNodeFlags_DefaultOpen))
				ShowBrushes(Terrain);
			if (ImGui::CollapsingHeader("Layers", ImGuiTreeNodeFlags_DefaultOpen))
				ShowLayers(Terrain);
			ImGui::PushID("decorations");
			if (ImGui::CollapsingHeader("Decorations", ImGuiTreeNodeFlags_DefaultOpen))
				ShowDecorations(Terrain);
			ImGui::PopID();
			if (ImGui::CollapsingHeader("Hills by Chance"))
				ShowHills(Terrain);
		}
		else
			Edit.reset();
		bRefreshPreviews = 0;
		ShowQuestion();
	}
	ImGui::End();
	bOpen = bStays;
	unguard;
}
