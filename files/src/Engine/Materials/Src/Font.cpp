// Fonts: where the characters are in their pictures and how wide a text is.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UFont);

namespace
{

// Until version 122 each picture of a font had its own list of characters.
struct FFontPage
{
	struct FCell
	{
		INT	StartU, StartV, USize, VSize;

		friend FArchive& operator<<(FArchive& Ar, FCell& Cell)
		{
			return Ar << Cell.StartU << Cell.StartV << Cell.USize << Cell.VSize;
		}
	};

	UTexture*		Texture;
	TArray<FCell>	Cells;

	friend FArchive& operator<<(FArchive& Ar, FFontPage& Page)
	{
		return Ar << Page.Texture << Page.Cells;
	}
};

void ReadPages(FArchive& Ar, UFont* Font)
{
	TArray<FFontPage> Pages;
	INT CharactersPerPage;
	Ar << Pages << CharactersPerPage;

	for (INT i = 0; i < Pages.Num(); ++i)
	{
		const INT Index = Font->Textures.AddItem(Pages(i).Texture);
		for (INT j = 0; j < Pages(i).Cells.Num(); ++j)
		{
			const FFontPage::FCell& Cell = Pages(i).Cells(j);
			const FFontCharacter Character = {Cell.StartU, Cell.StartV, Cell.USize, Cell.VSize, (BYTE)Index};
			Font->Characters.AddItem(Character);
		}
	}
}

}

UFont::UFont()
{
}

void UFont::Serialize(FArchive& Ar)
{
	guard(UFont::Serialize);

	Super::Serialize(Ar);
	if (Ar.Ver() < 122)
		ReadPages(Ar, this);
	else
		Ar << Characters << Textures;
	if (Ar.Ver() >= 119)
		Ar << Kerning;
	if (Ar.Ver() >= 69)
		Ar << CharRemap << IsRemapped;
	else
		IsRemapped = 0;

	unguardobj;
}

TCHAR UFont::RemapChar(TCHAR Character)
{
	const _WORD Code = ToUnicode(Character);
	if (IsRemapped)
	{
		const _WORD* Number = CharRemap.Find(Code);
		return Number ? (TCHAR)*Number : NULLCHARACTER;
	}
	return Code < Characters.Num() && Characters(Code).VSize ? Character : NULLCHARACTER;
}

void UFont::GetCharSize(TCHAR Character, FLOAT& Width, FLOAT& Height)
{
	Width = Height = 0.f;

	if (const FButtonGlyph* Button = FButtonGlyph::Find(this, Character))
	{
		Width = Button->Width;
		Height = Button->Height;
		return;
	}

	INT Number = (TCHARU)RemapChar(Character);
	if (!Characters.IsValidIndex(Number))
		Number = NULLCHARACTER;
	if (!Characters.IsValidIndex(Number))
		return;

	// Text from outlines has widths with fractions.
	FFontCharacter Cell = Characters(Number);
	Width = Cell.USize;
	FOutlineText::GetCell(this, Character, Cell, Width);
	Height = Cell.VSize;
}

// The space between characters is counted for all but the first and the last one, as the menus expect.
void UFont::StrLen(const TCHAR* Text, FLOAT& Width, FLOAT& Height, FLOAT ScaleX, FLOAT ScaleY, INT SpaceX)
{
	Width = Height = 0.f;
	for (UBOOL bFirst = 1; *Text; ++Text, bFirst = 0)
	{
		const FLetterPage Page(Text);
		FLOAT CharWidth, CharHeight;
		GetCharSize(*Text, CharWidth, CharHeight);
		if (!bFirst && Text[1])
			CharWidth += SpaceX + Kerning;
		Width += CharWidth * ScaleX;
		Height = Max(Height, CharHeight * ScaleY);
	}
}
