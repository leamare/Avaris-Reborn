/*=============================================================================
	UnOutlineText.cpp: Text from outlines instead of the pictures in font packages.
=============================================================================*/

#include "Engine.h"
#include "OutlineFont.h"
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

static const TCHAR* FontConfig = TEXT("Fonts.ini");

/*-----------------------------------------------------------------------------
	The texture with the letters that were drawn.
-----------------------------------------------------------------------------*/

class FLetterTexture : public FTexture
{
public:
	enum { SIDE = 1024 };

	FLetterTexture() : Pixels( SIDE * SIDE, FColor(255,255,255,0) ) {}

	// Makes room for something of a size, with a border. Returns false when it is full.
	UBOOL Reserve( INT Width, INT Height, INT& X, INT& Y )
	{
		Width += 2;
		Height += 2;
		if( Width > SIDE || Height > SIDE )
			return 0;
		if( RowX + Width > SIDE )
		{
			RowX = 0;
			RowY += RowHeight;
			RowHeight = 0;
		}
		if( RowY + Height > SIDE )
			return 0;
		X = RowX + 1;
		Y = RowY + 1;
		RowX += Width;
		RowHeight = ::Max( RowHeight, Height );
		return 1;
	}
	void Clear()
	{
		RowX = RowY = RowHeight = 0;
		std::fill( Pixels.begin(), Pixels.end(), FColor(255,255,255,0) );
		Revision++;
	}
	void Write( INT X, INT Y, INT Width, INT Height, const BYTE* Alpha, FColor Color )
	{
		// The border has the color too, blending may ask for it.
		for( INT Row=-1; Row<=Height; Row++ )
			for( INT Column=-1; Column<=Width; Column++ )
			{
				Color.A = Row >= 0 && Row < Height && Column >= 0 && Column < Width ? Alpha[Row * Width + Column] : 0;
				Pixels[(Y + Row) * SIDE + X + Column] = Color;
			}
		Revision++;
	}

	INT GetRevision() { return Revision; }
	INT GetWidth() { return SIDE; }
	INT GetHeight() { return SIDE; }
	INT GetFirstMip() { return 0; }
	INT GetNumMips() { return 1; }
	ETextureFormat GetFormat() { return TEXF_RGBA8; }
	ETexClampMode GetUClamp() { return TC_Clamp; }
	ETexClampMode GetVClamp() { return TC_Clamp; }
	void* GetRawTextureData( INT MipIndex ) { return MipIndex ? NULL : &Pixels[0]; }
	void GetTextureData( INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL )
	{
		if( MipIndex == 0 && DestFormat == TEXF_RGBA8 )
			for( INT Y=0; Y<SIDE; Y++ )
				appMemcpy( (BYTE*)Dest + Y * DestStride, &Pixels[Y * SIDE], SIDE * sizeof(FColor) );
	}
	void UnloadRawTextureData( INT ) {}
	UTexture* GetUTexture() { return NULL; }
	UBOOL GrowsInPlace() { return 1; }

private:
	std::vector<FColor>	Pixels;
	INT					RowX = 0, RowY = 0, RowHeight = 0, Revision = 1;
};

/*-----------------------------------------------------------------------------
	Fonts.
-----------------------------------------------------------------------------*/

struct FPictureSize
{
	INT X, Y;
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
	std::map<INT,FOutline>				Outlines;		// In units of this font, from the corner of the cell.
};

// Several sizes of the same letters.
struct FFontFamily
{
	std::vector<std::shared_ptr<FPictureFont>>	Traced;	// The first that has a letter gives its outline.
	FTrueTypeFont						TrueType;
	TArray<BYTE>						TrueTypeFile;
	UBOOL								HasTrueType;
	FLOAT								BoldX, BoldY, Width;
};

struct FTextFont
{
	std::shared_ptr<FPictureFont>		Pictures;
	std::shared_ptr<FFontFamily>		Family;
	std::map<INT,FOutline>				Outlines;		// In units of this font, on the line of the text.
};

// A letter in the texture.
struct FDrawnLetter
{
	INT		Page;			// INDEX_NONE for one that shows nothing.
	INT		U, V, UL, VL;
	INT		Left, Top;		// Of the picture from the origin, in pixels.
};

enum { MAX_PAGES = 4 };

static FLetterTexture* Pages[MAX_PAGES];
static UBOOL PagesFull;
static UBOOL Enabled = 1;	// The setting of the client that drew last.

