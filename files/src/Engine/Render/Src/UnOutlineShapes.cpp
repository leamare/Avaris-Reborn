/*=============================================================================
	UnOutlineShapes.cpp: Parts of the menus from shapes instead of their pictures.
=============================================================================*/

#include "Engine.h"
#include "OutlineFont.h"
#include "OutlinePages.h"
#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

static const TCHAR* ShapeConfig = TEXT("Shapes.ini");
static const TCHAR* TracedConfig = TEXT("TracedShapes.ini");

/*-----------------------------------------------------------------------------
	FShapePicture.
-----------------------------------------------------------------------------*/

struct FShapeColor
{
	FLOAT	R, G, B, A;		// From 0 to 1, the colors are not multiplied with A.
	FLOAT	X, Y;			// Where it is, if there are several.
};

struct FShapeCircle
{
	FLOAT	X, Y, Radius;
};

struct FShapeLayer
{
	std::vector<FShapeColor>					Colors;
	std::vector<std::vector<FOutlinePoint>>		Polygons;
	std::vector<FShapeCircle>					Circles;
	FLOAT										Edge = 0.f;		// Only a line along the inside of the edge, this wide.
};

struct FShapePicture::FData
{
	INT							Width = 0, Height = 0;
	UBOOL						KeepsBorders = 0;
	UBOOL						Traced = 0;			// Has no lines between pixels.
	DWORD						Replaces = 0;		// Checksum of the picture, 0 if it is to look like the shape.
	std::vector<FShapeLayer>	Layers;
};

FShapePicture::FShapePicture() : Data( new FData ) {}
FShapePicture::~FShapePicture() { delete Data; }
INT FShapePicture::GetWidth() const { return Data->Width; }
INT FShapePicture::GetHeight() const { return Data->Height; }
UBOOL FShapePicture::KeepsBorders() const { return Data->KeepsBorders; }

static const TCHAR* SkipBlanks( const TCHAR* Text )
{
	while( *Text == ' ' || *Text == '\t' )
		Text++;
	return Text;
}

static UBOOL ReadNumber( const TCHAR*& Text, FLOAT& Value )
{
	TCHAR* End;
	Value = strtod( Text, &End );
	if( End == Text || !(Value > -100000.f && Value < 100000.f) )		// "nan" and "inf" are numbers for strtod.
		return 0;
	Text = End;
	return 1;
}

static UBOOL ReadPlace( const TCHAR*& Text, FLOAT& X, FLOAT& Y )
{
	if( !ReadNumber( Text, X ) || *Text != ',' )
		return 0;
	Text++;
	return ReadNumber( Text, Y );
}

// See Shapes.ini.
static UBOOL ReadLayer( const TCHAR* Text, FShapeLayer& Layer )
{
	for( Text=SkipBlanks( Text ); *Text && *Text!='|'; Text=SkipBlanks( Text ) )
	{
		if( !appStrnicmp( Text, TEXT("edge"), 4 ) )
		{
			Text = SkipBlanks( Text + 4 );
			if( !ReadNumber( Text, Layer.Edge ) || Layer.Edge <= 0.f )
				return 0;
			continue;
		}
		TCHAR* End;
		const DWORD Value = strtoul( Text, &End, 16 );
		if( End - Text != 8 )
			return 0;
		FShapeColor Color = { (Value >> 24) / 255.f, (Value >> 16 & 255) / 255.f, (Value >> 8 & 255) / 255.f, (Value & 255) / 255.f, 0.f, 0.f };
		Text = End;
		if( *Text == '@' && !ReadPlace( ++Text, Color.X, Color.Y ) )
			return 0;
		Layer.Colors.push_back( Color );
	}
	while( *Text == '|' )
	{
		Text = SkipBlanks( Text + 1 );
		if( !appStrnicmp( Text, TEXT("circle"), 6 ) )
		{
			FShapeCircle Circle;
			Text = SkipBlanks( Text + 6 );
			if( !ReadPlace( Text, Circle.X, Circle.Y ) || !ReadNumber( Text, Circle.Radius ) )
				return 0;
			Layer.Circles.push_back( Circle );
			Text = SkipBlanks( Text );
			continue;
		}
		std::vector<FOutlinePoint> Polygon;
		for( ; *Text && *Text!='|'; Text=SkipBlanks( Text ) )
		{
			FOutlinePoint Point;
			if( !ReadPlace( Text, Point.X, Point.Y ) )
				return 0;
			Polygon.push_back( Point );
		}
		if( Polygon.size() < 3 )
			return 0;
		Layer.Polygons.push_back( Polygon );
	}
	return !*Text && Layer.Colors.size() && (Layer.Polygons.size() || Layer.Circles.size());
}

