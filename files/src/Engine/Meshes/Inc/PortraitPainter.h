// Paints a still picture of a fighter: a bust with the lights of a photographer, cut to a frame of the menus.
#pragma once

// Who is painted and how. Colors are red, green and blue, 1 is full.
struct FPortraitLook
{
	const TCHAR		*Name;
	const TCHAR		*BodyMesh, *HeadMesh, *Movements, *Pose;
	FLOAT			Frame;					// Of the pose, 0 to 1.
	const TCHAR		*BodySkin, *HeadSkin;	// Colors, and in the alpha how much it shines.
	const TCHAR		*HeadGlow;				// Where the head gives light itself, or NULL.
	FLOAT			Turn, Lift;				// Degrees: from where the painter looks, to the side and from above.
	FLOAT			Size;					// Of the head, 1 is usual.
	FLOAT			MoveX, MoveY;			// Of the head on the picture, 1 is its usual height.
	FLOAT			Exposure, Shine;
	FVector			Key, Rim, Wall, Glow;
};

enum EPortraitFrame
{
	PORTRAIT_Large,							// 256x512, seen from the side.
	PORTRAIT_Tall,							// 128x256.
};

class ENGINE_API FPortraitPainter
{
public:
	// Scale times as large as the pictures of the game. Returns false if something of the fighter is missing.
	static UBOOL Paint(const FPortraitLook& Look, EPortraitFrame Frame, INT Scale, INT& Width, INT& Height, TArray<FColor>& Colors);

	// The menus show a tall picture a good deal narrower than it is painted. This makes one of 128x256 that looks right there:
	// the frame stays, and of what is inside only the middle is left.
	static void FitTall(INT& Width, INT& Height, TArray<FColor>& Colors);
};
