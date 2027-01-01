// Shows the variables of objects as a tree with a field for each of them.
#include "PropertyPanel.h"

#include <algorithm>
#include <math.h>

#include "imgui_internal.h"

static const TCHAR* const Different = TEXT("(different)");

FPropertyPanel::~FPropertyPanel()
{
	if (bLive && bStep)
		FEditedObjects::EndStep();
}

const FPropertyPlace& FPropertyPanel::Place(UProperty* Property, const FPropertyPlace* Owner, INT Index)
{
	Places.emplace_back(Property, Owner, Index);
	return Places.back();
}

void FPropertyPanel::SetLive(const std::function<void()>& InChange)
{
	if (!bLive && bStep)
		FEditedObjects::BeginStep();
	bLive = 1;
	Change = InChange;
}

static UBOOL Contains(const TCHAR* Text, const char* Part)
{
	return !*Part || ImStristr(Text, NULL, Part, NULL) != NULL;
}

void FPropertyPanel::Show(const FEditedObjects& Edited)
{
	guard(FPropertyPanel::Show);
	Places.clear();
	Parts.clear();
	Change = nullptr;
	if (!bLive)
		bStep = !Edited.DefaultsOf;
	if (Edited.Objects.Num())
	{
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 9.f);
		ImGui::InputTextWithHint("##filter", "Search", Filter, sizeof(Filter), ImGuiInputTextFlags_EscapeClearsAll);
		ImGui::SameLine();
		bool bOnly = bOnlyChanged != 0;
		if (ImGui::Checkbox("Only changed", &bOnly))
			bOnlyChanged = bOnly;
		ImGui::SetItemTooltip("Only what is not like the defaults of the class");

		ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(ImGui::GetStyle().CellPadding.x, 1.f));
		if (ImGui::BeginTable("variables", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY))
		{
			ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.45f);
			ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.55f);
			ImGui::PushID(*Filter || bOnlyChanged ? "found" : "all");		// What a search opens is closed again after it.
			ShowVariables(Edited, 1);
			ImGui::PopID();
			ImGui::EndTable();
		}
		ImGui::PopStyleVar();
	}
	if (Change)
		Change();
	if (bLive && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		bLive = 0;
		DragRest = 0.0;
		if (bStep)
			FEditedObjects::EndStep();
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Rows.
-----------------------------------------------------------------------------*/

void FPropertyPanel::ShowVariables(const FEditedObjects& Edited, UBOOL bTop)
{
	guard(FPropertyPanel::ShowVariables);
	struct FRow
	{
		UProperty*		Property;
		const TCHAR*	Category;
	};
	std::vector<FRow> Rows;
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Edited.Class); It; ++It)
	{
		if (!(It->PropertyFlags & CPF_Edit) || Edited.Class->HideCategories.FindItemIndex(It->Category) != INDEX_NONE)
			continue;
		if (Edited.bSettings && Edited.Class != It->GetOwnerClass() && It->PropertyFlags & CPF_GlobalConfig)
			continue;
		if (bTop)
		{
			if (OnlyCategory != NAME_None && It->Category != OnlyCategory)
				continue;
			if (!Contains(It->GetName(), Filter) && !Contains(*It->Category, Filter))
				continue;
			if (bOnlyChanged && !Edited.IsChanged(Place(*It, NULL, It->ArrayDim > 1 ? INDEX_NONE : 0)))
				continue;
		}
		Rows.push_back({ *It, *It->Category });
	}
	const UBOOL bCategories = bTop && OnlyCategory == NAME_None && !(Edited.Class->ClassFlags & CLASS_CollapseCategories);
	std::stable_sort(Rows.begin(), Rows.end(), [&](const FRow& A, const FRow& B)
	{
		const INT Order = bCategories ? appStricmp(A.Category, B.Category) : 0;
		return Order ? Order < 0 : appStricmp(A.Property->GetName(), B.Property->GetName()) < 0;
	});

	const TCHAR* Category = NULL;
	UBOOL bOpen = 1;
	for (const FRow& Row : Rows)
	{
		if (bCategories && Row.Category != Category)
		{
			if (Category && bOpen)
				ImGui::TreePop();
			Category = Row.Category;
			ImGui::TableNextRow(0, ImGui::GetFrameHeight());
			ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImGuiCol_TableHeaderBg));
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			if (*Filter || bOnlyChanged)
				ImGui::SetNextItemOpen(true);
			bOpen = ImGui::TreeNodeEx(Category, ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick);
			if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
				ImGui::GetStateStorage()->SetInt(ImGui::GetID(Category), !bOpen);
			ImGui::TableNextColumn();
			if (!appStricmp(Category, TEXT("LightColor")))
				ShowLightColor(Edited);
		}
		if (bOpen)
			ShowVariable(Edited, Place(Row.Property, NULL, Row.Property->ArrayDim > 1 ? INDEX_NONE : 0), Row.Property->GetName());
	}
	if (Category && bOpen)
		ImGui::TreePop();
	if (Rows.empty())
	{
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TextDisabled("Nothing here");
	}
	unguard;
}