UBOOL FShapePicture::Load( const TCHAR* Section, const TCHAR* Config )
{
	guard(FShapePicture::Load);

	Data->Layers.clear();
	FString Source = Section, Value, Flip;
	if( GConfig->GetString( Section, TEXT("Like"), Value, Config ) )
	{
		Source = Value;
		GConfig->GetString( Section, TEXT("Flip"), Flip, Config );
	}
	if( !GConfig->GetString( *Source, TEXT("Size"), Value, Config ) )
		return 0;
	Data->Width = appAtoi( *Value );
	Data->Height = Value.InStr( TEXT("x") ) >= 0 ? appAtoi( *Value.Mid( Value.InStr( TEXT("x") ) + 1 ) ) : 0;
	Data->KeepsBorders = GConfig->GetString( *Source, TEXT("Borders"), Value, Config ) && Value == TEXT("Keep");
	Data->Traced = GConfig->GetString( *Source, TEXT("Traced"), Value, Config ) && appAtoi( *Value );
	Data->Replaces = GConfig->GetString( Section, TEXT("Replaces"), Value, Config ) ? strtoul( *Value, NULL, 16 ) : 0;
	UBOOL Good = Data->Width > 0 && Data->Height > 0;
	for( INT i=0; Good && GConfig->GetString( *Source, *FString::Printf( TEXT("Layer%i"), i ), Value, Config ); i++ )
	{
		Data->Layers.emplace_back();
		Good = ReadLayer( *Value, Data->Layers.back() );
	}
	if( !Good || Data->Layers.empty() )
	{
		debugf( NAME_Warning, TEXT("%s: %s can not be read"), Config, *Source );
		Data->Layers.clear();
		return 0;
	}

	const UBOOL FlipX = Flip == TEXT("H"), FlipY = Flip == TEXT("V");
	for( FShapeLayer& Layer : Data->Layers )
	{
		for( FShapeColor& Color : Layer.Colors )
		{
			Color.X = FlipX ? Data->Width - Color.X : Color.X;
			Color.Y = FlipY ? Data->Height - Color.Y : Color.Y;
		}
		for( FShapeCircle& Circle : Layer.Circles )
		{
			Circle.X = FlipX ? Data->Width - Circle.X : Circle.X;
			Circle.Y = FlipY ? Data->Height - Circle.Y : Circle.Y;
		}
		for( std::vector<FOutlinePoint>& Polygon : Layer.Polygons )
		{
			FLOAT Area = 0.f;
			for( FOutlinePoint& Point : Polygon )
			{
				Point.X = FlipX ? Data->Width - Point.X : Point.X;
				Point.Y = FlipY ? Data->Height - Point.Y : Point.Y;
			}
			for( size_t i=0; i<Polygon.size(); i++ )
			{
				const FOutlinePoint& Next = Polygon[(i + 1) % Polygon.size()];
				Area += Polygon[i].X * Next.Y - Next.X * Polygon[i].Y;
			}
			// One that runs the other way would be a hole. A traced picture has some.
			if( Area < 0.f && !Data->Traced )
				std::reverse( Polygon.begin(), Polygon.end() );
		}
	}
	return 1;

	unguard;
}

//
// Lines between pixels of the picture become lines between pixels of the screen, so thin ones do not get blurred.
// Both sides are the same.
//
static FLOAT SnapPlace( FLOAT Place, INT Size, INT Pixels )
{
	const FLOAT Scale = (FLOAT)Pixels / Size;
	if( Scale < 1.f || Place < 0.f || Place > Size )
		return Place * Scale;
	if( Place > Size / 2.f )
		return Pixels - SnapPlace( Size - Place, Size, Pixels );
	const INT Whole = appFloor( Place );
	const FLOAT Low = appFloor( Whole * Scale + 0.5f );
	const FLOAT High = Whole + 1 > Size / 2.f ? (Whole + 1) * Scale : appFloor( (Whole + 1) * Scale + 0.5f );
	return Low + (Place - Whole) * (High - Low);
}

// With borders of their own size, the halves of the shape stay at the sides and what is between them gets longer.
static FLOAT GetPlace( FLOAT Place, INT Size, INT Pixels, FLOAT Border )
{
	if( Border <= 0.f )
		return SnapPlace( Place, Size, Pixels );
	const UBOOL bFar = Place > Size / 2.f;
	const FLOAT Side = ::Min( SnapPlace( bFar ? Size - Place : Place, Size, appRound( Size * Border ) ), Pixels / 2.f );
	return bFar ? Pixels - Side : Side;
}

static FShapeColor GetLayerColor( const FShapeLayer& Layer, FLOAT X, FLOAT Y )
{
	const std::vector<FShapeColor>& Colors = Layer.Colors;
	if( Colors.size() == 1 )
		return Colors[0];
	const FLOAT DirX = Colors.back().X - Colors[0].X, DirY = Colors.back().Y - Colors[0].Y;
	const auto Along = [&]( FLOAT PX, FLOAT PY ) { return (PX - Colors[0].X) * DirX + (PY - Colors[0].Y) * DirY; };
	const FLOAT Place = Along( X, Y );
	if( Place <= 0.f )
		return Colors[0];
	for( size_t i=1; i<Colors.size(); i++ )
	{
		const FLOAT From = Along( Colors[i-1].X, Colors[i-1].Y ), To = Along( Colors[i].X, Colors[i].Y );
		if( Place >= To || To <= From )
			continue;
		const FLOAT Part = (Place - From) / (To - From);
		const FShapeColor &A = Colors[i-1], &B = Colors[i];
		return FShapeColor{ A.R + (B.R - A.R) * Part, A.G + (B.G - A.G) * Part, A.B + (B.B - A.B) * Part, A.A + (B.A - A.A) * Part, 0.f, 0.f };
	}
	return Colors.back();
}

