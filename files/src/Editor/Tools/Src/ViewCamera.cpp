// What the mouse does in a view of the map: it moves the camera or the selected actors, zooms, and draws boxes.
#include "EditModes.h"

// How far one pixel of the mouse goes. The setting for the speed is 1, 4 or 16.
static const FLOAT CameraSpeed = 0.3f, ActorSpeed = 0.25f;
static const FLOAT TurnSpeed = 64.f / 20.f * 4.f, TiltSpeed = 64.f / 12.f * 4.f;

FFlatAxes::FFlatAxes(const UViewport* View)
{
	switch (View->Actor->RendMap)
	{
		case REN_OrthXZ:	Across = 0; Down = 2; Depth = 1; DownSign = -1.f; break;
		case REN_OrthYZ:	Across = 1; Down = 2; Depth = 0; DownSign = -1.f; break;
		default:			Across = 0; Down = 1; Depth = 2; DownSign = 1.f; break;
	}
}

FVector FFlatAxes::Move(FLOAT X, FLOAT Y) const
{
	FVector Result(0, 0, 0);
	Result.Component(Across) = X;
	Result.Component(Down) = Y * DownSign;
	return Result;
}

// Where a pixel of a flat view is in the level. The depth is that of the camera.
static FVector GetFlatPlace(const UViewport* View, FLOAT X, FLOAT Y)
{
	const FLOAT Scale = FFlatAxes::UnitsPerPixel(View);
	return View->Actor->Location + FFlatAxes(View).Move((X - View->SizeX / 2) * Scale, (Y - View->SizeY / 2) * Scale);
}

static void Zoom(APlayerController* Camera, FLOAT Factor)
{
	Camera->OrthoZoom = Clamp<FLOAT>(Camera->OrthoZoom * Factor, UUnrealEdEngine::MinOrthoZoom, UUnrealEdEngine::MaxOrthoZoom);
}

// The pointer stays over the same place of the level.
static void ZoomAt(UViewport* View, FLOAT Factor, FLOAT X, FLOAT Y)
{
	const FVector Before = GetFlatPlace(View, X, Y);
	Zoom(View->Actor, Factor);
	View->Actor->Location.AddBounded(Before - GetFlatPlace(View, X, Y), UUnrealEdEngine::WorldEdge);
}

struct FMotion
{
	FVector		Move = FVector(0, 0, 0);
	FRotator	Turn = FRotator(0, 0, 0);
};

// Left and right button move, both together zoom. With actors the right one turns them.
static FMotion GetFlatMotion(const UViewport* View, DWORD Buttons, FLOAT DX, FLOAT DY, UBOOL bActors)
{
	const FFlatAxes Axes(View);
	FMotion Motion;
	if (bActors && (Buttons & (MOUSE_Left | MOUSE_Right)) == MOUSE_Right)
	{
		const INT Angle = appRound(DX * 8.f * 4.f);
		switch (Axes.Depth)
		{
			case 0:		Motion.Turn.Roll = Angle; break;
			case 1:		Motion.Turn.Pitch = -Angle; break;
			default:	Motion.Turn.Yaw = Angle; break;
		}
	}
	else
	{
		const FLOAT Scale = FFlatAxes::UnitsPerPixel(View);
		Motion.Move = Axes.Move(DX * Scale, DY * Scale);
	}
	return Motion;
}

static FMotion GetCameraMotion(const UViewport* View, DWORD Buttons, FLOAT DX, FLOAT DY, FLOAT Speed)
{
	FMotion Motion;
	const FRotator Rotation = View->Actor->Rotation;
	switch (Buttons & (MOUSE_Left | MOUSE_Right | MOUSE_Middle))
	{
		case MOUSE_Left:						// Walks.
			Motion.Move = FRotator(0, Rotation.Yaw, 0).Vector() * -DY * Speed;
			Motion.Turn.Yaw = appRound(DX * TurnSpeed);
			break;
		case MOUSE_Right:						// Looks around, or tilts the head.
			if (Buttons & MOUSE_Alt)
				Motion.Turn.Roll = appRound(DX * TurnSpeed);
			else
			{
				Motion.Turn.Pitch = appRound(-DY * TiltSpeed);
				Motion.Turn.Yaw = appRound(DX * TurnSpeed);
			}
			break;
		default:								// Steps aside and up.
			Motion.Move = (GMath.UnitCoords / FRotator(0, Rotation.Yaw, 0)).YAxis * DX * Speed;
			Motion.Move.Z -= DY * Speed;
			break;
	}
	return Motion;
}