// The fields that a small structure shows in one line, like X, Y and Z.
static std::vector<UProperty*> GetNumbers(const UStruct* Struct)
{
	std::vector<UProperty*> Result;
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(const_cast<UStruct*>(Struct)); It; ++It)
	{
		if (!(It->PropertyFlags & CPF_Edit))
			continue;
		if (Result.size() == 4 || It->ArrayDim != 1 || !(It->IsA(UFloatProperty::StaticClass()) || It->IsA(UIntProperty::StaticClass())))
			return {};
		Result.push_back(*It);
	}
	return Result;
}

static UBOOL IsColor(const UStructProperty* Property)
{
	return Property && !appStricmp(Property->Struct->GetName(), TEXT("Color"));
}

static UBOOL IsFixed(const FPropertyPlace& Place)
{
	for (const FPropertyPlace* Step = &Place; Step; Step = Step->Owner)
		if (Step->Property->PropertyFlags & CPF_EditConst)
			return 1;
	return 0;
}

void FPropertyPanel::ShowVariable(const FEditedObjects& Edited, const FPropertyPlace& Place, const TCHAR* Label)
{
	guard(FPropertyPanel::ShowVariable);
	UBOOL bDiffers = 0;
	BYTE* const Value = Edited.Value(Place, bDiffers);
	if (!Value)
		return;
	const UObjectProperty* const Reference = Cast<UObjectProperty>(Place.Property);
	const UBOOL bInline = Reference && Place.Property->PropertyFlags & (CPF_EditInline | CPF_EditInlineUse);
	const UBOOL bParts = Place.IsFixedArray() || Cast<UArrayProperty>(Place.Property) || Cast<UStructProperty>(Place.Property) || bInline;

	ImGui::TableNextRow(0, ImGui::GetFrameHeight());
	ImGui::TableNextColumn();
	ImGui::PushID(Label);
	ImGui::AlignTextToFramePadding();
	const UBOOL bChanged = Edited.IsChanged(Place);
	if (bChanged)
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
	ImGuiTreeNodeFlags Flags = ImGuiTreeNodeFlags_SpanAvailWidth;
	if (!bParts)
		Flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
	if (bInline && !bDiffers && !*(UObject**)Value && Place.IsItem())
		ImGui::SetNextItemOpen(true, ImGuiCond_Once);			// Shows the button for a new one.
	const UBOOL bOpen = ImGui::TreeNodeEx("##row", Flags, "%s", Label);
	if (bChanged)
		ImGui::PopStyleColor();
	ShowContextMenu(Edited, Place);

	ImGui::TableNextColumn();
	ImGui::BeginDisabled(IsFixed(Place) != 0);
	ShowValue(Edited, Place, Value, bDiffers);
	ImGui::EndDisabled();
	if (bParts && bOpen)
	{
		ShowParts(Edited, Place, Value);
		ImGui::TreePop();
	}
	ImGui::PopID();
	unguard;
}

void FPropertyPanel::ShowParts(const FEditedObjects& Edited, const FPropertyPlace& Owner, BYTE* Value)
{
	guard(FPropertyPanel::ShowParts);
	if (Owner.IsFixedArray())
	{
		for (INT Index = 0; Index < Owner.Property->ArrayDim; ++Index)
			ShowVariable(Edited, Place(Owner.Property, Owner.Owner, Index), *FString::Printf(TEXT("[%i]"), Index));
	}
	else if (const UArrayProperty* const List = Cast<UArrayProperty>(Owner.Property))
	{
		for (INT Index = 0; Index < ((FArray*)Value)->Num(); ++Index)
			ShowVariable(Edited, Place(List->Inner, &Owner, Index), *FString::Printf(TEXT("[%i]"), Index));
	}
	else if (const UStructProperty* const Structure = Cast<UStructProperty>(Owner.Property))
	{
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Structure->Struct); It; ++It)
			if (It->PropertyFlags & CPF_Edit)
				ShowVariable(Edited, Place(*It, &Owner, It->ArrayDim > 1 ? INDEX_NONE : 0), It->GetName());
	}
	else
	{
		Parts.emplace_back();
		FEditedObjects& Inside = Parts.back();
		for (INT Index = 0; Index < Edited.Objects.Num(); ++Index)
			if (UObject* const Object = *(UObject**)Owner.ValueIn(Edited.Objects(Index)))
				Inside.Objects.FindItemIndex(Object) == INDEX_NONE ? Inside.Add(Object) : void();
		if (Inside.Objects.Num())
		{
			if (Owner.Property->PropertyFlags & CPF_EditInlineNotify)
				Inside.Owner = &Edited;
			ShowVariables(Inside, 0);
		}
		else
			ShowNewObject(Edited, Owner);
	}
	unguard;
}

