// The window where shapes are drawn.
#include "ShapeWindow.h"

#include <algorithm>

#include "AssetWindow.h"
#include "EditorIcons.h"
#include "GuiDrawing.h"
#include "GuiText.h"
#include "imgui_internal.h"

static const TCHAR* const ShapeFiles = TEXT("2ds");

static FVector GetMiddle(const FOutline& Outline)
{
	FVector Sum(0, 0, 0);
	for (const FShapeCorner& Corner : Outline)
		Sum += Corner.Place;
	return Sum / Max<INT>(Outline.size(), 1);
}

FShapeWindow::FShapeWindow()
{
	New();
	Steps.clear();
	Changed();
	bUnsaved = 0;
}

/*-----------------------------------------------------------------------------
	What can be done with the drawing.
-----------------------------------------------------------------------------*/

void FShapeWindow::New()
{
	Drawing = FShapeDrawing();
	AddOutline();
	Path = TEXT("");
}

void FShapeWindow::Changed()
{
	if (Step + 1 < Steps.size())
		Steps.resize(Step + 1);
	if (Steps.size() >= 200)
		Steps.erase(Steps.begin());
	Steps.push_back(Drawing);
	Step = Steps.size() - 1;
	bUnsaved = 1;
	Message = TEXT("");
}

void FShapeWindow::GoToStep(size_t NewStep)
{
	if (NewStep >= Steps.size())
		return;
	Step = NewStep;
	Drawing = Steps[Step];
	bUnsaved = 1;
}

void FShapeWindow::AddOutline()
{
	guard(FShapeWindow::AddOutline);
	Choose(0);
	// A further shape stands to the right of the others, chosen, so that it can be dragged at once.
	FVector Middle(0, 0, 0);
	for (const FOutline& Other : Drawing.Outlines)
		for (const FShapeCorner& Point : Other)
			Middle.X = Max(Middle.X, Point.Place.X + 192.f);
	FOutline Outline;
	for (const FVector& Place : { FVector(-128, -128, 0), FVector(-128, 128, 0), FVector(128, 128, 0), FVector(128, -128, 0) })
	{
		Outline.push_back(FShapeCorner(Middle + Place));
		Outline.back().Chosen = Drawing.Outlines.empty() ? 0 : CHOSEN_Corner;
	}
	Drawing.Outlines.push_back(Outline);
	unguard;
}

void FShapeWindow::Choose(DWORD Parts)
{
	for (FOutline& Outline : Drawing.Outlines)
		for (FShapeCorner& Point : Outline)
			Point.Chosen = Point.bCurved ? Parts : Parts & (CHOSEN_Corner | CHOSEN_Side);
}

INT FShapeWindow::CountChosenSides() const
{
	INT Count = 0;
	for (const FOutline& Outline : Drawing.Outlines)
		for (const FShapeCorner& Point : Outline)
			Count += IsSideChosen(Point) ? 1 : 0;
	return Count;
}

void FShapeWindow::DeleteChosen()
{
	guard(FShapeWindow::DeleteChosen);
	UBOOL bAny = 0;
	for (size_t Index = Drawing.Outlines.size(); Index-- > 0; )
	{
		FOutline& Outline = Drawing.Outlines[Index];
		const size_t Before = Outline.size();
		Outline.erase(std::remove_if(Outline.begin(), Outline.end(), [](const FShapeCorner& Point) { return (Point.Chosen & CHOSEN_Corner) != 0; }), Outline.end());
		bAny |= Outline.size() != Before;
		if (Outline.size() < 3)
			Drawing.Outlines.erase(Drawing.Outlines.begin() + Index);
	}
	if (bAny)
		Changed();
	unguard;
}

void FShapeWindow::SplitChosen()
{
	guard(FShapeWindow::SplitChosen);
	UBOOL bAny = 0;
	for (FOutline& Outline : Drawing.Outlines)
		for (size_t Side = Outline.size(); Side-- > 0; )
			if (IsSideChosen(Outline[Side]))
			{
				const FVector Place = GetSideMiddle(Outline, Side);
				SplitSide(Outline, Side, Outline[Side].bCurved ? Place : Snap(Place));
				bAny = 1;
			}
	if (bAny)
		Changed();
	unguard;
}

void FShapeWindow::SetChosenSides(INT bCurved, INT Detail)
{
	guard(FShapeWindow::SetChosenSides);
	if (Detail != INDEX_NONE)
		NewDetail = Detail;
	if (!CountChosenSides())
		return;
	for (FOutline& Outline : Drawing.Outlines)
		for (size_t Side = 0; Side < Outline.size(); ++Side)
			if (IsSideChosen(Outline[Side]))
			{
				if (bCurved != INDEX_NONE)
				{
					if (bCurved && !Outline[Side].bCurved)
						Outline[Side].Detail = NewDetail;
					SetCurved(Outline, Side, bCurved);
					Outline[Side].Chosen |= CHOSEN_Side;
				}
				if (Detail != INDEX_NONE)
					Outline[Side].Detail = Detail;
			}
	Changed();
	unguard;
}

