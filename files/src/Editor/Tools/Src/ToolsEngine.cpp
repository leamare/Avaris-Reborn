// The engine of the editor: its start, its commands and what it tells the program around it.
#include "EditModes.h"

IMPLEMENT_PACKAGE(UnrealEd);
IMPLEMENT_CLASS(UUnrealEdEngine);

UNREALED_API FEditorTools GTools;
UNREALED_API UUnrealEdEngine* GUnrealEd = NULL;

void UUnrealEdEngine::Init()
{
	guard(UUnrealEdEngine::Init);
	GUnrealEd = this;
	VERIFY_CLASS_OFFSET(U, EditorEngine, Tools);
	VERIFY_CLASS_OFFSET(U, EditorEngine, EditPackages);
	VERIFY_CLASS_SIZE(UUnrealEdEngine);
	VERIFY_CLASS_OFFSET(U, BrushBuilder, Group);
	VERIFY_CLASS_SIZE(UBrushBuilder);
	Super::Init();
	InitAudio();
	Mode = EM_ViewportMove;
	if (MovementSpeed <= 0.f)
		MovementSpeed = 4.f;
	SetMode(EM_ViewportMove);
	unguard;
}

void UUnrealEdEngine::Serialize(FArchive& Ar)
{
	guard(UUnrealEdEngine::Serialize);
	Super::Serialize(Ar);
	if (!Ar.IsPersistent())
		Ar << GTools.Kept;
	unguard;
}

void UUnrealEdEngine::EdCallback(DWORD Code, UBOOL Send, DWORD Number)
{
	guard(UUnrealEdEngine::EdCallback);
	switch (Code)
	{
		case EDC_SelPolyChange:
			if (Level && Level->Model)
				Level->Model->ClearRenderData(GRenDev);
			RedrawLevel(Level);
			break;
		case EDC_RedrawAllViewports:
			NoteSceneChange();
			RedrawLevel(Level);
			break;
		case EDC_RedrawCurrentViewport:
			if (UViewport* const View = GetCurrentViewport())
				View->DirtyViewport = 1;
			break;
		case EDC_MapChange:
			GTools.Drag = FDrag();
			GTools.Pivot = FPivot();
			ForgetCorners();
			CheckTerrain();
			CheckScene();
			if (Audio)
				Audio->NotifyLevelChange();
			RedrawLevel(Level);
			break;
	}
	if (GTools.Shell)
		GTools.Shell->EditorEvent(Code, Number);
	unguard;
}

// Only a view in which the level is in motion can be heard, or a sound that somebody tries out.
void UUnrealEdEngine::Tick(FLOAT DeltaSeconds)
{
	guard(UUnrealEdEngine::Tick);
	UViewport* const View = GetCurrentViewport();
	UViewport* const Listener = View && ((View->IsRealtime() && !View->IsOrtho()) || appSeconds() < GTools.ListenUntil) ? View : NULL;
	if (Audio && Audio->GetViewport() != Listener)
	{
		Audio->NotifyLevelChange();		// Ends what was playing.
		Audio->SetViewport(Listener);
	}
	Super::Tick(DeltaSeconds);
	unguard;
}

UObject* FEditorTools::FindCurrent(const UObjectProperty* Property) const
{
	guard(FEditorTools::FindCurrent);
	const UEditorEngine& Editor = *GUnrealEd;
	if (const UClassProperty* const ClassProperty = Cast<UClassProperty>((UObject*)Property))
		return Editor.CurrentClass && (!ClassProperty->MetaClass || Editor.CurrentClass->IsChildOf(ClassProperty->MetaClass)) ? Editor.CurrentClass : NULL;
	const UTexture* const Texture = Cast<UTexture>(Editor.CurrentMaterial);
	UObject* const Chosen[] = { Editor.CurrentMaterial, Editor.CurrentStaticMesh, Editor.CurrentMesh, Editor.CurrentClass,
		Texture ? Texture->Palette : NULL };
	for (UObject* const Object : Chosen)
		if (Object && Object->IsA(Property->PropertyClass))
			return Object;
	const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (Actors(Index) && Actors(Index)->bSelected && Actors(Index)->IsA(Property->PropertyClass))
			return Actors(Index);
	return NULL;
	unguard;
}

UBOOL UUnrealEdEngine::IsChanged() const
{
	const UPackage* const Package = Level ? Cast<UPackage>(Level->GetOuter()) : NULL;
	return Package && Package->bDirty;
}

void UUnrealEdEngine::SetChanged(UBOOL bChanged)
{
	if (UPackage* const Package = Level ? Cast<UPackage>(Level->GetOuter()) : NULL)
		Package->bDirty = bChanged;
}

FKeepChanged::FKeepChanged() : bChanged(GUnrealEd->IsChanged()) {}
FKeepChanged::~FKeepChanged()	{ GUnrealEd->SetChanged(bChanged); }

void UUnrealEdEngine::SetMode(INT NewMode)
{
	guard(UUnrealEdEngine::SetMode);
	if (NewMode != Mode)
	{
		EndModeDrag(this);
		ForgetCorners();
		if (Mode == EM_BrushClip)
			brushclipDeleteMarkers();
		else if (Mode == EM_Polygon)
			polygonDeleteMarkers();
		ForgetTerrain(NewMode);
	}
	Mode = NewMode;
	GTools.Drag = FDrag();
	EdCallback(EDC_CamModeChange, 0, NewMode);
	EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

UBOOL UUnrealEdEngine::Exec(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::Exec);
	// These come first, as the engine knows only a part of some of them.
	struct FGroup
	{
		const TCHAR* Word;
		UBOOL (UUnrealEdEngine::*Run)(const TCHAR*, FOutputDevice&);
	};
	static const FGroup Groups[] =
	{
		{ TEXT("ACTOR"),	&UUnrealEdEngine::ExecActor },
		{ TEXT("SELECT"),	&UUnrealEdEngine::ExecSelect },
		{ TEXT("EDIT"),		&UUnrealEdEngine::ExecEdit },
		{ TEXT("PIVOT"),	&UUnrealEdEngine::ExecPivot },
		{ TEXT("MODE"),		&UUnrealEdEngine::ExecMode },
		{ TEXT("CAMERA"),	&UUnrealEdEngine::ExecCamera },
		{ TEXT("TERRAIN"),	&UUnrealEdEngine::ExecTerrain },
		{ TEXT("MATINEE"),	&UUnrealEdEngine::ExecMatinee },
	};
	for (const FGroup& Group : Groups)
	{
		const TCHAR* Rest = Command;
		if (ParseCommand(&Rest, Group.Word) && (this->*Group.Run)(Rest, Ar))
			return 1;
	}
	const TCHAR* Rest = Command;
	if (ParseCommand(&Rest, TEXT("POLYGON")) && ParseCommand(&Rest, TEXT("CREATE")))
	{
		FLOAT Depth = 256.f;
		Parse(Rest, TEXT("DEPTH="), Depth);
		MakePolygonBrush(this, Max(Depth, 1.f));
		return 1;
	}
	return Super::Exec(Command, Ar);
	unguard;
}
