// The modes of the editor: turning and scaling actors, moving and turning textures, markers for cuts and polygons, and
// dragging corners and faces of brushes.
#include "EditModes.h"
#include "LineDrawing.h"

#include <vector>

// A corner of a polygon that is selected.
struct FCorner
{
	ABrush*		Brush;
	INT			Poly, Number;

	FVector& Place() const						{ return Brush->Brush->Polys->Element(Poly).Vertex[Number]; }
	FVector WorldPlace() const					{ return Place().TransformPointBy(Brush->ToWorld()); }
	UBOOL operator==(const FCorner& Other) const	{ return Brush == Other.Brush && Poly == Other.Poly && Number == Other.Number; }
};
static TArray<FCorner> Corners;

// What is being dragged right now.
static struct FModeDrag
{
	UBOOL				bActive = 0;
	FLOAT				RestX = 0.f, RestY = 0.f;		// Of the mouse, for what goes in steps.
	FBox				Box = FBox(0);					// Around the actors that are being scaled.
	FVector				Outwards = FVector(1, 1, 1);	// -1 where the lower side of the box is pulled.
	FVector				Growth = FVector(0, 0, 0), Scale = FVector(1, 1, 1);
	FLOAT				Angle = 0.f;
	TArray<FVector>		TextureU, TextureV;				// As they were, one for each surface.
} ModeDrag;

void RefreshBrush(ABrush* Brush)
{
	Brush->Brush->BuildBound();
	if (!Brush->IsStaticBrush())
		GUnrealEd->csgPrepMovingBrush(Brush);
}

template<class T> static void ForEachSelectedBrush(ULevel* Level, const T& Do)
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (Actor && Actor->bSelected && Actor->IsBrush() && Actor->Brush)
			Do((ABrush*)Actor);
	}
}

/*-----------------------------------------------------------------------------
	Corners.
-----------------------------------------------------------------------------*/

void ForgetCorners()
{
	Corners.Empty();
}

// Undo and other tools can take away what was selected.
static void CheckCorners(ULevel* Level)
{
	ABrush* Known = NULL;
	for (INT Index = Corners.Num() - 1; Index >= 0; --Index)
	{
		const FCorner& Corner = Corners(Index);
		UBOOL bGood = Corner.Brush == Known || (Level->Actors.FindItemIndex(Corner.Brush) != INDEX_NONE && Corner.Brush->bSelected && Corner.Brush->Brush);
		if (bGood)
		{
			Known = Corner.Brush;
			const TTransArray<FPoly>& Polys = Known->Brush->Polys->Element;
			bGood = Corner.Poly < Polys.Num() && Corner.Number < Polys(Corner.Poly).NumVertices;
		}
		if (!bGood)
			Corners.Remove(Index);
	}
}

// Polygons have their own corners, and those of neighbours are at the same place. In a flat view also what is behind.
static void SelectCornersAt(const UViewport* View, ABrush* Brush, const FVector& Place, UBOOL bToggle)
{
	const FFlatAxes Axes(View);
	const TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
	const FCoords ToWorld = Brush->ToWorld();
	TArray<FCorner> Found;
	UBOOL bAllSelected = 1;
	for (INT Poly = 0; Poly < Polys.Num(); ++Poly)
		for (INT Number = 0; Number < Polys(Poly).NumVertices; ++Number)
		{
			FVector Away = Polys(Poly).Vertex[Number].TransformPointBy(ToWorld) - Place;
			if (View->IsOrtho())
				Away.Component(Axes.Depth) = 0.f;
			if (Away.SizeSquared() > 0.04f)
				continue;
			FCorner Corner = { Brush, Poly, Number };
			bAllSelected &= Corners.FindItemIndex(Corner) != INDEX_NONE;
			Found.AddItem(Corner);
		}
	for (INT Index = 0; Index < Found.Num(); ++Index)
		if (bToggle && bAllSelected)
			Corners.RemoveItem(Found(Index));
		else
			Corners.AddUniqueItem(Found(Index));
}

