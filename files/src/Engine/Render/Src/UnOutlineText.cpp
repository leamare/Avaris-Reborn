/*=============================================================================
	UnOutlineText.cpp: Text from outlines instead of the pictures in font packages.
=============================================================================*/

#include "Engine.h"
#include "OutlineFont.h"
#include "OutlinePages.h"
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

static const TCHAR* FontConfig = TEXT("Fonts.ini");

/*-----------------------------------------------------------------------------
	Fonts.
-----------------------------------------------------------------------------*/

struct FPictureSize
{
	INT X, Y;
};

// What is connected in a texture.
struct FPictureParts
{
	struct FPart
	{
		INT		MinX, MinY, MaxX, MaxY;
		DWORD	Ink;
	};
	std::vector<INT>	Numbers;	// Of the part each pixel belongs to, INDEX_NONE for empty ones.
	std::vector<FPart>	Parts;
};

// A size of the pictures.
struct FPictureFont
{
	FString								Name;
	UFont*								Font;			// Checked before use, a level change may unload it.
	std::vector<std::vector<BYTE>>		Alpha;			// Of the textures.
	std::vector<FPictureSize>			Sizes;
	FColor								Color;
	FLOAT								Capital, Line;	// How high capitals are, and where the text stands in the cell.
	INT									CellHeight;
	std::vector<std::shared_ptr<FPictureParts>>	Parts;	// Of the textures, made when a letter is traced.
};

// Several sizes of the same letters.
struct FFontFamily
{
	FTrueTypeFont						Traced;			// Made from the pictures.
	TArray<BYTE>						TracedFile;
	FTrueTypeFont						TrueType;		// For the letters the pictures do not have.
	TArray<BYTE>						TrueTypeFile;
	FLOAT								BoldX, BoldY, Width;
	std::shared_ptr<FFontFamily>		Next;			// For what neither has.
};

struct FTextFont
{
	std::shared_ptr<FPictureFont>		Pictures;
	std::shared_ptr<FFontFamily>		Family;
	const FFontFamily*					First = NULL;	// The one for the alphabet of the language, NULL until it is looked for.
	std::map<INT,FOutline>				Outlines;		// In units of this font, on the line of the text.
	FLOAT								Tracking = 0.f;	// What letters get in addition, for texts as long as with the pictures.
	FLOAT								Widths[512];	// Below 0 if not known yet. See GetLetterNumber.
};

// A letter in the texture.
struct FDrawnLetter
{
	INT		Page;			// INDEX_NONE for one that shows nothing.
	INT		U, V, UL, VL;
	INT		Left, Top;		// Of the picture from the origin, in pixels.
};

static UBOOL Enabled = 1;	// The setting of the client that drew last.

// Not a global object: it takes memory when it is made, and the engine has none while its library is loaded.
static std::unordered_map<QWORD,FDrawnLetter>& GetLetters()
{
	static std::unordered_map<QWORD,FDrawnLetter> Letters;
	return Letters;
}

// What the pictures show for a character, whatever the language is. Those from 128 to 159 have other codes in Unicode.
static INT GetPictureCode( TCHAR Character )
{
	static const _WORD Codes[32] =
	{
		0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
		0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178
	};
	const INT Code = (TCHARU)Character;
	return Code >= 128 && Code < 160 ? Codes[Code - 128] : Code;
}

// Those of another alphabet, which the chat may have, begin at 256.
static INT GetLetterNumber( TCHAR Character )
{
	return (TCHARU)Character + (appLetterPage() == appCodePage() ? 0 : 256);
}

static const FFontCharacter* FindPicture( UFont* Font, INT Code )
{
	if( Code >= Font->Characters.Num() )
		return NULL;
	const FFontCharacter& Cell = Font->Characters(Code);
	return Cell.VSize > 0 && Font->Textures.IsValidIndex( Cell.TextureIndex ) && Font->Textures(Cell.TextureIndex) ? &Cell : NULL;
}

// The picture of a letter of a text, which has the letters of its language.
static const FFontCharacter* FindCell( UFont* Font, TCHAR Character )
{
	const INT Code = (TCHARU)Character;
	return Code < 128 || appLetterToUnicode( Character ) == GetPictureCode( Character ) ? FindPicture( Font, Code ) : NULL;
}

