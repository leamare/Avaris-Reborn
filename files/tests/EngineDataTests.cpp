// Line breaking, compressed textures and index buffers.
#include <errno.h>
#include <sys/stat.h>
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "LineBreaking.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static INT Failures = 0;

static void Expect( UBOOL Condition, const ANSICHAR* Message )
{
	if( !Condition )
	{
		fprintf( stderr, "FAIL: %s\n", Message );
		Failures++;
	}
}

static FLOAT TenWide( UNICHAR Character, UBOOL bFollowed )
{
	return 10.f;
}

static FLOAT AlmostTenWide( UNICHAR Character, UBOOL bFollowed )
{
	return 10.4f;
}

// The lines, joined by '/'.
static std::u16string Broken( const char16_t* Text, INT Width, UNICHAR LineEnd='|', FCharacterWidth CharacterWidth=TenWide )
{
	TArray<FTextLine> Lines;
	BreakIntoLines( (const UNICHAR*)Text, Width, LineEnd, CharacterWidth, Lines );
	std::u16string Result;
	for( INT i=0; i<Lines.Num(); i++ )
		Result += (i ? u"/" : u"") + std::u16string( Text + Lines(i).Start, Lines(i).Length );
	return Result;
}

static void TestLines()
{
	Expect( Broken(u"one two three",70)==u"one two/three", "a line ends after the last word that fits" );
	Expect( Broken(u"one two three",200)==u"one two three", "a short text stays one line" );
	Expect( Broken(u"one two three",130,'|',AlmostTenWide)==u"one two/three", "parts of pixels count too" );
	Expect( Broken(u"ab",1)==u"a/b", "a line has at least one character" );
	Expect( Broken(u"abcdef gh",40)==u"abcd/ef/gh", "a word longer than the line is cut" );
	Expect( Broken(u"one|two",200)==u"one/two", "the separator ends a line" );
	Expect( Broken(u"one||two|",200)==u"one//two", "separators in the middle make empty lines" );
	Expect( Broken(u"one\ntwo",200)==u"one/two", "a line feed ends a line too" );
	Expect( Broken(u"well-known x",60)==u"well-k/nown x", "words with a hyphen stay together like in the original" );
	Expect( Broken(u"   ",10)==u"", "nothing but blanks makes no line" );
	Expect( Broken(u"\u65e5\u672c\u8a9e\u3002\u6587",30)==u"\u65e5\u672c/\u8a9e\u3002\u6587", "no line starts with a full stop" );
}

static FColor Pixel( INT X, INT Y )
{
	return FColor( X*4, Y*4, 128, X<32 ? 255 : Y*4 );
}

static void TestTexture( ETextureFormat Format, INT AlphaError )
{
	UTexture* Texture = ConstructObject<UTexture>( UTexture::StaticClass() );
	Texture->Format = TEXF_RGBA8;
	Texture->Init( 64, 32 );
	for( INT i=0; i<64*32; i++ )
		((FColor*)&Texture->Mips(0).DataArray(0))[i] = Pixel( i%64, i/64 );
	Expect( Texture->Compress(Format,1), "a texture with plain colors is compressed" );
	Expect( Texture->Mips.Num()==7, "compression makes all mips" );
	Expect( Texture->Mips(0).DataArray.Num()==(Format==TEXF_DXT1 ? 1024 : 2048), "a compressed mip has the right size" );
	Expect( Texture->Mips(6).DataArray.Num()==(Format==TEXF_DXT1 ? 8 : 16), "the smallest mip is one block" );
	Expect( Texture->Decompress(TEXF_RGBA8) && Texture->Format==TEXF_RGBA8, "a compressed texture is decoded" );
	INT Color = 0, Alpha = 0;
	for( INT i=0; i<64*32; i++ )
	{
		const FColor Is = ((FColor*)&Texture->Mips(0).DataArray(0))[i], Should = Pixel( i%64, i/64 );
		Color = Max( Color, Max( Max(Abs(Is.R-Should.R),Abs(Is.G-Should.G)), Abs(Is.B-Should.B) ) );
		Alpha = Max( Alpha, Format==TEXF_DXT1 ? 255-Is.A : Abs(Is.A-Should.A) );
	}
	printf( "format %i: largest error of color %i, of alpha %i\n", Format, Color, Alpha );
	Expect( Color<=12, "colors survive compression" );
	Expect( Alpha<=AlphaError, "alpha survives compression" );
}

typedef std::array<INT,3> FTriangleCorners;

