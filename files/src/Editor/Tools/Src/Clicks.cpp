// A click on something in a view of the map.
#include "AssetTools.h"
#include "EditModes.h"

// Where a ray of a click meets the level, for what is to be put there.
static void FindClickedPlace(UUnrealEdEngine* Editor, UViewport* View, INT X, INT Y)
{
	guard(FindClickedPlace);
	APlayerController* const Camera = View->Actor;
	FCameraSceneNode Scene(View, &View->RenderTarget, Camera, Camera->Location, Camera->Rotation, Camera->FovAngle);
	const FLOAT ScreenX = X * 2.f / View->SizeX - 1.f, ScreenY = 1.f - Y * 2.f / View->SizeY;
	if (View->IsOrtho())
	{
		const FFlatAxes Axes(View);
		const FVector Place = Scene.Deproject(FPlane(ScreenX, ScreenY, 0.f, 1.f));
		// The depth of what was clicked on last is a good guess.
		Editor->ClickLocation.Component(Axes.Across) = Place.Component(Axes.Across);
		Editor->ClickLocation.Component(Axes.Down) = Place.Component(Axes.Down);
		Editor->ClickPlane = FPlane(0, 0, 0, 0);
		return;
	}
	const FVector Direction = (Scene.Deproject(FPlane(ScreenX, ScreenY, 0.f, NEAR_CLIPPING_PLANE)) - Scene.ViewOrigin).SafeNormal();
	FCheckResult Hit(1.f);
	if (!Editor->Level->SingleLineCheck(Hit, Camera, Scene.ViewOrigin + Direction * WORLD_MAX, Scene.ViewOrigin, TRACE_World))
	{
		Editor->ClickLocation = Hit.Location;
		Editor->ClickPlane = FPlane(Hit.Location, Hit.Normal);
	}
	else
	{
		Editor->ClickLocation = Scene.ViewOrigin + Direction * 256.f;
		Editor->ClickPlane = FPlane(0, 0, 0, 0);
	}
	unguard;
}

// Not inside of what was clicked on.
static FVector GetPlaceFor(UUnrealEdEngine* Editor, UClass* Class)
{
	const FVector Normal = Editor->ClickPlane;
	const FVector Extent = Class->GetDefaultActor()->GetCylinderExtent();
	FVector Place = Editor->ClickLocation;
	Editor->Constraints.Snap(Place, FVector(0, 0, 0));
	return Place + Normal * (FBoxPushOut(Normal, Extent) + 0.1f);
}

class FMapClicks : public FHitObserver
{
public:
	UUnrealEdEngine*	Editor;
	UBOOL				bHandled;

	FMapClicks(UUnrealEdEngine* InEditor) : Editor(InEditor), bHandled(0) {}

	void Click(const FHitCause& Cause, const HHitProxy& Hit)
	{
		if (ClickInMode(Editor, Cause.Viewport, Cause.Buttons, &Hit))
		{
			bHandled = 1;
			return;
		}
		if (Hit.IsA(TEXT("HBspSurf")) && ClickOnWay(Editor, Cause.Viewport, Cause.Buttons, appRound(Cause.MouseX), appRound(Cause.MouseY)))
			;
		else if (Hit.IsA(TEXT("HBspSurf")))
			ClickSurface(Cause, ((const HBspSurf&)Hit).iSurf);
		else if (AActor* const Actor = Hit.IsA(TEXT("HBrushVertex")) ? ((const HBrushVertex&)Hit).Brush : const_cast<HHitProxy&>(Hit).GetActor())
			ClickActor(Cause, Actor, Hit);
		else
			return;
		bHandled = 1;
	}