static std::shared_ptr<FPictureParts> FindParts( const std::vector<BYTE>& Alpha, FPictureSize Size )
{
	guard(FindParts);

	auto Result = std::make_shared<FPictureParts>();
	Result->Numbers.assign( Alpha.size(), INDEX_NONE );
	std::vector<INT> Open;
	for( INT Start=0; Start<(INT)Alpha.size(); Start++ )
	{
		if( !Alpha[Start] || Result->Numbers[Start] != INDEX_NONE )
			continue;
		const INT Number = (INT)Result->Parts.size();
		FPictureParts::FPart Part = { Size.X, Size.Y, 0, 0, 0 };
		Result->Numbers[Start] = Number;
		Open.push_back( Start );
		while( !Open.empty() )
		{
			const INT X = Open.back() % Size.X, Y = Open.back() / Size.X;
			Part.Ink += Alpha[Open.back()];
			Open.pop_back();
			Part.MinX = ::Min( Part.MinX, X );
			Part.MinY = ::Min( Part.MinY, Y );
			Part.MaxX = ::Max( Part.MaxX, X );
			Part.MaxY = ::Max( Part.MaxY, Y );
			for( INT NextY=::Max( Y - 1, 0 ); NextY<=::Min( Y + 1, Size.Y - 1 ); NextY++ )
				for( INT NextX=::Max( X - 1, 0 ); NextX<=::Min( X + 1, Size.X - 1 ); NextX++ )
				{
					const INT Next = NextY * Size.X + NextX;
					if( Alpha[Next] && Result->Numbers[Next] == INDEX_NONE )
					{
						Result->Numbers[Next] = Number;
						Open.push_back( Next );
					}
				}
		}
		Result->Parts.push_back( Part );
	}
	return Result;

	unguard;
}

//
// The outline of a letter in pixels, from the corner of its cell. Letters reach a little out of their cells, and those of
// their neighbours into them.
//
static FOutline Trace( FPictureFont& Pictures, const FFontCharacter& Cell )
{
	guard(Trace);

	const INT Reach = 3;
	const FPictureSize Size = Pictures.Sizes[Cell.TextureIndex];
	const std::vector<BYTE>& Alpha = Pictures.Alpha[Cell.TextureIndex];
	if( Cell.USize <= 0 || Cell.VSize <= 0 || Cell.USize > Size.X || Cell.VSize > Size.Y || Cell.StartU < 0 || Cell.StartV < 0 )
		return FOutline();
	std::shared_ptr<FPictureParts>& Parts = Pictures.Parts[Cell.TextureIndex];
	if( !Parts )
		Parts = FindParts( Alpha, Size );

	const INT Width = Cell.USize + 2 * Reach, Height = Cell.VSize + 2 * Reach;
	const auto GetPixel = [&]( INT X, INT Y )
	{
		X += Cell.StartU - Reach;
		Y += Cell.StartV - Reach;
		return X >= 0 && Y >= 0 && X < Size.X && Y < Size.Y ? Y * Size.X + X : INDEX_NONE;
	};
	struct FInside
	{
		INT		MinX = MAXINT, MaxX = -1;
		DWORD	Ink = 0;
	};
	std::map<INT,FInside> Insides;
	for( INT Y=Reach; Y<Height-Reach; Y++ )
		for( INT X=Reach; X<Width-Reach; X++ )
		{
			const INT Pixel = GetPixel( X, Y );
			if( Pixel == INDEX_NONE || !Alpha[Pixel] )
				continue;
			FInside& Inside = Insides[Parts->Numbers[Pixel]];
			Inside.MinX = ::Min( Inside.MinX, X );
			Inside.MaxX = ::Max( Inside.MaxX, X );
			Inside.Ink += Alpha[Pixel];
		}

	// Each part belongs to the letter or to a neighbour. Those of letters that touch are divided between the cells.
	enum { PART_Other, PART_Own, PART_Shared };
	std::map<INT,INT> Kinds;
	for( const auto& Inside : Insides )
	{
		const FPictureParts::FPart& Part = Parts->Parts[Inside.first];
		const FLOAT Share = (FLOAT)Inside.second.Ink / Part.Ink;
		const UBOOL IsNear = Part.MinX >= Cell.StartU - Reach && Part.MaxX < Cell.StartU + Cell.USize + Reach &&
			Part.MinY >= Cell.StartV - Reach && Part.MaxY < Cell.StartV + Cell.VSize + Reach;
		const UBOOL IsAtSide = Inside.second.MaxX < 2 * Reach || Inside.second.MinX >= Width - 2 * Reach;
		Kinds[Inside.first] = Share >= 0.75f && IsNear ? PART_Own : Share <= 0.25f && IsAtSide ? PART_Other : PART_Shared;
	}
	std::vector<BYTE> Letter( Width * Height, 0 );
	for( INT Y=0; Y<Height; Y++ )
		for( INT X=0; X<Width; X++ )
		{
			const INT Pixel = GetPixel( X, Y );
			if( Pixel == INDEX_NONE || !Alpha[Pixel] )
				continue;
			const auto Kind = Kinds.find( Parts->Numbers[Pixel] );
			if( Kind == Kinds.end() || Kind->second == PART_Other )
				continue;
			const UBOOL IsInside = X >= Reach - 1 && X <= Width - Reach && Y >= Reach && Y < Height - Reach;
			if( Kind->second == PART_Own || IsInside )
				Letter[Y * Width + X] = Alpha[Pixel];
		}
	FOutline Outline = TraceOutline( &Letter[0], Width, Width, Height );
	Outline.Transform( 1.f, 1.f, -Reach, -Reach );
	return Outline;

	unguard;
}

