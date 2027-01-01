// A click on something in a view of the map.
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
		if (Hit.IsA(TEXT("HBspSurf")))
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
		if (ClickInMode(Editor, Cause.Viewport, Cause.Buttons, NULL))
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

	// Thin lines are hard to meet.
	enum { REACH = 2, MAX_HITS = 1024 };
	BYTE Hits[MAX_HITS];
	INT Size = MAX_HITS;
	View->HitX = X - REACH;
	View->HitY = Y - REACH;
	View->HitXL = View->HitYL = REACH * 2 + 1;
	Editor->DrawView(View, Hits, &Size);

	FMapClicks Clicks(Editor);
	const FHitCause Cause(&Clicks, View, Buttons, X, Y);
	View->ExecuteHits(Cause, Hits, Size);
	if (!Clicks.bHandled)
		Clicks.ClickNothing(Cause);
	View->DirtyViewport = 1;
	unguard;
}
