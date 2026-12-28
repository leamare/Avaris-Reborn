/*=============================================================================
	UnButtonGlyphs.h: What prompts show for a button.

	The game draws prompts with a font of the buttons of the original
	controller. FButtonGlyph::Find decides what stands in for a character of
	that font: a picture of the gamepad or key in use, the name of a key, or
	nothing, which leaves the character. ButtonGlyphs.ini lists the pictures.
=============================================================================*/

struct ENGINE_API FButtonGlyph
{
	UTexture*	Picture;		// Drawn in the middle of the area, or behind the label if there is one.
	FString		Label;
	TCHAR		Character;		// To draw from the button font if there is neither a picture nor a label.
	FLOAT		Width, Height;	// In units of the button font.

	// What to draw for a character, or NULL if it is not of the button font or does not name a button.
	static const FButtonGlyph* Find( UFont* Font, TCHAR Character );

	// How much wider than the button what is drawn for it is.
	static FLOAT Overhang( UFont* Font, TCHAR Character );

	void Draw( UCanvas* Canvas, FLOAT X, FLOAT Y, FLOAT ScaleX, FLOAT ScaleY, FPlane Color ) const;

	// The scoreboard has materials for its buttons. Returns whether it drew a glyph instead of the material.
	static UBOOL DrawIcon( UCanvas* Canvas, UMaterial* Icon, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FPlane Color );

	static UFont*		ButtonFont;
	static UViewport*	Viewport;	// The one being drawn.
	static UBOOL		InMenu;		// Menus have their own keys, a match those the player has chosen.
};