static std::shared_ptr<FPictureFont> LoadPictures( const TCHAR* Name )
{
	guard(LoadPictures);

	static std::map<std::string,std::shared_ptr<FPictureFont>> Known;
	std::string Key = Name;
	for( char& Letter : Key )
		Letter = appToUpper( Letter );
	auto Found = Known.find( Key );
	if( Found != Known.end() )
		return Found->second;

	std::shared_ptr<FPictureFont>& Result = Known[Key];
	UFont* Font = Cast<UFont>( UObject::StaticLoadObject( UFont::StaticClass(), NULL, Name, NULL, LOAD_NoWarn | LOAD_Quiet, NULL ) );
	if( !Font || Font->IsRemapped )
	{
		debugf( NAME_Warning, TEXT("Fonts.ini: %s can not be drawn from outlines"), Name );
		return Result;
	}
	Font->AddToRoot();

	auto Pictures = std::make_shared<FPictureFont>();
	Pictures->Name = Name;
	Pictures->Font = Font;
	DWORD Sum[3] = { 0, 0, 0 }, Count = 0;
	for( INT i=0; i<Font->Textures.Num(); i++ )
	{
		Pictures->Alpha.emplace_back();
		Pictures->Sizes.push_back( FPictureSize{ 0, 0 } );
		Pictures->Parts.emplace_back();
		if( !Font->Textures(i) || !Font->Textures(i)->Mips.Num() )
			continue;
		INT Width, Height;
		TArray<FColor> Colors;
		if( !ReadTexturePicture( Font->Textures(i), Width, Height, Colors ) )
		{
			debugf( NAME_Warning, TEXT("Fonts.ini: %s has a texture that can not be read"), Name );
			return Result;
		}
		Pictures->Sizes[i] = FPictureSize{ Width, Height };
		Pictures->Alpha[i].resize( Width * Height );
		for( INT Pixel=0; Pixel<Width*Height; Pixel++ )
		{
			const FColor& Color = Colors(Pixel);
			Pictures->Alpha[i][Pixel] = Color.A;
			if( Color.A > 200 )
			{
				Sum[0] += Color.R;
				Sum[1] += Color.G;
				Sum[2] += Color.B;
				Count++;
			}
		}
	}

	// Every font has digits, and this one stands on the line without a curve.
	const FFontCharacter* Cell = Count ? FindCell( Font, '1' ) : NULL;
	const FOutline One = Cell && Cell->TextureIndex < (INT)Pictures->Sizes.size() ? Trace( *Pictures, *Cell ) : FOutline();
	if( One.IsEmpty() )
	{
		debugf( NAME_Warning, TEXT("Fonts.ini: %s has no digits"), Name );
		return Result;
	}
	FLOAT MinX, MinY, MaxX, MaxY;
	One.GetBounds( MinX, MinY, MaxX, MaxY );
	Pictures->Capital = MaxY - MinY;
	Pictures->Line = MaxY;
	Pictures->CellHeight = Cell->VSize;
	Pictures->Color = FColor( Sum[0] / Count, Sum[1] / Count, Sum[2] / Count );
	Result = Pictures;
	return Result;

	unguard;
}