template<class T> static void ChangePlaces(FShapeDrawing& Drawing, const T& Change)
{
	for (FOutline& Outline : Drawing.Outlines)
		for (FShapeCorner& Point : Outline)
		{
			Point.Place = Change(Point.Place);
			for (FVector& Handle : Point.Handles)
				Handle = Change(Handle);
		}
}

void FShapeWindow::Turn(FLOAT Degrees)
{
	const FLOAT Angle = Degrees * PI / 180.f, Sin = appSin(Angle), Cos = appCos(Angle);
	const FVector Origin = Drawing.Origin;
	ChangePlaces(Drawing, [&](const FVector& Place)
	{
		const FVector Way = Place - Origin;
		return Origin + FVector(Way.X * Cos + Way.Y * Sin, Way.Y * Cos - Way.X * Sin, 0.f);
	});
	Changed();
}

void FShapeWindow::Scale(FLOAT X, FLOAT Y)
{
	const FVector Origin = Drawing.Origin;
	ChangePlaces(Drawing, [&](const FVector& Place) { return Origin + FVector((Place.X - Origin.X) * X, (Place.Y - Origin.Y) * Y, 0.f); });
	Changed();
}

void FShapeWindow::Make()
{
	Later([this]
	{
		Message = MakeShapeBrush(Drawing, Brush);
		if (Message.Len())
			GWarn->Logf(NAME_Warning, TEXT("No brush was made: %s"), *Message);
	});
}

/*-----------------------------------------------------------------------------
	Files.
-----------------------------------------------------------------------------*/

void FShapeWindow::AskFile(EFileTask Task)
{
	guard(FShapeWindow::AskFile);
	FileTask = Task;
	if (Task == FILE_Image)
		Dialog.Open(TEXT("Picture Behind the Shape"), TEXT("../"), TEXT("tga;pcx;bmp;dds"), 0);
	else
		Dialog.Open(Task == FILE_Save ? TEXT("Save Shape") : TEXT("Open Shape"), Path.Len() ? *Path : TEXT("../Maps/"), ShapeFiles, Task == FILE_Save);
	unguard;
}

void FShapeWindow::Save(const FString& File)
{
	guard(FShapeWindow::Save);
	if (!SaveShapes(*File, Drawing))
	{
		GWarn->Logf(NAME_Warning, TEXT("%s can not be written"), *File);
		return;
	}
	Path = File;
	bUnsaved = 0;
	debugf(TEXT("Saved %s"), *File);
	unguard;
}

void FShapeWindow::LoadImage(const FString& File)
{
	guard(FShapeWindow::LoadImage);
	UTexture* const Loaded = ImportObject<UTexture>(GUnrealEd->Level, UObject::GetTransientPackage(), TEXT("ShapePicture"), 0, *File);
	if (Loaded)
		Image = Loaded;
	else
		GWarn->Logf(NAME_Warning, TEXT("%s can not be read"), *File);
	unguard;
}

