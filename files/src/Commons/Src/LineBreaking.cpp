// Breaks a text into lines. Where a line may end is decided by libunibreak (src/ThirdParty/libunibreak).

#include "Engine.h"
#include "LineBreaking.h"
#include <linebreak.h>
extern "C"
{
#include <eastasianwidthdef.h>
}

static UBOOL IsBlank( UNICHAR Character )
{
	return Character==' ' || Character=='\t' || Character=='\r' || Character==0x3000;
}

static UBOOL IsWide( UNICHAR Character )
{
	// Nothing below this is East Asian, the lookup is slow.
	if( Character<0x1100 )
		return 0;
	const EastAsianWidthClass Width = ub_get_char_eaw_class( Character );
	return Width==EAW_W || Width==EAW_F || Width==EAW_H;
}

// Adds the part of the paragraph without the blanks at its end.
static void AddLine( const UNICHAR* Text, INT Start, INT End, TArray<FTextLine>& Lines )
{
	while( End>Start && IsBlank(Text[End-1]) )
		End--;
	if( End>Start )
	{
		FTextLine Line = { Start, End - Start };
		Lines.AddItem( Line );
	}
}

static void BreakParagraph( const UNICHAR* Text, INT Start, INT End, FLOAT Width, FCharacterWidth CharacterWidth, TArray<FTextLine>& Lines )
{
	TArray<char> Breaks( End - Start );
	set_linebreaks_utf16( Text + Start, End - Start, "", &Breaks(0) );

	const INT First = Start;
	while( Start<End )
	{
		// The first character that does not fit. Letters drawn from outlines are not whole pixels wide.
		INT Overflow = Start;
		FLOAT Used = 0.f;
		for( ; Overflow<End; Overflow++ )
		{
			Used += CharacterWidth( Text[Overflow], Overflow+1<End );
			if( Used>Width+0.01f )
				break;
		}
		if( Overflow==End )
		{
			AddLine( Text, Start, End, Lines );
			return;
		}

		// The last place before it where the line may end, otherwise the word is cut.
		INT Next = Max( Overflow, Start+1 );
		for( INT i=Overflow; i>Start; i-- )
		{
			INT After = i;
			while( After<End && IsBlank(Text[After]) )
				After++;
			const UBOOL Between = After>i || IsBlank(Text[i-1]) || IsWide(Text[i-1]) || IsWide(Text[i]);
			if( Between && (After==End || Breaks(After-1-First)!=LINEBREAK_NOBREAK) )
			{
				Next = i;
				break;
			}
		}
		AddLine( Text, Start, Next, Lines );
		for( Start=Next; Start<End && IsBlank(Text[Start]); Start++ );
	}
}

void BreakIntoLines( const UNICHAR* Text, FLOAT Width, UNICHAR LineEnd, FCharacterWidth CharacterWidth, TArray<FTextLine>& Lines )
{
	guardSlow(BreakIntoLines);
	for( INT Start=0; Text[Start]; )
	{
		INT End = Start;
		while( Text[End] && Text[End]!=LineEnd && Text[End]!='\n' )
			End++;
		if( End>Start )
			BreakParagraph( Text, Start, End, Width, CharacterWidth, Lines );
		else if( Text[End]==LineEnd )
		{
			FTextLine Empty = { Start, 0 };
			Lines.AddItem( Empty );
		}
		Start = Text[End] ? End+1 : End;
	}
	unguardSlow;
}