// What is no number counts as missing.
static FLOAT ReadLimited( const TCHAR* Section, const TCHAR* Key, FLOAT Default, FLOAT Low, FLOAT High )
{
	FLOAT Value = Default;
	GConfig->GetFloat( Section, Key, Value, FontConfig );
	return Value >= Low ? ::Min( Value, High ) : Value < Low ? Low : Default;
}

//
// Makes a TrueType font from the pictures of the game. The space beside the letters is that of the other font, since the
// cells of the pictures only know whole pixels.
//
static void MakeTrueType( const FString& Fonts, const TCHAR* Name, DWORD Revision, const FFontFamily& Family, TArray<BYTE>& File )
{
	guard(MakeTrueType);

	std::vector<std::shared_ptr<FPictureFont>> Sources;
	for( FString Left=Fonts, Font, Rest; Left.Len(); Left=Rest )
	{
		Rest.Empty();
		if( !Left.Split( TEXT(","), &Font, &Rest ) )
			Font = Left;
		if( Font.Len() )
			if( auto Pictures = LoadPictures( *Font ) )
				Sources.push_back( Pictures );
	}

	std::vector<FOutlineLetter> Letters;
	for( INT Code=33; Code<256; Code++ )
		for( const auto& Source : Sources )
		{
			const FFontCharacter* Cell = GetPictureCode( Code ) ? FindPicture( Source->Font, Code ) : NULL;
			if( !Cell || Cell->TextureIndex >= (INT)Source->Sizes.size() )
				continue;
			FOutlineLetter Letter;
			Letter.Character = GetPictureCode( Code );
			Letter.Outline = Trace( *Source, *Cell );
			if( Letter.Outline.IsEmpty() )
				continue;
			// The pictures cut some letters off, and round the sides of others to different pixels.
			if( Letter.Character < 128 && strchr( "AHIMOTUVWXY08ovwx", Letter.Character ) )
				BalanceOutline( Letter.Outline, false );
			else if( Letter.Character < 128 && strchr( "NSZsz", Letter.Character ) )
				BalanceOutline( Letter.Outline, true );
			if( Letter.Character < 128 && strchr( "AKVWXYkvwxy", Letter.Character ) )
				SharpenSlants( Letter.Outline, Source->Capital * 0.25f );
			if( Letter.Character < 128 && strchr( "aegs", Letter.Character ) )
				ThickenBars( Letter.Outline, Source->Capital * 0.155f );
			const FLOAT Scale = 1.f / Source->Capital;
			Letter.Outline.Transform( Scale, Scale, 0.f, -Source->Line * Scale );
			FLOAT MinX, MinY, MaxX, MaxY, OtherMinX, OtherMaxX, Advance;
			Letter.Outline.GetBounds( MinX, MinY, MaxX, MaxY );
			FLOAT Before = MinX, After = Cell->USize * Scale - MaxX;
			FOutline Other;
			if( Family.TrueType.GetOutline( Letter.Character, Other, Advance ) && !Other.IsEmpty() )
			{
				Other.GetBounds( OtherMinX, MinY, OtherMaxX, MaxY );
				Before = OtherMinX;
				After = Advance - OtherMaxX;
			}
			Letter.Outline.Transform( 1.f, 1.f, Before - MinX, 0.f );
			Letter.Advance = Before + MaxX - MinX + After;
			Letters.push_back( Letter );
			break;
		}
	std::sort( Letters.begin(), Letters.end(), []( const FOutlineLetter& A, const FOutlineLetter& B ) { return A.Character < B.Character; } );

	File.Empty();
	if( Letters.empty() )
		return;
	const std::vector<uint8_t> Bytes = SaveTrueType( Letters, TCHAR_TO_ANSI(Name), Revision );
	File.Add( Bytes.size() );
	appMemcpy( &File(0), &Bytes[0], Bytes.size() );

	unguard;
}