// Left along X, right along Y, both up and down. Or as the camera sees it.
static FMotion GetActorMotion(const UViewport* View, DWORD Buttons, FLOAT DX, FLOAT DY, FLOAT Speed, UBOOL bAsSeen)
{
	FMotion Motion;
	const DWORD Pressed = Buttons & (MOUSE_Left | MOUSE_Right);
	if (Pressed == (MOUSE_Left | MOUSE_Right) || (Buttons & MOUSE_Middle))
		Motion.Move.Z = -DY * Speed;
	else if (bAsSeen)
	{
		const FCoords Axes = GMath.UnitCoords / FRotator(0, View->Actor->Rotation.Yaw, 0);
		Motion.Move = Pressed == MOUSE_Left ? Axes.YAxis * DX * Speed : Axes.XAxis * -DY * Speed;
	}
	else
		Motion.Move.Component(Pressed == MOUSE_Left ? 0 : 1) = (Pressed == MOUSE_Left ? DX : -DY) * Speed;
	return Motion;
}

void UUnrealEdEngine::Click(UViewport* View, DWORD Buttons, FLOAT X, FLOAT Y)
{
	guard(UUnrealEdEngine::Click);
	if (!(Buttons & MOUSE_FirstHit) || !View->Actor)
		return;
	FDrag& Drag = GTools.Drag;
	Drag = FDrag();
	Drag.View = View;
	Drag.Kind = DRAG_View;
	Drag.ScreenStartX = Drag.ScreenEndX = X;
	Drag.ScreenStartY = Drag.ScreenEndY = Y;
	if (View->IsOrtho())
	{
		Drag.Start = Drag.End = GetFlatPlace(View, X, Y);
		if ((Buttons & MOUSE_Ctrl) && (Buttons & MOUSE_Alt))
			Drag.Kind = DRAG_Box;
		else if ((Buttons & MOUSE_Shift) && (Buttons & MOUSE_Middle))
		{
			Drag.Kind = DRAG_Measure;
			Constraints.Snap(Drag.Start, GTools.Pivot.GridBase);
			Drag.End = Drag.Start;
		}
	}
	if (Drag.Kind == DRAG_View && BeginTerrainPaint(this, View, Buttons, X, Y))
		Drag.Kind = DRAG_Paint;
	unguard;
}

