// Passes over the whole view, and the brightness that follows the scene.
#ifndef AVARIS_SCENELEVELS_H
#define AVARIS_SCENELEVELS_H

// Over the current view. bSpareMarked: not over what has SPARED_BY_EFFECTS in the stencil.
ENGINE_API UBOOL DrawScreenEffect(FRenderInterface* RI, const FScreenEffect& Effect, UBOOL bSpareMarked = 0, const FScreenLayer* Layers = NULL, INT NumLayers = 1);

// Stretches the brightness of the scene over that of the screen, slowly, like an eye that gets used to a place.
class ENGINE_API FSceneLevels
{
public:
	void Draw(UViewport* Viewport, FRenderInterface* RI);
	// From where on something is bright in this scene.
	FLOAT GetGlowThreshold() const { return Clamp((bShown ? (White - Black) * 0.5f : 0.5f) + 0.05f, 0.2f, 0.8f); }

private:
	void Measure(const TArray<BYTE>& Samples, const class ALevelInfo* Level);

	FLOAT Black = 0.f, White = 1.f, Average = 0.f;
	FLOAT WantedBlack = 0.f, WantedWhite = 1.f, WantedAverage = 0.f;
	DOUBLE LastTime = 0.0;
	UBOOL bShown = 0;
};
extern ENGINE_API FSceneLevels GSceneLevels;

#endif