static UBOOL LoadTrueType( const TCHAR* Name, FTrueTypeFont& Font, TArray<BYTE>& File )
{
	return GFileManager->FileSize( Name ) > 0 && appLoadFileToArray( File, Name ) && File.Num() && Font.Load( &File(0), File.Num() );
}

static std::shared_ptr<FFontFamily> LoadFamily( const TCHAR* Name )
{
	guard(LoadFamily);

	static std::map<std::string,std::shared_ptr<FFontFamily>> Known;
	std::shared_ptr<FFontFamily>& Result = Known[Name];
	if( Result )
		return Result;
	Result = std::make_shared<FFontFamily>();

	Result->BoldX = ReadLimited( Name, TEXT("BoldX"), 0.f, -1.f, 1.f );
	Result->BoldY = ReadLimited( Name, TEXT("BoldY"), 0.f, -1.f, 1.f );
	Result->Width = ReadLimited( Name, TEXT("Width"), 1.f, 0.1f, 10.f );
	FString Fonts, Other;
	if( GConfig->GetString( Name, TEXT("TrueType"), Other, FontConfig ) && Other.Len() && !LoadTrueType( *Other, Result->TrueType, Result->TrueTypeFile ) )
		debugf( NAME_Warning, TEXT("Fonts.ini: the font %s can not be read"), *Other );

	FString Next;
	if( GConfig->GetString( Name, TEXT("Next"), Next, FontConfig ) && Next.Len() )
		Result->Next = LoadFamily( *Next );

	// Made once and kept beside the other files, until the settings or the way to make it change.
	if( GConfig->GetString( Name, TEXT("Traced"), Fonts, FontConfig ) && Fonts.Len() )
	{
		const INT Version = 4;
		const FString File = FString::Printf( TEXT("%s.ttf"), Name );
		const DWORD Revision = appStrCrcCaps( *FString::Printf( TEXT("%i|%s|%s"), Version, *Fonts, *Other ) );
		if( !LoadTrueType( *File, Result->Traced, Result->TracedFile ) || Result->Traced.GetRevision() != Revision )
		{
			MakeTrueType( Fonts, Name, Revision, *Result, Result->TracedFile );
			if( !Result->TracedFile.Num() || !Result->Traced.Load( &Result->TracedFile(0), Result->TracedFile.Num() ) )
				debugf( NAME_Warning, TEXT("Fonts.ini: no font can be made from the pictures of %s"), Name );
			else if( appSaveArrayToFile( Result->TracedFile, *File ) )
				debugf( NAME_Init, TEXT("Made the font %s from the pictures of the game"), *File );
			else
				debugf( NAME_Warning, TEXT("%s can not be written, so the font is made again at the next start"), *File );
		}
	}
	return Result;

	unguard;
}

//
// The outline of a letter in units of the font, from where it begins on the line of the text. Returns its width.
//
static FLOAT GetOutline( const FTextFont& Font, TCHAR Character, FOutline& Outline )
{
	guard(GetOutline);

	const FLOAT Capital = Font.Pictures->Capital;
	const INT Code = appLetterToUnicode( Character );
	FLOAT Advance = 0.f;
	if( !Code )
		return 0.f;
	const FFontFamily* First = Font.First ? Font.First : Font.Family.get();
	for( const FFontFamily *Family = First, *Next; Family; Family = Next )
	{
		// After the first one all the others in their order.
		Next = Family == First ? Font.Family.get() : Family->Next.get();
		if( Next == First )
			Next = First->Next.get();
		if( Family->Traced.GetOutline( Code, Outline, Advance ) )
		{
			Outline.Transform( Capital, Capital, 0.f, 0.f );
			return Advance * Capital;
		}
		if( Family->TrueType.GetOutline( Code, Outline, Advance ) )
		{
			if( Family->BoldX != 0.f || Family->BoldY != 0.f )
				Outline.Embolden( Family->BoldX, Family->BoldY );
			Outline.Transform( Capital * Family->Width, Capital, 0.f, 0.f );
			return Advance * Capital * Family->Width;
		}
	}
	return 0.f;

	unguard;
}