void FShapeWindow::UseFile(const FString& File)
{
	guard(FShapeWindow::UseFile);
	if (FileTask == FILE_Image)
		Later([this, File] { LoadImage(File); });
	else if (FileTask == FILE_Save)
		Save(File);
	else if (!LoadShapes(*File, Drawing))
		GWarn->Logf(NAME_Warning, TEXT("%s is not a file with a shape"), *File);
	else
	{
		Changed();
		Path = File;
		bUnsaved = 0;
		Middle = FVector(0, 0, 0);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	The canvas.
-----------------------------------------------------------------------------*/

ImVec2 FShapeWindow::ToScreen(const FVector& Place) const
{
	return ImVec2(Corner.x + Size.x * 0.5f + (Place.X - Middle.X) * Zoom, Corner.y + Size.y * 0.5f - (Place.Y - Middle.Y) * Zoom);
}

FVector FShapeWindow::ToDrawing(const ImVec2& Place) const
{
	return FVector(Middle.X + (Place.x - Corner.x - Size.x * 0.5f) / Zoom, Middle.Y - (Place.y - Corner.y - Size.y * 0.5f) / Zoom, 0.f);
}

FVector FShapeWindow::Snap(const FVector& Place) const
{
	const FLOAT Grid = Max(GUnrealEd->Constraints.GridSize.X, 1.f);
	return GUnrealEd->Constraints.GridEnabled ? FVector(appRound(Place.X / Grid) * Grid, appRound(Place.Y / Grid) * Grid, 0.f) : FVector(appRound(Place.X), appRound(Place.Y), 0.f);
}

void FShapeWindow::ZoomTo(FLOAT NewZoom, const ImVec2& Place)
{
	const FVector Fixed = ToDrawing(Place);
	Zoom = Clamp(NewZoom, 0.02f, 16.f);
	Middle += Fixed - ToDrawing(Place);
}

static FLOAT GetDistance(const ImVec2& A, const ImVec2& B)
{
	return appSqrt(Square(A.x - B.x) + Square(A.y - B.y));
}

static FLOAT GetLineDistance(const ImVec2& Point, const ImVec2& From, const ImVec2& To)
{
	return GetDistance(Point, ImLineClosestPoint(From, To, Point));
}

// The nearest corner or handle, then the middle of an outline and the ring of the origin around it, then a side.
FShapeWindow::FTarget FShapeWindow::FindTarget(const ImVec2& Mouse) const
{
	guard(FShapeWindow::FindTarget);
	const FLOAT Reach = ImGui::GetFontSize() * 0.5f;
	FTarget Found;
	FLOAT Nearest = Reach;
	const auto Try = [&](FLOAT Distance, INT Outline, INT Point, DWORD Part)
	{
		if (Distance > Nearest)
			return;
		Nearest = Distance;
		Found.bHit = 1;
		Found.Outline = Outline;
		Found.Corner = Point;
		Found.Part = Part;
	};
	for (size_t Outline = 0; Outline < Drawing.Outlines.size(); ++Outline)
		for (size_t Point = 0; Point < Drawing.Outlines[Outline].size(); ++Point)
		{
			const FShapeCorner& Here = Drawing.Outlines[Outline][Point];
			Try(GetDistance(Mouse, ToScreen(Here.Place)), Outline, Point, CHOSEN_Corner);
			for (INT Handle = 0; Handle < 2 && Here.bCurved; ++Handle)
				Try(GetDistance(Mouse, ToScreen(Here.Handles[Handle])), Outline, Point, CHOSEN_Handle << Handle);
		}
	if (Found.bHit)
		return Found;
	for (size_t Outline = 0; Outline < Drawing.Outlines.size(); ++Outline)
		Try(GetDistance(Mouse, ToScreen(GetMiddle(Drawing.Outlines[Outline]))), Outline, INDEX_NONE, 0);
	if (!Found.bHit && GetDistance(Mouse, ToScreen(Drawing.Origin)) < Reach * 2.f)
		Try(0.f, INDEX_NONE, INDEX_NONE, 0);
	if (Found.bHit)
		return Found;
	for (size_t Outline = 0; Outline < Drawing.Outlines.size(); ++Outline)
	{
		const FOutline& Points = Drawing.Outlines[Outline];
		for (size_t Side = 0; Side < Points.size(); ++Side)
		{
			FOutline Alone;
			Alone.push_back(Points[Side]);
			Alone.push_back(Points[(Side + 1) % Points.size()]);
			Alone[1].bCurved = 0;
			const TArray<FVector> Line = TraceOutline(Alone);
			for (INT Index = 0; Index + 1 < Line.Num(); ++Index)
				Try(GetLineDistance(Mouse, ToScreen(Line(Index)), ToScreen(Line(Index + 1))), Outline, Side, CHOSEN_Side);
		}
	}
	return Found;
	unguard;
}

// From where everything was when the mouse went down, so that small steps are not lost on the grid.
void FShapeWindow::MoveChosen(const FVector& Delta)
{
	guard(FShapeWindow::MoveChosen);
	if (Target.Outline == INDEX_NONE)
	{
		Drawing.Origin = Snap(Before.Origin + Delta);
		return;
	}
	for (size_t Outline = 0; Outline < Drawing.Outlines.size(); ++Outline)
	{
		FOutline& Points = Drawing.Outlines[Outline];
		const FOutline& Old = Before.Outlines[Outline];
		const size_t Count = Points.size();
		for (size_t Index = 0; Index < Count; ++Index)
		{
			const size_t Last = (Index + Count - 1) % Count;
			const UBOOL bCorner = (Old[Index].Chosen & (CHOSEN_Corner | CHOSEN_Side)) || (Old[Last].Chosen & CHOSEN_Side);
			if (bCorner)
				Points[Index].Place = Snap(Old[Index].Place + Delta);
			// The handles next to a corner go with it.
			const FVector Shift = Points[Index].Place - Old[Index].Place;
			if (Old[Index].Chosen & CHOSEN_Handle)
				Points[Index].Handles[0] = Snap(Old[Index].Handles[0] + Delta);
			else if (bCorner)
				Points[Index].Handles[0] = Old[Index].Handles[0] + Shift;
			if (Old[Last].Chosen & (CHOSEN_Handle << 1))
				Points[Last].Handles[1] = Snap(Old[Last].Handles[1] + Delta);
			else if (bCorner)
				Points[Last].Handles[1] = Old[Last].Handles[1] + Shift;
		}
	}
	unguard;
}

void FShapeWindow::HandleMouse(UBOOL bHovered)
{
	guard(FShapeWindow::HandleMouse);
	const ImGuiIO& IO = ImGui::GetIO();
	const ImVec2 Mouse = IO.MousePos;
	if (bHovered && IO.MouseWheel)
		ZoomTo(Zoom * appPow(1.25f, IO.MouseWheel), Mouse);

	if (Drag == DRAG_None && bHovered)
	{
		const UBOOL bRight = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || bRight)
		{
			Target = FindTarget(Mouse);
			DragStart = ToDrawing(Mouse);
			bMoved = 0;
			FShapeCorner* const Point = Target.Corner != INDEX_NONE ? &Drawing.Outlines[Target.Outline][Target.Corner] : NULL;
			if (!bRight && Target.Part == CHOSEN_Side && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				SplitSide(Drawing.Outlines[Target.Outline], Target.Corner, Snap(DragStart));
				Changed();
				return;
			}
			if (Point && IO.KeyCtrl && !bRight)
				Point->Chosen ^= Target.Part;
			else if (!IO.KeyCtrl && !(Point && (Point->Chosen & Target.Part)))
			{
				Choose(0);
				if (Point)
					Point->Chosen |= Target.Part;
				else if (Target.Outline != INDEX_NONE)
					for (FShapeCorner& Any : Drawing.Outlines[Target.Outline])
						Any.Chosen = CHOSEN_Corner | (Any.bCurved ? CHOSEN_Handle | (CHOSEN_Handle << 1) : 0);
			}
			Before = Drawing;
			Drag = bRight ? DRAG_View : Target.bHit ? DRAG_Points : DRAG_Box;
		}
		else if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
		{
			Drag = DRAG_View;
			bMoved = 1;
		}
	}
	if (Drag == DRAG_None)
		return;

	const UBOOL bRight = Drag == DRAG_View && !ImGui::IsMouseDown(ImGuiMouseButton_Middle);
	const ImGuiMouseButton Button = Drag != DRAG_View ? ImGuiMouseButton_Left : bRight ? ImGuiMouseButton_Right : ImGuiMouseButton_Middle;
	bMoved |= ImGui::IsMouseDragging(Button, 4.f);
	if (ImGui::IsMouseDown(Button))
	{
		if (Drag == DRAG_View && bMoved)
			Middle += FVector(-IO.MouseDelta.x / Zoom, IO.MouseDelta.y / Zoom, 0.f);
		else if (Drag == DRAG_Points && bMoved)
			MoveChosen(ToDrawing(Mouse) - DragStart);
		return;
	}
	if (Drag == DRAG_Points && bMoved)
		Changed();
	else if (Drag == DRAG_Box && bMoved)
	{
		const FVector End = ToDrawing(Mouse);
		const auto IsInside = [&](const FVector& Place)
		{
			return Place.X >= Min(DragStart.X, End.X) && Place.X <= Max(DragStart.X, End.X) && Place.Y >= Min(DragStart.Y, End.Y) && Place.Y <= Max(DragStart.Y, End.Y);
		};
		for (FOutline& Outline : Drawing.Outlines)
			for (FShapeCorner& Point : Outline)
			{
				if (IsInside(Point.Place))
					Point.Chosen |= CHOSEN_Corner;
				for (INT Handle = 0; Handle < 2 && Point.bCurved; ++Handle)
					if (IsInside(Point.Handles[Handle]))
						Point.Chosen |= CHOSEN_Handle << Handle;
			}
	}
	else if (Drag == DRAG_View && !bMoved)
	{
		MenuPlace = DragStart;
		ImGui::OpenPopup("##shape");
	}
	Drag = DRAG_None;
	unguard;
}

void FShapeWindow::DrawCanvas() const
{
	guard(FShapeWindow::DrawCanvas);
	ImDrawList* const List = ImGui::GetWindowDrawList();
	const ImVec2 End(Corner.x + Size.x, Corner.y + Size.y);
	const ImU32 Accent = ImGui::GetColorU32(ImGuiCol_ButtonActive), Text = ImGui::GetColorU32(ImGuiCol_Text), Weak = ImGui::GetColorU32(ImGuiCol_TextDisabled);
	List->PushClipRect(Corner, End, true);
	List->AddRectFilled(Corner, End, ImGui::GetColorU32(ImGuiCol_FrameBg));
	if (Image)
	{
		const FVector Half(Image->MaterialUSize() * ImageScale * 0.5f, Image->MaterialVSize() * ImageScale * 0.5f, 0.f);
		const ImVec2 From = ToScreen(FVector(-Half.X, Half.Y, 0.f)), To = ToScreen(FVector(Half.X, -Half.Y, 0.f));
		List->AddImage(GuiPicture(Image), From, To);
		// Materials are drawn without a look at their alpha: the background goes over them instead.
		List->AddRectFilled(From, To, ImGui::GetColorU32(ImGuiCol_WindowBg, 1.f - ImageStrength));
	}

	// Lines of the grid that are too close together are left out.
	FLOAT Grid = Max(GUnrealEd->Constraints.GridSize.X, 1.f);
	while (Grid * Zoom < 8.f)
		Grid *= 2.f;
	const FVector First = ToDrawing(ImVec2(Corner.x, End.y)), Last = ToDrawing(ImVec2(End.x, Corner.y));
	const auto GetLineColor = [&](INT Number) { return ImGui::GetColorU32(ImGuiCol_Border, !Number ? 1.f : Number % 8 ? 0.25f : 0.6f); };
	for (INT Number = appCeil(First.X / Grid); Number * Grid <= Last.X; ++Number)
		List->AddLine(ToScreen(FVector(Number * Grid, First.Y, 0.f)), ToScreen(FVector(Number * Grid, Last.Y, 0.f)), GetLineColor(Number));
	for (INT Number = appCeil(First.Y / Grid); Number * Grid <= Last.Y; ++Number)
		List->AddLine(ToScreen(FVector(First.X, Number * Grid, 0.f)), ToScreen(FVector(Last.X, Number * Grid, 0.f)), GetLineColor(Number));

	const FLOAT Dot = ImGui::GetFontSize() * 0.25f;
	const auto AddPoint = [&](const FVector& Place, UBOOL bChosen, ImU32 Color)
	{
		const ImVec2 Screen = ToScreen(Place);
		List->AddRectFilled(ImVec2(Screen.x - Dot, Screen.y - Dot), ImVec2(Screen.x + Dot, Screen.y + Dot), bChosen ? Accent : Color);
		if (bChosen)
			List->AddRect(ImVec2(Screen.x - Dot - 1.f, Screen.y - Dot - 1.f), ImVec2(Screen.x + Dot + 1.f, Screen.y + Dot + 1.f), Text);
	};
	for (const FOutline& Outline : Drawing.Outlines)
	{
		for (size_t Side = 0; Side < Outline.size(); ++Side)
		{
			const FShapeCorner& From = Outline[Side];
			const FVector& To = Outline[(Side + 1) % Outline.size()].Place;
			const ImU32 Color = IsSideChosen(From) ? Accent : Text;
			const FLOAT Width = From.Chosen & CHOSEN_Side ? 3.f : 1.5f;
			if (From.bCurved)
			{
				FOutline Alone;
				Alone.push_back(From);
				Alone.push_back(FShapeCorner(To));
				const TArray<FVector> Line = TraceOutline(Alone);
				for (INT Index = 0; Index + 1 < Line.Num(); ++Index)
					List->AddLine(ToScreen(Line(Index)), ToScreen(Line(Index + 1)), Color, Width);
				List->AddLine(ToScreen(From.Place), ToScreen(From.Handles[0]), Weak);
				List->AddLine(ToScreen(To), ToScreen(From.Handles[1]), Weak);
				for (INT Handle = 0; Handle < 2; ++Handle)
					AddPoint(From.Handles[Handle], From.Chosen & (CHOSEN_Handle << Handle), Weak);
			}
			else
				List->AddLine(ToScreen(From.Place), ToScreen(To), Color, Width);
		}
		for (const FShapeCorner& Point : Outline)
			AddPoint(Point.Place, Point.Chosen & CHOSEN_Corner, Text);
		const ImVec2 Center = ToScreen(GetMiddle(Outline));
		List->AddLine(ImVec2(Center.x - Dot, Center.y - Dot), ImVec2(Center.x + Dot, Center.y + Dot), Text, 1.5f);
		List->AddLine(ImVec2(Center.x - Dot, Center.y + Dot), ImVec2(Center.x + Dot, Center.y - Dot), Text, 1.5f);
	}
	const ImVec2 Origin = ToScreen(Drawing.Origin);
	const ImU32 OriginColor = IM_COL32(235, 120, 70, 255);
	const FLOAT Ring = ImGui::GetFontSize() * 0.75f;
	List->AddCircle(Origin, Ring, OriginColor, 0, 2.f);
	for (const FLOAT Way : { -1.f, 1.f })
	{
		List->AddLine(ImVec2(Origin.x + Ring * Way, Origin.y), ImVec2(Origin.x + Ring * 1.6f * Way, Origin.y), OriginColor, 2.f);
		List->AddLine(ImVec2(Origin.x, Origin.y + Ring * Way), ImVec2(Origin.x, Origin.y + Ring * 1.6f * Way), OriginColor, 2.f);
	}
	if (Brush.Kind == SHAPE_Revolve)
		List->AddLine(ImVec2(Origin.x, Corner.y), ImVec2(Origin.x, End.y), OriginColor);
	if (Drag == DRAG_Box && bMoved)
	{
		const ImVec2 From = ToScreen(DragStart), To = ImGui::GetIO().MousePos;
		const ImVec2 Low(Min(From.x, To.x), Min(From.y, To.y)), High(Max(From.x, To.x), Max(From.y, To.y));
		List->AddRectFilled(Low, High, ImGui::GetColorU32(ImGuiCol_ButtonActive, 0.2f));
		List->AddRect(Low, High, Accent);
	}
	List->PopClipRect();
	unguard;
}

void FShapeWindow::ShowMenu()
{
	guard(FShapeWindow::ShowMenu);
	if (!ImGui::BeginPopup("##shape"))
		return;
	const bool bSides = CountChosenSides() > 0;
	if (ImGui::MenuItem("Put the Origin Here"))
	{
		Drawing.Origin = Snap(MenuPlace);
		Changed();
	}
	if (ImGui::MenuItem("New Shape"))
	{
		AddOutline();
		Changed();
	}
	ImGui::Separator();
	if (ImGui::MenuItem("Split the Sides", "Ctrl+I", false, bSides))
		SplitChosen();
	if (ImGui::MenuItem("Straight Sides", NULL, false, bSides))
		SetChosenSides(0, INDEX_NONE);
	if (ImGui::MenuItem("Curved Sides", NULL, false, bSides))
		SetChosenSides(1, INDEX_NONE);
	if (ImGui::BeginMenu("Parts of a Curve"))
	{
		for (const INT Detail : { 1, 2, 3, 4, 5, 10, 15, 20 })
			if (ImGui::MenuItem(*FString::Printf(TEXT("%i"), Detail), NULL, NewDetail == Detail))
				SetChosenSides(INDEX_NONE, Detail);
		ImGui::EndMenu();
	}
	ImGui::Separator();
	if (ImGui::MenuItem("Delete", "Del"))
		DeleteChosen();
	ImGui::EndPopup();
	unguard;
}

void FShapeWindow::ShowCanvas()
{
	guard(FShapeWindow::ShowCanvas);
	Corner = ImGui::GetCursorScreenPos();
	Size = ImGui::GetContentRegionAvail();
	Size.x = Max(Size.x, 32.f);
	Size.y = Max(Size.y, 32.f);
	ImGui::InvisibleButton("##canvas", Size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	const UBOOL bHovered = ImGui::IsItemHovered();
	HandleMouse(bHovered);
	DrawCanvas();
	if (bHovered || Drag != DRAG_None)
	{
		const FVector Place = Snap(ToDrawing(ImGui::GetIO().MousePos));
		ImGui::GetWindowDrawList()->AddText(ImVec2(Corner.x + ImGui::GetFontSize() * 0.5f, Corner.y + Size.y - ImGui::GetFontSize() * 1.5f), ImGui::GetColorU32(ImGuiCol_Text),
			*FString::Printf(TEXT("%g, %g"), Place.X, Place.Y));
	}
	ShowMenu();
	unguard;
}

/*-----------------------------------------------------------------------------
	Around the canvas.
-----------------------------------------------------------------------------*/

void FShapeWindow::ShowImageMenu()
{
	guard(FShapeWindow::ShowImageMenu);
	if (!ImGui::BeginPopup("##image"))
		return;
	if (ImGui::MenuItem("From a File..."))
		AskFile(FILE_Image);
	if (ImGui::MenuItem("The Chosen Texture", NULL, false, GUnrealEd->CurrentMaterial != NULL))
		Image = GUnrealEd->CurrentMaterial;
	if (ImGui::MenuItem("None", NULL, false, Image != NULL))
		Image = NULL;
	ImGui::Separator();
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.f);
	ImGui::SliderFloat("Strength", &ImageStrength, 0.05f, 1.f, "%.2f");
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.f);
	ImGui::DragFloat("Units per Dot", &ImageScale, 0.01f, 0.01f, 64.f, "%g", ImGuiSliderFlags_Logarithmic);
	ImGui::EndPopup();
	unguard;
}