void UUnrealEdEngine::MouseDelta(UViewport* View, DWORD Buttons, FLOAT DX, FLOAT DY)
{
	guard(UUnrealEdEngine::MouseDelta);
	FDrag& Drag = GTools.Drag;
	if (Drag.Kind == DRAG_None || !View->Actor || (!DX && !DY))
		return;
	Drag.bMoved = 1;
	Drag.ScreenEndX += DX;
	Drag.ScreenEndY += DY;
	View->DirtyViewport = 1;
	if (Drag.Kind == DRAG_Box || Drag.Kind == DRAG_Measure)
	{
		Drag.End = GetFlatPlace(View, Drag.ScreenEndX, Drag.ScreenEndY);
		if (Drag.Kind == DRAG_Measure)
			Constraints.Snap(Drag.End, GTools.Pivot.GridBase);
		return;
	}

	if (Drag.Kind == DRAG_Paint)
	{
		PaintTerrain(this, View, Buttons);
		return;
	}

	if (DragInMode(this, View, Buttons, DX, DY))
		return;
	const UBOOL bActors = (Buttons & (MOUSE_Ctrl | MOUSE_Shift)) != 0;
	APlayerController* const Camera = View->Actor;
	const FLOAT Speed = (bActors ? ActorSpeed : CameraSpeed) * MovementSpeed;
	if (View->IsOrtho() && (Buttons & MOUSE_Left) && (Buttons & MOUSE_Right) && !bActors)
	{
		Zoom(Camera, 1.f + Clamp(DY / 200.f, -0.5f, 0.5f));
		return;
	}
	const FMotion Motion = View->IsOrtho() ? GetFlatMotion(View, Buttons, DX, DY, bActors)
		: bActors ? GetActorMotion(View, Buttons, DX, DY, Speed, ViewCorrected3DDrag)
		: GetCameraMotion(View, Buttons, DX, DY, Speed);
	if (bActors && DragHandle(this, Motion.Move))
		return;
	if (bActors)
	{
		NoteActorMovement(Level);
		MoveSelected(Motion.Move, Motion.Turn, 0, Buttons & MOUSE_Shift ? Camera : NULL);
		return;
	}
	Camera->Location.AddBounded(Motion.Move, UUnrealEdEngine::WorldEdge);
	Camera->Rotation += Motion.Turn;
	// Not over the back.
	if (Motion.Turn.Pitch)
		Camera->Rotation.Pitch = Clamp(((Camera->Rotation.Pitch + 32768) & 65535) - 32768, -16384, 16384);
	DragLockedActor(View);
	unguard;
}

// A camera that is locked to the selected actor takes it along, as one step to undo.
void UUnrealEdEngine::DragLockedActor(UViewport* View)
{
	guard(UUnrealEdEngine::DragLockedActor);
	FDrag& Drag = GTools.Drag;
	APlayerController* const Camera = View->Actor;
	if (!View->IsOrtho() && View->bLockOnSelectedActors && View->LockedActor && View->LockedActor == GetFirstSelected())
	{
		AActor* const Actor = View->LockedActor;
		if (!Drag.bTakesActor)
		{
			Trans->Begin(TEXT("Move Actors"));
			Actor->Modify();
			Drag.bTakesActor = 1;
		}
		Actor->Location = Camera->Location;
		Actor->Rotation = Camera->Rotation;
		Actor->bLightChanged = 1;
		Actor->PostEditMove();
		EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	unguard;
}

void UUnrealEdEngine::Fly(UViewport* View, const FVector& Move)
{
	guard(UUnrealEdEngine::Fly);
	FDrag& Drag = GTools.Drag;
	if (Drag.Kind != DRAG_View || Drag.View != View || !View->Actor)
		return;
	Drag.bMoved = 1;			// Letting go of the button opens no menu then.
	View->DirtyViewport = 1;
	View->Actor->Location.AddBounded(Move, UUnrealEdEngine::WorldEdge);
	DragLockedActor(View);
	unguard;
}

static UBOOL IsInside(const FVector& Place, const FBox& Box, const FFlatAxes& Axes)
{
	for (const INT Axis : { Axes.Across, Axes.Down })
		if (Place.Component(Axis) < Box.Min.Component(Axis) || Place.Component(Axis) > Box.Max.Component(Axis))
			return 0;
	return 1;
}

// Brushes and static meshes count with every corner, all others with their place.
static UBOOL HasPointInside(AActor* Actor, const FBox& Box, const FFlatAxes& Axes)
{
	if (Actor->IsBrush() && Actor->Brush)
	{
		const FCoords ToWorld = Actor->ToWorld();
		const TTransArray<FPoly>& Polys = Actor->Brush->Polys->Element;
		for (INT Index = 0; Index < Polys.Num(); ++Index)
			for (INT Corner = 0; Corner < Polys(Index).NumVertices; ++Corner)
				if (IsInside(Polys(Index).Vertex[Corner].TransformPointBy(ToWorld), Box, Axes))
					return 1;
		return 0;
	}
	if (Actor->DrawType == DT_StaticMesh && Actor->StaticMesh)
	{
		const FMatrix ToWorld = Actor->LocalToWorld();
		const TArray<FStaticMeshVertex>& Corners = Actor->StaticMesh->VertexStream.Vertices;
		for (INT Index = 0; Index < Corners.Num(); ++Index)
			if (IsInside(ToWorld.TransformFVector(Corners(Index).Position), Box, Axes))
				return 1;
		return 0;
	}
	return IsInside(Actor->Location, Box, Axes);
}

static void SelectInBox(UUnrealEdEngine* Editor, UViewport* View, const FDrag& Drag, UBOOL bAdd)
{
	guard(SelectInBox);
	FBox Box(0);
	Box += Drag.Start;
	Box += Drag.End;
	if (Editor->Mode == EM_VertexEdit)
	{
		SelectCornersInBox(Editor, View, Box, bAdd);
		return;
	}
	ULevel* const Level = Editor->Level;
	const FFlatAxes Axes(View);
	const DWORD Shown = View->Actor->ShowFlags;
	Editor->Trans->Begin(TEXT("Box Selection"));
	if (!bAdd)
		Editor->SelectNone(Level, 0);
	for (INT Index = 2; Index < Level->Actors.Num(); ++Index)		// Not the level itself and the builder brush.
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || Actor->IsHiddenEd() || Actor->IsA(ACamera::StaticClass()))
			continue;
		if (!Actor->IsBrush() && !(Shown & SHOW_Actors))
			continue;
		if (Actor->DrawType == DT_StaticMesh && !(Shown & SHOW_StaticMeshes))
			continue;
		if (HasPointInside(Actor, Box, Axes))
			Editor->SelectActor(Level, Actor, 1, 0);
	}
	Editor->Trans->End();
	Editor->NoteSelectionChange(Level);
	unguard;
}