static UBOOL HasLetter( const FFontFamily& Family, INT Code )
{
	FOutline Outline;
	FLOAT Advance;
	return Family.Traced.GetOutline( Code, Outline, Advance ) || Family.TrueType.GetOutline( Code, Outline, Advance );
}

//
// Texts of a language whose alphabet the font does not have are drawn from the next one that has it, with their digits and
// all other letters, so that one text never has two fonts.
//
static void SetFirst( FTextFont& Font )
{
	guard(SetFirst);

	INT Most = -1;
	for( const FFontFamily* Family = Font.Family.get(); Family; Family = Family->Next.get() )
	{
		INT Count = 0;
		for( INT Character=0xC0; Character<256; Character++ )
		{
			const INT Code = appLetterToUnicode( Character );
			Count += Code && HasLetter( *Family, Code );
		}
		if( Count > Most + (Most >= 0 ? 16 : 0) )
		{
			Most = Count;
			Font.First = Family;
		}
	}

	unguard;
}

static void SetWidths( FTextFont& Font )
{
	guard(SetWidths);

	// Also when the first text has a letter of another alphabet.
	const INT Page = appSetLetterPage( 0 );
	// Other letters may be narrower than the pictures, they keep the space of the own ones.
	Font.First = Font.Family.get();
	FLOAT Cells = 0.f, Letters = 0.f;
	INT Count = 0;
	FOutline Outline;
	for( INT Code=0; Code<256; Code++ )
	{
		Font.Widths[Code] = -1.f;
		const FFontCharacter* Cell = FindCell( Font.Pictures->Font, Code );
		const UBOOL IsPlain = (Code >= '0' && Code <= '9') || (Code >= 'A' && Code <= 'Z') || (Code >= 'a' && Code <= 'z');
		const FLOAT Width = Cell && IsPlain ? GetOutline( Font, Code, Outline ) : 0.f;
		if( Width > 0.f )
		{
			Cells += Cell->USize;
			Letters += Width;
			Count++;
		}
	}
	if( Count )
		Font.Tracking = (Cells - Letters) / Count;
	SetFirst( Font );
	appSetLetterPage( Page );
	std::fill( std::begin( Font.Widths ), std::end( Font.Widths ), -1.f );

	unguard;
}

// NULL if the font is to be drawn from its pictures.
static FTextFont* FindFont( UFont* Font )
{
	guard(FindFont);

	static std::unordered_map<UFont*,std::unique_ptr<FTextFont>> Fonts;
	static UFont* LastOther = NULL;
	static QWORD LastTicks = 0;
	static INT CodePage = 0;
	if( CodePage != appCodePage() )
	{
		// The same characters are other letters now.
		CodePage = appCodePage();
		GetLetters().clear();
		for( auto& Known : Fonts )
			if( Known.second )
			{
				Known.second->Outlines.clear();
				SetWidths( *Known.second );
			}
	}
	// The pictures only have western letters.
	if( !Font || GIsEditor || (!Enabled && CodePage == 1252 && appLetterPage() == 1252) || (Font == LastOther && LastTicks == GTicks) )
		return NULL;
	auto Found = Fonts.find( Font );
	if( Found == Fonts.end() )
	{
		std::unique_ptr<FTextFont>& New = Fonts[Font];
		FString Family;
		// Fonts without a line in the file may be unloaded, and another one get their address, so ask again in the next frame.
		if( !GConfig->GetString( TEXT("Fonts"), Font->GetPathName(), Family, FontConfig ) || !Family.Len() )
		{
			Fonts.erase( Font );
			LastOther = Font;
			LastTicks = GTicks;
			return NULL;
		}
		if( auto Pictures = LoadPictures( Font->GetPathName() ) )
		{
			New = std::make_unique<FTextFont>();
			New->Pictures = Pictures;
			New->Family = LoadFamily( *Family );
			SetWidths( *New );
		}
		return New.get();
	}
	return Found->second.get();

	unguard;
}

static const FOutline& FindOutline( FTextFont& Font, TCHAR Character )
{
	guard(FindOutline);

	const auto Known = Font.Outlines.find( GetLetterNumber( Character ) );
	if( Known != Font.Outlines.end() )
		return Known->second;
	FOutline& Outline = Font.Outlines[GetLetterNumber( Character )];
	GetOutline( Font, Character, Outline );
	Outline.Transform( 1.f, 1.f, Font.Tracking / 2.f, 0.f );
	return Outline;

	unguard;
}

