// The engine for the modules on top of it. Headers that need a class of the scripts stand behind EngineClasses.h.
#pragma once

#ifndef ENGINE_API
	#define ENGINE_API DLL_IMPORT
#endif

#include "Core.h"
#include "NativeBinding.h"
#include "WorldLimits.h"
#include "EditorEvents.h"
#include "ActorEnums.h"
#include "CinematicTypes.h"

ENGINE_API extern FMemStack						GEngineMem;			// Emptied after each tick.
ENGINE_API extern FMemCache						GCache;
ENGINE_API extern class FTempLineBatcher*		GTempLineBatcher;	// Lines that scripts want to see.
ENGINE_API extern class FMatineeTools			GMatineeTools;
ENGINE_API extern class UGlobalTempObjects*		GGlobalTempObjects;	// Lets go of the objects of SharedObjects.h.

#include "SharedObjects.h"

// The scripts put their variables at multiples of 4 bytes, so do the classes in C++.
#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

// What the classes of the scripts are made of.
#include "RebuildOptions.h"
#include "Counters.h"
#include "Primitive.h"
#include "BspNodes.h"
#include "Polygon.h"
#include "ClipVolume.h"
#include "UnXboxData.h"
#include "RenderResource.h"
#include "TextureSource.h"
#include "RenderInterface.h"
#include "RenderDevice.h"
#include "SceneLevels.h"
#include "RenderBuffers.h"
#include "LineDrawing.h"
#include "CanvasTiles.h"
#include "Materials.h"
#include "Textures.h"
#include "Bsp.h"
#include "AnimSequence.h"
#include "Particles.h"
#include "Vibration.h"
#include "Statistics.h"

#include "EngineClasses.h"

// The game, its players and what they see it in.
#include "GameUrl.h"
#include "Level.h"
#include "InputSystem.h"
#include "Player.h"
#include "EngineBase.h"
#include "GameEngine.h"
#include "Canvas.h"
#include "HitProxies.h"
#include "Viewport.h"
#include "Client.h"
#include "UnButtonGlyphs.h"
#include "OutlineShapes.h"
#include "OutlineText.h"
#include "CameraEffects.h"

// The picture of a level.
#include "Lights.h"
#include "Occlusion.h"
#include "SceneNodes.h"
#include "DrawnActor.h"
#include "SceneHits.h"
#include "Projectors.h"

// Things that stand in it.
#include "Mesh.h"
#include "LodMesh.h"
#include "BoneTracks.h"
#include "MeshAnimation.h"
#include "SkeletalMesh.h"
#include "SkeletalImport.h"
#include "SkeletalMeshInstance.h"
#include "VertexMesh.h"
#include "ActorInlines.h"
#include "SoundSystem.h"
#include "Terrain.h"
#include "TerrainTools.h"
#include "StaticMesh.h"
#include "MatineeTools.h"
#include "FluidSurface.h"

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif
