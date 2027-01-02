// Curves over the life of a particle, in the window for emitters.
#include "ParticleWindow.h"

#include <algorithm>

#include "imgui_internal.h"

// A list of points, whatever they are called in the emitter.
struct FParticleWindow::FCurve
{
	const char*		Title = "";
	const char*		Hint = "";
	INT				Parts = 1;					// 3 for a vector.
	UBOOL			bOn = 0;
	UBOOL			bStays = 0;					// The last value goes on behind the last point. Else it is 1 again.
	FLOAT*			Repeats = NULL;
	INT				Num = 0;
	std::function<void(UBOOL)>			Switch;
	std::function<FLOAT&(INT)>			Time;
	std::function<FLOAT*(INT)>			Values;
	std::function<void(INT, FLOAT)>		Insert;		// A point with this time and without a value.
	std::function<void(INT)>			Remove;

	FLOAT Get(FLOAT At, INT Part) const
	{
		FLOAT From = 1.f, Start = 0.f;
		for (INT Index = 0; Index < Num; ++Index)
		{
			const FLOAT To = Values(Index)[Part], End = Time(Index);
			if (End >= At)
				return End > Start ? Lerp(From, To, (At - Start) / (End - Start)) : To;
			From = To;
			Start = End;
		}
		return bStays ? From : 1.f;
	}
	// Where a point with this time belongs.
	INT FindPlace(FLOAT At) const
	{
		INT Place = 0;
		while (Place < Num && Time(Place) <= At)
			++Place;
		return Place;
	}
};

static FLOAT* GetNumbers(FLOAT& Value)		{ return &Value; }
static FLOAT* GetNumbers(FVector& Value)	{ return &Value.X; }

void FParticleWindow::BeginChange(const TCHAR* StepName)
{
	if (bStep)
		return;
	bStep = 1;
	GUnrealEd->Trans->Begin(StepName);
	Layer->Modify();
}

void FParticleWindow::EndChange()
{
	if (!bStep)
		return;
	bStep = 0;
	GUnrealEd->Trans->End();
	NoteChange();
}

void FParticleWindow::NoteChange()
{
	GUnrealEd->SetChanged(1);
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
}

// The numbers of the chosen point.
void FParticleWindow::ShowPoint(FCurve& Shown)
{
	guard(FParticleWindow::ShowPoint);
	if (Curve != Shown.Title || Point >= Shown.Num || Point < 0)
	{
		ImGui::TextDisabled(Shown.Num ? "Double click: new point. Right click: delete" : "Double click puts a point there");
		return;
	}
	const FLOAT Font = ImGui::GetFontSize();
	const auto Number = [&](const char* Name, FLOAT& Value, FLOAT Speed, FLOAT From, FLOAT To, const char* Hint)
	{
		ImGui::SetNextItemWidth(Font * 4.5f);
		FLOAT New = Value;
		const bool bChanged = ImGui::DragFloat(Name, &New, Speed, From, To, "%.3g");
		if (ImGui::IsItemActivated())
			BeginChange(TEXT("Change Curve"));
		if (bChanged)
			Value = New;
		if (ImGui::IsItemDeactivated())
			EndChange();
		ImGui::SetItemTooltip("%s", Hint);
		ImGui::SameLine();
	};
	const FLOAT From = Point ? Shown.Time(Point - 1) : 0.f, To = Point + 1 < Shown.Num ? Shown.Time(Point + 1) : 1.f;
	Number("##time", Shown.Time(Point), 0.002f, From, To, "When, from 0 to 1");
	static const char* const Names[] = { "##x", "##y", "##z" };
	static const char* const Hints[] = { "X, red", "Y, green", "Z, blue" };
	for (INT Index = 0; Index < Shown.Parts; ++Index)
		Number(Names[Index], Shown.Values(Point)[Index], 0.01f, 0.f, 0.f, Shown.Parts == 1 ? "How much" : Hints[Index]);
	ImGui::NewLine();
	unguard;
}

