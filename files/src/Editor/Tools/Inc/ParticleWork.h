// Emitters of particles and their layers: making, changing and saving them.
#pragma once

#include <vector>

#include "EditorTools.h"

// What a new layer begins with.
struct FNewLayer
{
	enum EShape { SHAPE_Point, SHAPE_Box, SHAPE_Sphere, SHAPE_Floor, SHAPE_Wall };
	enum EDirection { DIRECTION_Up, DIRECTION_Ahead, DIRECTION_Down };
	enum ESpread { SPREAD_None, SPREAD_Some, SPREAD_All };

	UClass*			Kind = NULL;			// A class of UParticleEmitter.
	FString			Name;
	UMaterial*		Texture = NULL;
	UStaticMesh*	Mesh = NULL;
	UBOOL			bFadeIn = 0, bFadeOut = 0;
	INT				Shape = SHAPE_Point;
	FLOAT			Extent = 25.f;
	FLOAT			Speed = 0.f;
	INT				Direction = DIRECTION_Up, Spread = SPREAD_None;
	INT				Count = 20;
	FLOAT			Size = 1.f;				// In parts of the usual size.
	UBOOL			bTurned = 0;			// Each particle begins with another angle.
	FRange			Turns = FRange(0.f, 0.f);	// In a second.
	FLOAT			Lifetime = 4.f;
	UBOOL			bRespawn = 1, bBurst = 0;
	FLOAT			Gravity = 0.f;
	UBOOL			bCollide = 0;
	FLOAT			BeamNoise = 0.f, BeamLength = 500.f;
};

UNREALED_API std::vector<AEmitter*> FindEmitters();
UNREALED_API std::vector<UClass*> FindLayerClasses();
// Takes empty places out of the list and gives each layer a name.
UNREALED_API void PrepareLayers(AEmitter* Emitter);

// Steps for Undo. Those that make a layer give it back.
UNREALED_API AEmitter* AddEmitter();			// In front of the camera of the last view.
UNREALED_API UParticleEmitter* AddLayer(AEmitter* Emitter, const FNewLayer& Wanted);
UNREALED_API UParticleEmitter* CopyLayer(AEmitter* Emitter, UParticleEmitter* Layer);
UNREALED_API void DeleteLayer(AEmitter* Emitter, UParticleEmitter* Layer);
UNREALED_API void MoveLayer(AEmitter* Emitter, UParticleEmitter* Layer, INT Direction);
UNREALED_API void RenameLayer(UParticleEmitter* Layer, const TCHAR* Name);

// Actors that were duplicated have the same layers together.
UNREALED_API INT CountUsers(const UParticleEmitter* Layer);
UNREALED_API void SeparateLayers(AEmitter* Emitter);

// Files with one layer as text. Problem says why there is none.
UNREALED_API UBOOL SaveLayer(UParticleEmitter* Layer, const TCHAR* Path);
UNREALED_API UParticleEmitter* LoadLayer(AEmitter* Emitter, const TCHAR* Path, FString& Problem);
// A class with these layers as its defaults. Gives the file, or nothing if it cannot be written. Problem can also tell
// of things that only the map has.
UNREALED_API FString ExportEmitter(AEmitter* Emitter, const TCHAR* Package, const TCHAR* Class, UBOOL bAutoDestroy, FString& Problem);