void FPropertyPanel::ShowContextMenu(const FEditedObjects& Edited, const FPropertyPlace& Place)
{
	guard(FPropertyPanel::ShowContextMenu);
	UProperty* const Property = Place.Property;
	if (ImGui::BeginItemTooltip())
	{
		FString Type = Property->GetClass()->GetName();
		Type = Type.Left(Type.InStr(TEXT("Property")) == INDEX_NONE ? Type.Len() : Type.InStr(TEXT("Property")));
		if (const UStructProperty* const Structure = Cast<UStructProperty>(Property))
			Type = Structure->Struct->GetName();
		else if (const UObjectProperty* const Reference = Cast<UObjectProperty>(Property))
			Type = Reference->PropertyClass ? Reference->PropertyClass->GetName() : TEXT("Object");
		ImGui::TextUnformatted(*FString::Printf(TEXT("%s %s"), *Type, Property->GetName()));
		if (const UClass* const Class = Property->GetOwnerClass())
			ImGui::TextDisabled("%s", *FString::Printf(TEXT("of %s"), Class->GetName()));
		ImGui::EndTooltip();
	}
	if (!ImGui::BeginPopupContextItem("##menu"))
		return;
	if (ImGui::MenuItem("Copy the Name"))
		ImGui::SetClipboardText(Property->GetName());
	if (!Place.IsFixedArray())
	{
		const UBOOL bFixed = IsFixed(Place);
		if (ImGui::MenuItem("Copy the Value"))
			ImGui::SetClipboardText(*Place.Text(Edited.Objects(0)));
		const char* const Clipboard = ImGui::GetClipboardText();
		if (ImGui::MenuItem("Paste the Value", NULL, false, !bFixed && Clipboard && *Clipboard))
			Change = [&Edited, &Place, Text = FString(Clipboard)] { Edited.SetText(Place, *Text); };
	}
	ImGui::Separator();
	if (ImGui::MenuItem("Reset to the Default", NULL, false, !IsFixed(Place) && Edited.IsChanged(Place)))
		Change = [&Edited, &Place] { Edited.Reset(Place); };
	ImGui::EndPopup();
	unguard;
}

/*-----------------------------------------------------------------------------
	Values.
-----------------------------------------------------------------------------*/