void FParticleWindow::ShowCurve(FCurve& Shown)
{
	guard(FParticleWindow::ShowCurve);
	ImGui::PushID(Shown.Title);
	ImGui::Spacing();
	const FLOAT Font = ImGui::GetFontSize();
	bool bOn = Shown.bOn != 0;
	if (ImGui::Checkbox(Shown.Title, &bOn))
	{
		BeginChange(TEXT("Switch Curve"));
		Shown.Switch(bOn);
		EndChange();
	}
	ImGui::SetItemTooltip("%s", Shown.Hint);
	ImGui::SameLine(ImGui::GetContentRegionAvail().x - Font * 4.f);
	ImGui::SetNextItemWidth(Font * 4.f);
	FLOAT Repeats = *Shown.Repeats;
	const bool bRepeats = ImGui::DragFloat("##repeats", &Repeats, 0.05f, 0.f, 100.f, "%.3g x");
	if (ImGui::IsItemActivated())
		BeginChange(TEXT("Change Curve"));
	if (bRepeats)
		*Shown.Repeats = Max(Repeats, 0.f);
	if (ImGui::IsItemDeactivated())
		EndChange();
	ImGui::SetItemTooltip("How often it begins again");

	// As high as the highest point, in steps, so that it stays calm while a point is pulled.
	FLOAT Low = 0.f, High = 1.f;
	for (INT Index = 0; Index < Shown.Num; ++Index)
		for (INT Other = 0; Other < Shown.Parts; ++Other)
		{
			while (Shown.Values(Index)[Other] > High && High < 1e6f)
				High *= 2.f;
			while (Shown.Values(Index)[Other] < Low && Low > -1e6f)
				Low = Low ? Low * 2.f : -1.f;
		}
	const FLOAT Range = (High - Low) * 1.1f;
	const ImVec2 Corner = ImGui::GetCursorScreenPos(), Size(Max(ImGui::GetContentRegionAvail().x, 32.f), Font * 7.f);
	const FLOAT Edge = 5.f, Width = Size.x - 2.f * Edge, Height = Size.y - 2.f * Edge;
	const auto ToScreen = [&](FLOAT Time, FLOAT Value) { return ImVec2(Corner.x + Edge + Time * Width, Corner.y + Edge + (1.f - (Value - Low) / Range) * Height); };
	const ImVec2 Mouse = ImGui::GetMousePos();
	const FLOAT MouseTime = Clamp((Mouse.x - Corner.x - Edge) / Width, 0.f, 1.f), MouseValue = Low + (1.f - (Mouse.y - Corner.y - Edge) / Height) * Range;

	ImGui::InvisibleButton("curve", Size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	INT Near = INDEX_NONE, NearPart = 0;
	if (ImGui::IsItemHovered())
	{
		FLOAT Best = Square(Font * 0.7f);
		for (INT Index = 0; Index < Shown.Num; ++Index)
			for (INT Other = 0; Other < Shown.Parts; ++Other)
			{
				const ImVec2 At = ToScreen(Shown.Time(Index), Shown.Values(Index)[Other]);
				const FLOAT Away = Square(At.x - Mouse.x) + Square(At.y - Mouse.y);
				if (Away < Best)
				{
					Best = Away;
					Near = Index;
					NearPart = Other;
				}
			}
	}
	if (ImGui::IsItemActivated() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		Curve = Shown.Title;
		Point = Near;
		Part = NearPart;
	}
	if (ImGui::IsItemHovered() && Near == INDEX_NONE && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
	{
		BeginChange(TEXT("Add Point"));
		FLOAT Values[3];
		for (INT Index = 0; Index < Shown.Parts; ++Index)
			Values[Index] = Shown.Parts == 1 ? MouseValue : Shown.Get(MouseTime, Index);
		Point = Shown.FindPlace(MouseTime);
		Curve = Shown.Title;
		Shown.Insert(Point, MouseTime);
		++Shown.Num;
		for (INT Index = 0; Index < Shown.Parts; ++Index)
			Shown.Values(Point)[Index] = Values[Index];
		EndChange();
	}
	else if (Near != INDEX_NONE && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
	{
		BeginChange(TEXT("Delete Point"));
		Shown.Remove(Near);
		--Shown.Num;
		Point = INDEX_NONE;
		EndChange();
	}
	else if (ImGui::IsItemActive() && Curve == Shown.Title && Shown.Num > Point && Point >= 0 && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.f))
	{
		BeginChange(TEXT("Move Point"));
		const FLOAT From = Point ? Shown.Time(Point - 1) : 0.f, To = Point + 1 < Shown.Num ? Shown.Time(Point + 1) : 1.f;
		Shown.Time(Point) = Clamp(MouseTime, From, To);
		Shown.Values(Point)[Part] = Clamp(MouseValue, Low, Low + Range);
	}
	if (ImGui::IsItemDeactivated())
		EndChange();

	ImDrawList* const List = ImGui::GetWindowDrawList();
	List->AddRectFilled(Corner, ImVec2(Corner.x + Size.x, Corner.y + Size.y), ImGui::GetColorU32(ImGuiCol_FrameBg), 3.f);
	for (const FLOAT Line : { Low, 0.f, 1.f, High })
	{
		const ImVec2 At = ToScreen(0.f, Line);
		List->AddLine(At, ImVec2(At.x + Width, At.y), ImGui::GetColorU32(ImGuiCol_Border));
		List->AddText(ImVec2(At.x + 2.f, At.y - (Line == High ? 0.f : Font)), ImGui::GetColorU32(ImGuiCol_TextDisabled), *FString::Printf(TEXT("%g"), Line));
	}
	static const ImU32 Colors[] = { IM_COL32(235, 85, 75, 255), IM_COL32(95, 215, 90, 255), IM_COL32(90, 140, 245, 255) };
	for (INT Other = 0; Other < Shown.Parts; ++Other)
	{
		const ImU32 Color = Shown.Parts == 1 ? ImGui::GetColorU32(ImGuiCol_CheckMark) : Colors[Other];
		const ImU32 Line = Shown.bOn ? Color : (Color & 0xFFFFFF) | 0x60000000;
		ImVec2 Last = ToScreen(0.f, Shown.Get(0.f, Other));
		for (INT Index = 0; Index < Shown.Num; ++Index)
		{
			const ImVec2 At = ToScreen(Shown.Time(Index), Shown.Values(Index)[Other]);
			List->AddLine(Last, At, Line, 2.f);
			Last = At;
		}
		if (!Shown.Num || Shown.Time(Shown.Num - 1) < 1.f)
		{
			const ImVec2 Next = ToScreen(Shown.Num ? Shown.Time(Shown.Num - 1) : 0.f, Shown.Get(1.f, Other));
			List->AddLine(Last, Next, Line, 1.f);
			List->AddLine(Next, ToScreen(1.f, Shown.Get(1.f, Other)), Line, 1.f);
		}
		for (INT Index = 0; Index < Shown.Num; ++Index)
		{
			const ImVec2 At = ToScreen(Shown.Time(Index), Shown.Values(Index)[Other]);
			const UBOOL bChosen = Curve == Shown.Title && Point == Index;
			List->AddCircleFilled(At, bChosen || (Near == Index && NearPart == Other) ? 5.f : 3.5f, Color);
			if (bChosen)
				List->AddCircle(At, 6.5f, ImGui::GetColorU32(ImGuiCol_Text));
		}
	}
	ShowPoint(Shown);
	ImGui::PopID();
	unguard;
}

// The colors are a strip with a mark for each point.
void FParticleWindow::ShowColors()
{
	guard(FParticleWindow::ShowColors);
	const TCHAR* const Title = TEXT("Color");
	ImGui::PushID("colors");
	const FLOAT Font = ImGui::GetFontSize();
	bool bOn = Layer->UseColorScale;
	if (ImGui::Checkbox("Color", &bOn))
	{
		BeginChange(TEXT("Switch Curve"));
		Layer->UseColorScale = bOn;
		EndChange();
	}
	ImGui::SameLine(ImGui::GetContentRegionAvail().x - Font * 4.f);
	ImGui::SetNextItemWidth(Font * 4.f);
	FLOAT Repeats = Layer->ColorScaleRepeats;
	const bool bRepeats = ImGui::DragFloat("##repeats", &Repeats, 0.05f, 0.f, 100.f, "%.3g x");
	if (ImGui::IsItemActivated())
		BeginChange(TEXT("Change Curve"));
	if (bRepeats)
		Layer->ColorScaleRepeats = Max(Repeats, 0.f);
	if (ImGui::IsItemDeactivated())
		EndChange();
	ImGui::SetItemTooltip("How often it begins again");

	TArray<FParticleColorScale>& Points = Layer->ColorScale;
	const auto GetColor = [&](FLOAT At)
	{
		FPlane From(1, 1, 1, 1);
		FLOAT Start = 0.f;
		for (INT Index = 0; Index < Points.Num(); ++Index)
		{
			const FPlane To = Points(Index).Color.Plane();
			const FLOAT End = Points(Index).RelativeTime;
			if (End >= At)
			{
				const FLOAT Alpha = End > Start ? (At - Start) / (End - Start) : 1.f;
				return FPlane(Lerp(From.X, To.X, Alpha), Lerp(From.Y, To.Y, Alpha), Lerp(From.Z, To.Z, Alpha), Lerp(From.W, To.W, Alpha));
			}
			From = To;
			Start = End;
		}
		return FPlane(1, 1, 1, 1);
	};
	const auto ToGui = [](const FPlane& Color) { return ImGui::ColorConvertFloat4ToU32(ImVec4(Color.X, Color.Y, Color.Z, Color.W)); };

	const FLOAT Bar = Font * 1.8f, Mark = Font * 0.45f, Edge = 5.f;
	const ImVec2 Corner = ImGui::GetCursorScreenPos(), Size(Max(ImGui::GetContentRegionAvail().x, 32.f), Bar + Mark * 2.5f);
	const FLOAT Width = Size.x - 2.f * Edge;
	const auto GetX = [&](FLOAT Time) { return Corner.x + Edge + Time * Width; };
	const ImVec2 Mouse = ImGui::GetMousePos();
	const FLOAT MouseTime = Clamp((Mouse.x - Corner.x - Edge) / Width, 0.f, 1.f);
	ImGui::InvisibleButton("strip", Size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	INT Near = INDEX_NONE;
	if (ImGui::IsItemHovered())
		for (INT Index = 0; Index < Points.Num(); ++Index)
			if (Abs(GetX(Points(Index).RelativeTime) - Mouse.x) < Mark * 1.3f
				&& (Near == INDEX_NONE || Abs(GetX(Points(Index).RelativeTime) - Mouse.x) < Abs(GetX(Points(Near).RelativeTime) - Mouse.x)))
				Near = Index;
	if (ImGui::IsItemActivated() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		Curve = Title;
		Point = Near;
	}
	if (ImGui::IsItemHovered() && Near == INDEX_NONE && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
	{
		const FPlane Color = GetColor(MouseTime);
		INT Place = 0;
		while (Place < Points.Num() && Points(Place).RelativeTime <= MouseTime)
			++Place;
		BeginChange(TEXT("Add Point"));
		Points.InsertZeroed(Place);
		Points(Place).RelativeTime = MouseTime;
		Points(Place).Color = FColor(Color);
		Curve = Title;
		Point = Place;
		EndChange();
	}
	else if (Near != INDEX_NONE && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
	{
		BeginChange(TEXT("Delete Point"));
		Points.Remove(Near);
		Point = INDEX_NONE;
		EndChange();
	}
	else if (ImGui::IsItemActive() && Curve == Title && Points.IsValidIndex(Point) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.f))
	{
		BeginChange(TEXT("Move Point"));
		const FLOAT From = Point ? Points(Point - 1).RelativeTime : 0.f, To = Point + 1 < Points.Num() ? Points(Point + 1).RelativeTime : 1.f;
		Points(Point).RelativeTime = Clamp(MouseTime, From, To);
	}
	if (ImGui::IsItemDeactivated())
		EndChange();

	ImDrawList* const List = ImGui::GetWindowDrawList();
	const FLOAT Left = Corner.x + Edge, Top = Corner.y, Half = Bar / 2.f;
	// Squares behind it show how much can be seen through.
	for (INT Column = 0; Column * Half < Width; ++Column)
		for (INT Row = 0; Row < 2; ++Row)
			List->AddRectFilled(ImVec2(Left + Column * Half, Top + Row * Half), ImVec2(Min(Left + (Column + 1) * Half, Left + Width), Top + (Row + 1) * Half),
				(Column + Row) % 2 ? IM_COL32(70, 70, 70, 255) : IM_COL32(110, 110, 110, 255));
	FLOAT Start = 0.f;
	FPlane Last = GetColor(0.f);
	for (INT Index = 0; Index < Points.Num(); ++Index)
	{
		const FPlane Color = Points(Index).Color.Plane();
		const ImU32 A = ToGui(Last), B = ToGui(Color);
		List->AddRectFilledMultiColor(ImVec2(GetX(Start), Top), ImVec2(GetX(Points(Index).RelativeTime), Top + Bar), A, B, B, A);
		Last = Color;
		Start = Points(Index).RelativeTime;
	}
	if (Start < 1.f)
		List->AddRectFilled(ImVec2(GetX(Start), Top), ImVec2(GetX(1.f), Top + Bar), IM_COL32_WHITE);
	if (!Layer->UseColorScale)
		List->AddRectFilled(ImVec2(Left, Top), ImVec2(Left + Width, Top + Bar), IM_COL32(20, 26, 26, 170));
	for (INT Index = 0; Index < Points.Num(); ++Index)
	{
		const FLOAT X = GetX(Points(Index).RelativeTime);
		FPlane Color = Points(Index).Color.Plane();
		Color.W = 1.f;
		const ImVec2 From(X - Mark, Top + Bar), To(X + Mark, Top + Bar + Mark * 2.f);
		List->AddRectFilled(From, To, ToGui(Color), 2.f);
		List->AddRect(From, To, Curve == Title && Point == Index ? ImGui::GetColorU32(ImGuiCol_CheckMark) : IM_COL32(200, 200, 200, 160), 2.f, 0, Curve == Title && Point == Index ? 2.5f : 1.f);
	}

	if (Curve == Title && Points.IsValidIndex(Point))
	{
		FParticleColorScale& Chosen = Points(Point);
		const FPlane Color = Chosen.Color.Plane();
		FLOAT Parts[4] = { Color.X, Color.Y, Color.Z, Color.W };
		ImGui::SetNextItemWidth(Font * 4.f);
		FLOAT Time = Chosen.RelativeTime;
		const bool bTime = ImGui::DragFloat("##time", &Time, 0.002f, Point ? Points(Point - 1).RelativeTime : 0.f, Point + 1 < Points.Num() ? Points(Point + 1).RelativeTime : 1.f, "%.3g");
		if (ImGui::IsItemActivated())
			BeginChange(TEXT("Change Curve"));
		if (bTime)
			Chosen.RelativeTime = Time;
		if (ImGui::IsItemDeactivated())
			EndChange();
		ImGui::SetItemTooltip("When, from 0 to 1");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-1.f);
		const bool bColor = ImGui::ColorEdit4("##color", Parts, ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_Uint8);
		if (bColor)
		{
			BeginChange(TEXT("Change Color"));
			Chosen.Color = FColor(FPlane(Parts[0], Parts[1], Parts[2], Parts[3]));
		}
		// The window with the picker of colors has items of its own.
		else if (bStep && !ImGui::IsAnyItemActive())
			EndChange();
	}
	else
		ImGui::TextDisabled(Points.Num() ? "Double click: new color. Right click: delete" : "Double click puts a color there");
	ImGui::PopID();
	unguard;
}

void FParticleWindow::ShowCurves()
{
	guard(FParticleWindow::ShowCurves);
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	ImGui::TextWrapped("From the beginning of a particle to its end");
	ImGui::PopStyleColor();
	ShowColors();

	const auto Fill = [](FCurve& Shown, auto& Points, auto Position, auto Value)
	{
		Shown.Num = Points.Num();
		Shown.Time = [&Points, Position](INT Index) -> FLOAT& { return Points(Index).*Position; };
		Shown.Values = [&Points, Value](INT Index) { return GetNumbers(Points(Index).*Value); };
		Shown.Insert = [&Points, Position](INT Index, FLOAT At)
		{
			Points.InsertZeroed(Index);
			Points(Index).*Position = At;
		};
		Shown.Remove = [&Points](INT Index) { Points.Remove(Index); };
	};
	UParticleEmitter* const Changed = Layer;
	{
		FCurve Shown;
		Shown.Title = "Size";
		Shown.Hint = "Times the size that the particle began with";
		Shown.bOn = Layer->UseSizeScale && !Layer->UseRegularSizeScale;
		Shown.Repeats = &Layer->SizeScaleRepeats;
		Shown.Switch = [Changed](UBOOL bOn)
		{
			Changed->UseSizeScale = bOn;
			if (bOn)
				Changed->UseRegularSizeScale = 0;
		};
		Fill(Shown, Layer->SizeScale, &FParticleTimeScale::RelativeTime, &FParticleTimeScale::RelativeSize);
		ShowCurve(Shown);
	}
	{
		FCurve Shown;
		Shown.Title = "Velocity";
		Shown.Hint = "Times the velocity of the particle";
		Shown.Parts = 3;
		Shown.bOn = Layer->UseVelocityScale;
		Shown.bStays = 1;
		Shown.Repeats = &Layer->VelocityScaleRepeats;
		Shown.Switch = [Changed](UBOOL bOn) { Changed->UseVelocityScale = bOn; };
		Fill(Shown, Layer->VelocityScale, &FParticleVelocityScale::RelativeTime, &FParticleVelocityScale::RelativeVelocity);
		ShowCurve(Shown);
	}
	{
		FCurve Shown;
		Shown.Title = "Revolution";
		Shown.Hint = "Times the revolutions per second. Revolution has to be on as well.";
		Shown.Parts = 3;
		Shown.bOn = Layer->UseRevolution && Layer->UseRevolutionScale;
		Shown.bStays = 1;
		Shown.Repeats = &Layer->RevolutionScaleRepeats;
		Shown.Switch = [Changed](UBOOL bOn)
		{
			Changed->UseRevolutionScale = bOn;
			if (bOn)
				Changed->UseRevolution = 1;
		};
		Fill(Shown, Layer->RevolutionScale, &FParticleRevolutionScale::RelativeTime, &FParticleRevolutionScale::RelativeRevolution);
		ShowCurve(Shown);
	}
	if (UBeamEmitter* const Beam = Cast<UBeamEmitter>(Layer))
	{
		ImGui::SeparatorText("Along the Beam");
		FCurve Slow;
		Slow.Title = "Low Frequency Noise";
		Slow.Hint = "Times the noise";
		Slow.Parts = 3;
		Slow.bOn = Beam->UseLowFrequencyScale;
		Slow.Repeats = &Beam->LFScaleRepeats;
		Slow.Switch = [Beam](UBOOL bOn) { Beam->UseLowFrequencyScale = bOn; };
		Fill(Slow, Beam->LFScaleFactors, &FParticleBeamScale::RelativeLength, &FParticleBeamScale::FrequencyScale);
		ShowCurve(Slow);
		FCurve Fast;
		Fast.Title = "High Frequency Noise";
		Fast.Hint = "Times the noise";
		Fast.Parts = 3;
		Fast.bOn = Beam->UseHighFrequencyScale;
		Fast.Repeats = &Beam->HFScaleRepeats;
		Fast.Switch = [Beam](UBOOL bOn) { Beam->UseHighFrequencyScale = bOn; };
		Fill(Fast, Beam->HFScaleFactors, &FParticleBeamScale::RelativeLength, &FParticleBeamScale::FrequencyScale);
		ShowCurve(Fast);
	}
	unguard;
}
