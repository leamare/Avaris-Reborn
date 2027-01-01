// A pass over the whole view that changes what has been drawn so far.
#pragma once

enum EScreenEffect
{
	// The brightness looks up a color in Textures[0], where Textures[1] allows it. W: how much of that shows.
	SE_Remap,
	// Y copies of the picture over each other, the first one smaller by X of the height at every edge, where Textures[1]
	// allows it. W: how much of each shows.
	SE_RadialBlur,
	// What is brighter than X shines over its surroundings: Y and W scale that. Z: the same for places with alpha.
	SE_Glow,
	// Grey with the noise of Textures[0] and Textures[1] through the alpha of Textures[2]. W: how much of that shows.
	SE_Static,
	// The picture moved by the four texture modifiers in Textures, X to W: how much of each.
	SE_Blur,
	// Stretches the brightness: X becomes black, 1 / Y above it white, Z is the exponent between them.
	SE_Levels,
	// Out of focus, by the alpha of the vertices times W. Drawn in layers with a test of the depth, see FScreenLayer.
	SE_Blurred
};

// One of several rectangles over the view. What is in front of it stays as it is, behind it the effect shows by Amount, until
// the next layer. Depth is that of the depth buffer, and the layers start with the nearest one.
struct FScreenLayer
{
	float Depth, Amount;
};
const int MAX_SCREEN_LAYERS = 12;

struct FScreenEffect
{
	EScreenEffect Kind;
	class UMaterial* Textures[4] = {};
	float X = 0.f, Y = 0.f, Z = 0.f, W = 1.f;

	FScreenEffect(EScreenEffect InKind) : Kind(InKind) {}
};

// The numbers in the shaders of the renderers. Remapping has numbers of its own, because materials use it as well.
const int FIRST_SCREEN_EFFECT = 101;

inline bool IsScreenEffect(int ShaderType)
{
	return ShaderType > FIRST_SCREEN_EFFECT && ShaderType <= FIRST_SCREEN_EFFECT + SE_Blurred;
}

// These read smaller copies of the picture too.
inline bool NeedsSceneMips(int ShaderType)
{
	return ShaderType == FIRST_SCREEN_EFFECT + SE_Glow || ShaderType == FIRST_SCREEN_EFFECT + SE_Levels || ShaderType == FIRST_SCREEN_EFFECT + SE_Blurred;
}

// The picture is measured with a copy of it that is smaller than this.
const int SCENE_SAMPLES = 32;

inline int SceneSampleMip(int Width, int Height)
{
	int Mip = 0;
	while ((Width > Height ? Width : Height) >> Mip > SCENE_SAMPLES)
		++Mip;
	return Mip;
}

// The stencil mark of what some effects leave as it is.
const int SPARED_BY_EFFECTS = 0xBE;