void FPropertyPanel::ShowValue(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value, UBOOL bDiffers)
{
	guard(FPropertyPanel::ShowValue);
	UProperty* const Property = Place.Property;
	FLOAT Width = ImGui::GetContentRegionAvail().x;
	const FLOAT Space = ImGui::GetStyle().ItemInnerSpacing.x;
	const ImVec2 Square(ImGui::GetFrameHeight(), ImGui::GetFrameHeight());

	// An item of a list can be taken out, and others put before it.
	if (Place.IsItem() && !(Place.Owner->Property->PropertyFlags & CPF_EditConstArray))
	{
		const FPropertyPlace& List = *Place.Owner;
		const INT Index = Place.Index;
		Width -= (Square.x + Space) * 3.f;
		const FLOAT Start = ImGui::GetCursorPosX();
		ImGui::SetCursorPosX(Start + Width + Space);
		if (ImGui::ArrowButton("##up", ImGuiDir_Up) && Index > 0)
			Change = [&Edited, &List, Index] { Edited.Swap(List, Index, Index - 1); };
		ImGui::SetItemTooltip("Swap with the item above");
		ImGui::SameLine(0.f, Space);
		if (ImGui::Button("+", Square))
			Change = [&Edited, &List, Index] { Edited.Insert(List, Index); };
		ImGui::SetItemTooltip("Insert an item before this one");
		ImGui::SameLine(0.f, Space);
		if (ImGui::Button("x", Square))
			Change = [&Edited, &List, Index] { Edited.Remove(List, Index); };
		ImGui::SetItemTooltip("Delete this item");
		ImGui::SameLine();
		ImGui::SetCursorPosX(Start);
	}

	if (Place.IsFixedArray())
	{
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("%i items", Property->ArrayDim);
	}
	else if (const UArrayProperty* const List = Cast<UArrayProperty>(Property))
	{
		const INT Count = ((FArray*)Value)->Num();
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("%s", bDiffers ? Different : *FString::Printf(Count == 1 ? TEXT("%i item") : TEXT("%i items"), Count));
		if (List->PropertyFlags & CPF_EditConstArray)
			return;
		ImGui::SameLine();
		if (ImGui::Button("Add"))
		{
			ImGui::GetStateStorage()->SetInt(ImGui::GetID("##row"), 1);
			Change = [&Edited, &Place] { Edited.Insert(Place, MAXINT); };
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(!Count);
		if (ImGui::Button("Empty"))
			Change = [&Edited, &Place] { Edited.Clear(Place); };
		ImGui::EndDisabled();
	}
	else if (Property->IsA(UBoolProperty::StaticClass()))
	{
		bool bValue = Property->HasValue(Value) != 0;
		ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, bDiffers != 0);
		if (ImGui::Checkbox("##value", &bValue))
			Change = [&Edited, &Place, bNew = bDiffers ? 1 : (UBOOL)bValue] { Edited.SetBool(Place, bNew); };
		ImGui::PopItemFlag();
	}
	else if (const UByteProperty* const Byte = Cast<UByteProperty>(Property); Byte && Byte->Enum)
	{
		const TArray<FName>& Names = Byte->Enum->Names;
		ImGui::SetNextItemWidth(Width);
		if (ImGui::BeginCombo("##value", bDiffers ? Different : *Value < Names.Num() ? *Names(*Value) : "", ImGuiComboFlags_HeightLarge))
		{
			for (INT Index = 0; Index < Names.Num(); ++Index)
			{
				if (ImGui::Selectable(*Names(Index), !bDiffers && *Value == Index))
					Change = [&Edited, &Place, Index] { Edited.SetByte(Place, Index); };
				if (!bDiffers && *Value == Index && ImGui::IsWindowAppearing())
					ImGui::SetScrollHereY();
			}
			ImGui::EndCombo();
		}
	}
	else if (Byte)
	{
		const FLOAT Field = Min(Width, ImGui::GetFontSize() * 3.5f);
		ShowNumber(Edited, Place, Value, bDiffers, Field);
		if (Width > Field * 1.8f)
		{
			ImGui::SameLine(0.f, Space);
			ImGui::SetNextItemWidth(Width - Field - Space);
			INT Number = *Value;
			if (ImGui::SliderInt("##slider", &Number, 0, 255, "", ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp))
				SetLive([&Edited, &Place, Number] { Edited.SetByte(Place, Number); });
		}
	}
	else if (Property->IsA(UIntProperty::StaticClass()) || Property->IsA(UFloatProperty::StaticClass()))
		ShowNumber(Edited, Place, Value, bDiffers, Width);
	else if (Property->IsA(UNameProperty::StaticClass()) && Property->GetFName() == NAME_InitialState)
		ShowStates(Edited, Place, bDiffers);
	else if (Property->IsA(UStructProperty::StaticClass()))
		ShowStructure(Edited, Place, Value, bDiffers, Width);
	else if (Property->IsA(UObjectProperty::StaticClass()))
		ShowObject(Edited, Place, Value, bDiffers, Width);
	else
		ShowText(Edited, Place, bDiffers, Width);
	unguard;
}