void ClickInView(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, INT X, INT Y);

void UUnrealEdEngine::UnClick(UViewport* View, DWORD Buttons, INT X, INT Y)
{
	guard(UUnrealEdEngine::UnClick);
	const FDrag Drag = GTools.Drag;
	GTools.Drag = FDrag();
	View->DirtyViewport = 1;
	if (Drag.Kind == DRAG_None || !View->Actor)
		return;
	if (Drag.bTakesActor)
	{
		Trans->End();
		SetPivot(View->Actor->Location, 0, 0, 0);
		SetChanged(1);
		EdCallback(EDC_ActorPropertiesChange, 0, 0);
	}
	else if (Drag.Kind == DRAG_Paint)
		EndTerrainPaint(this);
	else if (EndModeDrag(this))
		EdCallback(EDC_ActorPropertiesChange, 0, 0);
	else if (GTools.bMoving)
	{
		FinishAllSnaps(Level);
		Trans->End();
		if (CountSelected())
			SetPivot(GTools.Pivot.Snapped, 0, 0, 1);
		EdCallback(EDC_ActorPropertiesChange, 0, 0);
		EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	else if (!Drag.bMoved)
		ClickInView(this, View, Buttons, X, Y);
	else if (Drag.Kind == DRAG_Box)
		SelectInBox(this, View, Drag, (Buttons & MOUSE_Shift) != 0);
	unguard;
}

// A flat view zooms, another one goes ahead.
void UUnrealEdEngine::MouseWheel(UViewport* View, DWORD Buttons, INT Delta)
{
	guard(UUnrealEdEngine::MouseWheel);
	if (!View->Actor)
		return;
	if (View->IsOrtho())
		ZoomAt(View, appPow(0.75f, Delta / 120.f), View->MouseClientPos.X, View->MouseClientPos.Y);
	else
		View->Actor->Location.AddBounded(View->Actor->Rotation.Vector() * (Delta / 120.f * 16.f * MovementSpeed), UUnrealEdEngine::WorldEdge);
	View->DirtyViewport = 1;
	unguard;
}
