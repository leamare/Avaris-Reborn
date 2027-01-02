// The right side of the window for assets, for meshes with a skeleton: the sequences that they play with the events in
// them, and all that belongs to the mesh.
#include <algorithm>

#include "AnimationTools.h"
#include "AssetWindow.h"
#include "EditorIcons.h"
#include "imgui_internal.h"

static const FLOAT DegreesPerUnit = 360.f / 65536.f;

static void Label(const char* Text, const char* Hint = NULL)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Text);
	if (Hint)
		ImGui::SetItemTooltip("%s", Hint);
	ImGui::SameLine(ImGui::GetFontSize() * 8.f);
	ImGui::SetNextItemWidth(-1.f);
}

static UBOOL EditNumber(const char* Name, FLOAT& Value, FLOAT Speed = 0.01f, FLOAT From = 0.f, FLOAT To = 0.f, const char* Hint = NULL)
{
	Label(Name, Hint);
	return ImGui::DragFloat(*(FString(TEXT("##")) + Name), &Value, Speed, From, To, "%.3g");
}

static UBOOL EditNumber(const char* Name, INT& Value, INT From, INT To, const char* Hint = NULL)
{
	Label(Name, Hint);
	return ImGui::DragInt(*(FString(TEXT("##")) + Name), &Value, 0.1f, From, To);
}

static UBOOL EditVector(const char* Name, FVector& Value, FLOAT Speed = 0.1f)
{
	Label(Name);
	return ImGui::DragFloat3(*(FString(TEXT("##")) + Name), &Value.X, Speed, 0.f, 0.f, "%.4g");
}

static UBOOL EditTurn(const char* Name, FRotator& Value)
{
	Label(Name, "Pitch, yaw and roll in degrees");
	FLOAT Degrees[3] = { Value.Pitch * DegreesPerUnit, Value.Yaw * DegreesPerUnit, Value.Roll * DegreesPerUnit };
	if (!ImGui::DragFloat3(*(FString(TEXT("##")) + Name), Degrees, 0.5f, 0.f, 0.f, "%.4g"))
		return 0;
	Value = FRotator(appRound(Degrees[0] / DegreesPerUnit), appRound(Degrees[1] / DegreesPerUnit), appRound(Degrees[2] / DegreesPerUnit));
	return 1;
}

// Takes what is typed when Enter is pressed, or when something else is clicked on.
static UBOOL EditName(const char* Id, FName& Value, FLOAT Width = -1.f)
{
	char Text[NAME_SIZE];
	appStrncpy(Text, Value == NAME_None ? TEXT("") : *Value, ARRAY_COUNT(Text));
	ImGui::SetNextItemWidth(Width);
	ImGui::InputText(Id, Text, sizeof(Text), ImGuiInputTextFlags_CharsNoBlank);
	if (!ImGui::IsItemDeactivatedAfterEdit())
		return 0;
	Value = *Text ? FName(Text) : FName(NAME_None);
	return 1;
}