// Not a global object: it takes memory when it is made, and the engine has none while its library is loaded.
static std::unordered_map<QWORD,FDrawnLetter>& GetLetters()
{
	static std::unordered_map<QWORD,FDrawnLetter> Letters;
	return Letters;
}

// The characters from 128 to 159 have other codes in Unicode.
static INT GetUnicode( TCHAR Character )
{
	static const _WORD Codes[32] =
	{
		0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
		0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178
	};
	const INT Code = (TCHARU)Character;
	return Code >= 128 && Code < 160 ? Codes[Code - 128] : Code;
}

static const FFontCharacter* FindCell( UFont* Font, TCHAR Character )
{
	const INT Code = (TCHARU)Character;
	if( Code >= Font->Characters.Num() )
		return NULL;
	const FFontCharacter& Cell = Font->Characters(Code);
	return Cell.VSize > 0 && Font->Textures.IsValidIndex( Cell.TextureIndex ) && Font->Textures(Cell.TextureIndex) ? &Cell : NULL;
}

static FOutline Trace( const FPictureFont& Pictures, const FFontCharacter& Cell )
{
	const FPictureSize Size = Pictures.Sizes[Cell.TextureIndex];
	const INT Width = ::Min<INT>( Cell.USize, Size.X - Cell.StartU ), Height = ::Min<INT>( Cell.VSize, Size.Y - Cell.StartV );
	if( Width <= 0 || Height <= 0 )
		return FOutline();
	return TraceOutline( &Pictures.Alpha[Cell.TextureIndex][Cell.StartV * Size.X + Cell.StartU], Size.X, Width, Height );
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
		UTexture* Texture = Font->Textures(i);
		if( !Texture || !Texture->Mips.Num() )
			continue;
		FMipmap& Mip = Texture->Mips(0);
		if( !Mip.DataArray.Num() )
			Mip.DataArray.Load();
		TArray<FColor> Colors;
		if( Texture->Format == TEXF_DXT1 || Texture->Format == TEXF_DXT3 || Texture->Format == TEXF_DXT5 )
			DecodeTextureBlocks( Mip.DataArray, Texture->Format, Mip.USize, Mip.VSize, Colors );
		else if( Texture->Format == TEXF_RGBA8 && Mip.DataArray.Num() >= Mip.USize * Mip.VSize * (INT)sizeof(FColor) )
		{
			Colors.Add( Mip.USize * Mip.VSize );
			appMemcpy( &Colors(0), &Mip.DataArray(0), Colors.Num() * sizeof(FColor) );
		}
		if( Colors.Num() < Mip.USize * Mip.VSize )
		{
			debugf( NAME_Warning, TEXT("Fonts.ini: %s has a texture that can not be read"), Name );
			return Result;
		}
		Pictures->Sizes[i] = FPictureSize{ Mip.USize, Mip.VSize };
		Pictures->Alpha[i].resize( Mip.USize * Mip.VSize );
		for( INT Pixel=0; Pixel<Mip.USize*Mip.VSize; Pixel++ )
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

static std::shared_ptr<FFontFamily> LoadFamily( const TCHAR* Name )
{
	guard(LoadFamily);

	static std::map<std::string,std::shared_ptr<FFontFamily>> Known;
	std::shared_ptr<FFontFamily>& Result = Known[Name];
	if( Result )
		return Result;
	Result = std::make_shared<FFontFamily>();

	FString Value;
	GConfig->GetString( Name, TEXT("Traced"), Value, FontConfig );
	while( Value.Len() )
	{
		FString Font, Rest;
		if( !Value.Split( TEXT(","), &Font, &Rest ) )
			Font = Value;
		Value = Rest;
		if( Font.Len() )
			if( auto Pictures = LoadPictures( *Font ) )
				Result->Traced.push_back( Pictures );
	}

	Result->BoldX = Result->BoldY = 0.f;
	Result->Width = 1.f;
	GConfig->GetFloat( Name, TEXT("BoldX"), Result->BoldX, FontConfig );
	GConfig->GetFloat( Name, TEXT("BoldY"), Result->BoldY, FontConfig );
	GConfig->GetFloat( Name, TEXT("Width"), Result->Width, FontConfig );
	Result->HasTrueType = 0;
	if( GConfig->GetString( Name, TEXT("TrueType"), Value, FontConfig ) && Value.Len() )
	{
		Result->HasTrueType = appLoadFileToArray( Result->TrueTypeFile, *Value ) && Result->TrueTypeFile.Num() &&
			Result->TrueType.Load( &Result->TrueTypeFile(0), Result->TrueTypeFile.Num() );
		if( !Result->HasTrueType )
			debugf( NAME_Warning, TEXT("Fonts.ini: the font %s can not be read"), *Value );
	}
	return Result;

	unguard;
}

// NULL if the font is to be drawn from its pictures.
static FTextFont* FindFont( UFont* Font )
{
	guard(FindFont);

	static std::unordered_map<UFont*,std::unique_ptr<FTextFont>> Fonts;
	static UFont* LastOther = NULL;
	static QWORD LastTicks = 0;
	if( !Font || GIsEditor || !Enabled || (Font == LastOther && LastTicks == GTicks) )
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
		}
		return New.get();
	}
	return Found->second.get();

	unguard;
}