//
// Leaves only the pixels that are not farther than Thickness from the outline.
//
static void KeepEdge( const FOutline& Outline, FLOAT Thickness, std::vector<BYTE>& Cover, INT Width, INT Height )
{
	const FLOAT Reach = Thickness + 1.f;
	std::vector<FLOAT> Distances( Cover.size(), Reach );
	for( const std::vector<FOutlinePoint>& Contour : Outline.Contours )
		for( size_t i=0; i<Contour.size(); i++ )
		{
			const FOutlinePoint &A = Contour[i], &B = Contour[(i + 1) % Contour.size()];
			const FLOAT DirX = B.X - A.X, DirY = B.Y - A.Y, Length = DirX * DirX + DirY * DirY;
			const INT MinX = ::Max( appFloor( ::Min( A.X, B.X ) - Reach ), 0 ), MaxX = ::Min( appCeil( ::Max( A.X, B.X ) + Reach ), Width );
			const INT MinY = ::Max( appFloor( ::Min( A.Y, B.Y ) - Reach ), 0 ), MaxY = ::Min( appCeil( ::Max( A.Y, B.Y ) + Reach ), Height );
			for( INT Y=MinY; Y<MaxY; Y++ )
				for( INT X=MinX; X<MaxX; X++ )
				{
					const FLOAT PX = X + 0.5f - A.X, PY = Y + 0.5f - A.Y;
					const FLOAT Along = Length > 0.f ? Clamp( (PX * DirX + PY * DirY) / Length, 0.f, 1.f ) : 0.f;
					FLOAT& Distance = Distances[Y * Width + X];
					Distance = ::Min( Distance, appSqrt( Square( PX - DirX * Along ) + Square( PY - DirY * Along ) ) );
				}
		}
	for( size_t i=0; i<Cover.size(); i++ )
		Cover[i] = appRound( Cover[i] * Clamp( Thickness + 0.5f - Distances[i], 0.f, 1.f ) );
}

void FShapePicture::Render( INT Width, INT Height, TArray<FColor>& Colors, FLOAT Border ) const
{
	guard(FShapePicture::Render);

	const FLOAT ScaleX = (FLOAT)Width / Data->Width, ScaleY = (FLOAT)Height / Data->Height;
	std::vector<FPlane> Sum( Width * Height, FPlane(0.f,0.f,0.f,0.f) );		// Colors multiplied with W.
	std::vector<BYTE> Cover( Width * Height );
	for( const FShapeLayer& Layer : Data->Layers )
	{
		FOutline Outline;
		for( const std::vector<FOutlinePoint>& Polygon : Layer.Polygons )
		{
			Outline.Contours.push_back( Polygon );
			for( FOutlinePoint& Point : Outline.Contours.back() )
			{
				Point.X = Data->Traced ? Point.X * ScaleX : GetPlace( Point.X, Data->Width, Width, Border );
				Point.Y = Data->Traced ? Point.Y * ScaleY : GetPlace( Point.Y, Data->Height, Height, Border );
			}
		}
		for( const FShapeCircle& Circle : Layer.Circles )
		{
			const INT Count = Clamp<INT>( appRound( Circle.Radius * ::Max( ScaleX, ScaleY ) * 2.f ), 16, 256 );
			Outline.Contours.emplace_back();
			for( INT i=0; i<Count; i++ )
			{
				const FLOAT Angle = 2.f * PI * i / Count;
				Outline.Contours.back().push_back( FOutlinePoint{ (Circle.X + Circle.Radius * appCos( Angle )) * ScaleX, (Circle.Y + Circle.Radius * appSin( Angle )) * ScaleY } );
			}
		}
		std::fill( Cover.begin(), Cover.end(), 0 );
		DrawOutline( Outline, &Cover[0], Width, Width, Height );
		if( Layer.Edge > 0.f )
			KeepEdge( Outline, ::Max( Layer.Edge * (ScaleX + ScaleY) / 2.f, 1.f ), Cover, Width, Height );
		for( INT Y=0; Y<Height; Y++ )
			for( INT X=0; X<Width; X++ )
				if( Cover[Y * Width + X] )
				{
					const FShapeColor Color = GetLayerColor( Layer, (X + 0.5f) / ScaleX, (Y + 0.5f) / ScaleY );
					const FLOAT Part = Cover[Y * Width + X] / 255.f;
					FPlane& Out = Sum[Y * Width + X];
					Out.X += (Color.R * Color.A - Out.X) * Part;
					Out.Y += (Color.G * Color.A - Out.Y) * Part;
					Out.Z += (Color.B * Color.A - Out.Z) * Part;
					Out.W += (Color.A - Out.W) * Part;
				}
	}

	Colors.Empty();
	Colors.Add( (Width + 2) * (Height + 2) );
	for( INT Y=0; Y<Height+2; Y++ )
		for( INT X=0; X<Width+2; X++ )
		{
			const FPlane& From = Sum[Clamp( Y - 1, 0, Height - 1 ) * Width + Clamp( X - 1, 0, Width - 1 )];
			const FLOAT Scale = From.W > 0.001f ? 255.f / From.W : 0.f;
			Colors(Y * (Width + 2) + X) = FColor( Clamp( appRound( From.X * Scale ), 0, 255 ), Clamp( appRound( From.Y * Scale ), 0, 255 ),
				Clamp( appRound( From.Z * Scale ), 0, 255 ), Clamp( appRound( From.W * 255.f ), 0, 255 ) );
		}

	unguard;
}

