// Terrains in the editor: how they and their layers are made, and what the mouse does to them. The brushes themselves
// are in the engine, see GTerrainTools.
#pragma once

#include <functional>
#include <vector>

#include "EditorTools.h"

// GTerrainTools.CurrentLayer: 0 for the heights, 1 and more for the layers, from here on for the decorations.
enum { FIRST_DECORATION = ATerrainInfo::MAX_LAYERS + 1 };

UNREALED_API std::vector<ATerrainInfo*> FindTerrains();
// The one that is worked on. Another one takes its place if it is gone.
UNREALED_API ATerrainInfo* GetCurrentTerrain();

struct FPicturePlan
{
	FString		Package, Group, Name;
	INT			SizeX = 256, SizeY = 256;
};
// These give NULL and say why if there is something in the way.
UNREALED_API UTexture* MakeLayerPicture(const FPicturePlan& Plan, FColor Fill, FString& Problem);
// Stands at this place, with a new picture for its heights.
UNREALED_API ATerrainInfo* MakeTerrain(const FPicturePlan& Plan, const FVector& Place, _WORD Height, FString& Problem);

// A terrain is drawn only in a zone that has a ZoneInfo which allows it. This puts one there if it is missing.
UNREALED_API UBOOL IsDrawn(const ATerrainInfo* Terrain);
UNREALED_API void MakeTerrainZone(ATerrainInfo* Terrain);

// A change of anything but the pictures, as a step that can be undone.
UNREALED_API void ChangeTerrain(ATerrainInfo* Terrain, const TCHAR* StepName, const std::function<void()>& Change);
// Hills by chance. In the whole terrain they replace what is there, else they are added in the rectangle of the brush "Select".
UNREALED_API void MakeHills(ATerrainInfo* Terrain, INT Steps, FLOAT Strength, UBOOL bEverywhere);

// Remembers what the brushes can change when it is made, and adds the difference to the steps for Undo at its end.
class UNREALED_API FTerrainStroke
{
public:
	FTerrainStroke(ATerrainInfo* InTerrain, UTexture* InPicture);		// The heights or the picture of a layer.
	void Finish(const TCHAR* StepName);
private:
	struct FState
	{
		TArray<BYTE>	Texels;
		TArray<DWORD>	Visible, Turned;
		TArray<FLOAT>	Layers;
		TArray<AActor*>	Actors;
		TArray<FVector>	Places;
	};
	ATerrainInfo*	Terrain;
	UTexture*		Picture;
	FState			Before;
	void Read(FState& State) const;
};
