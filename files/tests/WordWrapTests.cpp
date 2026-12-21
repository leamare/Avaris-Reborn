#include "Core.h"
#include "wordwrap.h"

#include <stdio.h>

static INT Failures = 0;

static void Expect( UBOOL Condition, const ANSICHAR* Message )
{
	if( !Condition )
	{
		fprintf( stderr, "FAIL: %s\n", Message );
		Failures++;
	}
}

static FLOAT CharacterWidth( WCHAR Character, UBOOL IncludeKerning )
{
	return Character == 0 ? 0.f : 10.f;
}

int main()
{
	static_assert( sizeof(INT) == 4, "INT must remain 32-bit" );
	static_assert( sizeof(DWORD) == 4, "DWORD must remain 32-bit" );
	static_assert( sizeof(QWORD) == 8, "QWORD must remain 64-bit" );
	static_assert( sizeof(WCHAR) == 2, "Word-wrap input must be UTF-16 code units" );

	WordWrap_SetOption( 0, WW_PROHIBITION );
	WordWrap_SetCallback( CharacterWidth, NULL );

	WCHAR Text[] = { 'o','n','e',' ','t','w','o',' ','t','h','r','e','e',0 };
	LPCWSTR End = NULL;
	LPCWSTR Next = WordWrap_FindNextLineW( Text, 70, &End, '\n' );
	Expect( End == Text + 6, "wrapping includes the last complete word" );
	Expect( Next == Text + 8, "wrapping skips whitespace before the next line" );

	End = NULL;
	Next = WordWrap_FindNextLineW( Text, 200, &End, '\n' );
	Expect( End == Text + 12, "an unwrapped line includes its final character" );
	Expect( Next == NULL, "an unwrapped line has no next-line pointer" );

	WCHAR Narrow[] = { 'a','b',0 };
	End = NULL;
	Next = WordWrap_FindNextLineW( Narrow, 1, &End, '\n' );
	Expect( End == Narrow, "a line narrower than one character still makes progress" );
	Expect( Next == Narrow + 1, "a narrow line resumes at the second character" );

	WCHAR Separator[] = { 'o','n','e','|','t','w','o',0 };
	End = NULL;
	Next = WordWrap_FindNextLineW( Separator, 200, &End, '|' );
	Expect( End == Separator + 2, "custom line separators end the current line" );
	Expect( Next == Separator + 4, "wrapping resumes after a custom separator" );

	TCHAR LongName[] = TEXT("GUI.STY_OnScreenKeyboardButtonPressed");
	appStrcpy(LongName, appStrstr(LongName, TEXT(".")) + 1);
	Expect(appStrcmp(LongName, TEXT("STY_OnScreenKeyboardButtonPressed")) == 0, "package-name suffix survives overlapping copy");
	Expect(appStrcmp(appItoa(255), TEXT("255")) == 0, "integer conversion supports player team IDs");
	Expect(appStrcmp(appItoa(0), TEXT("0")) == 0, "integer conversion supports zero");
	Expect(appStrcmp(appItoa(-2147483647 - 1), TEXT("-2147483648")) == 0, "integer conversion supports the minimum 32-bit value");

	if( Failures )
		return 1;
	printf( "WordWrapTests: all checks passed\n" );
	return 0;
}