void FShapeWindow::ShowTools()
{
	guard(FShapeWindow::ShowTools);
	const auto Gap = [] { ImGui::SameLine(0.f, ImGui::GetFontSize()); };
	const bool bSides = CountChosenSides() > 0;
	if (AssetButton(ICON_New, "New"))
	{
		New();
		Changed();
		bUnsaved = 0;
	}
	if (AssetButton(ICON_Open, "Open..."))
		AskFile(FILE_Open);
	if (AssetButton(ICON_Save, "Save (Ctrl+S)", Path.Len() == 0 || bUnsaved))
	{
		if (Path.Len())
			Save(Path);
		else
			AskFile(FILE_Save);
	}
	if (AssetButton(ICON_Copy, "Save As..."))
		AskFile(FILE_Save);
	Gap();
	if (AssetButton(ICON_Undo, "Undo (Ctrl+Z)", Step > 0))
		GoToStep(Step - 1);
	if (AssetButton(ICON_Redo, "Redo (Ctrl+Y)", Step + 1 < Steps.size()))
		GoToStep(Step + 1);
	Gap();
	if (AssetButton(ICON_Plus, "Add a Shape"))
	{
		AddOutline();
		Changed();
	}
	if (AssetButton(ICON_Split, "Split the Chosen Sides (Ctrl+I)", bSides))
		SplitChosen();
	if (AssetButton(ICON_Trash, "Delete the Chosen Corners (Del)"))
		DeleteChosen();
	Gap();
	if (AssetButton(ICON_Minus, "Straight Sides", bSides))
		SetChosenSides(0, INDEX_NONE);
	if (AssetButton(ICON_Shapes, "Curved Sides", bSides))
		SetChosenSides(1, INDEX_NONE);
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.f);
	INT Detail = NewDetail;
	if (ImGui::DragInt("##detail", &Detail, 0.1f, 1, 100, "%d", ImGuiSliderFlags_AlwaysClamp))
		NewDetail = Detail;
	if (ImGui::IsItemDeactivatedAfterEdit())
		SetChosenSides(INDEX_NONE, NewDetail);
	ImGui::SetItemTooltip("Parts of a curve");
	Gap();
	if (AssetButton("45\xc2\xb0", "Turn by 45 Degrees"))
		Turn(45.f);
	if (AssetButton("90\xc2\xb0", "Turn by 90 Degrees"))
		Turn(90.f);
	if (AssetButton(ICON_Invert, "Flip Horizontally"))
		Scale(-1.f, 1.f);
	if (AssetButton(ICON_Flip, "Flip Vertically"))
		Scale(1.f, -1.f);
	if (AssetButton("x2", "Twice as Large"))
		Scale(2.f, 2.f);
	if (AssetButton("/2", "Half as Large"))
		Scale(0.5f, 0.5f);
	Gap();
	if (AssetButton(ICON_Textures, "Picture Behind the Shape", true, Image != NULL))
		ImGui::OpenPopup("##image");
	ShowImageMenu();
	if (AssetButton(ICON_Home, "Look at the Origin"))
	{
		Middle = Drawing.Origin;
		Zoom = 1.f;
	}
	ImGui::NewLine();
	unguard;
}