static UBOOL EditBone(const char* Id, const USkeletalMesh* Mesh, FName& Value)
{
	UBOOL bChanged = 0;
	if (ImGui::BeginCombo(Id, Value == NAME_None ? "No Bone" : *Value, ImGuiComboFlags_HeightLarge))
	{
		for (INT Index = 0; Index < Mesh->RefSkeleton.Num(); ++Index)
		{
			const FMeshBone& Bone = Mesh->RefSkeleton(Index);
			ImGui::PushID(Index);
			if (ImGui::Selectable(*Bone.Name, Bone.Name == Value))
			{
				Value = Bone.Name;
				bChanged = 1;
			}
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	return bChanged;
}

static UBOOL EditKind(const char* Name, INT& Value, const char* Kinds)
{
	Label(Name);
	return ImGui::Combo(*(FString(TEXT("##")) + Name), &Value, Kinds);
}

static UBOOL EditMaterial(const char* Name, UMaterial*& Value)
{
	UBOOL bChanged = 0;
	ImGui::PushID(Name);
	if (ImGui::Button("Take"))
	{
		Value = GUnrealEd->CurrentMaterial;
		bChanged = 1;
	}
	ImGui::SetItemTooltip("The material that is chosen on the page of textures");
	ImGui::SameLine();
	if (ImGui::Button(ICON_Close))
	{
		Value = NULL;
		bChanged = 1;
	}
	ImGui::SameLine();
	ImGui::Text("%s  %s", Name, Value ? Value->GetPathName() : "Nothing");
	ImGui::PopID();
	return bChanged;
}

static const TCHAR* GetEventName(const UClass* Class)
{
	const TCHAR* const Start = TEXT("AnimNotify_");
	const TCHAR* const Name = Class->GetName();
	return appStrnicmp(Name, Start, appStrlen(Start)) ? Name : Name + appStrlen(Start);
}

/*-----------------------------------------------------------------------------
	Sequences.
-----------------------------------------------------------------------------*/

// The same movement for all actors in the map with this mesh.
void FAssetWindow::MoveLevelActors(UBOOL bMove)
{
	guard(FAssetWindow::MoveLevelActors);
	if (!bMove && !bMovesLevel)
		return;
	bMovesLevel = bMove;
	for (INT Index = 0; Index < GUnrealEd->Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = GUnrealEd->Level->Actors(Index);
		if (!Actor || Actor->bDeleteMe || !Actor->Mesh || Actor->Mesh != Look.Mesh)
			continue;
		USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(Actor->Mesh->MeshGetInstance(Actor));
		if (!Instance)
			continue;
		if (bMove && Look.Set)
		{
			Instance->SetSkelAnim(Look.Set, NULL);
			Instance->AnimForcePose(Look.Animation, Look.Time, 0.f, 0);
		}
		else
			Instance->SetAnimSequence(0, NAME_None);
	}
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

void FAssetWindow::ShowAnimationSets(USkeletalMesh* Mesh)
{
	guard(FAssetWindow::ShowAnimationSets);
	const FLOAT Em = ImGui::GetFontSize();
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - Em * 8.5f);
	if (ImGui::BeginCombo("##set", Look.Set ? Look.Set->GetName() : "No Animations", ImGuiComboFlags_HeightLarge))
	{
		for (UObject* const Object : FindAssets(UMeshAnimation::StaticClass()))
		{
			ImGui::PushID(Object);
			if (ImGui::Selectable(Object->GetPathName(), Object == Look.Set))
			{
				Look.Set = CastChecked<UMeshAnimation>(Object);
				Look.Animation = NAME_None;
				ChosenEvent = INDEX_NONE;
			}
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("The animation set. Any of the loaded ones can be tried with the mesh.");
	ImGui::SameLine();
	const bool bLinked = Look.Set && Mesh->DefaultAnim == Look.Set;
	ImGui::BeginDisabled(!Look.Set);
	if (ImGui::Button(bLinked ? "Unlink" : "Link", ImVec2(Em * 4.5f, 0)))
		Later([this, Mesh, Set = bLinked ? (UMeshAnimation*)NULL : Look.Set]
		{
			LinkAnimation(Mesh, Set);
			Pictures.Forget(Mesh);
		});
	ImGui::SetItemTooltip(bLinked ? "The mesh has this set for all actors. Take it away." : "All actors with this mesh get the set, unless they have their own");
	ImGui::SameLine();
	if (ImGui::Button(ICON_Down "##settools", ImVec2(-1.f, 0)))
		ImGui::OpenPopup("settools");
	ImGui::EndDisabled();
	if (!Look.Set || !ImGui::BeginPopup("settools"))
		return;
	UMeshAnimation* const Set = Look.Set;
	if (ImGui::MenuItem("Add Sequences From Files..."))
		ImportSequences(Mesh, Set);
	if (ImGui::MenuItem("Sort by Name"))
		Later([Set]
		{
			Set->SortSequencesByName();
			MarkChanged(Set);
		});
	if (ImGui::MenuItem("Compress All", *FString::Printf(TEXT("%i KB"), Set->MemFootprint() / 1024)))
		Later([this, Set] { debugf(TEXT("%s has %i bytes now"), Set->GetName(), CompressSequences(Set, INDEX_NONE, KeysToKeep, bShortNumbers)); });
	ImGui::SetItemTooltip("With the numbers of the sequence below");
	if (ImGui::BeginMenu("Places of the Bones"))
	{
		static const char* const Kinds = "Automatic\0From the Movement\0From the Mesh\0";
		ImGui::TextDisabled("For the next import");
		if (ImGui::BeginChild("##bones", ImVec2(Em * 24.f, Em * 20.f)))
			for (INT Index = 0; Index < Set->RefBones.Num(); ++Index)
			{
				INT Kind = Set->RefBones(Index).TranslationMethod;
				ImGui::PushID(Index);
				ImGui::SetNextItemWidth(Em * 10.f);
				if (ImGui::Combo("##kind", &Kind, Kinds))
				{
					Set->RefBones(Index).TranslationMethod = (BYTE)Kind;
					MarkChanged(Set);
				}
				ImGui::SameLine();
				ImGui::TextUnformatted(*Set->RefBones(Index).Name);
				ImGui::PopID();
			}
		ImGui::EndChild();
		ImGui::EndMenu();
	}
	ImGui::Separator();
	if (ImGui::MenuItem("Copy All Groups and Events"))
		Later([Set] { CopySequenceMarks(Set); });
	if (ImGui::MenuItem("Paste the Groups", NULL, false, HasSequenceMarks() != 0))
		Later([Set] { debugf(TEXT("%i sequences got groups"), PasteSequenceGroups(Set)); });
	ImGui::SetItemTooltip("To the sequences with the same names");
	if (ImGui::MenuItem("Paste the Events", NULL, false, HasSequenceMarks() != 0))
		Later([this, Set]
		{
			ChosenEvent = INDEX_NONE;
			debugf(TEXT("%i sequences got events"), PasteSequenceEvents(Set));
		});
	ImGui::SetItemTooltip("To the sequences with the same names, in place of their own");
	ImGui::Separator();
	if (ImGui::MenuItem("Rename or Move..."))
		Ask(TEXT("Rename or Move"), TEXT("Rename"), FIELD_Place, Set, [this, Set]() -> FString
		{
			return RenameAsset(Set, Question.Package, Question.Group, Question.Name) ? TEXT("") : TEXT("There is one with this name already");
		});
	if (ImGui::MenuItem("Delete..."))
	{
		DeleteObject(Set);
		Question.Act = [this, Set, Delete = Question.Act]() -> FString
		{
			Look.Set = NULL;
			Look.Animation = NAME_None;
			ChosenEvent = INDEX_NONE;
			return Delete();
		};
	}
	ImGui::EndPopup();
	unguard;
}

void FAssetWindow::ImportSequences(USkeletalMesh* Mesh, UMeshAnimation* Set)
{
	guard(FAssetWindow::ImportSequences);
	AskFile(TEXT("Add Sequences"), TEXT("../"), TEXT("psa"), 0, 1, [this, Mesh, Set](const TArray<FString>& Paths)
	{
		Ask(TEXT("Add Sequences"), TEXT("Add"), 0, Set, [this, Mesh, Set, Paths]() -> FString
		{
			INT Count = 0;
			for (INT Index = 0; Index < Paths.Num(); ++Index)
			{
				GUnrealEd->Exec(*FString::Printf(TEXT("NEWANIM IMPORT FILE=\"%s\" PACKAGE=\"EditorAnimImport\" NAME=\"Set\" BROWSER=1 COMP=%f"), *Paths(Index), KeysToKeep), *GLog);
				UMeshAnimation* const From = FindObject<UMeshAnimation>(NULL, TEXT("EditorAnimImport.Set"));
				if (!From)
					continue;
				Count += MergeAnimations(Set, From, Mesh, bReplaceSequences);
				DeleteAsset(From);
			}
			if (!Count)
				return TEXT("No sequence was added, the log tells why");
			debugf(TEXT("%i sequences were added to %s"), Count, Set->GetName());
			return TEXT("");
		});
		Question.Text = FString::Printf(TEXT("%i files go into %s. Bones that it does not know are added to it."), Paths.Num(), Set->GetName());
		Question.ShowMore = [this]
		{
			bool bReplace = bReplaceSequences != 0;
			ImGui::Checkbox("In place of sequences with the same names", &bReplace);
			bReplaceSequences = bReplace;
			ImGui::SliderFloat("Part of the keys to keep", &KeysToKeep, 0.01f, 1.f, "%.2f");
		};
	});
	unguard;
}

void FAssetWindow::ShowSequence(UMeshAnimation* Set)
{
	guard(FAssetWindow::ShowSequence);
	const INT Index = Set->FindSequence(Look.Animation);
	if (Index == INDEX_NONE)
		return;
	FMeshAnimSeq& Sequence = Set->AnimSeqs(Index);
	const FLOAT Em = ImGui::GetFontSize(), Frames = Max(Sequence.NumFrames, 1);
	Label("Name");
	FName Name = Sequence.Name;
	if (EditName("##name", Name))
	{
		if (RenameSequence(Set, Sequence.Name, Name))
			Look.Animation = Name;
		else
			debugf(NAME_Warning, TEXT("There is a sequence %s already"), *Name);
	}
	if (EditNumber("Speed", Sequence.Rate, 0.1f, 0.01f, 1000.f, "Frames in a second"))
		MarkChanged(Set);

	Label("Groups");
	INT Removed = INDEX_NONE;
	for (INT Group = 0; Group < Sequence.Groups.Num(); ++Group)
	{
		ImGui::PushID(Group);
		if (ImGui::Button(*FString::Printf(TEXT("%s  ") ICON_Close, *Sequence.Groups(Group))))
			Removed = Group;
		ImGui::SetItemTooltip("Take it out of the group");
		ImGui::PopID();
		ImGui::SameLine();
	}
	if (Removed != INDEX_NONE)
	{
		Sequence.Groups.Remove(Removed);
		MarkChanged(Set);
	}
	FName NewGroup = NAME_None;
	if (EditName("##newgroup", NewGroup, Em * 7.f))
	{
		Sequence.AddGroup(NewGroup);
		MarkChanged(Set);
	}
	ImGui::SetItemTooltip("The name of a group to put it into");

	Label("Keys", "How many of its keys a compression keeps, and whether it writes short numbers");
	ImGui::SetNextItemWidth(Em * 6.f);
	ImGui::SliderFloat("##keys", &KeysToKeep, 0.01f, 1.f, "%.2f");
	ImGui::SameLine();
	bool bShort = bShortNumbers != 0;
	if (ImGui::Checkbox("Short", &bShort))
		bShortNumbers = bShort;
	ImGui::SameLine();
	if (ImGui::Button("Compress"))
		Later([this, Set, Index] { CompressSequences(Set, Index, KeysToKeep, bShortNumbers); });
	ImGui::SameLine();
	ImGui::TextDisabled("%i bytes", Set->SequenceMemFootprint(Sequence.Name));

	// Events.
	ImGui::SeparatorText(*FString::Printf(TEXT("Events (%i)"), Sequence.Notifys.Num()));
	if (ImGui::Button(ICON_Plus "  Add at This Frame"))
		ImGui::OpenPopup("newevent");
	if (ImGui::BeginPopup("newevent"))
	{
		std::vector<UClass*> Classes;
		for (TObjectIterator<UClass> It; It; ++It)
			if (It->IsChildOf(UAnimNotify::StaticClass()) && !(It->ClassFlags & CLASS_Abstract))
				Classes.push_back(*It);
		std::sort(Classes.begin(), Classes.end(), [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
		for (UClass* const Class : Classes)
			if (ImGui::MenuItem(GetEventName(Class)))
			{
				FMeshAnimNotify Note;
				Note.Time = Look.Time;
				Note.NotifyObject = (UAnimNotify*)UObject::StaticConstructObject(Class, Set, NAME_None, RF_Public);
				Sequence.Notifys.AddItem(Note);
				ChosenEvent = Sequence.Notifys.Num() - 1;
				MarkChanged(Set);
			}
		ImGui::EndPopup();
	}
	if (Sequence.Notifys.Num())
	{
		ImGui::SameLine();
		if (ImGui::Button("Remove All"))
		{
			Sequence.Notifys.Empty();
			ChosenEvent = INDEX_NONE;
			MarkChanged(Set);
		}
	}
	INT Deleted = INDEX_NONE;
	for (INT Event = 0; Event < Sequence.Notifys.Num(); ++Event)
	{
		FMeshAnimNotify& Note = Sequence.Notifys(Event);
		FLOAT Frame = Note.Time * Frames;
		ImGui::PushID(Event);
		ImGui::SetNextItemWidth(Em * 5.f);
		if (ImGui::DragFloat("##frame", &Frame, 0.1f, 0.f, Frames, "%.1f"))
		{
			Note.Time = Clamp(Frame / Frames, 0.f, 1.f);
			Look.Time = Min(Note.Time, 0.9999f);
			bPlaying = 0;
			MarkChanged(Set);
		}
		ImGui::SetItemTooltip("The frame when it happens");
		ImGui::SameLine();
		if (ImGui::Button(ICON_Close))
			Deleted = Event;
		ImGui::SameLine();
		if (ImGui::Selectable(Note.NotifyObject ? GetEventName(Note.NotifyObject->GetClass()) : *Note.Function, ChosenEvent == Event))
		{
			ChosenEvent = Event;
			Look.Time = Min(Note.Time, 0.9999f);
			bPlaying = 0;
		}
		ImGui::PopID();
	}
	if (Deleted != INDEX_NONE)
	{
		Sequence.Notifys.Remove(Deleted);
		ChosenEvent = INDEX_NONE;
		MarkChanged(Set);
	}
	if (ChosenEvent != INDEX_NONE && ChosenEvent < Sequence.Notifys.Num())
		if (UAnimNotify* const Object = Sequence.Notifys(ChosenEvent).NotifyObject)
		{
			if (Edited.Objects.Num() != 1 || Edited.Objects(0) != Object)
			{
				Edited.Empty();
				Edited.Add(Object);
				Object->SetFlags(RF_Transactional);
			}
			if (ImGui::BeginChild("##event", ImVec2(0, Em * 16.f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY))
				Panel.Show(Edited);
			ImGui::EndChild();
		}
	unguard;
}

// A sequence whose keys never change is a pose, there is nothing to play.
static UBOOL IsPose(UMeshAnimation* Set, INT Index)
{
	const FMeshAnimSeq& Sequence = Set->AnimSeqs(Index);
	MotionChunk* const Move = Set->GetMovement(Sequence.Name);
	if (!Move)
		return 1;
	const INT Tracks = Max(Move->BoneTracks.Num(), Move->AnimTracks.Num());
	for (INT Track = 0; Track < Tracks; ++Track)
	{
		FQuat First, Turn;
		FVector Start, Place;
		Move->GetKey(Track, 0.f, FVector(0, 0, 0), First, Start);
		for (INT Frame = 1; Frame < Sequence.NumFrames; ++Frame)
		{
			Move->GetKey(Track, Frame, FVector(0, 0, 0), Turn, Place);
			if (Abs(First.X - Turn.X) + Abs(First.Y - Turn.Y) + Abs(First.Z - Turn.Z) + Abs(First.W - Turn.W) > 0.001f || (Start - Place).Size() > 0.01f)
				return 0;
		}
	}
	return 1;
}

// Right under the picture, where it is seen in a small window too.
void FAssetWindow::ShowPlayback()
{
	guard(FAssetWindow::ShowPlayback);
	UMeshAnimation* const Set = Look.Set;
	if (!Set)
		return;
	const FLOAT Em = ImGui::GetFontSize();
	const INT Current = Set->FindSequence(Look.Animation);
	const FLOAT Frames = Current != INDEX_NONE ? Max(Set->AnimSeqs(Current).NumFrames, 1) : 1.f, Rate = Current != INDEX_NONE ? Max(Set->AnimSeqs(Current).Rate, 0.01f) : 1.f;
	const UBOOL bPose = Current != INDEX_NONE && IsPose(Set, Current);
	if (bPose)
		bPlaying = 0;
	ImGui::BeginDisabled(Current == INDEX_NONE || bPose);
	if (ImGui::Button(bPlaying ? ICON_Pause : ICON_Play))
	{
		if (!bPlaying && !bLoopSequence && Look.Time >= 0.999f)
			Look.Time = 0.f;
		bPlaying = !bPlaying;
	}
	ImGui::SameLine();
	FLOAT Frame = Look.Time * Frames;
	UBOOL bStep = 0;
	ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
	if (ImGui::Button(ICON_Left))
	{
		Frame = appCeil(Frame - 0.01f) - 1.f;
		bStep = 1;
	}
	ImGui::SameLine();
	if (ImGui::Button(ICON_Right))
	{
		Frame = appFloor(Frame + 0.01f) + 1.f;
		bStep = 1;
	}
	ImGui::PopItemFlag();
	ImGui::SameLine();
	if (AssetButton(ICON_Refresh, "Play it again and again", true, bLoopSequence))
		bLoopSequence = !bLoopSequence;
	ImGui::SameLine();
	if (AssetButton(ICON_Hierarchy, "Move all actors in the map with this mesh, too", true, bMoveLevel))
		bMoveLevel = !bMoveLevel;
	ImGui::SameLine();
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::SliderFloat("##time", &Frame, 0.f, Frames, bPose ? "A pose, nothing moves" : *FString::Printf(TEXT("%%.1f of %.0f, %.0f per second"), Frames, Rate)) || bStep)
	{
		Look.Time = Clamp(Frame / Frames, 0.f, 0.9999f);
		bPlaying = 0;
	}
	if (Current != INDEX_NONE)
	{
		const ImVec2 From = ImGui::GetItemRectMin(), To = ImGui::GetItemRectMax();
		for (INT Event = 0; Event < Set->AnimSeqs(Current).Notifys.Num(); ++Event)
		{
			const FLOAT X = From.x + (To.x - From.x) * Set->AnimSeqs(Current).Notifys(Event).Time;
			ImGui::GetWindowDrawList()->AddLine(ImVec2(X, To.y - Em * 0.35f), ImVec2(X, To.y), ImGui::GetColorU32(Event == ChosenEvent ? ImGuiCol_Text : ImGuiCol_CheckMark), 2.f);
		}
	}
	ImGui::EndDisabled();
	unguard;
}

void FAssetWindow::ShowSequences(USkeletalMesh* Mesh)
{
	guard(FAssetWindow::ShowSequences);
	ShowAnimationSets(Mesh);
	UMeshAnimation* const Set = Look.Set;
	if (!Set)
		return;
	const FLOAT Em = ImGui::GetFontSize();

	ImGui::SetNextItemWidth(-1.f);
	ImGui::InputTextWithHint("##find", *FString::Printf(TEXT("Find one of %i sequences"), Set->AnimSeqs.Num()), SequenceFilter, sizeof(SequenceFilter));
	if (ImGui::BeginChild("##sequences", ImVec2(0, Em * 9.f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY))
	{
		if (ImGui::Selectable("Pose of the Mesh", Look.Animation == NAME_None))
		{
			Look.Animation = NAME_None;
			bPlaying = 0;
		}
		std::vector<INT> Found;
		for (INT Index = 0; Index < Set->AnimSeqs.Num(); ++Index)
		{
			const FMeshAnimSeq& Sequence = Set->AnimSeqs(Index);
			bool bFound = !SequenceFilter[0] || ImStristr(*Sequence.Name, NULL, SequenceFilter, NULL) != NULL;
			for (INT Group = 0; Group < Sequence.Groups.Num() && !bFound; ++Group)
				bFound = ImStristr(*Sequence.Groups(Group), NULL, SequenceFilter, NULL) != NULL;
			if (bFound)
				Found.push_back(Index);
		}
		ImGuiListClipper Clipper;
		Clipper.Begin((INT)Found.size());
		while (Clipper.Step())
			for (INT Row = Clipper.DisplayStart; Row < Clipper.DisplayEnd; ++Row)
			{
				const INT Index = Found[Row];
				const FMeshAnimSeq& Sequence = Set->AnimSeqs(Index);
				const FName Name = Sequence.Name;
				ImGui::PushID(Index);
				if (ImGui::Selectable(*Name, Look.Animation == Name, ImGuiSelectableFlags_AllowDoubleClick))
				{
					if (Look.Animation != Name || ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
					{
						Look.Time = 0.f;
						bPlaying = !IsPose(Set, Index);
						ChosenEvent = INDEX_NONE;
					}
					Look.Animation = Name;
				}
				ImGui::SetItemTooltip("%i frames, %.0f per second, %i events, %i groups", Sequence.NumFrames, Sequence.Rate, Sequence.Notifys.Num(), Sequence.Groups.Num());
				if (ImGui::BeginPopupContextItem("##sequence"))
				{
					if (ImGui::MenuItem("Further Up", NULL, false, Index > 0))
						Later([Set, Index]
						{
							Set->MoveSequenceByIndex(Index, Index - 1);
							MarkChanged(Set);
						});
					if (ImGui::MenuItem("Further Down", NULL, false, Index + 1 < Set->AnimSeqs.Num()))
						Later([Set, Index]
						{
							Set->MoveSequenceByIndex(Index, Index + 1);
							MarkChanged(Set);
						});
					if (ImGui::MenuItem("Copy the Name"))
						ImGui::SetClipboardText(*Name);
					if (ImGui::MenuItem("Delete"))
						Later([this, Set, Name]
						{
							DeleteSequence(Set, Name);
							ChosenEvent = INDEX_NONE;
							if (Look.Animation == Name)
								Look.Animation = NAME_None;
						});
					ImGui::EndPopup();
				}
				ImGui::PopID();
			}
	}
	ImGui::EndChild();
	ShowSequence(Set);
	unguard;
}

/*-----------------------------------------------------------------------------
	The mesh.
-----------------------------------------------------------------------------*/

void FAssetWindow::ShowSkeletalMeshSettings(USkeletalMesh* Mesh)
{
	guard(FAssetWindow::ShowSkeletalMeshSettings);
	UBOOL bChanged = 0, bBoxes = 0;
	if (ImGui::Button("Copy All"))
		CopyMeshSettings(Mesh);
	ImGui::SetItemTooltip("Scale, place, bounds, detail and sockets");
	ImGui::SameLine();
	ImGui::BeginDisabled(!HasMeshSettings());
	if (ImGui::Button("Paste"))
		Later([this, Mesh]
		{
			PasteMeshSettings(Mesh);
			Pictures.Forget(Mesh);
			ShownMesh = NULL;
		});
	ImGui::EndDisabled();
	if (ImGui::CollapsingHeader("Shape", ImGuiTreeNodeFlags_DefaultOpen))
	{
		const FVector Before = Mesh->Scale;
		if (EditVector("Scale", Mesh->Scale, 0.01f))
		{
			for (INT Axis = 0; Axis < 3; ++Axis)
				if (!Mesh->Scale[Axis])
					Mesh->Scale[Axis] = Before.Component(Axis);
			bChanged = 1;
		}
		bBoxes |= ImGui::IsItemDeactivatedAfterEdit();
		bChanged |= EditVector("Place", Mesh->Origin);
		bChanged |= EditTurn("Turn", Mesh->RotOrigin);
		bChanged |= EditNumber("Smoothness", Mesh->SkinTesselationFactor, 0.01f, 0.f, 16.f, "How finely the graphics card divides the skin");
		bChanged |= EditNumber("Detail", Mesh->LODStrength, 0.01f, 0.f, 16.f, "How soon the models for the distance are taken");
	}
	if (ImGui::CollapsingHeader("Bounds"))
	{
		bChanged |= EditVector("Smallest", Mesh->BoundingBox.Min, 1.f);
		bChanged |= EditVector("Largest", Mesh->BoundingBox.Max, 1.f);
		bChanged |= EditVector("Middle", Mesh->BoundingSphere, 1.f);
		bChanged |= EditNumber("Radius", Mesh->BoundingSphere.W, 1.f, 0.f, 65536.f);
	}
	if (ImGui::CollapsingHeader(*FString::Printf(TEXT("Materials (%i)###materials"), Mesh->Materials.Num())))
	{
		for (INT Index = 0; Index < Mesh->Materials.Num(); ++Index)
			bChanged |= EditMaterial(*FString::Printf(TEXT("%i"), Index), Mesh->Materials(Index));
		if (ImGui::Button(ICON_Plus "##material"))
		{
			Mesh->Materials.AddItem(NULL);
			bChanged = 1;
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(!Mesh->Materials.Num());
		if (ImGui::Button(ICON_Minus "##material"))
		{
			Mesh->Materials.Remove(Mesh->Materials.Num() - 1);
			bChanged = 1;
		}
		ImGui::EndDisabled();
	}
	if (ImGui::CollapsingHeader(*FString::Printf(TEXT("Sockets (%i)###sockets"), (INT)Sockets.size())))
	{
		UBOOL bWrite = 0;
		INT Deleted = INDEX_NONE;
		for (size_t Index = 0; Index < Sockets.size(); ++Index)
		{
			FMeshSocket& Socket = Sockets[Index];
			ImGui::PushID((INT)Index);
			Label("Name");
			bWrite |= EditName("##alias", Socket.Alias, -ImGui::GetFontSize() * 2.5f);
			ImGui::SameLine();
			if (ImGui::Button(ICON_Close))
				Deleted = (INT)Index;
			Label("Bone");
			bWrite |= EditBone("##bone", Mesh, Socket.Bone);
			bWrite |= EditVector("Place", Socket.Place);
			bWrite |= EditTurn("Turn", Socket.Turn);
			ImGui::Separator();
			ImGui::PopID();
		}
		if (Deleted != INDEX_NONE)
		{
			Sockets.erase(Sockets.begin() + Deleted);
			bWrite = 1;
		}
		if (ImGui::Button(ICON_Plus "##socket"))
			Sockets.push_back(FMeshSocket());
		if (bWrite)
			WriteSockets(Mesh, Sockets);
	}
	if (ImGui::CollapsingHeader(*FString::Printf(TEXT("Hit Spheres (%i)###spheres"), Mesh->BoneCollisionSpheres.Num())))
	{
		INT Deleted = INDEX_NONE;
		for (INT Index = 0; Index < Mesh->BoneCollisionSpheres.Num(); ++Index)
		{
			FSkelBoneSphere& Sphere = Mesh->BoneCollisionSpheres(Index);
			ImGui::PushID(Index);
			Label("Bone");
			ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 2.5f);
			bChanged |= EditBone("##bone", Mesh, Sphere.BoneName);
			ImGui::SameLine();
			if (ImGui::Button(ICON_Close))
				Deleted = Index;
			bChanged |= EditVector("Place", Sphere.Offset);
			bChanged |= EditNumber("Radius", Sphere.Radius, 0.1f, 0.001f, 65536.f);
			ImGui::Separator();
			ImGui::PopID();
		}
		if (Deleted != INDEX_NONE)
		{
			Mesh->BoneCollisionSpheres.Remove(Deleted);
			bChanged = 1;
		}
		if (ImGui::Button(ICON_Plus "##sphere") && Mesh->RefSkeleton.Num())
		{
			FSkelBoneSphere Sphere;
			Sphere.BoneName = Mesh->RefSkeleton(0).Name;
			Sphere.Offset = FVector(0, 0, 0);
			Sphere.Radius = 10.f;
			Mesh->BoneCollisionSpheres.AddItem(Sphere);
			bChanged = 1;
		}
	}
	if (ImGui::CollapsingHeader(*FString::Printf(TEXT("Hit Boxes (%i)###boxes"), Mesh->BoneCollisionBoxes.Num())))
	{
		INT Deleted = INDEX_NONE;
		for (INT Index = 0; Index < Mesh->BoneCollisionBoxes.Num(); ++Index)
		{
			FSkelBoneBox& Box = Mesh->BoneCollisionBoxes(Index);
			ImGui::PushID(Index);
			Label("Bone");
			ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 2.5f);
			bBoxes |= EditBone("##bone", Mesh, Box.BoneName);
			ImGui::SameLine();
			if (ImGui::Button(ICON_Close))
				Deleted = Index;
			EditVector("Place", Box.Offset);
			bBoxes |= ImGui::IsItemDeactivatedAfterEdit();
			EditVector("Half Sizes", Box.Radii);
			bBoxes |= ImGui::IsItemDeactivatedAfterEdit();
			for (INT Axis = 0; Axis < 3; ++Axis)
				Box.Radii[Axis] = Max(Box.Radii[Axis], 0.01f);
			ImGui::Separator();
			ImGui::PopID();
		}
		if (Deleted != INDEX_NONE)
		{
			Mesh->BoneCollisionBoxes.Remove(Deleted);
			bBoxes = 1;
		}
		if (ImGui::Button(ICON_Plus "##box") && Mesh->RefSkeleton.Num())
		{
			FSkelBoneBox Box;
			Box.BoneName = Mesh->RefSkeleton(0).Name;
			Box.Offset = FVector(0, 0, 0);
			Box.Radii = FVector(10, 10, 10);
			Mesh->BoneCollisionBoxes.AddItem(Box);
			bBoxes = 1;
		}
	}
	if (ImGui::CollapsingHeader("Flat Picture Far Away"))
	{
		bool bFlat = Mesh->bImpostorPresent != 0;
		if (ImGui::Checkbox("It has one", &bFlat))
		{
			Mesh->bImpostorPresent = bFlat;
			bChanged = 1;
		}
		FImpostorProps& Flat = Mesh->ImpostorProps;
		bChanged |= EditMaterial("Picture", Flat.Material);
		bChanged |= EditVector("Scale", Flat.Scale3D, 0.01f);
		bChanged |= EditVector("Place", Flat.RelativeLocation);
		bChanged |= EditTurn("Turn", Flat.RelativeRotation);
		Label("Color");
		FPlane Color = Flat.ImpColor.Plane();
		if (ImGui::ColorEdit4("##color", &Color.X, ImGuiColorEditFlags_AlphaPreviewHalf))
		{
			Flat.ImpColor = FColor(Color);
			bChanged = 1;
		}
		bChanged |= EditKind("Faces", Flat.ImpSpaceMode, "The Camera\0As It Is Placed\0The Camera, Upright\0The Camera, Lying\0");
		bChanged |= EditKind("Comes", Flat.ImpDrawMode, "At Once\0Slowly\0");
		bChanged |= EditKind("Light", Flat.ImpLightMode, "None\0Round\0Flat\0");
	}
	if (bBoxes)
		Later([Mesh] { UpdateBoneBoxes(Mesh); });
	if (bChanged)
	{
		MarkChanged(Mesh);
		Pictures.Forget(Mesh);
	}
	unguard;
}

void FAssetWindow::ShowLodModels(USkeletalMesh* Mesh)
{
	guard(FAssetWindow::ShowLodModels);
	Label("Shown");
	if (ImGui::BeginCombo("##shown", Look.Lod ? *FString::Printf(TEXT("Model %i"), Look.Lod) : "The Best One"))
	{
		for (INT Level = 0; Level <= Mesh->LODModels.Num(); ++Level)
			if (ImGui::Selectable(Level ? *FString::Printf(TEXT("Model %i"), Level) : "The Best One", Look.Lod == Level))
				Look.Lod = Level;
		ImGui::EndCombo();
	}
	INT Deleted = INDEX_NONE;
	for (size_t Index = 0; Index < Plans.size(); ++Index)
	{
		FLodPlan& Plan = Plans[Index];
		const INT Level = (INT)Index;
		const UBOOL bThere = Level < Mesh->LODModels.Num();
		ImGui::PushID(Level);
		if (ImGui::CollapsingHeader(*FString::Printf(TEXT("Model %i%s###model"), Level + 1, bThere ? "" : ", new"), ImGuiTreeNodeFlags_DefaultOpen))
		{
			if (bThere)
			{
				const FStaticLODModel& Model = Mesh->LODModels(Level);
				INT Faces = 0;
				for (INT Section = 0; Section < Model.SmoothSections.Num(); ++Section)
					Faces += Model.SmoothSections(Section).TotalFaces;
				for (INT Section = 0; Section < Model.RigidSections.Num(); ++Section)
					Faces += Model.RigidSections(Section).TotalFaces;
				ImGui::TextDisabled("%i vertices, %i triangles, %i parts, %i KB", Model.GPUVertexStream.Vertices.Num() ? Model.GPUVertexStream.Vertices.Num() : Model.SmoothStreamWedges + Model.RigidVertexStream.Vertices.Num(),
					Faces, Model.SmoothSections.Num() + Model.RigidSections.Num(), Mesh->LODFootprint(Level, 0) / 1024);
			}
			EditNumber("From Size", Plan.Size, 0.01f, 0.f, 100.f, "How large the mesh is on the screen when this model comes");
			EditNumber("Tolerance", Plan.Hysteresis, 0.001f, 0.f, 1.f, "So that it does not change all the time at the border");
			bool bMake = Plan.bMake != 0, bChip = Plan.bGraphicsChip != 0;
			if (ImGui::Checkbox("Made from the first one", &bMake))
				Plan.bMake = bMake;
			ImGui::SetItemTooltip("Else it stays as it is, as an artist has made it");
			ImGui::BeginDisabled(!bMake);
			EditNumber("Vertices", Plan.Part, 0.005f, 0.01f, 1.f, "Which part of them it keeps");
			EditNumber("Bones", Plan.MaxInfluences, 1, 8, "How many may move one vertex");
			EditKind("Stiff Parts", Plan.Method, "None\0Only These\0With Smooth Ones\0All in One Piece\0All, Forced\0");
			if (Plan.Method != MSM_SmoothOnly)
			{
				EditNumber("Smallest", Plan.MinFaces, 1, 10000, "Triangles of a part");
				EditNumber("At Most", Plan.MaxParts, 1, 255, "Parts");
			}
			ImGui::EndDisabled();
			if (ImGui::Checkbox("The graphics chip moves it", &bChip))
				Plan.bGraphicsChip = bChip;
			ImGui::BeginDisabled(!bThere);
			if (ImGui::Button("From a File..."))
				AskFile(TEXT("Model for a Distance"), TEXT("../"), TEXT("psk"), 0, 0, [this, Mesh, Level](const TArray<FString>& Paths)
				{
					if (!ImportLodModel(Mesh, Level, *Paths(0)))
						debugf(NAME_Warning, TEXT("%s was not imported"), *Paths(0));
					Pictures.Forget(Mesh);
					ShownMesh = NULL;
				});
			ImGui::EndDisabled();
			if (Level)
			{
				ImGui::SameLine();
				if (ImGui::Button("Delete"))
					Deleted = Level;
			}
		}
		ImGui::PopID();
	}
	if (Deleted != INDEX_NONE)
		Plans.erase(Plans.begin() + Deleted);
	if (ImGui::Button(ICON_Plus "  Another Model"))
	{
		FLodPlan Plan = Plans.empty() ? FLodPlan() : Plans.back();
		Plan.Part *= 0.5f;
		Plan.Size *= 0.5f;
		Plan.bMake = 1;
		Plans.push_back(Plan);
	}
	ImGui::SameLine();
	if (ImGui::Button("Make Them"))
		Later([this, Mesh]
		{
			MakeLodModels(Mesh, Plans);
			Pictures.Forget(Mesh);
			ShownMesh = NULL;
		});
	ImGui::SetItemTooltip("Nothing of this page is used before");
	unguard;
}

void FAssetWindow::ShowSkeleton(USkeletalMesh* Mesh)
{
	guard(FAssetWindow::ShowSkeleton);
	ImGui::TextDisabled("%i bones, %i models, %i KB", Mesh->RefSkeleton.Num(), Mesh->LODModels.Num(), Mesh->MemFootprint() / 1024);
	if (Look.Set)
		ImGui::TextDisabled("%s: %i sequences, %i bones, %i KB", Look.Set->GetName(), Look.Set->AnimSeqs.Num(), Look.Set->RefBones.Num(), Look.Set->MemFootprint() / 1024);
	if (ImGui::BeginChild("##skeleton", ImVec2(0, 0), ImGuiChildFlags_Borders))
		for (INT Index = 0; Index < Mesh->RefSkeleton.Num(); ++Index)
		{
			INT Depth = 0;
			for (INT Bone = Index; Bone > 0 && Depth < 64; Bone = Mesh->RefSkeleton(Bone).ParentIndex)
				++Depth;
			bool bKnown = !Look.Set;
			for (INT Bone = 0; !bKnown && Bone < Look.Set->RefBones.Num(); ++Bone)
				bKnown = Look.Set->RefBones(Bone).Name == Mesh->RefSkeleton(Index).Name;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + Depth * ImGui::GetFontSize() * 0.7f);
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(bKnown ? ImGuiCol_Text : ImGuiCol_TextDisabled));
			ImGui::PushID(Index);
			if (ImGui::Selectable(*Mesh->RefSkeleton(Index).Name))
				ImGui::SetClipboardText(*Mesh->RefSkeleton(Index).Name);
			ImGui::SetItemTooltip(bKnown ? "A click copies the name" : "The animation set does not move this bone");
			ImGui::PopID();
			ImGui::PopStyleColor();
		}
	ImGui::EndChild();
	unguard;
}

// How the picture shows a mesh with a skeleton. In a menu, there are many.
void FAssetWindow::ShowSkeletalLook()
{
	static const struct { const char* Name; UBOOL FMeshLook::* Switch; const char* Hint; } Switches[] =
	{
		{ "Bones",				&FMeshLook::bBones,			"A line from each bone to its parent" },
		{ "Names of the Bones",	&FMeshLook::bBoneNames,		NULL },
		{ "Without the Skin",	&FMeshLook::bHideSkin,		NULL },
		{ "Influences",			&FMeshLook::bInfluences,	"The directions of the vertices. Green ones follow one bone, red ones two, violet ones three, blue ones four." },
		{ "Bounds",				&FMeshLook::bBounds,		"The box and the sphere that tell whether it is in view" },
		{ "Hit Shapes",			&FMeshLook::bCollision,		"The spheres and boxes of its bones" },
		{ "Pose of the Mesh",	&FMeshLook::bRefPose,		"Without the animation" },
		{ "Unmoved",			&FMeshLook::bRawPlace,		"Without the place that the mesh gives itself" },
	};
	for (const auto& Entry : Switches)
	{
		bool bOn = Look.*Entry.Switch != 0;
		if (ImGui::MenuItem(Entry.Name, NULL, &bOn))
			Look.*Entry.Switch = bOn;
		if (Entry.Hint)
			ImGui::SetItemTooltip("%s", Entry.Hint);
	}
}

// Before the picture is asked for, which takes the set along.
void FAssetWindow::FollowMesh(USkeletalMesh* Mesh)
{
	guard(FAssetWindow::FollowMesh);
	if (ShownMesh != Mesh || ShownName != Mesh->GetFName())
	{
		if (ShownMesh && ShownMesh != Mesh)
			ChosenEvent = INDEX_NONE;
		if (ShownMesh != NULL || !Look.Set)
			Look.Set = Mesh->DefaultAnim;
		ShownMesh = Mesh;
		ShownName = Mesh->GetFName();
		Plans = ReadLodPlans(Mesh);
		Sockets = ReadSockets(Mesh);
		Look.Lod = Min(Look.Lod, Mesh->LODModels.Num());
	}
	unguard;
}

void FAssetWindow::ShowSkeletalMesh(USkeletalMesh* Mesh)
{
	guard(FAssetWindow::ShowSkeletalMesh);
	const FMeshAnimSeq* const Playing = bPlaying && Look.Set ? Look.Set->GetAnimSeq(Look.Animation) : NULL;
	if (Playing)
	{
		Look.Time += ImGui::GetIO().DeltaTime * Max(Playing->Rate, 0.01f) / Max(Playing->NumFrames, 1);
		if (bLoopSequence)
			Look.Time = appFmod(Look.Time, 1.f);
		else if (Look.Time >= 1.f)
		{
			Look.Time = 0.9999f;
			bPlaying = 0;
		}
	}
	if (ImGui::BeginTabBar("##mesh", ImGuiTabBarFlags_DrawSelectedOverline))
	{
		static const struct { const char* Name; void (FAssetWindow::*Page)(USkeletalMesh*); } Tabs[] =
		{
			{ "Sequences", &FAssetWindow::ShowSequences }, { "Mesh", &FAssetWindow::ShowSkeletalMeshSettings },
			{ "Distances", &FAssetWindow::ShowLodModels }, { "Skeleton", &FAssetWindow::ShowSkeleton },
		};
		for (const auto& Tab : Tabs)
			if (ImGui::BeginTabItem(Tab.Name))
			{
				if (ImGui::BeginChild(Tab.Name, ImVec2(0, 0)))
					(this->*Tab.Page)(Mesh);
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
		ImGui::EndTabBar();
	}
	if (bMoveLevel && Look.Set && Look.Animation != NAME_None)
		MoveLevelActors(1);
	else
		MoveLevelActors(0);
	unguard;
}