static std::vector<FTriangleCorners> Triangles( FRawIndexBuffer& Buffer, UBOOL Strip )
{
	std::vector<FTriangleCorners> Result;
	for( INT i=0; i+2<Buffer.Indices.Num(); i+=Strip ? 1 : 3 )
	{
		const INT Odd = Strip && (i&1);
		FTriangleCorners Corners = { Buffer.Indices(i), Buffer.Indices(i+1+Odd), Buffer.Indices(i+2-Odd) };
		if( Corners[0]==Corners[1] || Corners[1]==Corners[2] || Corners[0]==Corners[2] )
			continue;
		std::rotate( Corners.begin(), std::min_element(Corners.begin(),Corners.end()), Corners.end() );
		Result.push_back( Corners );
	}
	std::sort( Result.begin(), Result.end() );
	return Result;
}

static void TestTriangles()
{
	FRawIndexBuffer Grid;
	const INT Side = 40;
	for( INT i=0; i<Side*Side; i++ )
	{
		// Every seventh is in another place of the list.
		const INT Cell = i * 7 % (Side*Side), Corner = Cell / Side * (Side+1) + Cell % Side;
		const INT Quad[] = { Corner, Corner+1, Corner+Side+1, Corner+Side+1, Corner+1, Corner+Side+2 };
		for( INT j=0; j<6; j++ )
			Grid.Indices.AddItem( Quad[j] );
	}
	const std::vector<FTriangleCorners> Before = Triangles( Grid, 0 );
	DWORD Degenerate, Misses, Pages, Better;
	CalculateVertexCacheHits( 0, 32, &Grid.Indices(0), Grid.Indices.Num(), &Degenerate, &Misses, &Pages );
	for( INT Mode=0; Mode<4; Mode++ )
	{
		const UBOOL Strip = Mode & 1;
		FRawIndexBuffer Buffer;
		Buffer.Indices = Grid.Indices;
		const INT Primitives = Buffer.Stripify( Mode>>1, Strip );
		Expect( Primitives==(Strip ? Buffer.Indices.Num()-2 : Buffer.Indices.Num()/3), "the number of primitives fits the indices" );
		Expect( Triangles(Buffer,Strip)==Before, "the triangles stay the same and keep their front side" );
		CalculateVertexCacheHits( Strip, 32, &Buffer.Indices(0), Buffer.Indices.Num(), &Degenerate, &Better, &Pages );
		printf( "order %i: %i indices, %i vertices to transform instead of %i\n", Mode, Buffer.Indices.Num(), (INT)Better, (INT)Misses );
		Expect( Better<Misses, "fewer vertices have to be transformed" );
		Expect( !Strip || Buffer.Indices.Num()<Grid.Indices.Num(), "a strip needs fewer indices" );
	}
	FRawIndexBuffer Empty;
	Expect( Empty.Stripify(0,1)==0, "an empty buffer stays empty" );
}

static void TestStrings()
{
	TCHAR LongName[] = TEXT("GUI.STY_OnScreenKeyboardButtonPressed");
	appStrcpy( LongName, appStrstr(LongName,TEXT(".")) + 1 );
	Expect( appStrcmp(LongName,TEXT("STY_OnScreenKeyboardButtonPressed"))==0, "package-name suffix survives overlapping copy" );
	Expect( appStrcmp(appItoa(255),TEXT("255"))==0, "integer conversion supports player team IDs" );
	Expect( appStrcmp(appItoa(0),TEXT("0"))==0, "integer conversion supports zero" );
	Expect( appStrcmp(appItoa(-2147483647 - 1),TEXT("-2147483648"))==0, "integer conversion supports the minimum 32-bit value" );
}

static FLogFile Log;
static FConsoleErrors Error;
static FConsoleMessages Warn;
static FSystemFileManager FileManager;

int main()
{
	setbuf( stdout, NULL );
	appInit( TEXT("Avaris"), TEXT("-NOHOMEDIR"), &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 0 );
	static_assert( sizeof(INT)==4 && sizeof(DWORD)==4 && sizeof(QWORD)==8 && sizeof(UNICHAR)==2, "sizes that the packages rely on" );
	TestLines();
	TestStrings();
	TestTriangles();
	TestTexture( TEXF_DXT1, 0 );
	TestTexture( TEXF_DXT3, 9 );
	TestTexture( TEXF_DXT5, 4 );
	appPreExit();
	appExit();
	if( Failures )
		return 1;
	printf( "EngineDataTests: all checks passed\n" );
	return 0;
}