// In units of the font. The space keeps the width it has in the pictures.
static FLOAT GetWidth( FTextFont& Font, TCHAR Character )
{
	FLOAT& Width = Font.Widths[GetLetterNumber( Character )];
	if( Width < 0.f )
	{
		FOutline Outline;
		const FFontCharacter* Cell = FindCell( Font.Pictures->Font, Character );
		Width = (TCHARU)Character > ' ' ? GetOutline( Font, Character, Outline ) : 0.f;
		if( Width > 0.f )
			Width = ::Max( Width + Font.Tracking, 0.f );
		else if( Cell )
			Width = Cell->USize;
	}
	return Width;
}

UBOOL FOutlineText::GetCell( UFont* Font, TCHAR Character, FFontCharacter& Cell, FLOAT& Width )
{
	guard(FOutlineText::GetCell);

	Width = Cell.USize;
	if( !Font || Font->IsRemapped )
		return 0;
	FTextFont* Text = FindFont( Font );
	if( !Text )
		return 0;
	const FLOAT Own = GetWidth( *Text, Character );
	if( Own <= 0.f )
		return 0;
	Width = Own;
	if( !FindCell( Font, Character ) )
	{
		Cell.StartU = Cell.StartV = Cell.TextureIndex = 0;
		Cell.USize = appCeil( Own );
		Cell.VSize = Text->Pictures->CellHeight;
	}
	return 1;

	unguard;
}

//
// Draws a letter into one of the textures. NULL if there is no room until the next frame.
//
static const FDrawnLetter* FindLetter( FTextFont& Font, TCHAR Character, FLOAT ScaleX, INT Capital, INT WidthKey, INT Phase )
{
	guard(FindLetter);

	static std::unordered_map<FTextFont*,INT> Numbers;
	const INT Number = Numbers.emplace( &Font, (INT)Numbers.size() ).first->second;
	const QWORD Key = (QWORD)Number << 44 | (QWORD)WidthKey << 24 | (QWORD)Capital << 12 | (QWORD)Phase << 9 | GetLetterNumber( Character );
	std::unordered_map<QWORD,FDrawnLetter>& Letters = GetLetters();
	auto Known = Letters.find( Key );
	if( Known != Letters.end() )
		return &Known->second;

	FDrawnLetter Letter = { INDEX_NONE, 0, 0, 0, 0, 0, 0 };
	FOutline Outline = FindOutline( Font, Character );
	if( !Outline.IsEmpty() )
	{
		Outline.Transform( ScaleX, Capital / Font.Pictures->Capital, Phase / 4.f, 0.f );
		SnapBars( Outline );
		FLOAT MinX, MinY, MaxX, MaxY;
		Outline.GetBounds( MinX, MinY, MaxX, MaxY );
		Letter.Left = appFloor( MinX );
		Letter.Top = appFloor( MinY );
		Letter.UL = appCeil( MaxX ) - Letter.Left;
		Letter.VL = appCeil( MaxY ) - Letter.Top;
		if( Letter.UL > 0 && Letter.VL > 0 )
		{
			Letter.Page = FOutlinePages::Reserve( Letter.UL, Letter.VL, Letter.U, Letter.V );
			if( Letter.Page == INDEX_NONE )
				return NULL;
			Outline.Transform( 1.f, 1.f, -Letter.Left, -Letter.Top );
			std::vector<BYTE> Alpha( Letter.UL * Letter.VL, 0 );
			DrawOutline( Outline, &Alpha[0], Letter.UL, Letter.UL, Letter.VL );
			FColor Color = Font.Pictures->Color;
			Color.A = 0;
			std::vector<FColor> Colors( (Letter.UL + 2) * (Letter.VL + 2), Color );
			for( INT Y=0; Y<Letter.VL; Y++ )
				for( INT X=0; X<Letter.UL; X++ )
					Colors[(Y + 1) * (Letter.UL + 2) + X + 1].A = Alpha[Y * Letter.UL + X];
			FOutlinePages::Write( Letter.Page, Letter.U, Letter.V, Letter.UL, Letter.VL, &Colors[0] );
		}
	}
	return &Letters.emplace( Key, Letter ).first->second;

	unguard;
}

