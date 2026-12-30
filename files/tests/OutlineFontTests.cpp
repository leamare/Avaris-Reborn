// Letters as outlines: tracing a picture, drawing in another size, the TrueType font.
#include "OutlineFont.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>

static int Failures = 0;
#define CHECK( Condition ) do { if( !(Condition) ) { std::printf( "%s:%d: %s\n", __FILE__, __LINE__, #Condition ); ++Failures; } } while( 0 )

static double Sum( const std::vector<uint8_t>& Picture )
{
	double Result = 0;
	for( uint8_t Value : Picture )
		Result += Value / 255.0;
	return Result;
}

// Coverage of a shape given by a test for one place, 16 samples in each direction.
template<class TShape> static std::vector<uint8_t> Paint( int Size, TShape Inside )
{
	std::vector<uint8_t> Picture( Size * Size );
	for( int Y = 0; Y < Size; ++Y )
		for( int X = 0; X < Size; ++X )
		{
			int Count = 0;
			for( int Sample = 0; Sample < 256; ++Sample )
				Count += Inside( X + (Sample % 16 + 0.5) / 16, Y + (Sample / 16 + 0.5) / 16 );
			Picture[Y * Size + X] = uint8_t(Count * 255 / 256);
		}
	return Picture;
}

static double Difference( const std::vector<uint8_t>& A, const std::vector<uint8_t>& B )
{
	double Total = 0;
	for( size_t Index = 0; Index < A.size(); ++Index )
		Total += std::pow( double(A[Index]) - B[Index], 2 );
	return std::sqrt( Total / A.size() );
}

template<class TShape> static void CheckShape( const char* Name, TShape Inside, double Limit )
{
	const int Size = 32, Scale = 4;
	const std::vector<uint8_t> Small = Paint( Size, Inside );
	FOutline Outline = TraceOutline( Small.data(), Size, Size, Size );
	CHECK( !Outline.IsEmpty() );

	std::vector<uint8_t> Again( Size * Size );
	DrawOutline( Outline, Again.data(), Size, Size, Size );
	const double Same = Difference( Small, Again );

	// Four times the size has to look like the shape painted in that size.
	Outline.Transform( Scale, Scale, 0, 0 );
	std::vector<uint8_t> Large( Size * Size * Scale * Scale );
	DrawOutline( Outline, Large.data(), Size * Scale, Size * Scale, Size * Scale );
	const double Grown = Difference( Large, Paint( Size * Scale, [&]( double X, double Y ) { return Inside( X / Scale, Y / Scale ); } ) );

	std::printf( "%s: %.1f in the same size, %.1f in four times the size\n", Name, Same, Grown );
	CHECK( Same < Limit );
	CHECK( Grown < Limit * 2 );
}