static bool EditNumber(const char* Name, INT& Value, INT Low, INT High)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Name);
	ImGui::SameLine(ImGui::GetFontSize() * 6.f);
	ImGui::SetNextItemWidth(-1.f);
	ImGui::PushID(Name);
	const bool bChanged = ImGui::DragInt("##number", &Value, 1.f, Low, High, "%d", ImGuiSliderFlags_AlwaysClamp);
	ImGui::PopID();
	return bChanged;
}

void FShapeWindow::ShowSide()
{
	guard(FShapeWindow::ShowSide);
	static const struct { const char* Name; EShapeKind Kind; const char* Hint; } Kinds[] =
	{
		{ "Sheet",				SHAPE_Sheet,	"Flat, without a thickness" },
		{ "Extrude",			SHAPE_Extrude,	"The same on both ends" },
		{ "Extrude to a Point",	SHAPE_Point,	"All sides meet over the origin" },
		{ "Extrude to a Bevel",	SHAPE_Bevel,	"As to a point, but cut off before" },
		{ "Revolve",			SHAPE_Revolve,	"Turned around the line that goes up through the origin" },
	};
	ImGui::SeparatorText("Brush");
	for (const auto& Entry : Kinds)
	{
		if (ImGui::RadioButton(Entry.Name, Brush.Kind == Entry.Kind))
		{
			Brush.Kind = Entry.Kind;
			Message = TEXT("");
		}
		ImGui::SetItemTooltip("%s", Entry.Hint);
	}
	ImGui::Spacing();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Along");
	static const char* const Axes[3] = { "X", "Y", "Z" };
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		ImGui::SameLine(Axis ? 0.f : ImGui::GetFontSize() * 6.f);
		if (Axis)
			ImGui::SameLine();
		ImGui::RadioButton(Axes[Axis], &Brush.Axis, Axis);
	}
	if (Brush.Kind == SHAPE_Extrude || Brush.Kind == SHAPE_Point)
		EditNumber("Depth", Brush.Depth, 1, 65536);
	if (Brush.Kind == SHAPE_Bevel)
	{
		EditNumber("Point at", Brush.PointHeight, 2, 65536);
		EditNumber("Cut at", Brush.CapHeight, 1, 65536);
	}
	if (Brush.Kind == SHAPE_Revolve)
	{
		EditNumber("Whole Turn", Brush.SidesPerTurn, 3, 256);
		ImGui::SetItemTooltip("Sides of a whole turn");
		EditNumber("Sides", Brush.Sides, 1, Brush.SidesPerTurn);
		ImGui::SetItemTooltip("So many of them are made");
		Brush.Sides = Min(Brush.Sides, Brush.SidesPerTurn);
	}
	ImGui::Spacing();
	if (ImGui::Button("Make the Brush", ImVec2(-1.f, 0)))
		Make();
	if (Message.Len())
	{
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(235, 120, 70, 255));
		ImGui::TextWrapped("%s", *Message);
		ImGui::PopStyleColor();
	}

	FShapeCorner* Single = NULL;
	INT Count = 0;
	for (FOutline& Outline : Drawing.Outlines)
		for (FShapeCorner& Point : Outline)
			if (Point.Chosen & CHOSEN_Corner)
			{
				Single = &Point;
				++Count;
			}
	ImGui::SeparatorText(Count == 1 ? "Corner" : "Origin");
	FVector& Place = Count == 1 ? Single->Place : Drawing.Origin;
	for (INT Axis = 0; Axis < 2; ++Axis)
	{
		INT Value = appRound(Place[Axis]);
		ImGui::PushID(Count == 1 ? 1 : 0);
		if (EditNumber(Axis ? "Y" : "X", Value, -65536, 65536))
			Place[Axis] = Value;
		if (ImGui::IsItemDeactivatedAfterEdit())
			Changed();
		ImGui::PopID();
	}
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	ImGui::Spacing();
	ImGui::TextWrapped("A double click on a side puts a corner there. The right button moves the drawing.");
	ImGui::PopStyleColor();
	unguard;
}

