// Shows in the editor how the pawns of a scene move. The scripts do not run there, so this looks up which animations the
// triggers of the scene start, and lets a double of each pawn play them.
#pragma once

namespace CinematicPreview
{

void Update(ASceneManager* Scene, FLOAT ScenePct);

}
