// The characters of the game as their pawn classes put them together.
#pragma once

#include "EditorTools.h"
#include <vector>

struct FCharacterLook
{
	UMesh*		Body = NULL;
	UMesh*		Head = NULL;			// Moves with the body. NULL if the body has it.
	TArray<UMaterial*>	BodySkins;	// Empty ones keep what the mesh has.
	UMaterial*	HeadSkin = NULL;		// For all parts of the head.
};

// The pawn classes that name a body, by name. Loads those of the game.
std::vector<UObject*> FindCharacters();
// FALSE if the object is no such class or its body is not there.
UBOOL GetCharacterLook(UObject* Object, FCharacterLook& Look);