FLOAT FShapePicture::Compare( const TArray<FColor>& Colors ) const
{
	guard(FShapePicture::Compare);

	TArray<FColor> Own;
	Render( Data->Width, Data->Height, Own );
	DOUBLE Sum = 0.0;
	for( INT Y=0; Y<Data->Height; Y++ )
		for( INT X=0; X<Data->Width; X++ )
		{
			const FColor A = Own((Y + 1) * (Data->Width + 2) + X + 1), B = Colors(Y * Data->Width + X);
			const INT Color = ::Max( Abs( A.R * A.A - B.R * B.A ), ::Max( Abs( A.G * A.A - B.G * B.A ), Abs( A.B * A.A - B.B * B.A ) ) ) / 255;
			Sum += ::Max( Color, Abs( A.A - B.A ) );
		}
	return Sum / (255.0 * Data->Width * Data->Height);

	unguard;
}

UBOOL FShapePicture::IsFor( INT Width, INT Height, const TArray<FColor>& Colors, FLOAT Limit ) const
{
	if( Width != Data->Width || Height != Data->Height || Colors.Num() < Width * Height )
		return 0;
	return Data->Replaces ? GetChecksum( Width, Height, Colors ) == Data->Replaces : Compare( Colors ) <= Limit;
}

DWORD FShapePicture::GetChecksum( INT Width, INT Height, const TArray<FColor>& Colors )
{
	return appMemCrc( &Colors(0), Width * Height * sizeof(FColor) );
}

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

struct FDrawnShape
{
	INT		Page = INDEX_NONE;
	INT		U = 0, V = 0;
	QWORD	Asked = 0;			// The frame that needed this size first.
};

// Width, height, and the size of the borders in 64ths, 0 if they are scaled with the rest.
typedef std::array<INT,3> FShapeSize;

struct FMenuShape
{
	FShapePicture							Picture;
	std::map<FShapeSize,FDrawnShape>		Sizes;
	INT										Generation = 0;

	// A sheet of icons only has these, some may be missing.
	INT										CellWidth = 0, CellHeight = 0, Columns = 0;
	std::vector<std::unique_ptr<FMenuShape>>	Cells;
};

static UObject* GetPackage( UObject* Object )
{
	while( Object->GetOuter() )
		Object = Object->GetOuter();
	return Object;
}

/*-----------------------------------------------------------------------------
	Icons of weapons.

	Each one is there twice, side by side: as a line of one pixel and filled.
	The line is the edge of the filled one, which is large enough to trace it.
-----------------------------------------------------------------------------*/

struct FIconSheet
{
	INT						Width, Height, CellWidth, CellHeight;
	const TArray<FColor>&	Colors;

	INT GetColumns() const { return Width / CellWidth; }
	INT GetCount() const { return GetColumns() * (Height / CellHeight); }
	BYTE GetAlpha( INT Cell, INT X, INT Y ) const
	{
		if( X < 0 || Y < 0 || X >= CellWidth || Y >= CellHeight )
			return 0;
		return Colors((Cell / GetColumns() * CellHeight + Y) * Width + Cell % GetColumns() * CellWidth + X).A;
	}
	UBOOL IsOpaque( INT Cell, INT X, INT Y ) const { return GetAlpha( Cell, X, Y ) > 127; }
	UBOOL IsEdge( INT Cell, INT X, INT Y ) const
	{
		return IsOpaque( Cell, X, Y ) && !(IsOpaque( Cell, X - 1, Y ) && IsOpaque( Cell, X + 1, Y ) && IsOpaque( Cell, X, Y - 1 ) && IsOpaque( Cell, X, Y + 1 ));
	}
	UBOOL IsEmpty( INT Cell ) const
	{
		for( INT Y=0; Y<CellHeight; Y++ )
			for( INT X=0; X<CellWidth; X++ )
				if( IsOpaque( Cell, X, Y ) )
					return 0;
		return 1;
	}
	// How much of a line lies on the edge of the other cell or next to it, and how much of that edge has a line.
	UBOOL IsSoftEdge( INT Line, INT Filled ) const
	{
		INT Lines = 0, OnEdge = 0, Edges = 0, HasLine = 0;
		for( INT Y=0; Y<CellHeight; Y++ )
			for( INT X=0; X<CellWidth; X++ )
			{
				const INT Alpha = GetAlpha( Line, X, Y );
				const UBOOL bEdge = IsEdge( Filled, X, Y );
				UBOOL bNear = 0;
				INT Most = 0;
				for( INT DY=-1; DY<=1; DY++ )
					for( INT DX=-1; DX<=1; DX++ )
					{
						bNear |= IsEdge( Filled, X + DX, Y + DY );
						Most = ::Max<INT>( Most, GetAlpha( Line, X + DX, Y + DY ) );
					}
				Lines += Alpha;
				OnEdge += bNear ? Alpha : 0;
				Edges += bEdge;
				HasLine += bEdge && Most > 64;
			}
		return OnEdge > Lines * 0.85f && HasLine > Edges * 0.85f;
	}
	// Whether a cell is the edge of the other one, which may be a pixel beside its place.
	UBOOL FindEdge( INT Line, INT Filled, INT& MoveX, INT& MoveY ) const
	{
		INT Best = 0, Most = 0;
		for( INT DY=-1; DY<=1; DY++ )
			for( INT DX=-1; DX<=1; DX++ )
			{
				INT Both = 0, Lines = 0, Edges = 0;
				for( INT Y=0; Y<CellHeight; Y++ )
					for( INT X=0; X<CellWidth; X++ )
					{
						const UBOOL A = IsOpaque( Line, X, Y ), B = IsEdge( Filled, X - DX, Y - DY );
						Lines += A;
						Edges += B;
						Both += A && B;
					}
				if( Both > Best )
				{
					Best = Both;
					Most = ::Max( Lines, Edges );
					MoveX = DX;
					MoveY = DY;
				}
			}
		if( Best > Most * 0.8f )
			return 1;
		// Lines with shades cover few pixels by half.
		MoveX = MoveY = 0;
		return IsSoftEdge( Line, Filled );
	}
	// How far the mean pixel is off, from 0 to 1.
	FLOAT Compare( INT Cell, const FShapePicture& Picture ) const
	{
		TArray<FColor> Own;
		Picture.Render( CellWidth, CellHeight, Own );
		DOUBLE Sum = 0.0;
		for( INT Y=0; Y<CellHeight; Y++ )
			for( INT X=0; X<CellWidth; X++ )
				Sum += Abs( Own((Y + 1) * (CellWidth + 2) + X + 1).A - GetAlpha( Cell, X, Y ) );
		return Sum / (255.0 * CellWidth * CellHeight);
	}
};

