// The looks of the editor: the colours of the launcher, and its fonts.
#include "EditorWindow.h"
#include "JetBrainsMono.h"
#include "Michroma.h"
#include "TablerIcons.h"
#include "Tektur.h"

ImFont* GTitleFont = NULL;
ImFont* GCodeFont = NULL;

static ImVec4 Mix(const ImVec4& From, const ImVec4& To, FLOAT Amount)
{
	return ImVec4(From.x + (To.x - From.x) * Amount, From.y + (To.y - From.y) * Amount, From.z + (To.z - From.z) * Amount, From.w + (To.w - From.w) * Amount);
}

void SetupTheme(FLOAT Scale)
{
	ImGuiStyle& Style = ImGui::GetStyle();
	Style = ImGuiStyle();
	const ImVec4 Ground(0.035f, 0.055f, 0.055f, 1.f), Panel(0.06f, 0.085f, 0.085f, 1.f), Raised(0.1f, 0.14f, 0.138f, 1.f);
	const ImVec4 Accent(0.16f, 0.55f, 0.48f, 1.f), Bright(0.2f, 0.8f, 0.68f, 1.f), White(0.86f, 0.9f, 0.89f, 1.f), Gray(0.5f, 0.6f, 0.58f, 1.f);
	ImVec4* const Colors = Style.Colors;
	ImGui::StyleColorsDark();
	Colors[ImGuiCol_Text] = White;
	Colors[ImGuiCol_TextDisabled] = Gray;
	Colors[ImGuiCol_WindowBg] = Colors[ImGuiCol_MenuBarBg] = Panel;
	Colors[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
	Colors[ImGuiCol_PopupBg] = ImVec4(Panel.x, Panel.y, Panel.z, 0.98f);
	Colors[ImGuiCol_Border] = ImVec4(0.23f, 0.35f, 0.33f, 0.8f);
	Colors[ImGuiCol_FrameBg] = Ground;
	Colors[ImGuiCol_FrameBgHovered] = Raised;
	Colors[ImGuiCol_FrameBgActive] = Mix(Raised, Accent, 0.3f);
	Colors[ImGuiCol_TitleBg] = Colors[ImGuiCol_TitleBgCollapsed] = Ground;
	Colors[ImGuiCol_TitleBgActive] = Ground;
	Colors[ImGuiCol_ScrollbarBg] = Ground;
	Colors[ImGuiCol_ScrollbarGrab] = Mix(Raised, Gray, 0.3f);
	Colors[ImGuiCol_ScrollbarGrabHovered] = Mix(Raised, Accent, 0.6f);
	Colors[ImGuiCol_ScrollbarGrabActive] = Accent;
	Colors[ImGuiCol_CheckMark] = Colors[ImGuiCol_SliderGrabActive] = Bright;
	Colors[ImGuiCol_SliderGrab] = Accent;
	Colors[ImGuiCol_Button] = Raised;
	Colors[ImGuiCol_ButtonHovered] = Colors[ImGuiCol_HeaderHovered] = Mix(Raised, Accent, 0.6f);
	Colors[ImGuiCol_ButtonActive] = Colors[ImGuiCol_HeaderActive] = Accent;
	Colors[ImGuiCol_Header] = Mix(Raised, Accent, 0.35f);
	Colors[ImGuiCol_Separator] = Colors[ImGuiCol_Border];
	Colors[ImGuiCol_SeparatorHovered] = Colors[ImGuiCol_ResizeGripHovered] = Accent;
	Colors[ImGuiCol_SeparatorActive] = Colors[ImGuiCol_ResizeGripActive] = Bright;
	Colors[ImGuiCol_ResizeGrip] = Raised;
	Colors[ImGuiCol_Tab] = Colors[ImGuiCol_TabDimmed] = Ground;
	Colors[ImGuiCol_TabHovered] = Mix(Raised, Accent, 0.6f);
	Colors[ImGuiCol_TabSelected] = Colors[ImGuiCol_TabDimmedSelected] = Panel;
	Colors[ImGuiCol_TabSelectedOverline] = Bright;
	Colors[ImGuiCol_TabDimmedSelectedOverline] = Accent;
	Colors[ImGuiCol_DockingPreview] = ImVec4(Accent.x, Accent.y, Accent.z, 0.6f);
	Colors[ImGuiCol_DockingEmptyBg] = ImVec4(0, 0, 0, 0);		// The window has this color itself, or a picture.
	Colors[ImGuiCol_TextSelectedBg] = ImVec4(Accent.x, Accent.y, Accent.z, 0.5f);
	Colors[ImGuiCol_NavCursor] = Bright;
	Colors[ImGuiCol_TableHeaderBg] = Raised;
	Colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.f, 1.f, 1.f, 0.02f);
	Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.f, 0.f, 0.f, 0.45f);

	Style.WindowRounding = Style.PopupRounding = 5.f;
	Style.FrameRounding = Style.GrabRounding = Style.TabRounding = Style.ScrollbarRounding = 3.f;
	Style.WindowPadding = ImVec2(8, 8);
	Style.FramePadding = ImVec2(7, 4);
	Style.ItemSpacing = ImVec2(7, 5);
	Style.WindowBorderSize = Style.PopupBorderSize = 1.f;
	Style.FrameBorderSize = 1.f;
	Style.TabBarOverlineSize = 2.f;
	Style.DockingSeparatorSize = 3.f;
	Style.WindowMenuButtonPosition = ImGuiDir_None;
	Style.SeparatorTextBorderSize = 1.f;
	Style.ScaleAllSizes(Scale);
	Style.FontScaleDpi = Scale;
	Style.FontSizeBase = 15.f;

	ImFontConfig Config;
	Config.FontDataOwnedByAtlas = false;
	ImFontAtlas* const Fonts = ImGui::GetIO().Fonts;
	ImGui::GetIO().FontDefault = Fonts->AddFontFromMemoryTTF(TekturTtf, TekturTtf_len, 15.f, &Config);
	Config.MergeMode = true;
	Config.GlyphOffset = ImVec2(0.f, 2.f);
	Fonts->AddFontFromMemoryTTF(TablerIconsTtf, TablerIconsTtf_len, 15.f, &Config);
	Config.MergeMode = false;
	Config.GlyphOffset = ImVec2(0.f, 0.f);
	GTitleFont = Fonts->AddFontFromMemoryTTF(MichromaTtf, MichromaTtf_len, 15.f, &Config);
	GCodeFont = Fonts->AddFontFromMemoryTTF(JetBrainsMonoTtf, JetBrainsMonoTtf_len, 15.f, &Config);
}
