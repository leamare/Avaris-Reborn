// Breaks a text into lines that fit into a width.

#pragma once

struct FTextLine
{
	INT Start;
	INT Length;
};

// Returns the width of a character. bFollowed is set if another character of the same line follows.
typedef FLOAT (*FCharacterWidth)( UNICHAR Character, UBOOL bFollowed );

// Adds the lines of the text. A new line starts after each LineEnd and '\n'; lines of nothing but blanks are left out.
// Latin text breaks only between words, East Asian text also between characters.
ENGINE_API void BreakIntoLines( const UNICHAR* Text, FLOAT Width, UNICHAR LineEnd, FCharacterWidth CharacterWidth, TArray<FTextLine>& Lines );