UBOOL FOutlineText::Draw( UCanvas* Canvas, UFont* Font, TCHAR Character, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL,
	FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FPlane Color )
{
	guard(FOutlineText::Draw);

	if( Canvas->Viewport )
		Enabled = Canvas->Viewport->GetOuterUClient()->OutlineText;
	FTextFont* Text = FindFont( Font );
	if( !Text || UL <= 0.f || VL <= 0.f || XL <= 0.f || YL <= 0.f )
		return 0;

	static INT Generation = 0;
	if( Generation != FOutlinePages::GetGeneration() )
	{
		Generation = FOutlinePages::GetGeneration();
		GetLetters().clear();
	}

	// Where the letter begins and how large it is on the screen.
	const FCanvasUtil* Util = Canvas->GetCanvasUtil();
	const FPictureFont& Pictures = *Text->Pictures;
	FLOAT Left = X - U * XL / UL, Line = Y + (Pictures.Line - V) * YL / VL;
	Util->MapToPhysical( Left, Line );
	const FLOAT Scale = Util->VirtualScale > 0.f ? Util->VirtualScale : 1.f;
	const FLOAT Capital = Pictures.Capital * YL / VL * Scale;
	const INT CapitalPixels = ::Max( appRound( Capital ), 1 ), WidthKey = appRound( XL / UL * Scale * Pictures.Capital * 8.f );
	if( CapitalPixels >= 512 || WidthKey <= 0 || WidthKey >= 4096 * 4 )
		return 0;

	// Letters stand on whole pixels.
	const INT Quarter = appFloor( Left * 4.f + 0.5f ), Column = Quarter >> 2, Row = appRound( Line );
	const FDrawnLetter* Letter = FindLetter( *Text, Character, WidthKey / (Pictures.Capital * 8.f), CapitalPixels, WidthKey, Quarter & 3 );
	if( !Letter )
		return 0;
	if( Letter->Page == INDEX_NONE )
		return 1;

	FLOAT X0 = Column + Letter->Left, Y0 = Row + Letter->Top, X1 = X0 + Letter->UL, Y1 = Y0 + Letter->VL;
	FLOAT U0 = Letter->U, V0 = Letter->V, U1 = U0 + Letter->UL, V1 = V0 + Letter->VL;
	const FFontCharacter* Cell = FindCell( Font, Character );
	const FLOAT Width = GetWidth( *Text, Character ), Height = Cell ? Cell->VSize : Pictures.CellHeight;
	if( U > 0.f || V > 0.f || U + UL < Width - 0.01f || V + VL < Height )
	{
		// Only a part of it is inside of what the canvas shows.
		FLOAT ClipX0 = X, ClipY0 = Y, ClipX1 = X + XL, ClipY1 = Y + YL;
		Util->MapToPhysical( ClipX0, ClipY0 );
		Util->MapToPhysical( ClipX1, ClipY1 );
		if( ClipX0 > X0 && U > 0.f )							{ U0 += ClipX0 - X0; X0 = ClipX0; }
		if( ClipY0 > Y0 && V > 0.f )							{ V0 += ClipY0 - Y0; Y0 = ClipY0; }
		if( ClipX1 < X1 && U + UL < Width - 0.01f )			{ U1 -= X1 - ClipX1; X1 = ClipX1; }
		if( ClipY1 < Y1 && V + VL < Height )				{ V1 -= Y1 - ClipY1; Y1 = ClipY1; }
		if( X1 <= X0 || Y1 <= Y0 )
			return 1;
	}
	Util->MapToLogical( X0, Y0 );
	Util->MapToLogical( X1, Y1 );

	const BYTE Style = Canvas->Style;
	if( Style == STY_Normal || Style == STY_Masked )
		Canvas->Style = STY_Alpha;
	Canvas->DrawTile( FOutlinePages::GetMaterial( Letter->Page ), X0, Y0, X1 - X0, Y1 - Y0, U0, V0, U1 - U0, V1 - V0, 0.f, Color );
	Canvas->Style = Style;
	return 1;

	unguard;
}