static FString GetCellSection( const TCHAR* Name, INT Cell )
{
	return FString::Printf( TEXT("%s.%i"), Name, Cell );
}

static void WriteTracedCell( const TCHAR* Section, const FIconSheet& Sheet, const FOutline& Outline, UBOOL bEdge, FLOAT MoveX, FLOAT MoveY, const TCHAR* Config )
{
	std::string Layer = bEdge ? "FFFFFFFF edge 1" : "FFFFFFFF";
	for( const std::vector<FOutlinePoint>& Contour : Outline.Contours )
	{
		Layer += " |";
		for( const FOutlinePoint& Point : Contour )
		{
			char Text[64];
			snprintf( Text, sizeof(Text), " %.2f,%.2f", Point.X + MoveX, Point.Y + MoveY );
			Layer += Text;
		}
	}
	GConfig->SetString( Section, TEXT("Size"), *FString::Printf( TEXT("%ix%i"), Sheet.CellWidth, Sheet.CellHeight ), Config );
	GConfig->SetString( Section, TEXT("Traced"), TEXT("1"), Config );
	GConfig->SetString( Section, TEXT("Layer0"), Layer.c_str(), Config );
}

//
// Made once and kept beside the other files, until the picture or the way to make them changes.
//
void FShapePicture::TraceIcons( const TCHAR* Name, INT Width, INT Height, const TArray<FColor>& Colors, INT CellWidth, INT CellHeight, const TCHAR* Config )
{
	guard(FShapePicture::TraceIcons);

	const FIconSheet Sheet = { Width, Height, CellWidth, CellHeight, Colors };
	const INT Version = 2;
	const FString Revision = FString::Printf( TEXT("%i-%08X"), Version, FShapePicture::GetChecksum( Sheet.Width, Sheet.Height, Sheet.Colors ) );
	FString Known;
	if( GConfig->GetString( Name, TEXT("Revision"), Known, Config ) && Known == Revision )
		return;

	std::vector<BYTE> Alpha( Sheet.CellWidth * Sheet.CellHeight );
	const auto Trace = [&]( INT Cell )
	{
		for( INT Y=0; Y<Sheet.CellHeight; Y++ )
			for( INT X=0; X<Sheet.CellWidth; X++ )
				Alpha[Y * Sheet.CellWidth + X] = Sheet.GetAlpha( Cell, X, Y );
		return TraceDrawing( &Alpha[0], Sheet.CellWidth, Sheet.CellWidth, Sheet.CellHeight );
	};
	FString Used;
	for( INT Cell=0; Cell<Sheet.GetCount(); Cell++ )
	{
		if( Sheet.IsEmpty( Cell ) )
			continue;
		INT MoveX = 0, MoveY = 0;
		const UBOOL bPair = Cell % Sheet.GetColumns() == 0 && Sheet.GetColumns() > 1 && !Sheet.IsEmpty( Cell + 1 ) && Sheet.FindEdge( Cell, Cell + 1, MoveX, MoveY );
		const FOutline Outline = Trace( bPair ? Cell + 1 : Cell );
		const INT Last = bPair ? Cell + 1 : Cell;
		for( INT Written=Cell; Written<=Last && !Outline.IsEmpty(); Written++ )
		{
			const UBOOL bEdge = bPair && Written == Cell;
			const FString Section = GetCellSection( Name, Written );
			WriteTracedCell( *Section, Sheet, Outline, bEdge, bEdge ? MoveX : 0.f, bEdge ? MoveY : 0.f, Config );
			// One that did not work out stays a picture.
			FShapePicture Picture;
			if( Picture.Load( *Section, Config ) && Sheet.Compare( Written, Picture ) < (bEdge ? 0.08f : 0.04f) )
				Used += FString::Printf( TEXT("%s%i"), Used.Len() ? TEXT(",") : TEXT(""), Written );
			else
				debugf( NAME_Warning, TEXT("Shapes.ini: icon %s can not be traced"), *Section );
		}
		Cell = Last;
	}
	GConfig->SetString( Name, TEXT("Revision"), *Revision, Config );
	GConfig->SetString( Name, TEXT("Icons"), *Used, Config );
	GConfig->Flush( 0, Config );

	unguard;
}