	void ClickActor(const FHitCause& Cause, AActor* Actor, const HHitProxy& Hit)
	{
		guard(FMapClicks::ClickActor);
		ULevel* const Level = Editor->Level;
		const UBOOL bRight = (Cause.Buttons & MOUSE_Right) != 0;
		Editor->Trans->Begin(TEXT("Clicking on Actors"));
		if (bRight && Hit.IsA(TEXT("HBrushVertex")))
		{
			// The corner becomes the pivot.
			if (!Actor->bSelected)
				Editor->SelectActor(Level, Actor, 1, 1);
			Editor->SetPivot(((const HBrushVertex&)Hit).Location, 1, 0, 1);
			Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
		}
		else if ((Cause.Buttons & MOUSE_Ctrl) && !bRight)
			Editor->SelectActor(Level, Actor, !Actor->bSelected);
		else if (!bRight || !Actor->bSelected)
		{
			Editor->SelectNone(Level, 0);
			Editor->SelectActor(Level, Actor);
		}
		Editor->Trans->End();
		if (bRight && !Hit.IsA(TEXT("HBrushVertex")))
			Editor->EdCallback(Actor->DrawType == DT_StaticMesh && Actor->StaticMesh ? EDC_RtClickActorStaticMesh : EDC_RtClickActor, 0, 0);
		else if ((Cause.Buttons & MOUSE_LeftDouble) && GTools.Shell)
			GTools.Shell->ShowActorProperties();
		unguard;
	}

	void ClickSurface(const FHitCause& Cause, INT Surface)
	{
		guard(FMapClicks::ClickSurface);
		ULevel* const Level = Editor->Level;
		UModel* const Model = Level->Model;
		if (!Model->Surfs.IsValidIndex(Surface))
			return;
		FBspSurf& Surf = Model->Surfs(Surface);
		const UBOOL bLeft = (Cause.Buttons & MOUSE_Left) != 0, bRight = (Cause.Buttons & MOUSE_Right) != 0;
		const UBOOL bCtrl = (Cause.Buttons & MOUSE_Ctrl) != 0, bShift = (Cause.Buttons & MOUSE_Shift) != 0, bAlt = (Cause.Buttons & MOUSE_Alt) != 0;

		if (bAlt && bRight)
		{
			Editor->CurrentMaterial = Surf.Material;
			Editor->EdCallback(EDC_CurTexChange, 0, 0);
			return;
		}
		Editor->Trans->Begin(TEXT("Clicking on Surfaces"));
		if (bCtrl && bShift && bLeft)
			Editor->SelectActor(Level, Surf.Actor);
		else if (bLeft && (bAlt || bShift))
		{
			if (bShift)
				Editor->SelectBSPSurf(Level, Surface, 1, 0);
			for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
				if (Index == Surface || (bShift && (Model->Surfs(Index).PolyFlags & PF_Selected)))
				{
					Model->ModifySurf(Index, 1);
					Model->Surfs(Index).Material = Editor->CurrentMaterial;
					Editor->polyUpdateMaster(Model, Index, 0);
				}
			Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
		}
		else if (bCtrl && bLeft)
			Editor->SelectBSPSurf(Level, Surface, !(Surf.PolyFlags & PF_Selected));
		else if (bLeft || !(Surf.PolyFlags & PF_Selected))
		{
			const UBOOL bWasSelected = (Surf.PolyFlags & PF_Selected) != 0;
			Editor->SelectNone(Level, 0);
			Editor->SelectBSPSurf(Level, Surface, bRight || !bWasSelected);
		}
		Editor->Trans->End();
		Editor->EdCallback(EDC_SelPolyChange, 0, 0);
		if (bRight)
			Editor->EdCallback(EDC_RtClickPoly, 0, 0);
		unguard;
	}

	void ClickNothing(const FHitCause& Cause)
	{
		if (ClickInMode(Editor, Cause.Viewport, Cause.Buttons, NULL) || ClickOnWay(Editor, Cause.Viewport, Cause.Buttons, appRound(Cause.MouseX), appRound(Cause.MouseY)))
			return;
		if (Cause.Buttons & MOUSE_Right)
			Editor->EdCallback(Editor->CurrentClass ? EDC_RtClickWindowCanAdd : EDC_RtClickWindow, 0, 0);
		else if (!(Cause.Buttons & MOUSE_Ctrl))
		{
			Editor->Trans->Begin(TEXT("Select None"));
			Editor->SelectNone(Editor->Level, 1);
			Editor->Trans->End();
		}
	}
};