void SelectCornersInBox(UUnrealEdEngine* Editor, UViewport* View, const FBox& Box, UBOOL bAdd)
{
	guard(SelectCornersInBox);
	if (!bAdd)
		Corners.Empty();
	const FFlatAxes Axes(View);
	ForEachSelectedBrush(Editor->Level, [&](ABrush* Brush)
	{
		const FCoords ToWorld = Brush->ToWorld();
		const TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
		for (INT Poly = 0; Poly < Polys.Num(); ++Poly)
			for (INT Number = 0; Number < Polys(Poly).NumVertices; ++Number)
			{
				const FVector Place = Polys(Poly).Vertex[Number].TransformPointBy(ToWorld);
				UBOOL bInside = 1;
				for (const INT Axis : { Axes.Across, Axes.Down })
					bInside &= Place.Component(Axis) >= Box.Min.Component(Axis) && Place.Component(Axis) <= Box.Max.Component(Axis);
				const FCorner Corner = { Brush, Poly, Number };
				if (bInside)
					Corners.AddUniqueItem(Corner);
			}
	});
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

static TArray<ABrush*> GetCornerBrushes()
{
	TArray<ABrush*> Brushes;
	for (INT Index = 0; Index < Corners.Num(); ++Index)
		Brushes.AddUniqueItem(Corners(Index).Brush);
	return Brushes;
}

static void KeepForUndo(ABrush* Brush)
{
	Brush->Modify();
	Brush->Brush->Modify();
	Brush->Brush->Polys->Element.ModifyAllItems();
}

static void ShiftCorners(const FVector& Delta)
{
	for (INT Index = 0; Index < Corners.Num(); ++Index)
		Corners(Index).Place() += Delta.TransformVectorBy(Corners(Index).Brush->ToLocal());
}

static UBOOL IsFlat(const FPoly& Poly)
{
	FVector Normal(0, 0, 0);
	for (INT Corner = 2; Corner < Poly.NumVertices; ++Corner)
		Normal += (Poly.Vertex[Corner - 1] - Poly.Vertex[0]) ^ (Poly.Vertex[Corner] - Poly.Vertex[0]);
	Normal.Normalize();
	for (INT Corner = 1; Corner < Poly.NumVertices; ++Corner)
		if (Abs((Poly.Vertex[Corner] - Poly.Vertex[0]) | Normal) > 0.1f)
			return 0;
	return 1;
}

// Polygons with fewer than three corners go. Those that are bent become triangles, as the level needs flat ones.
static void RepairBrushes()
{
	guard(RepairBrushes);
	const TArray<ABrush*> Brushes = GetCornerBrushes();
	TArray<FVector> Places;
	for (INT Index = 0; Index < Corners.Num(); ++Index)
		Places.AddUniqueItem(Corners(Index).WorldPlace());
	Corners.Empty();
	for (INT Index = 0; Index < Brushes.Num(); ++Index)
	{
		ABrush* const Brush = Brushes(Index);
		TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
		for (INT Number = Polys.Num() - 1; Number >= 0; --Number)
		{
			if (Polys(Number).Fix() < 3)
			{
				Polys.Remove(Number);
				continue;
			}
			const FPoly Whole = Polys(Number);
			const INT Triangles = IsFlat(Whole) ? 1 : Whole.NumVertices - 2;
			for (INT Triangle = 0; Triangle < Triangles; ++Triangle)
			{
				FPoly Part = Whole;
				if (Triangles > 1)
				{
					Part.NumVertices = 3;
					Part.Vertex[1] = Whole.Vertex[Triangle + 1];
					Part.Vertex[2] = Whole.Vertex[Triangle + 2];
				}
				Part.Normal = FVector(0, 0, 0);
				if (Part.Finalize(1))
					continue;
				// The texture lies in the plane of the polygon.
				Part.TextureU -= Part.Normal * (Part.TextureU | Part.Normal);
				Part.TextureV -= Part.Normal * (Part.TextureV | Part.Normal);
				if (Triangle)
					Polys.AddItem(Part);
				else
					Polys(Number) = Part;
			}
		}
		for (INT Number = 0; Number < Polys.Num(); ++Number)
			if (Polys(Number).iLink >= Polys.Num())
				Polys(Number).iLink = INDEX_NONE;
		RefreshBrush(Brush);
		// Their numbers are others now.
		for (INT Poly = 0; Poly < Polys.Num(); ++Poly)
			for (INT Number = 0; Number < Polys(Poly).NumVertices; ++Number)
			{
				const FCorner Corner = { Brush, Poly, Number };
				const FVector Place = Corner.WorldPlace();
				for (INT Kept = 0; Kept < Places.Num(); ++Kept)
					if ((Places(Kept) - Place).SizeSquared() < 0.04f)
					{
						Corners.AddItem(Corner);
						break;
					}
			}
	}
	unguard;
}

UBOOL MoveCorners(UUnrealEdEngine* Editor, const FVector& Delta)
{
	guard(MoveCorners);
	CheckCorners(Editor->Level);
	if (!Corners.Num())
		return 0;
	Editor->Trans->Begin(TEXT("Move Corners"));
	const TArray<ABrush*> Brushes = GetCornerBrushes();
	for (INT Index = 0; Index < Brushes.Num(); ++Index)
		KeepForUndo(Brushes(Index));
	ShiftCorners(Delta);
	RepairBrushes();
	Editor->Trans->End();
	Editor->SetChanged(1);
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return 1;
	unguard;
}

// The faces of the selected brushes that look towards the pointer, with all corners they share with others.
static void SelectFacesTowards(ULevel* Level, const UViewport* View, const FVector& Place)
{
	guard(SelectFacesTowards);
	Corners.Empty();
	if (!View->IsOrtho())
		return;
	const FFlatAxes Axes(View);
	ForEachSelectedBrush(Level, [&](ABrush* Brush)
	{
		const FCoords ToWorld = Brush->ToWorld();
		TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
		for (INT Index = 0; Index < Polys.Num(); ++Index)
		{
			const FPoly& Poly = Polys(Index);
			FVector Middle(0, 0, 0);
			for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
				Middle += Poly.Vertex[Corner].TransformPointBy(ToWorld) / Poly.NumVertices;
			FVector Normal = Poly.Normal.TransformVectorBy(ToWorld);
			Normal.Component(Axes.Depth) = 0.f;
			if (Normal.Size() > 0.1f && ((Place - Middle) | Normal) > 0.f)
				for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
					SelectCornersAt(View, Brush, Poly.Vertex[Corner].TransformPointBy(ToWorld), 0);
		}
	});
	unguard;
}

/*-----------------------------------------------------------------------------
	Scaling.
-----------------------------------------------------------------------------*/

static FBox GetSelectedBox(ULevel* Level)
{
	FBox Box(0);
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || !Actor->bSelected)
			continue;
		if (UPrimitive* const Primitive = Actor->GetPrimitive())
			Box += Primitive->GetRenderBoundingBox(Actor).TransformBy(Actor->LocalToWorld());
		else
			Box += Actor->Location;
	}
	return Box;
}