// Dragging changes the number, a click lets one type it or a formula.
void FPropertyPanel::ShowNumber(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value, UBOOL bDiffers, FLOAT Width)
{
	guard(FPropertyPanel::ShowNumber);
	const UProperty* const Property = Place.Property;
	const UBOOL bFloat = Property->IsA(UFloatProperty::StaticClass());
	const DOUBLE Number = bFloat ? *(FLOAT*)Value : Property->IsA(UIntProperty::StaticClass()) ? *(INT*)Value : *Value;
	const FString Text = bFloat ? FString::Printf(TEXT("%.7g"), Number) : FString::Printf(TEXT("%i"), (INT)Number);
	ImGui::PushID(Property);
	const ImGuiID Id = ImGui::GetID("##number");
	ImGui::SetNextItemWidth(Width);
	if (Typing == Id)
	{
		if (bStartTyping)
			ImGui::SetKeyboardFocusHere();
		ImGui::InputText("##typed", Typed, sizeof(Typed), ImGuiInputTextFlags_AutoSelectAll);
		if (ImGui::IsItemDeactivated())
		{
			if (ImGui::IsItemDeactivatedAfterEdit() && Text != Typed)
				Change = [&Edited, &Place, New = FString(Typed)]
				{
					if (!Edited.SetNumber(Place, *New))
						debugf(NAME_Warning, TEXT("This is no number and no formula: %s"), *New);
				};
			Typing = 0;
		}
		else if (!bStartTyping && !ImGui::IsItemActive())
			Typing = 0;
		bStartTyping = 0;
	}
	else
	{
		// The text stands for itself: a percent sign would be a format.
		float Moved = 0.f;
		// Real numbers go in round steps: 0.01, 0.1, 1 or 10, as large as the number asks for.
		const DOUBLE Unit = bFloat ? pow(10.0, floor(log10(Clamp(fabs(Number) * 0.01, 0.01, 10.0)) + 0.001)) : 1.0;
		const FLOAT Speed = bFloat ? (FLOAT)Unit : Max((FLOAT)fabs(Number) * 0.005f, 0.25f);
		ImGui::DragFloat("##number", &Moved, Speed, 0.f, 0.f, bDiffers ? "..." : *Text, ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat);
		if (ImGui::IsItemHovered())
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
		if (Moved != 0.f)
		{
			DragRest += Moved;
			const DOUBLE Step = floor(DragRest / Unit + 0.5) * Unit;
			DragRest -= Step;
			if (Step != 0.0)
				SetLive([&Edited, &Place, Step] { Edited.AddToNumber(Place, Step); });
		}
		if (ImGui::IsItemDeactivated() && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < ImGui::GetIO().MouseDragThreshold * ImGui::GetIO().MouseDragThreshold)
		{
			Typing = Id;
			bStartTyping = 1;
			ImStrncpy(Typed, bDiffers ? "" : *Text, sizeof(Typed));
		}
	}
	ImGui::PopID();
	unguard;
}

void FPropertyPanel::ShowText(const FEditedObjects& Edited, const FPropertyPlace& Place, UBOOL bDiffers, FLOAT Width)
{
	guard(FPropertyPanel::ShowText);
	static char Buffer[4096];
	const FString Text = bDiffers ? FString() : Place.Text(Edited.Objects(0));
	ImStrncpy(Buffer, *Text, sizeof(Buffer));
	ImGui::SetNextItemWidth(Width);
	ImGui::BeginDisabled(Text.Len() >= (INT)sizeof(Buffer) || Cast<UDelegateProperty>(Place.Property) != NULL);
	ImGui::InputTextWithHint("##value", bDiffers ? Different : "", Buffer, sizeof(Buffer));
	if (ImGui::IsItemDeactivatedAfterEdit() && Text != Buffer)
		Change = [&Edited, &Place, New = FString(Buffer)] { Edited.SetText(Place, *New); };
	ImGui::EndDisabled();
	unguard;
}

void FPropertyPanel::ShowStates(const FEditedObjects& Edited, const FPropertyPlace& Place, UBOOL bDiffers)
{
	guard(FPropertyPanel::ShowStates);
	const FString Text = Place.Text(Edited.Objects(0));
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (!ImGui::BeginCombo("##value", bDiffers ? Different : *Text))
		return;
	TArray<FName> States;
	States.AddItem(NAME_None);
	for (TFieldIterator<UState> It(Edited.Class); It; ++It)
		if (It->StateFlags & STATE_Editable)
			States.AddUniqueItem(It->GetFName());
	for (INT Index = 0; Index < States.Num(); ++Index)
		if (ImGui::Selectable(*States(Index), !bDiffers && Text == *States(Index)))
			Change = [&Edited, &Place, Name = FString(*States(Index))] { Edited.SetText(Place, *Name); };
	ImGui::EndCombo();
	unguard;
}