//
// The outline of a letter in units of the font, with the line of the text at 0. Empty if there is none.
//
static const FOutline& FindOutline( FTextFont& Font, TCHAR Character, FLOAT* Advance=NULL )
{
	guard(FindOutline);

	const FPictureFont& Pictures = *Font.Pictures;
	const FFontFamily& Family = *Font.Family;
	const INT Code = (TCHARU)Character;
	auto Known = Font.Outlines.find( Code );
	if( Known != Font.Outlines.end() && !Advance )
		return Known->second;
	FOutline& Outline = Font.Outlines[Code];
	Outline = FOutline();

	const FFontCharacter* Cell = FindCell( Pictures.Font, Character );
	for( const auto& Source : Family.Traced )
		if( const FFontCharacter* From = FindCell( Source->Font, Character ) )
		{
			auto Traced = Source->Outlines.find( Code );
			if( Traced == Source->Outlines.end() )
				Traced = Source->Outlines.emplace( Code, Trace( *Source, *From ) ).first;
			Outline = Traced->second;
			const FLOAT Scale = Pictures.Capital / Source->Capital;
			Outline.Transform( Scale, Scale, 0.f, -Source->Line * Scale );
			if( Advance )
				*Advance = From->USize * Scale;
			break;
		}
	FLOAT Natural;
	if( Outline.IsEmpty() && Family.HasTrueType && GetUnicode( Character ) && Family.TrueType.GetOutline( GetUnicode( Character ), Outline, Natural ) )
	{
		if( Family.BoldX != 0.f || Family.BoldY != 0.f )
			Outline.Embolden( Family.BoldX, Family.BoldY );
		Outline.Transform( Family.Width * Pictures.Capital, Pictures.Capital, 0.f, 0.f );
		if( Advance )
			*Advance = Natural * Family.Width * Pictures.Capital;
	}

	// In the middle of where the letter is in the picture of this size.
	if( Cell && !Outline.IsEmpty() )
	{
		FLOAT MinX, MinY, MaxX, MaxY, Left = 0.f, Right = Cell->USize;
		const FOutline Own = Trace( Pictures, *Cell );
		if( !Own.IsEmpty() )
			Own.GetBounds( Left, MinY, Right, MaxY );
		Outline.GetBounds( MinX, MinY, MaxX, MaxY );
		Outline.Transform( 1.f, 1.f, (Left + Right - MinX - MaxX) / 2.f, 0.f );
	}
	return Outline;

	unguard;
}

