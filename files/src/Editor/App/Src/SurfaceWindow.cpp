// The properties of the selected surfaces.
#include "EditorIcons.h"
#include "GuiDrawing.h"
#include "MapWindows.h"
#include "imgui_internal.h"

static const char* const Columns[2] = { "U", "V" };

static bool WideButton(const char* Label, FLOAT Ems)
{
	return ImGui::Button(Label, ImVec2(ImGui::GetFontSize() * Ems, 0));
}

static void Label(const char* Text)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Text);
	ImGui::SameLine(ImGui::GetFontSize() * 6.f);
}

void FMapWindows::ShowFlags(const FSurfaceSummary& Surfaces)
{
	static const struct { const char* Name; DWORD Flag; const char* Hint; } Flags[] =
	{
		{ "Invisible",		PF_Invisible,		"Is not drawn, but stops what moves" },
		{ "Fake Backdrop",	PF_FakeBackdrop,	"Shows the sky" },
		{ "Two Sided",		PF_TwoSided,		"Can be seen from behind as well" },
		{ "Special Lit",	PF_SpecialLit,		"Only lights with bSpecialLit reach it" },
		{ "Unlit",			PF_Unlit,			"Always at full brightness" },
		{ "Portal",			PF_Portal,			"Divides the level into zones" },
		{ "Mirror",			PF_Mirrored,		"Reflects the level" },
		{ "Antiportal",		PF_AntiPortal,		"Nothing behind it is drawn" },
	};
	if (!ImGui::BeginTable("##flags", 2))
		return;
	for (const auto& Entry : Flags)
	{
		ImGui::TableNextColumn();
		bool bOn = (Surfaces.AllFlags & Entry.Flag) != 0;
		ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, !bOn && (Surfaces.AnyFlags & Entry.Flag));
		if (ImGui::Checkbox(Entry.Name, &bOn))
			Run(*FString::Printf(TEXT("POLY SET SETFLAGS=%i CLEARFLAGS=%i"), bOn ? (INT)Entry.Flag : 0, bOn ? 0 : (INT)Entry.Flag));
		ImGui::PopItemFlag();
		ImGui::SetItemTooltip("%s", Entry.Hint);
	}
	ImGui::EndTable();
}

void FMapWindows::ShowTextureTools()
{
	const FLOAT Em = ImGui::GetFontSize();
	ImGui::SeparatorText("Pan");
	static const INT Steps[] = { -64, -16, -4, -1, 1, 4, 16, 64 };
	for (INT Axis = 0; Axis < 2; ++Axis)
	{
		ImGui::PushID(Axis);
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(Columns[Axis]);
		for (const INT Step : Steps)
		{
			ImGui::SameLine(0.f, Step == 1 ? Em * 0.8f : Step == -64 ? Em * 0.6f : 3.f);
			if (WideButton(*FString::Printf(TEXT("%+i"), Step), 2.5f))
				Run(*FString::Printf(TEXT("POLY TEXPAN %s=%i"), Axis ? TEXT("V") : TEXT("U"), Step));
		}
		ImGui::PopID();
	}

	ImGui::SeparatorText("Rotation");
	static const struct { const char* Name; FLOAT Cosine, Sine; } Turns[] = { { "-90\xc2\xb0", 0.f, -1.f }, { "-45\xc2\xb0", 0.70711f, -0.70711f }, { "+45\xc2\xb0", 0.70711f, 0.70711f }, { "+90\xc2\xb0", 0.f, 1.f } };
	for (const auto& Turn : Turns)
	{
		if (WideButton(Turn.Name, 3.2f))
			Run(*FString::Printf(TEXT("POLY TEXMULT UU=%f VV=%f UV=%f VU=%f"), Turn.Cosine, Turn.Cosine, Turn.Sine, -Turn.Sine));
		ImGui::SameLine(0.f, 3.f);
	}
	ImGui::SameLine(0.f, Em * 0.8f);
	if (WideButton("Flip U", 4.f))
		Run(TEXT("POLY TEXMULT UU=-1 VV=1"));
	ImGui::SameLine(0.f, 3.f);
	if (WideButton("Flip V", 4.f))
		Run(TEXT("POLY TEXMULT UU=1 VV=-1"));

	ImGui::SeparatorText("Scale");
	UBOOL bApply = 0;
	static const FLOAT Scales[] = { 0.0625f, 0.125f, 0.25f, 0.5f, 1.f, 2.f, 4.f, 8.f, 16.f };
	for (const FLOAT Scale : Scales)
	{
		if (WideButton(Scale < 1.f ? *FString::Printf(TEXT("1/%i"), appRound(1.f / Scale)) : *FString::Printf(TEXT("%i"), appRound(Scale)), 2.3f))
		{
			TextureScale[0] = TextureScale[1] = Scale;
			bApply = 1;
		}
		ImGui::SameLine(0.f, 3.f);
	}
	ImGui::NewLine();
	ImGui::SetNextItemWidth(Em * 5.f);
	if (ImGui::InputFloat("U", &TextureScale[0], 0.f, 0.f, "%g") && bSameScale)
		TextureScale[1] = TextureScale[0];
	ImGui::SameLine();
	ImGui::SetNextItemWidth(Em * 5.f);
	ImGui::BeginDisabled(bSameScale);
	ImGui::InputFloat("V", &TextureScale[1], 0.f, 0.f, "%g");
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Checkbox("Same", &bSameScale) && bSameScale)
		TextureScale[1] = TextureScale[0];
	ImGui::SameLine();
	ImGui::BeginDisabled(!TextureScale[0] || !TextureScale[1]);
	bApply |= ImGui::Button("Apply");
	ImGui::EndDisabled();
	ImGui::Checkbox("Relative to what it is now", &bRelative);
	if (bApply)
		Run(*FString::Printf(TEXT("POLY TEXSCALE %sUU=%f VV=%f"), bRelative ? TEXT("RELATIVE ") : TEXT(""), 1.f / TextureScale[0], 1.f / TextureScale[1]));
}