int main( int Count, char** Arguments )
{
	CheckShape( "box", []( double X, double Y ) { return X > 6.3 && X < 24.6 && Y > 5.5 && Y < 27.2; }, 6 );
	CheckShape( "ring", []( double X, double Y ) { const double R = std::hypot( X - 16, Y - 16 ); return R < 12.4 && R > 7.2; }, 8 );
	CheckShape( "slope", []( double X, double Y ) { return Y > 4 && Y < 28 && X > 4 + (28 - Y) * 0.5 && X < 10 + (28 - Y) * 0.5; }, 8 );

	// Halves become alike: a leg that is cut off comes back, and what is not alike at all stays.
	const auto InA = []( double X, double Y ) { const double Off = std::fabs( X - 16 ), Edge = (Y - 4) * 0.4 + 2; return Y > 4 && Y < 28 && Off < Edge && (Off > Edge - 5 || (Y > 17 && Y < 21)); };
	const auto InN = []( double X, double Y ) { return Y > 6 && Y < 26 && X > 6 && X < 26 && (X < 10 || X > 22 || std::fabs( X - 6 - (Y - 6) ) < 3); };
	const auto InL = []( double X, double Y ) { return Y > 6 && Y < 26 && X > 6 && X < 22 && (X < 10 || Y > 22); };
	const auto CheckBalance = []( const char* Name, const std::vector<uint8_t>& From, const std::vector<uint8_t>& Wanted, bool HalfTurn )
	{
		FOutline Outline = TraceOutline( From.data(), 32, 32, 32 );
		BalanceOutline( Outline, HalfTurn );
		std::vector<uint8_t> Drawn( 32 * 32 );
		DrawOutline( Outline, Drawn.data(), 32, 32, 32 );
		std::printf( "%s: %.1f after both halves were made alike\n", Name, Difference( Wanted, Drawn ) );
		CHECK( Difference( Wanted, Drawn ) < 9 );
	};
	CheckBalance( "A with a cut leg", Paint( 32, [&]( double X, double Y ) { return X > 6 && InA( X, Y ); } ), Paint( 32, InA ), false );
	CheckBalance( "N with a wide stem", Paint( 32, [&]( double X, double Y ) { return InN( X, Y ) || (Y > 6 && Y < 26 && X > 21.6 && X < 26); } ), Paint( 32, InN ), true );
	CheckBalance( "L", Paint( 32, InL ), Paint( 32, InL ), false );

	// The corner of a slanted stroke comes back, a bar inside gets its height, and what is right stays.
	const auto CheckPoints = []( const char* Name, FOutline Outline, float MinX, float MaxX, size_t Num )
	{
		float Left, Top, Right, Bottom;
		SharpenSlants( Outline, 4 );
		Outline.GetBounds( Left, Top, Right, Bottom );
		std::printf( "%s: from %.2f to %.2f, %i points\n", Name, Left, Right, int(Outline.Contours[0].size()) );
		CHECK( std::fabs( Left - MinX ) < 0.01 && std::fabs( Right - MaxX ) < 0.01 && Outline.Contours[0].size() == Num );
	};
	FOutline Slant;
	Slant.Contours = { { { 2, 0 }, { 6, 0 }, { 12, 12 }, { 7, 12 }, { 2, 2 } } };
	CheckPoints( "cut slant", Slant, 1, 12, 4 );
	std::reverse( Slant.Contours[0].begin(), Slant.Contours[0].end() );
	CheckPoints( "cut slant the other way", Slant, 1, 12, 4 );
	Slant.Contours = { { { 0, 0 }, { 9, 0 }, { 9, 9 }, { 0, 9 } } };
	CheckPoints( "box", Slant, 0, 9, 4 );
	FOutline Bar;
	Bar.Contours = { { { 0, 0 }, { 12, 0 }, { 12, 12 }, { 0, 12 } }, { { 3, 3 }, { 3, 6 }, { 9, 6 }, { 9, 3 } }, { { 3, 7 }, { 3, 9.5f }, { 9, 9.5f }, { 9, 7 } } };
	ThickenBars( Bar, 2 );
	CHECK( std::fabs( Bar.Contours[1][1].Y - 5.5 ) < 0.01 && std::fabs( Bar.Contours[2][0].Y - 7.5 ) < 0.01 );
	CHECK( Bar.Contours[0][0].Y == 0 && Bar.Contours[0][2].Y == 12 && Bar.Contours[1][0].Y == 3 );

	// The edge of a bar may consist of pieces that are not quite on one line.
	Bar.Contours = { { { 0, 0 }, { 12, 0 }, { 12, 12 }, { 0, 12 } }, { { 3, 3 }, { 3, 6 }, { 6, 6.03f }, { 9, 6 }, { 9, 3 } }, { { 3, 7 }, { 3, 9.5f }, { 9, 9.5f }, { 9, 7 } } };
	ThickenBars( Bar, 2 );
	CHECK( std::fabs( Bar.Contours[2][0].Y - Bar.Contours[1][1].Y - 2 ) < 0.1 && std::fabs( Bar.Contours[2][3].Y - Bar.Contours[1][3].Y - 2 ) < 0.1 );

	// In a small letter the bar gets whole rows of pixels, in a large one it stays.
	const auto GetBar = []( float Scale, float& Top, float& Bottom )
	{
		FOutline Letter;
		Letter.Contours = { { { 0, 0 }, { 12, 0 }, { 12, 12 }, { 0, 12 } }, { { 3, 3 }, { 3, 5.4f }, { 9, 5.4f }, { 9, 3 } }, { { 3, 6.7f }, { 3, 9.5f }, { 9, 9.5f }, { 9, 6.7f } } };
		Letter.Transform( Scale, Scale, 0, 0 );
		SnapBars( Letter );
		Top = Letter.Contours[1][1].Y;
		Bottom = Letter.Contours[2][0].Y;
	};
	float Top, Bottom;
	GetBar( 1, Top, Bottom );
	std::printf( "small bar: from %.2f to %.2f\n", Top, Bottom );
	CHECK( std::fabs( Top - std::round( Top ) ) < 0.01 && std::fabs( Bottom - Top - 1 ) < 0.01 );
	GetBar( 10, Top, Bottom );
	CHECK( std::fabs( Top - 54 ) < 0.01 && std::fabs( Bottom - 67 ) < 0.01 );

	// Drawings without smooth edges: steps become slants, chains of pixels stay in one piece, holes keep their corners.
	const auto CheckDrawing = []( const char* Name, size_t Contours, double Limit, double Turn, auto Inside )
	{
		const int Size = 32, Scale = 4;
		std::vector<uint8_t> Steps( Size * Size ), Large( Size * Size * Scale * Scale );
		for( int Pixel = 0; Pixel < Size * Size; ++Pixel )
			Steps[Pixel] = Inside( Pixel % Size + 0.5, Pixel / Size + 0.5 ) ? 255 : 0;
		FOutline Outline = TraceDrawing( Steps.data(), Size, Size, Size );
		CHECK( Outline.Contours.size() == Contours );
		double Sharpest = 0;
		for( const auto& Contour : Outline.Contours )
			for( size_t i = 0, Num = Contour.size(); i < Num; ++i )
			{
				const FOutlinePoint &A = Contour[i], &B = Contour[(i + 1) % Num], &C = Contour[(i + 2) % Num];
				const double Change = std::atan2( C.Y - B.Y, C.X - B.X ) - std::atan2( B.Y - A.Y, B.X - A.X );
				Sharpest = std::max( Sharpest, std::fabs( std::remainder( Change, 6.283185307 ) ) * 57.29578 );
			}
		CHECK( Sharpest < Turn );
		Outline.Transform( Scale, Scale, 0, 0 );
		DrawOutline( Outline, Large.data(), Size * Scale, Size * Scale, Size * Scale );
		const double Grown = Difference( Large, Paint( Size * Scale, [&]( double X, double Y ) { return Inside( X / Scale, Y / Scale ); } ) );
		std::printf( "drawing of a %s: %i contours, turns of %.0f degrees, %.1f in four times the size\n", Name, int(Outline.Contours.size()), Sharpest, Grown );
		CHECK( Grown < Limit );
	};
	CheckDrawing( "slope", 1, 5, 130, []( double X, double Y ) { return Y > 4 && Y < 28 && X > 4 + (28 - Y) * 0.5 && X < 12 + (28 - Y) * 0.5; } );
	CheckDrawing( "disc", 1, 28, 30, []( double X, double Y ) { return std::hypot( X - 16, Y - 16 ) < 12; } );
	CheckDrawing( "square hole", 2, 5, 95, []( double X, double Y ) { return X > 4 && X < 28 && Y > 4 && Y < 28 && !(X > 12 && X < 20 && Y > 12 && Y < 20); } );
	CheckDrawing( "thin slant", 1, 15, 181, []( double X, double Y ) { return X > 4 && X < 28 && std::fabs( X - Y ) < 0.6; } );

	const std::vector<uint8_t> Nothing( 64 );
	CHECK( TraceOutline( Nothing.data(), 8, 8, 8 ).IsEmpty() );
	CHECK( TraceDrawing( Nothing.data(), 8, 8, 8 ).IsEmpty() );

	// A letter that touches the border of its picture.
	const std::vector<uint8_t> Full( 64, 255 );
	std::vector<uint8_t> FullAgain( 64 );
	DrawOutline( TraceOutline( Full.data(), 8, 8, 8 ), FullAgain.data(), 8, 8, 8 );
	CHECK( Difference( Full, FullAgain ) < 8 );

	// Outlines that leave the picture are cut off.
	FOutline Outside;
	Outside.Contours = { { { -100, -100 }, { 100, -100 }, { 100, 100 }, { -100, 100 } } };
	DrawOutline( Outside, FullAgain.data(), 8, 8, 8 );
	CHECK( Sum( FullAgain ) > 63 );

	// What is no number, too large, or as flat as a line does not leave the picture either.
	const float Zero = 0, Endless = 1 / Zero;
	for( float Odd : { Endless, -Endless, Endless - Endless, 3e38f, -3e38f, 1e9f } )
		for( int Corner = 0; Corner < 6; ++Corner )
		{
			FOutline Shape;
			Shape.Contours = { { { 1, 1 }, { 7, 2 }, { 4, 7 } } };
			(Corner % 2 ? Shape.Contours[0][Corner / 2].Y : Shape.Contours[0][Corner / 2].X) = Odd;
			DrawOutline( Shape, FullAgain.data(), 8, 8, 8 );
		}
	FOutline Flat;
	Flat.Contours = { { { 0, 1e-42f }, { 5000, 0 }, { 5000, 2e-42f } } };
	DrawOutline( Flat, FullAgain.data(), 8, 8, 8 );
	CHECK( Sum( FullAgain ) < 0.1 );

	CHECK( Count == 2 );
	std::ifstream File( Count == 2 ? Arguments[1] : "", std::ios::binary );
	const std::vector<char> Bytes( (std::istreambuf_iterator<char>( File )), std::istreambuf_iterator<char>() );
	FTrueTypeFont Font;
	CHECK( Font.Load( reinterpret_cast<const uint8_t*>(Bytes.data()), Bytes.size() ) );
	FOutline Letter;
	float Advance = 0, MinX, MinY, MaxX, MaxY;
	CHECK( Font.GetOutline( 'H', Letter, Advance ) && Advance > 0 );
	Letter.GetBounds( MinX, MinY, MaxX, MaxY );
	CHECK( std::fabs( MaxY ) < 0.02 && std::fabs( MinY + 1 ) < 0.02 );
	CHECK( Font.GetOutline( 0xA9, Letter, Advance ) );
	CHECK( !Font.GetOutline( 0x4E2D, Letter, Advance ) );

	// Letters come back from a file made of them, and characters between them are missing.
	std::vector<FOutlineLetter> Letters;
	for( int Character : { 0x41, 0x42, 0x48, 0x4F, 0xE9, 0x2026 } )
	{
		FOutlineLetter From;
		From.Character = Character;
		CHECK( Font.GetOutline( Character, From.Outline, From.Advance ) );
		Letters.push_back( From );
	}
	const std::vector<uint8_t> Made = SaveTrueType( Letters, "Test", 0x12345678 );
	FTrueTypeFont Again;
	CHECK( Again.Load( Made.data(), Made.size() ) && Again.GetRevision() == 0x12345678 );
	for( const FOutlineLetter& From : Letters )
	{
		std::vector<uint8_t> Old( 64 * 64 ), New( 64 * 64 );
		CHECK( Again.GetOutline( From.Character, Letter, Advance ) && std::fabs( Advance - From.Advance ) < 0.01 );
		FOutline Source = From.Outline;
		Source.Transform( 40, 40, 4, 54 );
		Letter.Transform( 40, 40, 4, 54 );
		DrawOutline( Source, Old.data(), 64, 64, 64 );
		DrawOutline( Letter, New.data(), 64, 64, 64 );
		CHECK( Difference( Old, New ) < 4 );
	}
	CHECK( !Again.GetOutline( 'C', Letter, Advance ) && !Again.GetOutline( 0xFFFF, Letter, Advance ) );
	Letters.erase( Letters.begin() + 2 );
	const std::vector<uint8_t> WithoutH = SaveTrueType( Letters, "Test", 1 );
	CHECK( Again.Load( WithoutH.data(), WithoutH.size() ) && Again.GetOutline( 'A', Letter, Advance ) );

	FTrueTypeFont Broken;
	CHECK( !Broken.Load( Nothing.data(), Nothing.size() ) );

	// A damaged or cut file is refused or read in part, but never read past its end. Each copy has its exact size.
	std::vector<uint8_t> Picture( 32 * 32 );
	unsigned Seed = 1;
	const auto Random = [&Seed] { return Seed = Seed * 1103515245 + 12345, Seed >> 8; };
	int Opened = 0;
	for( int Run = 0; Run < 600 && !Bytes.empty(); ++Run )
	{
		const size_t Size = Run % 2 ? Bytes.size() : Random() % Bytes.size();
		const std::unique_ptr<uint8_t[]> Copy( new uint8_t[Size] );
		std::copy( Bytes.begin(), Bytes.begin() + Size, Copy.get() );
		for( int Index = 0; Index < Run % 20 && Size; ++Index )
			Copy[Random() % (Index % 2 ? Size : std::min<size_t>( Size, 600 ))] = uint8_t(Random());
		FTrueTypeFont Damaged;
		if( !Damaged.Load( Copy.get(), Size ) )
			continue;
		++Opened;
		for( int Character = 0; Character < 0x180; ++Character )
			if( Damaged.GetOutline( Character, Letter, Advance ) )
			{
				size_t Points = 0;
				for( const auto& Contour : Letter.Contours )
					Points += Contour.size();
				CHECK( Points < 4096 * 13 );
				Letter.Transform( 24, 24, 4, 26 );
				DrawOutline( Letter, Picture.data(), 32, 32, 32 );
			}
	}
	CHECK( Opened > 100 );

	std::printf( Failures ? "%d checks failed\n" : "Outline font tests passed\n", Failures );
	return Failures != 0;
}