UBOOL FOutlineText::GetMissing( UFont* Font, TCHAR Character, FFontCharacter& Cell )
{
	guard(FOutlineText::GetMissing);

	if( !Font || Font->IsRemapped || (TCHARU)Character < 33 || FindCell( Font, Character ) )
		return 0;
	FTextFont* Text = FindFont( Font );
	if( !Text )
		return 0;

	// Asked for in every frame while a text is on the screen.
	static std::unordered_map<QWORD,INT> Widths;
	const QWORD Key = (QWORD)(size_t)Text * 256 + (TCHARU)Character;
	auto Known = Widths.find( Key );
	if( Known == Widths.end() )
	{
		FLOAT Advance = 0.f;
		FindOutline( *Text, Character, &Advance );
		Known = Widths.emplace( Key, appCeil( Advance ) ).first;
	}
	if( Known->second <= 0 )
		return 0;
	Cell.StartU = Cell.StartV = Cell.TextureIndex = 0;
	Cell.USize = Known->second;
	Cell.VSize = Text->Pictures->CellHeight;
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
	const QWORD Key = (QWORD)Number << 44 | (QWORD)WidthKey << 24 | (QWORD)Capital << 12 | (QWORD)Phase << 8 | (TCHARU)Character;
	std::unordered_map<QWORD,FDrawnLetter>& Letters = GetLetters();
	auto Known = Letters.find( Key );
	if( Known != Letters.end() )
		return &Known->second;

	FDrawnLetter Letter = { INDEX_NONE, 0, 0, 0, 0, 0, 0 };
	FOutline Outline = FindOutline( Font, Character );
	if( !Outline.IsEmpty() )
	{
		Outline.Transform( ScaleX, Capital / Font.Pictures->Capital, Phase / 4.f, 0.f );
		FLOAT MinX, MinY, MaxX, MaxY;
		Outline.GetBounds( MinX, MinY, MaxX, MaxY );
		Letter.Left = appFloor( MinX );
		Letter.Top = appFloor( MinY );
		Letter.UL = appCeil( MaxX ) - Letter.Left;
		Letter.VL = appCeil( MaxY ) - Letter.Top;
		if( Letter.UL > 0 && Letter.VL > 0 )
		{
			for( INT i=0; i<MAX_PAGES && Letter.Page==INDEX_NONE; i++ )
			{
				if( !Pages[i] )
					Pages[i] = NEW FLetterTexture;
				if( Pages[i]->Reserve( Letter.UL, Letter.VL, Letter.U, Letter.V ) )
					Letter.Page = i;
			}
			if( Letter.Page == INDEX_NONE )
			{
				PagesFull = 1;
				return NULL;
			}
			Outline.Transform( 1.f, 1.f, -Letter.Left, -Letter.Top );
			std::vector<BYTE> Alpha( Letter.UL * Letter.VL, 0 );
			DrawOutline( Outline, &Alpha[0], Letter.UL, Letter.UL, Letter.VL );
			Pages[Letter.Page]->Write( Letter.U, Letter.V, Letter.UL, Letter.VL, &Alpha[0], Font.Pictures->Color );
		}
	}
	return &Letters.emplace( Key, Letter ).first->second;

	unguard;
}

static UMaterial* GetPageMaterial( INT Page )
{
	DECLARE_STATIC_UOBJECT_ARRAY( UProxyBitmapMaterial, Materials, MAX_PAGES, {} );
	UProxyBitmapMaterial* Material = Materials[Page];
	if( Material->GetRenderInterface() != Pages[Page] )
	{
		Material->SetTextureInterface( Pages[Page] );
		Material->RenderHint |= MRH_Texture;
	}
	return Material;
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

	// What waited for the last frame is drawn, so the textures can be used again.
	static QWORD LastTicks = 0;
	if( LastTicks != GTicks )
	{
		LastTicks = GTicks;
		if( PagesFull )
		{
			for( FLetterTexture* Page : Pages )
				if( Page )
					Page->Clear();
			GetLetters().clear();
			PagesFull = 0;
		}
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
	if( U > 0.f || V > 0.f || (Cell && (UL < Cell->USize || VL < Cell->VSize)) )
	{
		// Only a part of it is inside of what the canvas shows.
		FLOAT ClipX0 = X, ClipY0 = Y, ClipX1 = X + XL, ClipY1 = Y + YL;
		Util->MapToPhysical( ClipX0, ClipY0 );
		Util->MapToPhysical( ClipX1, ClipY1 );
		if( ClipX0 > X0 && U > 0.f )							{ U0 += ClipX0 - X0; X0 = ClipX0; }
		if( ClipY0 > Y0 && V > 0.f )							{ V0 += ClipY0 - Y0; Y0 = ClipY0; }
		if( ClipX1 < X1 && Cell && U + UL < Cell->USize )		{ U1 -= X1 - ClipX1; X1 = ClipX1; }
		if( ClipY1 < Y1 && Cell && V + VL < Cell->VSize )		{ V1 -= Y1 - ClipY1; Y1 = ClipY1; }
		if( X1 <= X0 || Y1 <= Y0 )
			return 1;
	}
	Util->MapToLogical( X0, Y0 );
	Util->MapToLogical( X1, Y1 );

	const BYTE Style = Canvas->Style;
	if( Style == STY_Normal || Style == STY_Masked )
		Canvas->Style = STY_Alpha;
	Canvas->DrawTile( GetPageMaterial( Letter->Page ), X0, Y0, X1 - X0, Y1 - Y0, U0, V0, U1 - U0, V1 - V0, 0.f, Color );
	Canvas->Style = Style;
	return 1;

	unguard;
}
