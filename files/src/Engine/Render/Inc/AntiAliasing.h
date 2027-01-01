// The values of the AntiAliasing setting, the same in all renderers.
#pragma once

enum EAntiAliasing
{
	AA_Off,
	AA_FXAA,
	AA_SSAA,		// Twice the width and height.
	AA_MSAA2,
	AA_MSAA4,
	AA_MSAA8,
	AA_Count
};

// How many samples a pixel of the scene gets.
inline int MultisampleCount(int AntiAliasing)
{
	return AntiAliasing >= AA_MSAA2 ? 2 << (AntiAliasing - AA_MSAA2) : 1;
}

// The amount to use where Supported has the bits of the possible ones: not more than asked for, if there is a choice.
// Without any the scene gets FXAA.
inline int SupportedAntiAliasing(int AntiAliasing, unsigned Supported)
{
	if (AntiAliasing < AA_MSAA2)
		return AntiAliasing;
	for (int Mode = AntiAliasing; Mode >= AA_MSAA2; --Mode)
		if (Supported & unsigned(MultisampleCount(Mode)))
			return Mode;
	for (int Mode = AntiAliasing; Mode < AA_Count; ++Mode)
		if (Supported & unsigned(MultisampleCount(Mode)))
			return Mode;
	return AA_FXAA;
}