void FPropertyPanel::ShowStructure(const FEditedObjects& Edited, const FPropertyPlace& Owner, BYTE* Value, UBOOL bDiffers, FLOAT Width)
{
	guard(FPropertyPanel::ShowStructure);
	const UStructProperty* const Structure = CastChecked<UStructProperty>(Owner.Property);
	if (IsColor(Structure))
	{
		const FColor Color = *(FColor*)Value;
		float Parts[4] = { Color.R / 255.f, Color.G / 255.f, Color.B / 255.f, Color.A / 255.f };
		ImGui::SetNextItemWidth(Width);
		if (ImGui::ColorEdit4("##value", Parts, ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_Uint8 | ImGuiColorEditFlags_NoDragDrop))
		{
			const auto Byte = [&](INT Index) { return (BYTE)appRound(Clamp(Parts[Index], 0.f, 1.f) * 255.f); };
			SetLive([&Edited, &Owner, New = FColor(Byte(0), Byte(1), Byte(2), Byte(3))]
			{
				Edited.Edit(Owner, [&](BYTE* Value, UObject* Object) { *(FColor*)Value = New; });
			});
		}
		return;
	}
	const std::vector<UProperty*> Numbers = GetNumbers(Structure->Struct);
	if (Numbers.empty())
	{
		ImGui::AlignTextToFramePadding();
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(),
			ImVec2(ImGui::GetCursorScreenPos().x + Width, ImGui::GetCursorScreenPos().y + ImGui::GetFrameHeight()),
			ImGui::GetCursorScreenPos().x + Width, bDiffers ? Different : *Owner.Text(Edited.Objects(0)), NULL, NULL);
		ImGui::PopStyleColor();
		ImGui::Dummy(ImVec2(Width, ImGui::GetFrameHeight()));
		return;
	}
	const FLOAT Space = ImGui::GetStyle().ItemInnerSpacing.x;
	const FLOAT Each = (Width - Space * (Numbers.size() - 1)) / Numbers.size();
	for (size_t Index = 0; Index < Numbers.size(); ++Index)
	{
		if (Index)
			ImGui::SameLine(0.f, Space);
		const FPropertyPlace& Part = Place(Numbers[Index], &Owner, 0);
		UBOOL bPartDiffers = 0;
		if (BYTE* const PartValue = Edited.Value(Part, bPartDiffers))
			ShowNumber(Edited, Part, PartValue, bPartDiffers, Each);
		ImGui::SetItemTooltip("%s", Numbers[Index]->GetName());
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	References to objects.
-----------------------------------------------------------------------------*/

void FPropertyPanel::FindChoices(const UProperty* Property)
{
	guard(FPropertyPanel::FindChoices);
	Choices.clear();
	Matching.clear();
	ChoiceFilter[0] = 0;
	UClass* const Type = CastChecked<UObjectProperty>(Property)->PropertyClass;
	const UClassProperty* const ClassProperty = Cast<UClassProperty>((UObject*)Property);
	for (FObjectIterator It; It; ++It)
	{
		if (ClassProperty)
		{
			UClass* const Class = Cast<UClass>(*It);
			if (!Class || (ClassProperty->MetaClass && !Class->IsChildOf(ClassProperty->MetaClass)))
				continue;
		}
		else if (!It->IsA(Type) || It->IsPendingKill() || It->IsIn(UObject::GetTransientPackage()))
			continue;
		Choices.push_back({ *It, *FString(It->GetPathName()) });
	}
	std::sort(Choices.begin(), Choices.end(), [](const FChoice& A, const FChoice& B) { return appStricmp(A.Name.c_str(), B.Name.c_str()) < 0; });
	for (INT Index = 0; Index < (INT)Choices.size(); ++Index)
		Matching.push_back(Index);
	unguard;
}

void FPropertyPanel::ShowObject(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value, UBOOL bDiffers, FLOAT Width)
{
	guard(FPropertyPanel::ShowObject);
	const UObjectProperty* const Property = CastChecked<UObjectProperty>(Place.Property);
	UObject* const Object = *(UObject**)Value;
	AActor* const Actor = Cast<AActor>(Object);
	const FLOAT Space = ImGui::GetStyle().ItemInnerSpacing.x, Side = ImGui::GetFrameHeight();
	const FLOAT UseWidth = ImGui::CalcTextSize("Use").x + ImGui::GetStyle().FramePadding.x * 2.f;
	const FLOAT Field = Max(Width - UseWidth - Side - Space * 2.f, Side);

	// The name opens a list of all objects that fit.
	ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));
	ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
	if (ImGui::Button(*(FString(bDiffers ? Different : Object ? Object->GetPathName() : TEXT("None")) + TEXT("###object")), ImVec2(Field, 0)))
	{
		ImGui::OpenPopup("##objects");
		FindChoices(Property);
	}
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
	if (Object && !bDiffers)
		ImGui::SetItemTooltip("%s", *(FString(Object->GetFullName()) + (Actor ? TEXT("\nClick with Ctrl to go there") : TEXT(""))));
	if (Actor && !Edited.DefaultsOf && ImGui::IsItemClicked() && ImGui::GetIO().KeyCtrl)
	{
		ImGui::CloseCurrentPopup();
		Change = [Actor] { GUnrealEd->SelectNone(Actor->GetLevel(), 0); GUnrealEd->SelectActor(Actor->GetLevel(), Actor); GUnrealEd->Exec(TEXT("CAMERA ALIGN")); };
	}

	ImGui::SameLine(0.f, Space);
	UObject* const Current = GTools.FindCurrent(Property);
	ImGui::BeginDisabled(!Current || Current == Object);
	if (ImGui::Button("Use", ImVec2(UseWidth, 0)))
		Change = [&Edited, &Place, Current] { Edited.SetObject(Place, Current); };
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("%s", Current ? *(FString(TEXT("Take what is chosen: ")) + Current->GetPathName()) : "Nothing that fits is chosen");
	ImGui::SameLine(0.f, Space);
	ImGui::BeginDisabled(!Object && !bDiffers);
	if (ImGui::Button("x", ImVec2(Side, 0)))
		Change = [&Edited, &Place] { Edited.SetObject(Place, NULL); };
	ImGui::EndDisabled();
	ImGui::SetItemTooltip("Clear");

	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 28.f, ImGui::GetFontSize() * 24.f), ImGuiCond_Appearing);
	if (!ImGui::BeginPopup("##objects"))
		return;
	if (ImGui::IsWindowAppearing())
		ImGui::SetKeyboardFocusHere();
	ImGui::SetNextItemWidth(-FLT_MIN);
	const UBOOL bEnter = ImGui::InputTextWithHint("##find", "Search, or Package.Name and Enter to load", ChoiceFilter, sizeof(ChoiceFilter), ImGuiInputTextFlags_EnterReturnsTrue);
	if (ImGui::IsItemEdited())
	{
		Matching.clear();
		for (INT Index = 0; Index < (INT)Choices.size(); ++Index)
			if (Contains(Choices[Index].Name.c_str(), ChoiceFilter))
				Matching.push_back(Index);
	}
	UObject* Chosen = NULL;
	UBOOL bChosen = 0;
	if (bEnter && Matching.size() == 1)
	{
		Chosen = Choices[Matching[0]].Object;
		bChosen = 1;
	}
	else if (bEnter && Matching.empty() && strchr(ChoiceFilter, '.'))
	{
		Chosen = UObject::StaticLoadObject(Property->PropertyClass, NULL, ChoiceFilter, NULL, LOAD_NoWarn | LOAD_Quiet, NULL);
		const UClassProperty* const ClassProperty = Cast<UClassProperty>((UObject*)Property);
		if (ClassProperty && ClassProperty->MetaClass && Chosen && !((UClass*)Chosen)->IsChildOf(ClassProperty->MetaClass))
			Chosen = NULL;
		bChosen = Chosen != NULL;
		if (!bChosen)
			debugf(NAME_Warning, TEXT("There is no %s %s"), Property->PropertyClass->GetName(), ChoiceFilter);
	}
	if (ImGui::BeginChild("##list"))
	{
		ImGuiListClipper Clipper;
		Clipper.Begin((INT)Matching.size());
		while (Clipper.Step())
			for (INT Row = Clipper.DisplayStart; Row < Clipper.DisplayEnd; ++Row)
			{
				const FChoice& Choice = Choices[Matching[Row]];
				ImGui::PushID(Row);
				if (ImGui::Selectable(Choice.Name.c_str(), Choice.Object == Object))
				{
					Chosen = Choice.Object;
					bChosen = 1;
				}
				ImGui::PopID();
			}
	}
	ImGui::EndChild();
	if (bChosen)
	{
		Change = [&Edited, &Place, Chosen] { Edited.SetObject(Place, Chosen); };
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	unguard;
}