void FMapWindows::ShowAlignment()
{
	static const struct { const char* Name; ESurfaceAlign Kind; const char* Hint; } Kinds[] =
	{
		{ "Default",	SURFACE_Default,	"As on a new brush" },
		{ "Planar",		SURFACE_Planar,		"Along the axis of the level that each surface faces most, so that neighbours fit together" },
		{ "Walls",		SURFACE_Walls,		"Planar, but never from above" },
		{ "Floor",		SURFACE_Floor,		"Planar, always from above" },
		{ "Box",		SURFACE_Box,		"In the plane of each surface, upright" },
		{ "Face",		SURFACE_Face,		"The whole texture fills each surface" },
	};
	ImGui::SeparatorText("Alignment");
	const FLOAT Em = ImGui::GetFontSize();
	INT Column = 0;
	for (const auto& Entry : Kinds)
	{
		if (Column++ % 3)
			ImGui::SameLine(0.f, 3.f);
		if (WideButton(Entry.Name, 7.f))
			Later([this, Kind = Entry.Kind] { AlignSurfaces(Kind, Tiles[0], Tiles[1]); });
		ImGui::SetItemTooltip("%s", Entry.Hint);
	}
	Label("Tiles");
	for (INT Axis = 0; Axis < 2; ++Axis)
	{
		ImGui::SetNextItemWidth(Em * 5.f);
		ImGui::InputFloat(Axis ? "V##tiles" : "U##tiles", &Tiles[Axis], 0.f, 0.f, "%g");
		ImGui::SameLine();
	}
	if (ImGui::Button("Reset the Textures"))
		Later([] { ResetSurfaces(); });
	ImGui::SetItemTooltip("Place, direction and size as on a new brush");
}

void FMapWindows::ShowLightMaps(const FSurfaceSummary& Surfaces)
{
	ImGui::SeparatorText("Light Maps");
	Label("Scale");
	if (Surfaces.Count && !ImGui::IsAnyItemActive())
		LightMapScale = Surfaces.bManyLightMaps ? 0.f : Surfaces.LightMapScale;
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.f);
	FString Shown = Surfaces.bManyLightMaps ? FString(TEXT("different")) : FString::Printf(TEXT("%g"), LightMapScale);
	FLOAT Wanted = 0.f;
	if (ImGui::BeginCombo("##lightmapscale", *Shown))
	{
		for (INT Scale = 1; Scale <= 1024; Scale *= 2)
			if (ImGui::Selectable(*FString::Printf(TEXT("%i"), Scale), !Surfaces.bManyLightMaps && LightMapScale == Scale))
				Wanted = Scale;
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("Units of the level for each texel of light. Less is sharper and takes more memory. The next build of the lighting uses it.");
	if (Wanted > 0.f)
		Later([Wanted] { SetLightMapScale(Wanted); });
	ImGui::Text("%i lights, %i light maps, %i texels", Surfaces.Lights, Surfaces.LightMaps, Surfaces.LightMapTexels);
}

void FMapWindows::ShowSurfaces()
{
	guard(FMapWindows::ShowSurfaces);
	if (Begin(WINDOW_Surfaces, "Surface Properties", 27.f, 44.f))
	{
		const FSurfaceSummary Surfaces = SumUpSurfaces();
		const FLOAT Em = ImGui::GetFontSize();
		if (!Surfaces.Count)
			ImGui::TextDisabled("No surface is selected");
		else
		{
			if (Surfaces.Material && !Surfaces.bManyMaterials)
			{
				ImGui::Image(GuiPicture(Surfaces.Material), ImVec2(Em * 3.5f, Em * 3.5f));
				ImGui::SameLine();
			}
			ImGui::BeginGroup();
			ImGui::Text("%i %s selected", Surfaces.Count, Surfaces.Count == 1 ? "surface" : "surfaces");
			ImGui::TextDisabled("%s", Surfaces.bManyMaterials ? "Different materials" : Surfaces.Material ? Surfaces.Material->GetPathName() : "No material");
			if (UMaterial* const Current = GUnrealEd->CurrentMaterial)
			{
				if (ImGui::SmallButton("Apply the current material"))
					Run(TEXT("POLY SETTEXTURE"));
				ImGui::SetItemTooltip("%s", Current->GetPathName());
			}
			ImGui::EndGroup();
		}
		ImGui::BeginDisabled(!Surfaces.Count);
		ImGui::SeparatorText("Flags");
		ShowFlags(Surfaces);
		ShowTextureTools();
		ShowAlignment();
		ShowLightMaps(Surfaces);
		ImGui::EndDisabled();
	}
	ImGui::End();
	unguard;
}
