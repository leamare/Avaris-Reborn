// Shows in the editor how the pawns of a scene move. The scripts do not run there, so this looks up which animations the
// triggers of the scene start, and lets a double of each pawn play them.
#pragma once

namespace CinematicPreview
{

ENGINE_API void Update(ASceneManager* Scene, FLOAT ScenePct);
ENGINE_API void Stop(ULevel* Level);		// The pawns are themselves again.

}