// The sides that follow the mouse: in a flat view those where the drag started, else those that are farther from the pivot.
static void ChooseSides(const UViewport* View)
{
	const FVector Pivot = GTools.Pivot.Snapped;
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		const FLOAT Low = Pivot.Component(Axis) - ModeDrag.Box.Min.Component(Axis), High = ModeDrag.Box.Max.Component(Axis) - Pivot.Component(Axis);
		UBOOL bHigh = High >= Low;
		if (View->IsOrtho() && Axis != FFlatAxes(View).Depth && Min(Low, High) > 0.5f)
			bHigh = GTools.Drag.Start.Component(Axis) >= Pivot.Component(Axis);
		ModeDrag.Outwards.Component(Axis) = bHigh ? 1.f : -1.f;
	}
}

// The side that is pulled stays on the grid. The pivot does not move.
static void UpdateScale(UUnrealEdEngine* Editor)
{
	const FVector Pivot = GTools.Pivot.Snapped;
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		FLOAT& Scale = ModeDrag.Scale.Component(Axis);
		Scale = 1.f;
		const FLOAT Sign = ModeDrag.Outwards.Component(Axis);
		const FLOAT Reach = ((Sign > 0.f ? ModeDrag.Box.Max : ModeDrag.Box.Min).Component(Axis) - Pivot.Component(Axis)) * Sign;
		if (Reach < 0.5f || !ModeDrag.Growth.Component(Axis))
			continue;
		FVector Side = Pivot;
		Side.Component(Axis) += (Reach + ModeDrag.Growth.Component(Axis)) * Sign;
		Editor->Constraints.Snap(Side, FVector(0, 0, 0));
		Scale = Max((Side.Component(Axis) - Pivot.Component(Axis)) * Sign, 1.f) / Reach;
	}
}

static FVector ScaleAround(const FVector& Place, const FVector& Center, const FVector& Scale)
{
	return Center + (Place - Center) * Scale;
}

static void ScaleSelected(UUnrealEdEngine* Editor, const FVector& Scale)
{
	guard(ScaleSelected);
	if (Scale == FVector(1, 1, 1))
		return;
	ULevel* const Level = Editor->Level;
	const FVector Pivot = GTools.Pivot.Snapped;
	Editor->Trans->Begin(TEXT("Scale Actors"));
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || !Actor->bSelected)
			continue;
		if (Actor->IsBrush() && Actor->Brush)
		{
			ABrush* const Brush = (ABrush*)Actor;
			KeepForUndo(Brush);
			const FVector Center = Pivot.TransformPointBy(Brush->ToLocal()), Inverse(1.f / Scale.X, 1.f / Scale.Y, 1.f / Scale.Z);
			TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
			for (INT Number = 0; Number < Polys.Num(); ++Number)
			{
				FPoly& Poly = Polys(Number);
				Poly.Base = ScaleAround(Poly.Base, Center, Scale);
				for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
					Poly.Vertex[Corner] = ScaleAround(Poly.Vertex[Corner], Center, Scale);
				Poly.TextureU *= Inverse;
				Poly.TextureV *= Inverse;
				Poly.CalcNormal(1);
			}
			RefreshBrush(Brush);
		}
		else
		{
			Actor->Modify();
			// The scale of an actor is along its own axes.
			const FCoords Axes = GMath.UnitCoords / Actor->Rotation;
			const FVector Own((Axes.XAxis * Scale).Size(), (Axes.YAxis * Scale).Size(), (Axes.ZAxis * Scale).Size());
			Actor->SetDrawScale3D(Actor->DrawScale3D * Own);
			Actor->Location = ScaleAround(Actor->Location, Pivot, Scale);
			Actor->bLightChanged = 1;
		}
		Actor->PostEditMove();
	}
	Editor->Trans->End();
	Editor->SetChanged(1);
	unguard;
}

/*-----------------------------------------------------------------------------
	Textures.
-----------------------------------------------------------------------------*/

// Surfaces share their vectors, so the selected ones get their own.
static void BeginTextures(UUnrealEdEngine* Editor)
{
	guard(BeginTextures);
	UModel* const Model = Editor->Level->Model;
	Model->ModifySelectedSurfs(1);
	for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
	{
		FBspSurf& Surf = Model->Surfs(Index);
		const FVector Base = Model->Points(Surf.pBase), U = Model->Vectors(Surf.vTextureU), V = Model->Vectors(Surf.vTextureV);
		ModeDrag.TextureU.AddItem(U);
		ModeDrag.TextureV.AddItem(V);
		if (!(Surf.PolyFlags & PF_Selected))
			continue;
		Surf.pBase = Model->Points.AddItem(Base);
		Surf.vTextureU = Model->Vectors.AddItem(U);
		Surf.vTextureV = Model->Vectors.AddItem(V);
	}
	unguard;
}

static void EndTextures(UUnrealEdEngine* Editor)
{
	guard(EndTextures);
	UModel* const Model = Editor->Level->Model;
	FMemMark Mark(GMem);
	for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
	{
		FBspSurf& Surf = Model->Surfs(Index);
		if (!(Surf.PolyFlags & PF_Selected))
			continue;
		Editor->polyUpdateMaster(Model, Index, 1);
		FVector Base = Model->Points(Surf.pBase), U = Model->Vectors(Surf.vTextureU), V = Model->Vectors(Surf.vTextureV);
		Surf.pBase = Editor->bspAddPoint(Model, &Base, 0);
		Surf.vTextureU = Editor->bspAddVector(Model, &U, 0);
		Surf.vTextureV = Editor->bspAddVector(Model, &V, 0);
	}
	Mark.Pop();
	Model->ClearRenderData(Editor->GRenDev);
	unguard;
}