static UBOOL LoadIcons( FMenuShape& Shape, const TCHAR* Name, const FIconSheet& Sheet )
{
	guard(LoadIcons);

	if( Sheet.CellWidth <= 0 || Sheet.CellHeight <= 0 || Sheet.Width % Sheet.CellWidth || Sheet.Height % Sheet.CellHeight )
		return 0;
	FShapePicture::TraceIcons( Name, Sheet.Width, Sheet.Height, Sheet.Colors, Sheet.CellWidth, Sheet.CellHeight, TracedConfig );
	Shape.CellWidth = Sheet.CellWidth;
	Shape.CellHeight = Sheet.CellHeight;
	Shape.Columns = Sheet.GetColumns();
	Shape.Cells.resize( Sheet.GetCount() );
	FString Icons, Icon;
	GConfig->GetString( Name, TEXT("Icons"), Icons, TracedConfig );
	while( Icons.Len() )
	{
		if( !Icons.Split( TEXT(","), &Icon, &Icons ) )
		{
			Icon = Icons;
			Icons = TEXT("");
		}
		const INT Cell = appAtoi( *Icon );
		std::unique_ptr<FMenuShape> Part( new FMenuShape );
		if( Cell >= 0 && Cell < Sheet.GetCount() && Part->Picture.Load( *GetCellSection( Name, Cell ), TracedConfig )
			&& Part->Picture.GetWidth() == Sheet.CellWidth && Part->Picture.GetHeight() == Sheet.CellHeight )
			Shape.Cells[Cell] = std::move( Part );
	}
	return 1;

	unguard;
}

//
// NULL if there is no shape for the material.
//
static FMenuShape* FindShape( UCanvas* Canvas, UMaterial* Material )
{
	guard(FindShape);

	if( GIsEditor || !Material || Material->GetClass() != UTexture::StaticClass() )
		return NULL;
	if( Canvas->Viewport && !Canvas->Viewport->GetOuterUClient()->OutlineText )
		return NULL;

	// By name, the object may be another one after a level was loaded.
	static std::map<std::pair<INT,INT>,std::unique_ptr<FMenuShape>> Shapes;
	const std::pair<INT,INT> Key( GetPackage( Material )->GetFName().GetIndex(), Material->GetFName().GetIndex() );
	auto Found = Shapes.find( Key );
	if( Found != Shapes.end() )
		return Found->second.get();

	std::unique_ptr<FMenuShape>& Result = Shapes[Key];
	const FString Name = FString::Printf( TEXT("%s.%s"), GetPackage( Material )->GetName(), Material->GetName() );
	std::unique_ptr<FMenuShape> Shape( new FMenuShape );
	INT Width = 0, Height = 0;
	TArray<FColor> Colors;
	FString Cells;
	if( GConfig->GetString( *Name, TEXT("Icons"), Cells, ShapeConfig ) )
	{
		const INT Middle = Cells.InStr( TEXT("x") );
		if( !ReadTexturePicture( (UTexture*)Material, Width, Height, Colors )
			|| !LoadIcons( *Shape, *Name, FIconSheet{ Width, Height, appAtoi( *Cells ), Middle >= 0 ? appAtoi( *Cells.Mid( Middle + 1 ) ) : 0, Colors } ) )
		{
			debugf( NAME_Warning, TEXT("Shapes.ini: the icons of %s can not be read"), *Name );
			return NULL;
		}
		Result = std::move( Shape );
		return Result.get();
	}
	if( !Shape->Picture.Load( *Name, ShapeConfig ) )
		return NULL;

	if( !ReadTexturePicture( (UTexture*)Material, Width, Height, Colors ) || !Shape->Picture.IsFor( Width, Height, Colors, 0.08f ) )
	{
		debugf( NAME_Warning, TEXT("Shapes.ini: %s is another picture"), *Name );
		return NULL;
	}
	Result = std::move( Shape );
	return Result.get();

	unguard;
}

