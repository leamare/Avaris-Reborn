// What the windows for surfaces and for many actors at once do to the map.
#pragma once

#include "EditorTools.h"

// What the selected surfaces have in common.
struct FSurfaceSummary
{
	INT			Count = 0;
	DWORD		AllFlags = 0, AnyFlags = 0;			// PF_... that all of them have, and that at least one has.
	UMaterial*	Material = NULL;					// Of the first one that has any.
	UBOOL		bManyMaterials = 0, bManyLightMaps = 0;
	FLOAT		LightMapScale = 0.f;
	INT			LightMaps = 0, LightMapTexels = 0, Lights = 0;
};
UNREALED_API FSurfaceSummary SumUpSurfaces();

enum ESurfaceAlign
{
	SURFACE_Default,			// As on a new brush.
	SURFACE_Planar,				// Straight along the axis of the level that a surface faces most.
	SURFACE_Walls,				// The same, but never from above.
	SURFACE_Floor,				// Always from above.
	SURFACE_Box,				// In the plane of each surface, upright.
	SURFACE_Face				// The whole texture fills the surface.
};
// Tiles: how often the texture is there in the same place.
UNREALED_API void AlignSurfaces(ESurfaceAlign Kind, FLOAT TilesU = 1.f, FLOAT TilesV = 1.f);
UNREALED_API void ResetSurfaces();					// The texture starts and goes on as on a new brush.
UNREALED_API void SetLightMapScale(FLOAT Scale);	// Units for each texel of light.

// Copies of the selected actors, each one a step farther than the one before. All of them are selected then.
UNREALED_API void DuplicateInSteps(INT Count, const FVector& Move, const FRotator& Turn, const FVector& Scale);
// Adds to the brightness of the selected lights, or to each that many percent of its own.
UNREALED_API void ScaleLights(FLOAT Value, UBOOL bPercent);
// The selected emitters start again.
UNREALED_API void RestartParticles();
