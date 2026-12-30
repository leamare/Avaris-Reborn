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
#include <vector>

static const TCHAR* ShapeConfig = TEXT("Shapes.ini");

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
};

struct FShapePicture::FData
{
	INT							Width = 0, Height = 0;
	UBOOL						KeepsBorders = 0;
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
			// One that runs the other way would be a hole.
			if( Area < 0.f )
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
	const INT Whole = ::Min( appRound( Size * Border ), Pixels );
	const FLOAT Result = SnapPlace( Place, Size, Whole );
	return Place > Size / 2.f ? Pixels - Whole + Result : Result;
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
				Point.X = GetPlace( Point.X, Data->Width, Width, Border );
				Point.Y = GetPlace( Point.Y, Data->Height, Height, Border );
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
};

static UObject* GetPackage( UObject* Object )
{
	while( Object->GetOuter() )
		Object = Object->GetOuter();
	return Object;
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
	if( !Shape->Picture.Load( *Name, ShapeConfig ) )
		return NULL;

	INT Width = 0, Height = 0;
	TArray<FColor> Colors;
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

UBOOL FOutlineShapes::Draw( UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL,
	FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FPlane Color, UBOOL FlipX, UBOOL FlipY )
{
	guard(FOutlineShapes::Draw);

	if( !CanDraw( Canvas ) || XL <= 0.f || YL <= 0.f || UL <= 0.f || VL <= 0.f )
		return 0;
	FMenuShape* Shape = FindShape( Canvas, Material );
	if( !Shape )
		return 0;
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
	if( !Shape )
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