//
// The shape in a size, or in the nearest one there is while the size changes from frame to frame.
//
static const FDrawnShape* GetDrawnShape( FMenuShape& Shape, INT& Width, INT& Height, FLOAT Border=0.f )
{
	guard(GetDrawnShape);

	const INT Generation = FOutlinePages::GetGeneration();
	if( Shape.Generation != Generation )
	{
		Shape.Generation = Generation;
		Shape.Sizes.clear();
	}
	FDrawnShape& Exact = Shape.Sizes[FShapeSize{ Width, Height, appRound( Border * 64.f ) }];
	if( Exact.Page != INDEX_NONE )
		return &Exact;
	if( !Exact.Asked )
		Exact.Asked = GTicks;
	if( Exact.Asked == GTicks )
	{
		const FDrawnShape* Nearest = NULL;
		INT BestWidth = 0, BestHeight = 0, BestOff = 0;
		for( const auto& Size : Shape.Sizes )
		{
			const INT Off = Abs( Size.first[0] - Width ) + Abs( Size.first[1] - Height );
			if( Size.second.Page != INDEX_NONE && Size.first[2] == appRound( Border * 64.f ) && (!Nearest || Off < BestOff) )
			{
				Nearest = &Size.second;
				BestWidth = Size.first[0];
				BestHeight = Size.first[1];
				BestOff = Off;
			}
		}
		if( Nearest )
		{
			Width = BestWidth;
			Height = BestHeight;
			return Nearest;
		}
	}
	Exact.Page = FOutlinePages::Reserve( Width, Height, Exact.U, Exact.V );
	if( Exact.Page == INDEX_NONE )
		return NULL;
	TArray<FColor> Colors;
	Shape.Picture.Render( Width, Height, Colors, Border );
	FOutlinePages::Write( Exact.Page, Exact.U, Exact.V, Width, Height, &Colors(0) );
	return &Exact;

	unguard;
}

static FLOAT GetScale( UCanvas* Canvas )
{
	const FLOAT Scale = Canvas->GetCanvasUtil()->VirtualScale;
	return Scale > 0.f ? Scale : 1.f;
}

static UBOOL CanDraw( UCanvas* Canvas )
{
	return Canvas->Style == STY_Alpha || Canvas->Style == STY_Masked;
}

// All in pixels of the window and of the page.
static void DrawPart( UCanvas* Canvas, const FDrawnShape& Drawn, FLOAT X0, FLOAT Y0, FLOAT X1, FLOAT Y1, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL,
	FPlane Color, UBOOL FlipX=0, UBOOL FlipY=0 )
{
	if( X1 <= X0 || Y1 <= Y0 )
		return;
	const FCanvasUtil* Util = Canvas->GetCanvasUtil();
	Util->MapToLogical( X0, Y0 );
	Util->MapToLogical( X1, Y1 );
	UMaterial* Page = FOutlinePages::GetMaterial( Drawn.Page );
	U += Drawn.U;
	V += Drawn.V;
	// The canvas mirrors around the middle of the texture, which is the whole page here.
	if( FlipX )
		U = Page->MaterialUSize() - U - UL;
	if( FlipY )
		V = Page->MaterialVSize() - V - VL;
	Canvas->DrawTile( Page, X0, Y0, X1 - X0, Y1 - Y0, U, V, UL, VL, 0.f, Color, FlipX, FlipY );
}

UBOOL FOutlineShapes::IsEnabled()
{
	return !GIsEditor && UGameEngine::GEngine && UGameEngine::GEngine->Client && UGameEngine::GEngine->Client->OutlineText;
}

INT FOutlineShapes::GetEnlargement( UTexture* Texture, FString& Name )
{
	guard(FOutlineShapes::GetEnlargement);

	if( !Texture || !IsEnabled() )
		return 1;
	FString Value;
	Name = FString::Printf( TEXT("%s.%s"), GetPackage( Texture )->GetName(), Texture->GetName() );
	return GConfig->GetString( *Name, TEXT("Enlarge"), Value, ShapeConfig ) && appAtoi( *Value ) == 4 ? 4 : 1;

	unguard;
}

// The elements of the HUD come with a matrix, which mostly only moves and scales them. FALSE if it turns the box.
static UBOOL MoveBox( const FMatrix& Transform, FLOAT& X, FLOAT& Y, FLOAT& XL, FLOAT& YL )
{
	const FVector Start = Transform.TransformFVector( FVector( X, Y, 0.f ) ), End = Transform.TransformFVector( FVector( X + XL, Y + YL, 0.f ) ),
		Corner = Transform.TransformFVector( FVector( X + XL, Y, 0.f ) );
	if( Abs( Corner.X - End.X ) > 0.01f || Abs( Corner.Y - Start.Y ) > 0.01f )
		return 0;
	X = Start.X;
	Y = Start.Y;
	XL = End.X - Start.X;
	YL = End.Y - Start.Y;
	return 1;
}