void FPropertyPanel::ShowNewObject(const FEditedObjects& Edited, const FPropertyPlace& Place)
{
	guard(FPropertyPanel::ShowNewObject);
	const UObjectProperty* const Property = CastChecked<UObjectProperty>(Place.Property);
	std::vector<UClass*> Classes;
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsChildOf(Property->PropertyClass) && It->ClassFlags & CLASS_EditInlineNew && !(It->ClassFlags & CLASS_Abstract))
			Classes.push_back(*It);
	std::sort(Classes.begin(), Classes.end(), [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
	UClass* Class = Classes.empty() ? NULL : Classes[0];
	for (UClass* const Each : Classes)
		if (ClassToMake == Each->GetName())
			Class = Each;

	ImGui::TableNextRow(0, ImGui::GetFrameHeight());
	ImGui::TableNextColumn();
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("New");
	ImGui::TableNextColumn();
	ImGui::BeginDisabled(!Class || IsFixed(Place));
	if (ImGui::Button("New"))
		Change = [&Edited, &Place, Class] { Edited.NewObject(Place, Class); };
	ImGui::SameLine();
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::BeginCombo("##class", Class ? Class->GetName() : "No class fits", ImGuiComboFlags_HeightLarge))
	{
		for (UClass* const Each : Classes)
			if (ImGui::Selectable(Each->GetName(), Each == Class))
				ClassToMake = Each->GetName();
		ImGui::EndCombo();
	}
	ImGui::EndDisabled();
	unguard;
}