void FShapeWindow::Show()
{
	guard(FShapeWindow::Show);
	bActive = 0;
	if (Image)
		GTools.Kept.AddItem(Image);
	if (!bOpen)
		return;
	const FLOAT Em = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(Em * 64.f, Em * 42.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	const FString Title = FString(TEXT("Shape Editor")) + (Path.Len() ? FString(TEXT(" - ")) + Path + (bUnsaved ? TEXT(" *") : TEXT("")) : TEXT("")) + TEXT("###Shape Editor");
	if (bFocus)
		ImGui::SetNextWindowFocus();
	bFocus = 0;
	bool bStays = true;
	if (ImGui::Begin(ToUtf8(*Title).c_str(), &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		bActive = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
		ShowTools();
		const FLOAT Side = Em * 15.f;
		if (ImGui::BeginChild("##canvas", ImVec2(Max(ImGui::GetContentRegionAvail().x - Side, Em * 8.f), 0.f)))
			ShowCanvas();
		ImGui::EndChild();
		ImGui::SameLine();
		if (ImGui::BeginChild("##side"))
			ShowSide();
		ImGui::EndChild();
		if (FileTask != FILE_None)
		{
			FString File;
			const FFileDialog::EResult Result = Dialog.Show(File);
			if (Result == FFileDialog::Chosen)
				UseFile(File);
			if (Result != FFileDialog::Nothing)
				FileTask = FILE_None;
		}
	}
	ImGui::End();
	bOpen = bStays;
	unguard;
}

UBOOL FShapeWindow::Key(ImGuiKeyChord Keys)
{
	guard(FShapeWindow::Key);
	if (!bActive || ImGui::GetIO().WantTextInput || Drag != DRAG_None)
		return 0;
	switch (Keys)
	{
		case ImGuiMod_Ctrl | ImGuiKey_Z:
			if (Step > 0)
				GoToStep(Step - 1);
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_Y:
		case ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z:
			GoToStep(Step + 1);
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_S:
			if (Path.Len())
				Save(Path);
			else
				AskFile(FILE_Save);
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_A:	Choose(CHOSEN_Corner | CHOSEN_Handle | (CHOSEN_Handle << 1));	return 1;
		case ImGuiMod_Ctrl | ImGuiKey_I:	SplitChosen();		return 1;
		case ImGuiKey_Delete:				DeleteChosen();		return 1;
		default:							return 0;
	}
	unguard;
}
