/*=============================================================================
	OutlineText.h: Text from outlines instead of the pictures in font packages.

	The fonts of the game are small pictures of letters, which get blurred when
	they are enlarged to the size of the window. This finds the outlines in
	these pictures and draws the letters again in the size the window needs. The
	place and the size of a letter stay those of the original font, so nothing
	moves. Letters that the pictures do not have come from a TrueType font.
	Fonts.ini lists the fonts this is for.
=============================================================================*/

struct ENGINE_API FOutlineText
{
	// Draws a part of a letter. The part is in units of the font, from the corner of the letter, and the place on
	// the canvas is that of the part. Returns whether it did, else the letter is to be drawn from its picture.
	static UBOOL Draw( UCanvas* Canvas, UFont* Font, TCHAR Character, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL,
		FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FPlane Color );

	// The size of a letter that the pictures of the font do not have. Returns false for others.
	static UBOOL GetMissing( UFont* Font, TCHAR Character, FFontCharacter& Cell );
};