static void FindHits(UUnrealEdEngine* Editor, UViewport* View, INT X, INT Y, FHitObserver& Observer, DWORD Buttons)
{
	guard(FindHits);
	// Thin lines are hard to meet.
	enum { REACH = 2, MAX_HITS = 1024 };
	BYTE Hits[MAX_HITS];
	INT Size = MAX_HITS;
	View->HitX = X - REACH;
	View->HitY = Y - REACH;
	View->HitXL = View->HitYL = REACH * 2 + 1;
	Editor->DrawView(View, Hits, &Size);
	View->ExecuteHits(FHitCause(&Observer, View, Buttons, X, Y), Hits, Size);
	unguard;
}

void ClickInView(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, INT X, INT Y)
{
	guard(ClickInView);
	FindClickedPlace(Editor, View, X, Y);
	if ((Buttons & MOUSE_Left) && (GTools.bAddActor || GTools.bAddLight))
	{
		UClass* const Class = GTools.bAddLight ? ALight::StaticClass() : Editor->CurrentClass;
		if (Class)
			Editor->AddActor(Editor->Level, Class, GetPlaceFor(Editor, Class));
		return;
	}
	if (!(Buttons & (MOUSE_Left | MOUSE_Right)))
		return;

	if (ClickOnHandle(Editor, View, Buttons, X, Y))
	{
		View->DirtyViewport = 1;
		return;
	}

	FMapClicks Clicks(Editor);
	FindHits(Editor, View, X, Y, Clicks, Buttons);
	if (!Clicks.bHandled)
		Clicks.ClickNothing(FHitCause(&Clicks, View, Buttons, X, Y));
	View->DirtyViewport = 1;
	unguard;
}

// What lies under something that is dropped.
class FDropPlace : public FHitObserver
{
public:
	INT		Surface = INDEX_NONE;
	AActor*	Actor = NULL;

	void Click(const FHitCause& Cause, const HHitProxy& Hit)
	{
		if (Hit.IsA(TEXT("HBspSurf")))
			Surface = ((const HBspSurf&)Hit).iSurf;
		else
			Actor = const_cast<HHitProxy&>(Hit).GetActor();
	}
};

UBOOL DropInView(UViewport* View, INT X, INT Y, UObject* Asset)
{
	guard(DropInView);
	UUnrealEdEngine* const Editor = GUnrealEd;
	ULevel* const Level = Editor->Level;
	FindClickedPlace(Editor, View, X, Y);
	View->DirtyViewport = 1;
	if (UMaterial* const Material = Cast<UMaterial>(Asset))
	{
		FDropPlace Place;
		FindHits(Editor, View, X, Y, Place, MOUSE_Left);
		UModel* const Model = Level->Model;
		if (Model->Surfs.IsValidIndex(Place.Surface))
		{
			// On one of several selected surfaces it is for all of them.
			const UBOOL bSelected = (Model->Surfs(Place.Surface).PolyFlags & PF_Selected) != 0;
			Editor->Trans->Begin(TEXT("Set Material"));
			for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
				if (Index == Place.Surface || (bSelected && Model->Surfs(Index).PolyFlags & PF_Selected))
				{
					Model->ModifySurf(Index, 1);
					Model->Surfs(Index).Material = Material;
					Editor->polyUpdateMaster(Model, Index, 0);
				}
			Editor->Trans->End();
		}
		else if (Place.Actor && (Place.Actor->DrawType == DT_StaticMesh || Place.Actor->DrawType == DT_Mesh))
		{
			Editor->Trans->Begin(TEXT("Set Skin"));
			Place.Actor->Modify();
			if (!Place.Actor->Skins.Num())
				Place.Actor->Skins.AddZeroed();
			Place.Actor->Skins(0) = Material;
			Place.Actor->ClearRenderData();
			Editor->Trans->End();
		}
		else
			return 0;
		Editor->SetChanged(1);
		Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
		return 1;
	}
	if (UClass* const Class = Cast<UClass>(Asset))
		return Class->IsChildOf(AActor::StaticClass()) && Editor->AddActor(Level, Class, GetPlaceFor(Editor, Class)) != NULL;
	if (UStaticMesh* const Mesh = Cast<UStaticMesh>(Asset))
		return AddStaticMesh(Mesh, Editor->ClickLocation, Editor->ClickPlane) != NULL;
	if (Asset->IsA(GetPrefabClass()))
	{
		AddPrefab(Asset, Editor->ClickLocation);
		return 1;
	}
	return 0;
	unguard;
}
