// Shared by the files of the canvas.
#pragma once

// Cuts what is before 0 and after the limit from one axis of a tile, and as much from its part of the texture.
inline void ClipToAxis(FLOAT& Start, FLOAT& Length, FLOAT& TexStart, FLOAT& TexLength, FLOAT Limit)
{
	if (Length <= 0.f)
		return;
	const FLOAT Step = TexLength / Length;
	if (Start < 0.f)
	{
		TexStart -= Start * Step;
		TexLength += Start * Step;
		Length += Start;
		Start = 0.f;
	}
	if (Length > Limit - Start)
	{
		Length = Limit - Start;
		TexLength = Length * Step;
	}
}

// Takes the next character of a text, returns whether there is one. With hot keys '&' underlines the character after
// it, and "&&" is an ordinary '&'.
inline UBOOL NextCharacter(const TCHAR*& Text, UBOOL bHotKeys, TCHAR& Character, UBOOL& bUnderlined)
{
	bUnderlined = 0;
	if (bHotKeys && *Text == '&')
		bUnderlined = *++Text != '&';
	Character = *Text;
	if (!Character)
		return 0;
	++Text;
	return 1;
}

// The place of a character in the pictures of the font. Returns whether the font has it.
inline UBOOL FindCell(UFont* Font, TCHAR Character, FFontCharacter& Cell)
{
	const INT Number = (TCHARU)Font->RemapChar(Character);
	if (!Font->Characters.IsValidIndex(Number))
		return 0;
	Cell = Font->Characters(Number);
	return 1;
}
inline UTexture* PictureOf(UFont* Font, const FFontCharacter& Cell)
{
	return Font->Textures.IsValidIndex(Cell.TextureIndex) ? Font->Textures(Cell.TextureIndex) : NULL;
}