UBOOL FOutlineShapes::Draw( UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL,
	FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FPlane Color, UBOOL FlipX, UBOOL FlipY, const FMatrix* Transform )
{
	guard(FOutlineShapes::Draw);

	if( Transform && !MoveBox( *Transform, X, Y, XL, YL ) )
		return 0;
	if( !CanDraw( Canvas ) || XL <= 0.f || YL <= 0.f || UL <= 0.f || VL <= 0.f )
		return 0;
	FMenuShape* Shape = FindShape( Canvas, Material );
	if( !Shape )
		return 0;
	if( Shape->Cells.size() )
	{
		// Only a part of a single icon can be drawn.
		const INT Column = appFloor( U / Shape->CellWidth ), Row = appFloor( V / Shape->CellHeight ), Cell = Row * Shape->Columns + Column;
		if( Column < 0 || Row < 0 || Column >= Shape->Columns || Cell >= (INT)Shape->Cells.size() || !Shape->Cells[Cell] )
			return 0;
		U -= Column * Shape->CellWidth;
		V -= Row * Shape->CellHeight;
		Shape = Shape->Cells[Cell].get();
	}
	const INT USize = Shape->Picture.GetWidth(), VSize = Shape->Picture.GetHeight();
	if( U < 0.f || V < 0.f || U + UL > USize || V + VL > VSize )
		return 0;
	const FLOAT Border = Shape->Picture.KeepsBorders() ? GetScale( Canvas ) : 0.f;

	FLOAT X0 = X, Y0 = Y, X1 = X + XL, Y1 = Y + YL;
	Canvas->GetCanvasUtil()->MapToPhysical( X0, Y0 );
	Canvas->GetCanvasUtil()->MapToPhysical( X1, Y1 );
	X0 = appRound( X0 );
	Y0 = appRound( Y0 );
	X1 = ::Max<FLOAT>( appRound( X1 ), X0 + 1.f );
	Y1 = ::Max<FLOAT>( appRound( Y1 ), Y0 + 1.f );
	INT Width = ::Max( appRound( (X1 - X0) * USize / UL ), 1 ), Height = ::Max( appRound( (Y1 - Y0) * VSize / VL ), 1 );
	const FDrawnShape* Drawn = GetDrawnShape( *Shape, Width, Height, Border );
	if( !Drawn )
		return 0;
	const FLOAT ScaleX = (FLOAT)Width / USize, ScaleY = (FLOAT)Height / VSize;
	if( FlipX )
		U = USize - U - UL;
	if( FlipY )
		V = VSize - V - VL;
	const BYTE Style = Canvas->Style;
	Canvas->Style = STY_Alpha;
	DrawPart( Canvas, *Drawn, X0, Y0, X1, Y1, U * ScaleX, V * ScaleY, UL * ScaleX, VL * ScaleY, Color, FlipX, FlipY );
	Canvas->Style = Style;
	return 1;

	unguard;
}

UBOOL FOutlineShapes::DrawStretched( UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FPlane Color )
{
	guard(FOutlineShapes::DrawStretched);

	if( !CanDraw( Canvas ) || XL <= 0.f || YL <= 0.f )
		return 0;
	FMenuShape* Shape = FindShape( Canvas, Material );
	if( !Shape || Shape->Cells.size() )
		return 0;

	if( Shape->Picture.KeepsBorders() )
		return Draw( Canvas, Material, X, Y, XL, YL, 0.f, 0.f, Shape->Picture.GetWidth(), Shape->Picture.GetHeight(), Color, 0, 0 );

	const FCanvasUtil* Util = Canvas->GetCanvasUtil();
	const FLOAT Scale = GetScale( Canvas );
	FLOAT X0 = X, Y0 = Y, X1 = X + XL, Y1 = Y + YL;
	Util->MapToPhysical( X0, Y0 );
	Util->MapToPhysical( X1, Y1 );
	INT Width = ::Max( appRound( Shape->Picture.GetWidth() * Scale ), 2 ), Height = ::Max( appRound( Shape->Picture.GetHeight() * Scale ), 2 );
	// A box that only differs by the rounding has no middle, which would break slanted lines.
	const INT BoxWidth = appRound( X1 ) - appRound( X0 ), BoxHeight = appRound( Y1 ) - appRound( Y0 );
	if( BoxWidth > 0 && Abs( BoxWidth - Width ) <= 2 )
		Width = BoxWidth;
	if( BoxHeight > 0 && Abs( BoxHeight - Height ) <= 2 )
		Height = BoxHeight;
	const FDrawnShape* Drawn = GetDrawnShape( *Shape, Width, Height );
	if( !Drawn )
		return 0;

	// The borders keep the size of the picture, and show less of it when the box is smaller. The middle repeats one pixel.
	const INT Sizes[2] = { Width, Height }, Starts[2] = { appRound( X0 ), appRound( Y0 ) }, Ends[2] = { appRound( X1 ), appRound( Y1 ) };
	FLOAT Places[2][4], Parts[2][3], Lengths[2][3];
	for( INT Axis=0; Axis<2; Axis++ )
	{
		const INT Size = Sizes[Axis], Box = ::Max( Ends[Axis] - Starts[Axis], 1 ), Shown = ::Min( Size, Box ), First = Shown / 2, Last = Shown - First;
		Places[Axis][0] = Starts[Axis];
		Places[Axis][1] = Starts[Axis] + First;
		Places[Axis][2] = Starts[Axis] + Box - Last;
		Places[Axis][3] = Starts[Axis] + Box;
		Parts[Axis][0] = 0.f;
		Lengths[Axis][0] = First;
		Parts[Axis][1] = First + 0.5f;
		Lengths[Axis][1] = 0.f;
		Parts[Axis][2] = Size - Last;
		Lengths[Axis][2] = Last;
	}
	const BYTE Style = Canvas->Style;
	Canvas->Style = STY_Alpha;
	for( INT Row=0; Row<3; Row++ )
		for( INT Column=0; Column<3; Column++ )
			DrawPart( Canvas, *Drawn, Places[0][Column], Places[1][Row], Places[0][Column+1], Places[1][Row+1],
				Parts[0][Column], Parts[1][Row], Lengths[0][Column], Lengths[1][Row], Color );
	Canvas->Style = Style;
	return 1;

	unguard;
}
