/*=============================================================================
	OutlinePages.h: The textures with letters and shapes that were drawn.
=============================================================================*/

#ifndef OUTLINEPAGES_H
#define OUTLINEPAGES_H

#include <vector>

struct FOutlinePages
{
	// Makes room for a picture and returns the page, INDEX_NONE if there is none until the next frame.
	// Something large gets a page of its own.
	static INT Reserve( INT Width, INT Height, INT& U, INT& V );

	// Colors has a border of one pixel around the picture, blending may ask for it.
	static void Write( INT Page, INT U, INT V, INT Width, INT Height, const FColor* Colors );

	static UMaterial* GetMaterial( INT Page );

	// To be called before something is drawn. Everything is gone when the number is another one than before.
	static INT GetGeneration();
};

// The colors of a texture of a package. Returns false if they can not be read.
ENGINE_API UBOOL ReadTexturePicture( UTexture* Texture, INT& Width, INT& Height, TArray<FColor>& Colors );

#endif