/*-----------------------------------------------------------------------------
	The color of a light.
-----------------------------------------------------------------------------*/

static FLOAT Strongest(const FPlane& Color)
{
	return Max(Max(Color.X, Color.Y), Color.Z);
}

// Hue, saturation and brightness as the engine understands them: FGetHSV gives the closest color for them.
static void FindLightColor(const FLOAT* Wanted, BYTE& Hue, BYTE& Saturation, BYTE& Brightness)
{
	const FPlane Color(Wanted[0], Wanted[1], Wanted[2], 0.f);
	const FLOAT Most = Strongest(Color);
	FLOAT Best = 1e10f;
	for (INT Index = 0; Index < 256; ++Index)
	{
		const FLOAT Error = Abs(Strongest(FGetHSV(Hue, Saturation, Index)) - Most);
		if (Error < Best)
		{
			Best = Error;
			Brightness = Index;
		}
	}
	if (Most <= 0.f)
		return;
	Best = 1e10f;
	const FPlane Pure = Color * (1.f / Most);
	for (INT H = 0; H < 256; ++H)
		for (INT S = 0; S < 256; ++S)
		{
			const FPlane Found = FGetHSV(H, S, 255);
			const FPlane Error = Found * (1.f / Max(Strongest(Found), 0.001f)) - Pure;
			const FLOAT Size = Square(Error.X) + Square(Error.Y) + Square(Error.Z);
			if (Size < Best)
			{
				Best = Size;
				Hue = H;
				Saturation = S;
			}
		}
	// The strongest part depends on the hue as well.
	Best = 1e10f;
	for (INT Index = 0; Index < 256; ++Index)
	{
		const FLOAT Error = Abs(Strongest(FGetHSV(Hue, Saturation, Index)) - Most);
		if (Error < Best)
		{
			Best = Error;
			Brightness = Index;
		}
	}
}

void FPropertyPanel::ShowLightColor(const FEditedObjects& Edited)
{
	guard(FPropertyPanel::ShowLightColor);
	const FPropertyPlace* Members[3] = {};
	static const TCHAR* const Names[] = { TEXT("LightHue"), TEXT("LightSaturation"), TEXT("LightBrightness") };
	BYTE Now[3] = { 0, 255, 0 };
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Edited.Class); It; ++It)
		for (INT Index = 0; Index < ARRAY_COUNT(Names); ++Index)
			if (!appStricmp(It->GetName(), Names[Index]))
			{
				Members[Index] = &Place(*It, NULL, 0);
				const BYTE* const Value = Members[Index]->ValueIn(Edited.Objects(0));
				const FLOAT Number = It->IsA(UFloatProperty::StaticClass()) ? *(const FLOAT*)Value : *Value;
				Now[Index] = (BYTE)Clamp(Number, 0.f, 255.f);
			}
	if (!Members[0] || !Members[1] || !Members[2])
		return;
	const FPlane Color = FGetHSV(Now[0], Now[1], Now[2]);
	float Parts[3] = { Color.X, Color.Y, Color.Z };
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::ColorEdit3("##light", Parts, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoDragDrop))
	{
		FindLightColor(Parts, Now[0], Now[1], Now[2]);
		SetLive([&Edited, Hue = Members[0], Saturation = Members[1], Brightness = Members[2], New = FColor(Now[0], Now[1], Now[2])]
		{
			Edited.SetNumber(*Hue, *FString::Printf(TEXT("%i"), New.R));
			Edited.SetNumber(*Saturation, *FString::Printf(TEXT("%i"), New.G));
			Edited.SetNumber(*Brightness, *FString::Printf(TEXT("%i"), New.B));
		});
	}
	unguard;
}
