// What is selected: actors, and surfaces of the level.
#include "EditModes.h"

INT UUnrealEdEngine::CountSelected() const
{
	INT Count = 0;
	for (INT Index = 0; Level && Index < Level->Actors.Num(); ++Index)
		Count += Level->Actors(Index) && Level->Actors(Index)->bSelected;
	return Count;
}

AActor* UUnrealEdEngine::GetFirstSelected() const
{
	for (INT Index = 0; Level && Index < Level->Actors.Num(); ++Index)
		if (Level->Actors(Index) && Level->Actors(Index)->bSelected)
			return Level->Actors(Index);
	return NULL;
}

void UUnrealEdEngine::SelectActor(ULevel* InLevel, AActor* Actor, UBOOL bSelect, UBOOL bNotify)
{
	guard(UUnrealEdEngine::SelectActor);
	if (GTools.bSelectionLocked)
		return;
	if (Actor && !Actor->bSelected != !bSelect)
	{
		const FKeepChanged Keep;
		Actor->Modify();
		Actor->bSelected = bSelect;
	}
	if (bNotify)
		NoteSelectionChange(InLevel);
	unguard;
}

void UUnrealEdEngine::SelectBSPSurf(ULevel* InLevel, INT Surface, UBOOL bSelect, UBOOL bNotify)
{
	guard(UUnrealEdEngine::SelectBSPSurf);
	if (GTools.bSelectionLocked)
		return;
	DWORD& Flags = InLevel->Model->Surfs(Surface).PolyFlags;
	if (!(Flags & PF_Selected) != !bSelect)
	{
		InLevel->Model->ModifySurf(Surface, 0);
		Flags ^= PF_Selected;
		InLevel->Model->ClearRenderData(GRenDev);
	}
	if (bNotify)
		NoteSelectionChange(InLevel);
	unguard;
}

void UUnrealEdEngine::SelectNone(ULevel* InLevel, UBOOL bNotify, UBOOL bSurfaces)
{
	guard(UUnrealEdEngine::SelectNone);
	if (GTools.bSelectionLocked)
		return;
	ForgetCorners();
	ForgetHandle();
	// The brushes that these modes are for stay selected while markers and other things are clicked on.
	const UBOOL bKeepBrushes = Mode == EM_BrushClip || Mode == EM_FaceDrag;
	for (INT Index = 0; Index < InLevel->Actors.Num(); ++Index)
		if (InLevel->Actors(Index) && InLevel->Actors(Index)->bSelected && !(bKeepBrushes && InLevel->Actors(Index)->IsBrush()))
			SelectActor(InLevel, InLevel->Actors(Index), 0, 0);
	for (INT Index = 0; bSurfaces && Index < InLevel->Model->Surfs.Num(); ++Index)
		if (InLevel->Model->Surfs(Index).PolyFlags & PF_Selected)
			SelectBSPSurf(InLevel, Index, 0, 0);
	if (bNotify)
		NoteSelectionChange(InLevel);
	unguard;
}

// A single actor brings its own pivot, several keep the one that is there.
void UUnrealEdEngine::NoteSelectionChange(ULevel* InLevel)
{
	guard(UUnrealEdEngine::NoteSelectionChange);
	const INT Count = CountSelected();
	if (!Count)
		ResetPivot();
	else if (Count == 1)
		SetPivot(GetFirstSelected()->Location, 0, 0, 0);
	LockViews();
	EdCallback(EDC_SelChange, 0, 0);
	EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

// The cameras that are locked go to the one actor that is selected.
void UUnrealEdEngine::LockViews()
{
	guard(UUnrealEdEngine::LockViews);
	AActor* const Actor = CountSelected() == 1 ? GetFirstSelected() : NULL;
	for (INT Index = 0; Client && Index < Client->Viewports.Num(); ++Index)
	{
		UViewport* const View = Client->Viewports(Index);
		if (!View->Actor || View->IsOrtho())
			continue;
		View->LockedActor = NULL;
		if (Actor && !Actor->IsBrush())
			View->LockOnActor(Actor);
	}
	unguard;
}

AActor* UUnrealEdEngine::AddActor(ULevel* InLevel, UClass* Class, FVector Place, UBOOL bSilent)
{
	guard(UUnrealEdEngine::AddActor);
	check(Class);
	const TCHAR* Reason = NULL;
	if (Class->ClassFlags & CLASS_Abstract)
		Reason = TEXT("abstract");
	else if (Class->ClassFlags & CLASS_Transient)
		Reason = TEXT("transient");
	else if (!(Class->ClassFlags & CLASS_Placeable))
		Reason = TEXT("not placeable");
	if (Reason)
	{
		GWarn->Logf(NAME_Warning, TEXT("%s cannot be put into a level: the class is %s"), Class->GetName(), Reason);
		return NULL;
	}

	Trans->Begin(TEXT("Add Actor"));
	SelectNone(InLevel, 0);
	InLevel->Modify();
	AActor* const Actor = InLevel->SpawnActor(Class, NAME_None, Place);
	if (Actor)
	{
		AActor* const Default = Class->GetDefaultActor();
		if (Default->IsBrush())
			csgCopyBrush((ABrush*)Actor, (ABrush*)Default, 0, 0, 1);
		Actor->bLightChanged = 1;
		SelectActor(InLevel, Actor, 1, 0);
		Actor->PostEditMove();
		if (!bSilent)
			debugf(TEXT("Added %s at %.0f, %.0f, %.0f"), Actor->GetName(), Actor->Location.X, Actor->Location.Y, Actor->Location.Z);
	}
	else
		GWarn->Logf(NAME_Warning, TEXT("There is no room for %s here"), Class->GetName());
	Trans->End();
	NoteSelectionChange(InLevel);
	return Actor;
	unguard;
}