static void DragTextures(UUnrealEdEngine* Editor, DWORD Buttons, FLOAT DX, FLOAT DY)
{
	guard(DragTextures);
	UModel* const Model = Editor->Level->Model;
	const DWORD Pressed = Buttons & (MOUSE_Left | MOUSE_Right);
	if (Editor->Mode == EM_TextureRotate)
	{
		const FRotator Steps = Editor->Constraints.RotGridSize;
		ModeDrag.Angle += DX * 32.f;
		FLOAT Angle = ModeDrag.Angle;
		if (Editor->Constraints.RotGridEnabled && Steps.Yaw > 0)
			Angle = appRound(Angle / Steps.Yaw) * Steps.Yaw;
		const FLOAT Cos = appCos(Angle * PI / 32768.f), Sin = appSin(Angle * PI / 32768.f);
		for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
		{
			const FBspSurf& Surf = Model->Surfs(Index);
			if (!(Surf.PolyFlags & PF_Selected))
				continue;
			const FVector U = ModeDrag.TextureU(Index), V = ModeDrag.TextureV(Index);
			Model->Vectors(Surf.vTextureU) = U * Cos + V * Sin;
			Model->Vectors(Surf.vTextureV) = V * Cos - U * Sin;
		}
		Model->ClearRenderData(Editor->GRenDev);
		return;
	}
	const auto TakeSteps = [](FLOAT& Rest, FLOAT StepSize)
	{
		const INT Steps = appTrunc(Rest / StepSize);
		Rest -= Steps * StepSize;
		return Steps;
	};
	if (Pressed == (MOUSE_Left | MOUSE_Right))
	{
		// Doubles and halves on the grid.
		ModeDrag.RestY += DY;
		const INT Steps = TakeSteps(ModeDrag.RestY, Editor->Constraints.GridEnabled ? 48.f : 4.f);
		if (Steps)
		{
			const FLOAT Factor = appPow(Editor->Constraints.GridEnabled ? 0.5f : 0.95f, Steps);
			Editor->polyTexScale(Model, Factor, 0.f, 0.f, Factor, 0);
		}
		return;
	}
	// Left to the sides, right up and down, with Shift in large steps.
	const FLOAT Speed = Buttons & MOUSE_Shift ? 8.f : 1.f;
	ModeDrag.RestX += (Pressed == MOUSE_Right ? 0.f : DX) * Speed;
	ModeDrag.RestY += (Pressed == MOUSE_Right ? DY : 0.f) * Speed;
	const INT PanU = TakeSteps(ModeDrag.RestX, 1.f), PanV = TakeSteps(ModeDrag.RestY, 1.f);
	if (PanU || PanV)
		Editor->polyTexPan(Model, PanU, PanV, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	Dragging.
-----------------------------------------------------------------------------*/

static void BeginModeDrag(UUnrealEdEngine* Editor, UViewport* View)
{
	guard(BeginModeDrag);
	ModeDrag = FModeDrag();
	ModeDrag.bActive = 1;
	FPivot& Pivot = GTools.Pivot;
	switch (Editor->Mode)
	{
		case EM_TexturePan:
			Editor->Trans->Begin(TEXT("Pan Textures"));
			BeginTextures(Editor);
			break;
		case EM_TextureRotate:
			Editor->Trans->Begin(TEXT("Rotate Textures"));
			BeginTextures(Editor);
			break;
		case EM_ActorSnapScale:
			ModeDrag.Box = GetSelectedBox(Editor->Level);
			ChooseSides(View);
			break;
		case EM_VertexEdit:
		case EM_FaceDrag:
		{
			if (Editor->Mode == EM_FaceDrag)
				SelectFacesTowards(Editor->Level, View, GTools.Drag.Start);
			CheckCorners(Editor->Level);
			Editor->Trans->Begin(Editor->Mode == EM_FaceDrag ? TEXT("Drag Faces") : TEXT("Move Corners"));
			const TArray<ABrush*> Brushes = GetCornerBrushes();
			for (INT Index = 0; Index < Brushes.Num(); ++Index)
				KeepForUndo(Brushes(Index));
			// A corner comes to the grid, the others follow it.
			if (Corners.Num())
				Editor->SetPivot(Corners(0).WorldPlace(), 0, 0, 0);
			break;
		}
	}
	unguard;
}

UBOOL DragInMode(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, FLOAT DX, FLOAT DY)
{
	guard(DragInMode);
	const INT Mode = Editor->Mode;
	if (Mode != EM_ActorRotate && Mode != EM_ActorSnapScale && Mode != EM_TexturePan && Mode != EM_TextureRotate && Mode != EM_VertexEdit && Mode != EM_FaceDrag)
		return 0;
	if (!(Buttons & MOUSE_Ctrl))
		return ModeDrag.bActive;
	const DWORD Pressed = Buttons & (MOUSE_Left | MOUSE_Right);
	if (Mode == EM_ActorRotate)
	{
		const INT Angle = appRound((Pressed == (MOUSE_Left | MOUSE_Right) ? -DY : DX) * 32.f);
		FRotator Turn(Pressed == MOUSE_Left ? Angle : 0, Pressed == MOUSE_Right ? Angle : 0, Pressed == (MOUSE_Left | MOUSE_Right) ? Angle : 0);
		if (View->IsOrtho() && Pressed == MOUSE_Left)
		{
			// As seen in this view.
			const INT Depth = FFlatAxes(View).Depth;
			Turn = FRotator(Depth == 1 ? Angle : 0, Depth == 2 ? Angle : 0, Depth == 0 ? Angle : 0);
		}
		Editor->NoteActorMovement(Editor->Level);
		Editor->MoveSelected(FVector(0, 0, 0), Turn, 0, NULL);
		return 1;
	}
	if (!ModeDrag.bActive)
		BeginModeDrag(Editor, View);

	// In the plane of a flat view. Else left along X, right along Y, both up and down.
	FVector Delta(0, 0, 0);
	if (View->IsOrtho())
		Delta = FFlatAxes(View).Move(DX, DY) * FFlatAxes::UnitsPerPixel(View);
	else if (Pressed == (MOUSE_Left | MOUSE_Right) || (Buttons & MOUSE_Middle))
		Delta.Z = -DY * 0.25f * Editor->MovementSpeed;
	else
		Delta.Component(Pressed == MOUSE_Left ? 0 : 1) = (Pressed == MOUSE_Left ? DX : -DY) * 0.25f * Editor->MovementSpeed;

	switch (Mode)
	{
		case EM_TexturePan:
		case EM_TextureRotate:
			DragTextures(Editor, Buttons, DX, DY);
			break;
		case EM_ActorSnapScale:
			if (View->IsOrtho())
				Delta *= ModeDrag.Outwards;
			if (Buttons & MOUSE_Shift)
			{
				// The same for all sides.
				const FLOAT Amount = Delta.X + Delta.Y + Delta.Z;
				Delta = FVector(Amount, Amount, Amount);
			}
			ModeDrag.Growth += Delta;
			UpdateScale(Editor);
			break;
		default:
		{
			if (!Corners.Num())
				break;
			const FVector Before = GTools.Pivot.Snapped;
			GTools.Pivot.Location += Delta;
			GTools.Pivot.Snapped = GTools.Pivot.Location;
			FRotator Turn(0, 0, 0);
			Editor->Constraints.Snap(Editor->Level, GTools.Pivot.Snapped, FVector(0, 0, 0), Turn);
			// Only where the mouse goes.
			for (INT Axis = 0; Axis < 3; ++Axis)
				if (GTools.Pivot.Location.Component(Axis) == Before.Component(Axis))
					GTools.Pivot.Snapped.Component(Axis) = Before.Component(Axis);
			ShiftCorners(GTools.Pivot.Snapped - Before);
			break;
		}
	}
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return 1;
	unguard;
}

UBOOL EndModeDrag(UUnrealEdEngine* Editor)
{
	guard(EndModeDrag);
	if (!ModeDrag.bActive)
		return 0;
	switch (Editor->Mode)
	{
		case EM_TexturePan:
		case EM_TextureRotate:
			EndTextures(Editor);
			Editor->Trans->End();
			break;
		case EM_ActorSnapScale:
			ScaleSelected(Editor, ModeDrag.Scale);
			break;
		case EM_VertexEdit:
		case EM_FaceDrag:
			RepairBrushes();
			if (Editor->Mode == EM_FaceDrag)
				Corners.Empty();
			Editor->Trans->End();
			break;
	}
	ModeDrag = FModeDrag();
	Editor->SetChanged(1);
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Markers.
-----------------------------------------------------------------------------*/

static TArray<AActor*> GetMarkers(ULevel* Level, UClass* Class)
{
	TArray<AActor*> Markers;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (Level->Actors(Index) && Level->Actors(Index)->IsA(Class))
			Markers.AddItem(Level->Actors(Index));
	return Markers;
}

// Three are enough for a plane. The fourth one begins anew.
static void AddMarker(UUnrealEdEngine* Editor, FVector Place)
{
	guard(AddMarker);
	const UBOOL bClip = Editor->Mode == EM_BrushClip;
	UClass* const Class = bClip ? AClipMarker::StaticClass() : APolyMarker::StaticClass();
	INT Count = GetMarkers(Editor->Level, Class).Num();
	if (bClip && Count > 2)
	{
		Editor->Exec(TEXT("BRUSHCLIP DELETE"));
		Count = 0;
	}
	Editor->Constraints.Snap(Place, FVector(0, 0, 0));
	AActor* const Marker = Editor->AddActor(Editor->Level, Class, Place, 1);
	if (!Marker || !bClip)
		return;
	const TArray<AActor*> Markers = GetMarkers(Editor->Level, Class);
	for (INT Index = 0; Index < Markers.Num(); ++Index)
		if (UTexture* const Picture = FindObject<UTexture>(ANY_PACKAGE, *FString::Printf(TEXT("S_ClipMarker%i"), Index + 1)))
			Markers(Index)->Texture = Picture;
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

UBOOL ClickInMode(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, const HHitProxy* Hit)
{
	guard(ClickInMode);
	const UBOOL bRight = (Buttons & MOUSE_Right) != 0, bCtrl = (Buttons & MOUSE_Ctrl) != 0;
	const HBrushVertex* const Corner = Hit && Hit->IsA(TEXT("HBrushVertex")) ? (const HBrushVertex*)Hit : NULL;
	AActor* const Actor = Corner ? Corner->Brush : Hit ? const_cast<HHitProxy*>(Hit)->GetActor() : NULL;
	switch (Editor->Mode)
	{
		case EM_BrushClip:
		case EM_Polygon:
			if (Corner || (bRight && bCtrl))
			{
				AddMarker(Editor, Corner ? Corner->Location : Editor->ClickLocation);
				return 1;
			}
			return 0;
		case EM_VertexEdit:
			if (!Corner || !Corner->Brush->Brush)
			{
				if (!bRight && Actor && Actor->bSelected && Actor->IsBrush())
				{
					Corners.Empty();
					Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
					return 1;
				}
				return 0;
			}
			CheckCorners(Editor->Level);
			if (bRight)
			{
				// All of them move, so that this one is on the grid.
				FVector Place = Corner->Location;
				Editor->Constraints.Snap(Place, FVector(0, 0, 0));
				MoveCorners(Editor, Place - Corner->Location);
				return 1;
			}
			if (!Corner->Brush->bSelected)
				Editor->SelectActor(Editor->Level, Corner->Brush);
			if (!bCtrl)
				Corners.Empty();
			SelectCornersAt(View, Corner->Brush, Corner->Location, bCtrl);
			if (Corners.Num())
				Editor->SetPivot(Corner->Location, 0, 0, 0);
			Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
			return 1;
		case EM_FaceDrag:
			return Corner && !bRight;
		default:
			return 0;
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	A brush from a polygon.
-----------------------------------------------------------------------------*/

static FVector GetNormal(const TArray<FVector>& Points)
{
	FVector Normal(0, 0, 0);
	for (INT Index = 2; Index < Points.Num(); ++Index)
		Normal += (Points(Index - 1) - Points(0)) ^ (Points(Index) - Points(0));
	return Normal.SafeNormal();
}

static UBOOL IsLeftTurn(const FVector& A, const FVector& B, const FVector& C, const FVector& Normal, FLOAT Least)
{
	return (((B - A) ^ (C - B)) | Normal) > Least;
}

static UBOOL IsConvex(const TArray<FVector>& Points, const FVector& Normal)
{
	const INT Count = Points.Num();
	for (INT Index = 0; Index < Count; ++Index)
		if (!IsLeftTurn(Points(Index), Points((Index + 1) % Count), Points((Index + 2) % Count), Normal, -0.01f))
			return 0;
	return 1;
}

// Takes one corner after another from the outline, then puts the triangles together as far as they stay convex.
static std::vector<TArray<FVector>> SplitOutline(TArray<FVector> Points, const FVector& Normal)
{
	guard(SplitOutline);
	std::vector<TArray<FVector>> Parts;
	while (Points.Num() >= 3)
	{
		INT Ear = INDEX_NONE;
		const INT Count = Points.Num();
		for (INT Index = 0; Index < Count && Ear == INDEX_NONE; ++Index)
		{
			const FVector A = Points((Index + Count - 1) % Count), B = Points(Index), C = Points((Index + 1) % Count);
			if (Count > 3 && !IsLeftTurn(A, B, C, Normal, 0.01f))
				continue;
			UBOOL bEmpty = 1;
			for (INT Other = 0; Other < Count && bEmpty; ++Other)
			{
				const FVector Point = Points(Other);
				if (Point != A && Point != B && Point != C)
					bEmpty = !(IsLeftTurn(A, B, Point, Normal, -0.01f) && IsLeftTurn(B, C, Point, Normal, -0.01f) && IsLeftTurn(C, A, Point, Normal, -0.01f));
			}
			if (bEmpty || Count == 3)
				Ear = Index;
		}
		if (Ear == INDEX_NONE)
			return std::vector<TArray<FVector>>();		// Its lines cross.
		TArray<FVector> Triangle;
		Triangle.AddItem(Points((Ear + Count - 1) % Count));
		Triangle.AddItem(Points(Ear));
		Triangle.AddItem(Points((Ear + 1) % Count));
		if (IsLeftTurn(Triangle(0), Triangle(1), Triangle(2), Normal, 0.01f))
			Parts.push_back(Triangle);
		Points.Remove(Ear);
	}
	for (UBOOL bAgain = 1; bAgain; )
	{
		bAgain = 0;
		for (size_t First = 0; First < Parts.size() && !bAgain; ++First)
			for (size_t Second = First + 1; Second < Parts.size() && !bAgain; ++Second)
			{
				const TArray<FVector>& One = Parts[First];
				const TArray<FVector>& Two = Parts[Second];
				if (One.Num() + Two.Num() - 2 > FPoly::MAX_VERTICES)
					continue;
				for (INT I = 0; I < One.Num() && !bAgain; ++I)
					for (INT J = 0; J < Two.Num() && !bAgain; ++J)
					{
						if (One(I) != Two((J + 1) % Two.Num()) || One((I + 1) % One.Num()) != Two(J))
							continue;
						TArray<FVector> Both;
						for (INT K = 1; K <= One.Num(); ++K)
							Both.AddItem(One((I + K) % One.Num()));
						for (INT K = 2; K < Two.Num(); ++K)
							Both.AddItem(Two((J + K) % Two.Num()));
						if (!IsConvex(Both, Normal))
							continue;
						Parts[First] = Both;
						Parts.erase(Parts.begin() + Second);
						bAgain = 1;
					}
			}
	}
	return Parts;
	unguard;
}

static void AddFace(TTransArray<FPoly>& Polys, const TArray<FVector>& Points, const FVector& Normal)
{
	FPoly Poly;
	Poly.Init();
	Poly.NumVertices = Points.Num();
	for (INT Index = 0; Index < Points.Num(); ++Index)
		Poly.Vertex[Index] = Points(Index);
	Poly.Base = Points(0);
	Poly.CalcNormal(1);
	if ((Poly.Normal | Normal) < 0.f)
		Poly.Reverse();
	Poly.Material = GUnrealEd->CurrentMaterial;
	if (!Poly.Finalize(1))
		Polys.AddItem(Poly);
}

void MakePolygonBrush(UUnrealEdEngine* Editor, FLOAT Depth)
{
	guard(MakePolygonBrush);
	const TArray<AActor*> Markers = GetMarkers(Editor->Level, APolyMarker::StaticClass());
	TArray<FVector> Points;
	FVector Middle(0, 0, 0);
	for (INT Index = 0; Index < Markers.Num(); ++Index)
	{
		Points.AddUniqueItem(Markers(Index)->Location);
		Middle += Markers(Index)->Location / Markers.Num();
	}
	const FVector Normal = GetNormal(Points);
	if (Points.Num() < 3 || Normal.IsNearlyZero())
	{
		GWarn->Logf(NAME_Warning, TEXT("A polygon needs three markers that are not in one line. Ctrl with the right button puts them"));
		return;
	}
	Editor->Constraints.Snap(Middle, FVector(0, 0, 0));
	// All in one plane, around the place of the brush.
	const FVector First = Points(0);
	for (INT Index = 0; Index < Points.Num(); ++Index)
	{
		Points(Index) -= Normal * ((Points(Index) - First) | Normal);
		Points(Index) -= Middle;
	}
	const std::vector<TArray<FVector>> Parts = SplitOutline(Points, Normal);
	if (Parts.empty())
	{
		GWarn->Logf(NAME_Warning, TEXT("The lines of the polygon cross each other"));
		return;
	}
	Editor->Trans->Begin(TEXT("Brush from Polygon"));
	ABrush* const Brush = Editor->Level->Brush();
	KeepForUndo(Brush);
	TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
	Polys.Empty();
	Brush->Location = Middle;
	Brush->PrePivot = FVector(0, 0, 0);
	Brush->Rotation = FRotator(0, 0, 0);
	const FVector Half = Normal * (Depth / 2.f);
	for (const TArray<FVector>& Part : Parts)
		for (const FLOAT Side : { 1.f, -1.f })
		{
			TArray<FVector> Face = Part;
			for (INT Index = 0; Index < Face.Num(); ++Index)
				Face(Index) += Half * Side;
			AddFace(Polys, Face, Normal * Side);
		}
	for (INT Index = 0; Index < Points.Num(); ++Index)
	{
		const FVector From = Points(Index), To = Points((Index + 1) % Points.Num());
		TArray<FVector> Face;
		Face.AddItem(From + Half);
		Face.AddItem(From - Half);
		Face.AddItem(To - Half);
		Face.AddItem(To + Half);
		AddFace(Polys, Face, (To - From) ^ Normal);
	}
	RefreshBrush(Brush);
	Editor->Trans->End();
	Editor->Exec(TEXT("POLYGON DELETE"));
	Editor->SetMode(EM_ViewportMove);
	Editor->SelectNone(Editor->Level, 0);
	Editor->SelectActor(Editor->Level, Brush);
	Editor->SetPivot(Brush->Location, 0, 0, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

// The plane along which brushes will be cut: the line between the markers, and an arrow to the side that is cut off.
static void DrawClipMarkers(const UViewport* View, ULevel* Level, FRenderInterface* RI)
{
	const TArray<AActor*> Markers = GetMarkers(Level, AClipMarker::StaticClass());
	TArray<FVector> Places;
	for (INT Index = 0; Index < Markers.Num(); ++Index)
		Places.AddItem(Markers(Index)->Location);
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

void DrawMode(UUnrealEdEngine* Editor, UViewport* View, FCameraSceneNode& Scene, FRenderInterface* RI)
{
	guard(DrawMode);
	const FColor Color = Editor->C_BrushWire;
	switch (Editor->Mode)
	{
		case EM_BrushClip:
			DrawClipMarkers(View, Editor->Level, RI);
			break;
		case EM_Polygon:
		{
			const TArray<AActor*> Markers = GetMarkers(Editor->Level, APolyMarker::StaticClass());
			FLineBatcher Lines(RI, 0);
			for (INT Index = 0; Index < Markers.Num(); ++Index)
				Lines.DrawLine(Markers(Index)->Location, Markers((Index + 1) % Markers.Num())->Location, Color);
			break;
		}
		case EM_ActorSnapScale:
			if (ModeDrag.bActive)
			{
				const FVector Pivot = GTools.Pivot.Snapped;
				FLineBatcher Lines(RI, 0);
				Lines.DrawBox(FBox(ScaleAround(ModeDrag.Box.Min, Pivot, ModeDrag.Scale), ScaleAround(ModeDrag.Box.Max, Pivot, ModeDrag.Scale)), Color);
			}
			break;
		case EM_VertexEdit:
		case EM_FaceDrag:
		{
			CheckCorners(Editor->Level);
			FLineBatcher Lines(RI, 0);
			const FLOAT Width = 6.f / View->SizeX, Height = 6.f / View->SizeY;
			for (INT Index = 0; Index < Corners.Num(); ++Index)
			{
				const FPlane Point = Scene.Project(Corners(Index).WorldPlace());
				if (Point.W <= 0.f)
					continue;
				const auto GetPoint = [&](FLOAT X, FLOAT Y) { return Scene.Deproject(FPlane(Point.X + X * Width, Point.Y + Y * Height, Point.Z, Point.W)); };
				const FVector Places[] = { GetPoint(-1.f, -1.f), GetPoint(1.f, -1.f), GetPoint(1.f, 1.f), GetPoint(-1.f, 1.f) };
				for (INT Side = 0; Side < 4; ++Side)
					Lines.DrawLine(Places[Side], Places[(Side + 1) % 4], FColor(255, 255, 255));
			}
			break;
		}
	}
	unguard;
}
