// A view of the map: the level as the engine draws it, with the grid, the pivot and the other marks of the editor.
#include "EditorTools.h"
#include "LineDrawing.h"
#include "SceneNodes.h"

void DrawGrid(UViewport* View, FCameraSceneNode& Scene, FRenderInterface* RI, const FVector& Step);

static UBOOL HasPlainBackground(const UViewport* View)
{
	return View->IsOrtho() || View->IsWire() || !(View->Actor->ShowFlags & SHOW_Backdrop);
}

// Lines are in the world. The level has its own way to say so.
static void UseWorldSpace(const FCameraSceneNode& Scene, FRenderInterface* RI)
{
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	RI->SetTransform(TT_WorldToCamera, Scene.WorldToCamera);
	RI->SetTransform(TT_CameraToScreen, Scene.CameraToScreen);
}

// A cross of four pixels to each side, as large from far as from near.
static void DrawPivot(const UViewport* View, FCameraSceneNode& Scene, FRenderInterface* RI, FColor Color)
{
	const FVector Place = GTools.Pivot.Snapped;
	const FPlane Point = Scene.Project(Place);
	if (Point.W <= 0.f)
		return;
	const FLOAT Width = 8.f / View->SizeX, Height = 8.f / View->SizeY;
	const auto GetPoint = [&](FLOAT X, FLOAT Y) { return Scene.Deproject(FPlane(Point.X + X * Width, Point.Y + Y * Height, Point.Z, Point.W)); };
	FLineBatcher Lines(RI, 0);
	Lines.DrawLine(GetPoint(-1.f, 0.f), GetPoint(1.f, 0.f), Color);
	Lines.DrawLine(GetPoint(0.f, -1.f), GetPoint(0.f, 1.f), Color);
}

static void DrawPaths(ULevel* Level, FRenderInterface* RI)
{
	FLineBatcher Lines(RI);
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		const ANavigationPoint* const Point = Cast<ANavigationPoint>(Level->Actors(Index));
		if (!Point)
			continue;
		for (INT Path = 0; Path < Point->PathList.Num(); ++Path)
		{
			const UReachSpec* const Reach = Point->PathList(Path);
			if (Reach && Reach->Start && Reach->End)
				Lines.DrawLine(Reach->Start->Location, Reach->End->Location, FColor(Reach->PathColor()));
		}
	}
}

// A rectangle in the plane of a flat view.
static void DrawFrame(const UViewport* View, FRenderInterface* RI, const FVector& From, const FVector& To, FColor Color)
{
	const FFlatAxes Axes(View);
	FVector Side = From, Below = From;
	Side.Component(Axes.Across) = To.Component(Axes.Across);
	Below.Component(Axes.Down) = To.Component(Axes.Down);
	FLineBatcher Lines(RI, 0);
	Lines.DrawLine(From, Side, Color);
	Lines.DrawLine(Side, To, Color);
	Lines.DrawLine(To, Below, Color);
	Lines.DrawLine(Below, From, Color);
}

// The plane along which brushes will be cut: the line between the markers, and an arrow to the side that stays.
static void DrawClipMarkers(const UViewport* View, ULevel* Level, FRenderInterface* RI)
{
	TArray<FVector> Places;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (Level->Actors(Index) && Level->Actors(Index)->IsA(AClipMarker::StaticClass()))
			Places.AddItem(Level->Actors(Index)->Location);
	FLineBatcher Lines(RI, 0);
	const FColor Color(255, 0, 0);
	for (INT Index = 1; Index < Places.Num(); ++Index)
		Lines.DrawLine(Places(Index - 1), Places(Index), Color);
	if (Places.Num() == 3)
		Lines.DrawLine(Places(2), Places(0), Color);
	if (Places.Num() < 2 || (Places.Num() == 2 && !View->IsOrtho()))
		return;
	FVector Third = Places.Num() == 3 ? Places(2) : Places(0);
	if (Places.Num() == 2)
		Third.Component(FFlatAxes(View).Depth) -= 64.f;
	const FVector Normal = ((Places(1) - Places(0)) ^ (Third - Places(0))).SafeNormal();
	const FVector Middle = (Places(0) + Places(1)) / 2.f;
	Lines.DrawDirectionalArrow(Middle, Normal.Rotation(), Color);
}

void UUnrealEdEngine::Draw(UViewport* View, FLOAT DeltaSeconds, UBOOL Blit, BYTE* HitData, INT* HitSize)
{
	guard(UUnrealEdEngine::Draw);
	if (HitData)
		DrawView(View, HitData, HitSize);
	else
		View->DirtyViewport = 1;
	unguard;
}

void UUnrealEdEngine::DrawView(UViewport* View, BYTE* HitData, INT* HitSize)
{
	guard(UUnrealEdEngine::DrawView);
	if (!View->Actor || View->SizeX <= 0 || View->SizeY <= 0 || !View->Lock(HitData, HitSize))
		return;
	FRenderInterface* const RI = View->RI;
	APlayerController* const Camera = View->Actor;
	const UBOOL bFlat = View->IsOrtho();
	const UBOOL bPlain = HasPlainBackground(View);

	RI->PushState();
	View->Canvas->Update();
	const FColor Background = bFlat ? C_OrthoBackground : C_WireBackground;
	RI->Clear(bPlain, Background, 1, 1.f, 1, ~DEPTH_COMPLEXITY_MASK(View));

	const UBOOL bWasHidden = Camera->bHiddenEd;
	if (bFlat)
		Camera->bHiddenEd = 1;			// It would be in the middle all the time.
	{
		FCameraSceneNode Scene(View, &View->RenderTarget, Camera, Camera->Location, Camera->Rotation, Camera->FovAngle);
		if (bPlain && !View->HitTesting)
		{
			UseWorldSpace(Scene, RI);
			DrawGrid(View, Scene, RI, Constraints.GridSize);
			RI->Clear(0, Background, 1, 1.f, 0, 0);
		}
		PUSH_HIT(View, HCoords(&Scene));
		Scene.Render(RI);
		POP_HIT(View);

		if (!View->HitTesting)
		{
			UseWorldSpace(Scene, RI);
			if (Camera->ShowFlags & SHOW_Paths)
				DrawPaths(Level, RI);
			if (Mode == EM_BrushClip)
				DrawClipMarkers(View, Level, RI);
			if (GTools.Pivot.bShown && (bFlat || (Camera->ShowFlags & SHOW_SelectionHighlight)))
				DrawPivot(View, Scene, RI, C_BrushWire);
			const FDrag& Drag = GTools.Drag;
			if (Drag.View == View && Drag.Kind == DRAG_Box)
				DrawFrame(View, RI, Drag.Start, Drag.End, FColor(255, 0, 0));
			else if (Drag.View == View && Drag.Kind == DRAG_Measure)
			{
				FLineBatcher Lines(RI, 0);
				Lines.DrawLine(Drag.Start, Drag.End, FColor(255, 0, 0));
			}
		}
	}
	Camera->bHiddenEd = bWasHidden;
	RI->PopState();
	View->Unlock();
	View->DirtyViewport = 0;
	unguard;
}
