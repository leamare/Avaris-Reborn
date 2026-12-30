// Finds places for rectangles in a larger one, and for the light maps of all walls in textures.
#ifndef AVARIS_LIGHTMAPLAYOUT_H
#define AVARIS_LIGHTMAPLAYOUT_H

// Everything is pushed to the left. Of all places the one is taken that leaves the fewest pixels unused behind it.
class FRectanglePacker
{
public:
	FRectanglePacker(INT InWidth, INT InHeight) : Width(InWidth), Height(InHeight)	{ Filled.AddZeroed(Height); }

	void Clear()		{ appMemzero(&Filled(0), Filled.Num() * sizeof(INT)); }
	// Answers 0 if there is no room left.
	UBOOL Place(INT SizeX, INT SizeY, INT& OutX, INT& OutY);

private:
	const INT	Width, Height;
	TArray<INT>	Filled;		// how far each row is used
};

// Gives every wall that takes shadows its light map, still without any light.
void LayOutLightMaps(ULevel* Level);

#endif
