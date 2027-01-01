// The pivot, and how selected actors move and turn around it.
#include "EditorTools.h"

FVector UUnrealEdEngine::GetPivotLocation()
{
	return GTools.Pivot.Location;
}

void UUnrealEdEngine::ResetPivot()
{
	GTools.Pivot = FPivot();
}

static UBOOL IsMovable(const AActor* Actor)
{
	return Actor && Actor->bSelected && !Actor->bLockLocation;
}

// bMoveActors: the actors stay where they are and get another point to turn around.
void UUnrealEdEngine::SetPivot(FVector Place, UBOOL bSnapToGrid, UBOOL bMoveActors, UBOOL bIgnoreAxis)
{
	guard(UUnrealEdEngine::SetPivot);
	FPivot& Pivot = GTools.Pivot;
	if (!bIgnoreAxis)
		Pivot.GridBase = FVector(0, 0, 0);
	if (bSnapToGrid)
	{
		FRotator Turn(0, 0, 0);
		Constraints.Snap(Level, Place, Pivot.GridBase, Turn);
	}
	Pivot.Location = Pivot.Snapped = Place;
	Pivot.Rotation = Pivot.SnappedRotation = FRotator(0, 0, 0);

	INT Count = 0;
	Pivot.bSnaps = 0;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || !Actor->bSelected)
			continue;
		++Count;
		Pivot.bSnaps |= Actor->bEdShouldSnap;
		if (bMoveActors && Actor->IsBrush())
		{
			Actor->Modify();
			Actor->PrePivot += Place - Actor->Location;
			Actor->Location = Place;
			Actor->PostEditChange();
		}
	}
	Pivot.bShown = Count > 0;
	unguard;
}

// Called before every step of a movement. The first one of a drag remembers how everything was.
void UUnrealEdEngine::NoteActorMovement(ULevel* InLevel)
{
	guard(UUnrealEdEngine::NoteActorMovement);
	if (GUndo || GTools.bMoving)
		return;
	// The builder brush is always at hand.
	if (!CountSelected())
		SelectActor(InLevel, InLevel->Brush(), 1, 1);

	Trans->Begin(TEXT("Move Actors"));
	GTools.bMoving = 1;
	FPivot& Pivot = GTools.Pivot;
	Pivot.bSnaps = 0;
	for (INT Index = 0; Index < InLevel->Actors.Num(); ++Index)
	{
		AActor* const Actor = InLevel->Actors(Index);
		if (!IsMovable(Actor))
			continue;
		Actor->Modify();
		if (Actor->IsBrush() && Actor->Brush)
			Actor->Brush->Polys->Element.ModifyAllItems();
		Actor->bEdSnap |= Actor->bEdShouldSnap;
		Pivot.bSnaps |= Actor->bEdSnap;
	}
	unguard;
}

void UUnrealEdEngine::FinishAllSnaps(ULevel* InLevel)
{
	guard(UUnrealEdEngine::FinishAllSnaps);
	GTools.bMoving = 0;
	for (INT Index = 0; Index < InLevel->Actors.Num(); ++Index)
		if (InLevel->Actors(Index) && InLevel->Actors(Index)->bSelected)
			InLevel->Actors(Index)->PostEditMove();
	unguard;
}

// The level takes the polygons of a brush as they are, so they turn and not the brush.
static void TurnBrush(ABrush* Brush, const FRotator& Turn)
{
	const FCoords Axes = GMath.UnitCoords * Turn;
	TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
	for (INT Index = 0; Index < Polys.Num(); ++Index)
	{
		FPoly& Poly = Polys(Index);
		const auto TurnPoint = [&](FVector& Point) { Point = Brush->PrePivot + (Point - Brush->PrePivot).TransformVectorBy(Axes); };
		TurnPoint(Poly.Base);
		for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
			TurnPoint(Poly.Vertex[Corner]);
		Poly.TextureU = Poly.TextureU.TransformVectorBy(Axes);
		Poly.TextureV = Poly.TextureV.TransformVectorBy(Axes);
		Poly.Normal = FVector(0, 0, 0);
		Poly.Finalize(0);
	}
	Brush->Brush->BuildBound();
	if (!Brush->IsStaticBrush())
		GUnrealEd->csgPrepMovingBrush(Brush);
}

static void MoveActor(AActor* Actor, const FVector& Delta, const FRotator& Turn)
{
	if (!Delta.IsZero())
		Actor->bLightChanged = 1;
	Actor->Location.AddBounded(Delta, UUnrealEdEngine::WorldEdge);
	if (!Turn.IsZero())
	{
		if (Actor->IsBrush() && Actor->Brush)
			TurnBrush((ABrush*)Actor, Turn);
		else
			Actor->Rotation += Turn;
	}
	Actor->PostEditMove();
}

void UUnrealEdEngine::MoveSelected(const FVector& Delta, const FRotator& Turn, UBOOL bPivot, AActor* Camera)
{
	guard(UUnrealEdEngine::MoveSelected);
	FPivot& Pivot = GTools.Pivot;
	const FVector OldPlace = Pivot.Snapped;
	const FRotator OldRotation = Pivot.SnappedRotation;
	Pivot.Location.AddBounded(Delta, UUnrealEdEngine::WorldEdge);
	Pivot.Rotation += Turn;
	Pivot.Snapped = Pivot.Location;
	Pivot.SnappedRotation = Pivot.Rotation;
	if (Pivot.bSnaps || bPivot)
		Constraints.Snap(Level, Pivot.Snapped, Pivot.GridBase, Pivot.SnappedRotation);
	if (bPivot)
		return;

	const FVector Moved = Pivot.Snapped - OldPlace;
	const FRotator Turned = Pivot.SnappedRotation - OldRotation;
	if (Moved.IsZero() && Turned.IsZero())
		return;
	const FCoords Axes = GMath.UnitCoords * Turned;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!IsMovable(Actor))
			continue;
		const FVector Arm = Actor->Location - OldPlace;
		MoveActor(Actor, Moved + Arm.TransformVectorBy(Axes) - Arm, Turned);
	}
	if (Camera)
		Camera->Location.AddBounded(Moved, UUnrealEdEngine::WorldEdge);
	EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}
