/*=============================================================================
	OutlineFont.cpp: Letters as outlines, which can be drawn in any size.

	The curves between straight parts are fitted like in "An Algorithm for
	Automatically Fitting Digitized Curves" by Philip J. Schneider (Graphics
	Gems, 1990).
=============================================================================*/

#include "OutlineFont.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "../../ThirdParty/stb/stb_truetype.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/*-----------------------------------------------------------------------------
	Points.
-----------------------------------------------------------------------------*/

typedef FOutlinePoint FPoint;

static FPoint operator+( FPoint A, FPoint B ) { return { A.X + B.X, A.Y + B.Y }; }
static FPoint operator-( FPoint A, FPoint B ) { return { A.X - B.X, A.Y - B.Y }; }
static FPoint operator*( FPoint A, float B ) { return { A.X * B, A.Y * B }; }
static float Dot( FPoint A, FPoint B ) { return A.X * B.X + A.Y * B.Y; }
static float Cross( FPoint A, FPoint B ) { return A.X * B.Y - A.Y * B.X; }
static float Length( FPoint A ) { return std::sqrt( Dot(A,A) ); }

static FPoint Normal( FPoint A )
{
	const float L = Length( A );
	return L > 1e-6f ? A * (1.f / L) : FPoint{ 0.f, 0.f };
}

static FPoint CubicPoint( const FPoint* P, float T )
{
	const float S = 1.f - T;
	return P[0] * (S*S*S) + P[1] * (3.f*S*S*T) + P[2] * (3.f*S*T*T) + P[3] * (T*T*T);
}

// Leaves the first point out.
static void AddCubic( std::vector<FPoint>& Points, const FPoint* P, int Steps )
{
	for( int i=1; i<=Steps; i++ )
		Points.push_back( CubicPoint( P, float(i) / Steps ) );
}

/*-----------------------------------------------------------------------------
	FOutline.
-----------------------------------------------------------------------------*/

void FOutline::GetBounds( float& MinX, float& MinY, float& MaxX, float& MaxY ) const
{
	MinX = MinY = 1e9f;
	MaxX = MaxY = -1e9f;
	for( const auto& Contour : Contours )
		for( const FPoint& Point : Contour )
		{
			MinX = std::min( MinX, Point.X );
			MinY = std::min( MinY, Point.Y );
			MaxX = std::max( MaxX, Point.X );
			MaxY = std::max( MaxY, Point.Y );
		}
}

void FOutline::Transform( float ScaleX, float ScaleY, float MoveX, float MoveY )
{
	for( auto& Contour : Contours )
		for( FPoint& Point : Contour )
			Point = { Point.X * ScaleX + MoveX, Point.Y * ScaleY + MoveY };
}

void FOutline::Embolden( float X, float Y )
{
	// The outermost contour tells which side is outside.
	float Area = 0.f;
	for( const auto& Contour : Contours )
		for( size_t i=0; i<Contour.size(); i++ )
			Area += Cross( Contour[i], Contour[(i+1) % Contour.size()] );
	const float Side = Area > 0.f ? 1.f : -1.f;
	for( auto& Contour : Contours )
	{
		std::vector<FPoint> Moved;
		const size_t Num = Contour.size();
		for( size_t i=0; i<Num; i++ )
		{
			const FPoint In = Normal( Contour[i] - Contour[(i+Num-1) % Num] ), Out = Normal( Contour[(i+1) % Num] - Contour[i] );
			const FPoint Sum = Normal( In + Out );
			// Longer at a corner, so that both sides move by the same distance.
			const float Miter = 1.f / std::max( Dot(Sum,Out), 0.5f );
			Moved.push_back( { Contour[i].X + Side * Sum.Y * X * Miter, Contour[i].Y - Side * Sum.X * Y * Miter } );
		}
		Contour.swap( Moved );
	}
}

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

// Adds the part of the row right of a line, as differences between neighbours.
static void AddLine( std::vector<float>& Cover, int Width, int Height, FPoint A, FPoint B )
{
	if( A.Y == B.Y )
		return;
	const float Direction = A.Y < B.Y ? 1.f : -1.f;
	if( A.Y > B.Y )
		std::swap( A, B );
	const float Slope = (B.X - A.X) / (B.Y - A.Y);
	const int Last = std::min( Height, (int)std::ceil( B.Y ) );
	for( int Y=std::max( 0, (int)std::floor( A.Y ) ); Y<Last; Y++ )
	{
		const float Top = std::max( A.Y, float(Y) ), Bottom = std::min( B.Y, float(Y+1) );
		if( Bottom <= Top )
			continue;
		float* Row = &Cover[size_t(Y) * (Width+2)];
		const float High = (Bottom - Top) * Direction;
		float X0 = A.X + (Top - A.Y) * Slope, X1 = A.X + (Bottom - A.Y) * Slope;
		if( X0 > X1 )
			std::swap( X0, X1 );
		X0 = std::min( std::max( X0, 0.f ), float(Width) );
		X1 = std::min( std::max( X1, 0.f ), float(Width) );
		const int First = (int)X0, End = (int)std::ceil( X1 );
		if( End <= First + 1 )
		{
			const float Middle = (X0 + X1) / 2.f - First;
			Row[First] += High * (1.f - Middle);
			Row[First+1] += High * Middle;
			continue;
		}
		// The part of the height that lies left of each pixel's right side, integrated over the pixel.
		const float Step = 1.f / (X1 - X0);
		float Before = 0.f;
		for( int X=First; X<End; X++ )
		{
			const float From = std::max( X0, float(X) ), To = std::min( X1, float(X+1) );
			const float Share0 = (From - X0) * Step, Share1 = (To - X0) * Step;
			const float Area = (Share0 + Share1) / 2.f * (To - From) + Share1 * (X + 1 - To);
			Row[X] += High * (Area - Before);
			Before = Area;
		}
		Row[End] += High * (1.f - Before);
	}
}

void DrawOutline( const FOutline& Outline, uint8_t* Alpha, int Stride, int Width, int Height )
{
	std::vector<float> Cover( size_t(Width+2) * Height, 0.f );
	for( const auto& Contour : Outline.Contours )
		for( size_t i=0; i<Contour.size(); i++ )
			AddLine( Cover, Width, Height, Contour[i], Contour[(i+1) % Contour.size()] );
	for( int Y=0; Y<Height; Y++ )
	{
		float Sum = 0.f;
		for( int X=0; X<Width; X++ )
		{
			Sum += Cover[size_t(Y) * (Width+2) + X];
			Alpha[size_t(Y) * Stride + X] = (uint8_t)(std::min( std::fabs(Sum), 1.f ) * 255.f + 0.5f);
		}
	}
}

/*-----------------------------------------------------------------------------
	Tracing.
-----------------------------------------------------------------------------*/

namespace
{
	struct FPicture
	{
		const uint8_t* Alpha;
		int Stride, Width, Height;

		float At( int X, int Y ) const
		{
			return X < 0 || Y < 0 || X >= Width || Y >= Height ? 0.f : Alpha[size_t(Y) * Stride + X] / 255.f;
		}
		bool Inside( int X, int Y ) const { return At( X, Y ) >= 0.5f; }
	};

	struct FLine
	{
		size_t	First, Count;	// Points of the contour.
		FPoint	Middle, Direction;
		float	Cost;
		float	Doubt;		// Of short slanted ones, which may be a piece of a round corner.
	};
}

//
// The contours between pixels that are more and less than half covered. A point is where the edge has to be to cover
// the two pixels next to it as much as it does.
//
static std::vector<std::vector<FPoint>> FindContours( const FPicture& Picture )
{
	std::vector<std::vector<FPoint>> Contours;
	const int Width = Picture.Width, Height = Picture.Height;

	// Follows the sides of pixels with the inside on the right. Bits: the sides already used, starting at the top.
	std::vector<uint8_t> Used( size_t(Width) * Height, 0 );
	static const int StepX[] = { 1, 0, -1, 0 }, StepY[] = { 0, 1, 0, -1 };	// Along the top, right, bottom and left side.
	static const int OutX[] = { 0, 1, 0, -1 }, OutY[] = { -1, 0, 1, 0 };	// To the pixel on the other side.
	for( int StartY=0; StartY<Height; StartY++ ) for( int StartX=0; StartX<Width; StartX++ )
	{
		if( !Picture.Inside( StartX, StartY ) || Picture.Inside( StartX, StartY-1 ) || (Used[size_t(StartY) * Width + StartX] & 1) )
			continue;
		std::vector<FPoint> Points;
		int X = StartX, Y = StartY, Side = 0;
		do
		{
			Used[size_t(Y) * Width + X] |= 1 << Side;
			const float Beyond = Picture.At( X, Y ) + Picture.At( X + OutX[Side], Y + OutY[Side] ) - 1.f;
			Points.push_back( { X + 0.5f + OutX[Side] * (0.5f + Beyond), Y + 0.5f + OutY[Side] * (0.5f + Beyond) } );

			const int AheadX = X + StepX[Side], AheadY = Y + StepY[Side];
			if( !Picture.Inside( AheadX, AheadY ) )
				Side = (Side + 1) & 3;
			else if( !Picture.Inside( AheadX + OutX[Side], AheadY + OutY[Side] ) )
				X = AheadX, Y = AheadY;
			else
			{
				X = AheadX + OutX[Side];
				Y = AheadY + OutY[Side];
				Side = (Side + 3) & 3;
			}
		}
		while( X != StartX || Y != StartY || Side != 0 );
		if( Points.size() >= 4 )
			Contours.push_back( Points );
	}
	return Contours;
}

//
// The line through some points, and how far they are from it. Almost all straight lines of letters are level or upright,
// Level asks for such a line.
//
static float FitLine( const std::vector<FPoint>& Points, size_t First, size_t Count, bool Level, FLine& Line )
{
	const size_t Num = Points.size();
	const FPoint Ends = Points[(First+Count-1) % Num] - Points[First % Num];
	FPoint Middle = { 0.f, 0.f }, Direction;
	for( size_t i=0; i<Count; i++ )
		Middle = Middle + Points[(First+i) % Num];
	Middle = Middle * (1.f / Count);
	if( Level )
		Direction = std::fabs(Ends.X) > std::fabs(Ends.Y) ? FPoint{ 1.f, 0.f } : FPoint{ 0.f, 1.f };
	else
	{
		float XX = 0.f, XY = 0.f, YY = 0.f;
		for( size_t i=0; i<Count; i++ )
		{
			const FPoint D = Points[(First+i) % Num] - Middle;
			XX += D.X * D.X;
			XY += D.X * D.Y;
			YY += D.Y * D.Y;
		}
		const float Angle = 0.5f * std::atan2( 2.f * XY, XX - YY );
		Direction = { std::cos(Angle), std::sin(Angle) };
	}
	if( Dot( Direction, Ends ) < 0.f )
		Direction = Direction * -1.f;
	float Error = 0.f;
	for( size_t i=0; i<Count; i++ )
		Error = std::max( Error, std::fabs( Cross( Direction, Points[(First+i) % Num] - Middle ) ) );
	Line = { First, Count, Middle, Direction, 0.f, 0.f };
	return Error;
}

static float Off( const FLine& Line, FPoint Point )
{
	return Cross( Line.Direction, Point - Line.Middle );
}

//
// Whether points that are close to a line belong to one, and how badly they fit.
//
static bool IsStraight( const std::vector<FPoint>& Points, FLine& Line, bool Level, float Error, float Long )
{
	const size_t Num = Points.size();
	float Exact = 0.1f;
	// Letters have no lines that are only a little slanted.
	const float Slant = std::min( std::fabs(Line.Direction.X), std::fabs(Line.Direction.Y) );
	if( !Level && Slant < 0.2f )
		return false;
	if( Level )
	{
		if( Error > (Line.Count > 2 ? 0.16f : 0.05f) || Long < 0.8f )
			return false;
	}
	else if( Error > 0.14f )
	{
		// The steps of a slanted line are often moved to whole pixels. The points of a steep one then lie on both sides
		// by turns. In any case they have no bend, while the middle of a curve is on one side and its ends are on the other.
		int Turns = 0;
		float Side = 0.f, Bend = 0.f, Sum = 0.f;
		for( size_t i=0; i<Line.Count; i++ )
		{
			const FPoint Point = Points[(Line.First+i) % Num];
			const float Now = Off( Line, Point ), T = Dot( Point - Line.Middle, Line.Direction ) * 2.f / Long, Arc = T * T - 1.f / 3.f;
			Bend += Now * Arc;
			Sum += Arc * Arc;
			if( std::fabs(Now) < 0.05f )
				continue;
			Turns += Now * Side < 0.f;
			Side = Now;
		}
		if( (Long < 7.f || Turns < 4) && (Long < 4.f || Slant < 0.45f || std::fabs(Bend) > 0.15f * Sum) )
			return false;
		Exact = 0.4f;
	}
	else if( Long < 2.5f )
		return false;

	Line.Cost = Level ? 1.f : 4.f;
	Line.Doubt = Level ? 0.f : std::max( 7.f - Long, 0.f );
	for( size_t i=0; i<Line.Count; i++ )
	{
		const float Now = Off( Line, Points[(Line.First+i) % Num] ) / Exact;
		Line.Cost += 0.5f * Now * Now;
	}
	return true;
}

//
// All lines that may be a straight part of a contour.
//
static std::vector<FLine> FindLines( const std::vector<FPoint>& Points )
{
	const size_t Num = Points.size();
	std::vector<FLine> Lines;
	for( int Level=0; Level<2; Level++ )
	{
		// By the first point and the number of points.
		std::vector<std::vector<FLine>> Found( Num );
		std::vector<size_t> Longest( Num, 0 );
		for( size_t First=0; First<Num; First++ )
			for( size_t Count=2; Count<Num; Count++ )
			{
				FLine Line;
				const float Error = FitLine( Points, First, Count, Level, Line );
				if( Error > (Level ? 0.3f : 0.5f) )
					break;
				if( IsStraight( Points, Line, Level, Error, Length( Points[(First+Count-1) % Num] - Points[First] ) ) )
				{
					Found[First].push_back( Line );
					Longest[First] = Count;
				}
			}
		// Parts of longer ones do not help, except when the points at the ends already belong to a corner.
		for( size_t First=0; First<Num; First++ )
			for( const FLine& Line : Found[First] )
			{
				bool Part = false;
				for( size_t Before=0; Before<4 && !Part; Before++ )
					Part = Longest[(First+Num-Before) % Num] >= Line.Count + 4;
				if( !Part )
					Lines.push_back( Line );
			}
	}
	return Lines;
}

static float Distance( const std::vector<FPoint>& Line, FPoint Point )
{
	float Near = 1e9f;
	for( size_t i=0; i+1<Line.size(); i++ )
	{
		const FPoint D = Line[i+1] - Line[i];
		const float T = std::min( std::max( Dot( Point - Line[i], D ) / std::max( Dot(D,D), 1e-6f ), 0.f ), 1.f );
		Near = std::min( Near, Length( Line[i] + D * T - Point ) );
	}
	return Near;
}

//
// Curves through points, from the first to the last and with the given directions at both ends.
//
static void FitCurve( std::vector<FPoint>& Result, const std::vector<FPoint>& Points, FPoint Out, FPoint In, int Depth )
{
	const size_t Num = Points.size();
	const FPoint A = Points.front(), B = Points.back();
	const float Straight = Length( B - A );
	if( Num < 3 )
	{
		const FPoint P[] = { A, A + Out * (Straight / 3.f), B - In * (Straight / 3.f), B };
		AddCubic( Result, P, 8 );
		return;
	}

	std::vector<float> T( Num, 0.f );
	for( size_t i=1; i<Num; i++ )
		T[i] = T[i-1] + Length( Points[i] - Points[i-1] );
	for( size_t i=1; i<Num; i++ )
		T[i] /= T[Num-1];

	FPoint P[4];
	float Worst = 0.f;
	size_t WorstAt = Num / 2;
	for( int Pass=0; Pass<4; Pass++ )
	{
		// The lengths of the two handles with the smallest squares of distances.
		float C00 = 0.f, C01 = 0.f, C11 = 0.f, X0 = 0.f, X1 = 0.f;
		for( size_t i=0; i<Num; i++ )
		{
			const float S = 1.f - T[i], B1 = 3.f*S*S*T[i], B2 = 3.f*S*T[i]*T[i];
			const FPoint H0 = Out * B1, H1 = In * -B2;
			const FPoint Rest = Points[i] - A * (S*S*S + B1) - B * (B2 + T[i]*T[i]*T[i]);
			C00 += Dot( H0, H0 );
			C01 += Dot( H0, H1 );
			C11 += Dot( H1, H1 );
			X0 += Dot( H0, Rest );
			X1 += Dot( H1, Rest );
		}
		const float Det = C00 * C11 - C01 * C01;
		float L0 = std::fabs(Det) > 1e-8f ? (X0 * C11 - X1 * C01) / Det : 0.f, L1 = std::fabs(Det) > 1e-8f ? (C00 * X1 - C01 * X0) / Det : 0.f;
		if( L0 < Straight * 0.05f || L1 < Straight * 0.05f || L0 > Straight * 2.f || L1 > Straight * 2.f )
			L0 = L1 = Straight / 3.f;
		P[0] = A;
		P[1] = A + Out * L0;
		P[2] = B - In * L1;
		P[3] = B;

		Worst = 0.f;
		for( size_t i=1; i+1<Num; i++ )
		{
			// Newton's method for the nearest point of the curve.
			const float S = 1.f - T[i];
			const FPoint D = CubicPoint( P, T[i] ) - Points[i];
			const FPoint D1 = ((P[1]-P[0]) * (S*S) + (P[2]-P[1]) * (2.f*S*T[i]) + (P[3]-P[2]) * (T[i]*T[i])) * 3.f;
			const FPoint D2 = ((P[2]-P[1]*2.f+P[0]) * S + (P[3]-P[2]*2.f+P[1]) * T[i]) * 6.f;
			const float Off = Length( D );
			if( Off > Worst )
			{
				Worst = Off;
				WorstAt = i;
			}
			const float Below = Dot( D1, D1 ) + Dot( D, D2 );
			if( std::fabs(Below) > 1e-6f )
				T[i] = std::min( std::max( T[i] - Dot( D, D1 ) / Below, 0.f ), 1.f );
		}
	}
	if( Worst < 0.22f || Num < 5 || Depth > 6 )
	{
		AddCubic( Result, P, 12 );
		return;
	}

	WorstAt = std::min( std::max( WorstAt, size_t(2) ), Num - 3 );
	const FPoint Along = Normal( Points[WorstAt+2] - Points[WorstAt-2] );
	FitCurve( Result, std::vector<FPoint>( Points.begin(), Points.begin() + WorstAt + 1 ), Out, Along, Depth + 1 );
	FitCurve( Result, std::vector<FPoint>( Points.begin() + WorstAt, Points.end() ), Along, In, Depth + 1 );
}

static float Along( const FLine& Line, FPoint Point )
{
	return Dot( Point - Line.Middle, Line.Direction );
}

//
// What connects two lines, without the last point, and how badly it fits to the points between them.
//
// Gives up when it gets worse than the limit.
//
static float Connect( const std::vector<FPoint>& Points, const FLine& From, const FLine& To, float Limit, std::vector<FPoint>* Result )
{
	const size_t Num = Points.size(), Last = From.First + From.Count - 1;
	const size_t Gap = (To.First + 2 * Num - Last % Num - 1) % Num;
	const FPoint End = From.Middle + From.Direction * Along( From, Points[Last % Num] );
	const FPoint Next = To.Middle + To.Direction * Along( To, Points[To.First % Num] );
	const float Turn = Cross( From.Direction, To.Direction );
	const float Doubt = From.Doubt + To.Doubt;
	const bool Sharp = Dot( From.Direction, To.Direction ) < 0.6f;
	float Best = Limit;

	if( std::fabs(Turn) > 0.2f )
	{
		const FPoint Corner = From.Middle + From.Direction * (Cross( To.Middle - From.Middle, To.Direction ) / Turn);
		const float Before = Along( From, Corner ) - Along( From, End ), After = Along( To, Next ) - Along( To, Corner );
		float Near = Length( (End + Next) * 0.5f - Corner );
		for( size_t i=0; i<=Gap; i++ )
			Near = std::min( Near, Distance( { Points[(Last+i) % Num], Points[(Last+i+1) % Num] }, Corner ) );

		// Pixels cut some off a corner, and more off a sharper one.
		const float HalfAngle = std::sqrt( std::max( (1.f + Dot( From.Direction, To.Direction )) / 2.f, 0.04f ) );
		const float Cut = 0.4f / HalfAngle;
		if( Before > -1.2f && After > -1.2f && Before < 2.f * Cut + 0.6f && After < 2.f * Cut + 0.6f )
		{
			const float Off = std::max( Near - Cut, 0.f ) / 0.1f;
			float Cost = 0.5f * Off * Off + (Sharp ? 0.f : Doubt);
			// No point between them may go elsewhere.
			for( size_t i=1; i<=Gap && Cost<Best; i++ )
			{
				const float Away = std::max( Distance( { End, Corner, Next }, Points[(Last+i) % Num] ) - Cut, 0.f ) / 0.1f;
				Cost += 0.5f * Away * Away;
			}
			if( Cost < Best )
			{
				Best = Cost;
				if( Result )
					*Result = { Corner };
			}
		}
		if( Before > 0.3f && After > 0.3f && Best > 1.5f + Doubt )
		{
			// A round corner: a curve between both ends that comes as near to the corner as the points do.
			const float Middle = Length( (End - Corner) * 0.5f + (Next - Corner) * 0.5f );
			const float Handle = std::min( std::max( (1.f - Near / Middle) / 0.75f, 0.35f ), 0.9f );
			const FPoint P[] = { End, End + (Corner - End) * Handle, Next + (Corner - Next) * Handle, Next };
			std::vector<FPoint> Curve( 1, End );
			AddCubic( Curve, P, 10 );
			// Longer on one side than on the other is less likely.
			const float Uneven = std::log( (Before + 0.5f) / (After + 0.5f) );
			float Cost = 1.5f + Uneven * Uneven + Doubt;
			for( size_t i=1; i<=Gap && Cost<Best; i++ )
			{
				const float Off = Distance( Curve, Points[(Last+i) % Num] ) / 0.12f;
				Cost += 0.5f * Off * Off;
			}
			if( Cost < Best )
			{
				Best = Cost;
				if( Result )
					Result->swap( Curve );
			}
		}
	}
	else if( Gap < 3 && Dot( From.Direction, To.Direction ) > 0.f && Length( Next - End ) < 2.f )
	{
		if( 3.f + Doubt < Best )
		{
			Best = 3.f + Doubt;
			if( Result )
				*Result = { End, Next };
		}
	}

	if( Best > 9.f + 0.6f * Gap + Doubt && Gap >= 2 )
	{
		std::vector<FPoint> Between( 1, End ), Curve( 1, End );
		for( size_t i=1; i<=Gap; i++ )
			Between.push_back( Points[(Last+i) % Num] );
		Between.push_back( Next );
		FitCurve( Curve, Between, From.Direction, To.Direction, 0 );
		float Cost = 9.f + 0.6f * Gap + Doubt;
		for( FPoint Point : Between )
		{
			const float Off = Distance( Curve, Point ) / 0.12f;
			Cost += 0.5f * Off * Off;
		}
		if( Cost < Best )
		{
			Best = Cost;
			if( Result )
				Result->swap( Curve );
		}
	}
	return Best;
}

//
// The cheapest sequence of lines and corners around a contour.
//
static std::vector<FPoint> TraceContour( const std::vector<FPoint>& Points )
{
	const size_t Num = Points.size();
	std::vector<FLine> Lines = FindLines( Points );
	std::vector<FPoint> Result;
	if( Lines.empty() )
	{
		// All curves: any point can be the start.
		std::vector<FPoint> Closed = Points;
		Closed.push_back( Points[0] );
		const FPoint Start = Normal( Points[1] - Points[Num-1] );
		FitCurve( Result, Closed, Start, Start, 0 );
		return Result;
	}

	// Begin with the longest line, find the best way around, and go again from other lines of that way,
	// so that the first one is chosen as well.
	const size_t MaxGap = 32;
	float BestCost = 1e9f;
	std::vector<FLine> Best;
	FLine First = *std::max_element( Lines.begin(), Lines.end(), []( const FLine& A, const FLine& B ) { return A.Count - A.Cost < B.Count - B.Cost; } );
	std::vector<std::vector<const FLine*>> At( Num );
	for( const FLine& Line : Lines )
		At[Line.First].push_back( &Line );
	for( int Round=0, Same=0; Round<8 && Same<2; Round++ )
	{
		struct FStep
		{
			const FLine* Line;
			float Cost;
			int Before;
		};
		std::vector<FStep> Steps( 1, FStep{ &First, First.Cost, -1 } );
		std::vector<std::vector<int>> EndAt( Num + 1 );		// Steps by the place after their last point, counted from the first line.
		EndAt[First.Count].push_back( 0 );
		const auto Extend = [&]( const FLine& Line, size_t From ) -> std::pair<float,int>
		{
			float Cost = 1e9f;
			int Before = -1;
			for( size_t End=From; End>=First.Count && End+MaxGap>=From; End-- )
				for( int Step : EndAt[End] )
				{
					const float Rest = Cost - Steps[Step].Cost - Line.Cost;
					if( Rest <= 0.f )
						continue;
					const float Joint = Connect( Points, *Steps[Step].Line, Line, Rest, nullptr );
					if( Joint < Rest )
					{
						Cost = Steps[Step].Cost + Line.Cost + Joint;
						Before = Step;
					}
				}
			return { Cost, Before };
		};
		for( size_t i=First.Count; i<Num; i++ )
			for( const FLine* Line : At[(First.First+i) % Num] )
				if( i + Line->Count <= Num )
				{
					const auto Way = Extend( *Line, i );
					if( Way.second >= 0 && Way.first < BestCost + First.Cost )
					{
						EndAt[i + Line->Count].push_back( (int)Steps.size() );
						Steps.push_back( { Line, Way.first, Way.second } );
					}
				}
		const auto Way = Extend( First, Num );
		Same++;
		if( Way.second > 0 && Way.first - First.Cost < BestCost - 0.01f )
		{
			BestCost = Way.first - First.Cost;
			Best.clear();
			for( int Step=Way.second; Step>=0; Step=Steps[Step].Before )
				Best.push_back( *Steps[Step].Line );
			std::reverse( Best.begin(), Best.end() );
			Same = 0;
		}
		if( Best.empty() )
			break;
		std::rotate( Best.begin(), Best.begin() + (Best.size() + 1) / 2, Best.end() );
		First = Best[0];
	}
	if( Best.empty() )
	{
		// Something small without corners.
		Result = Points;
		return Result;
	}
	for( size_t i=0; i<Best.size(); i++ )
	{
		std::vector<FPoint> Part;
		Connect( Points, Best[i], Best[(i+1) % Best.size()], 1e9f, &Part );
		Result.insert( Result.end(), Part.begin(), Part.end() );
	}
	return Result;
}

FOutline TraceOutline( const uint8_t* Alpha, int Stride, int Width, int Height )
{
	const FPicture Picture = { Alpha, Stride, Width, Height };
	FOutline Outline, Points;
	for( auto& Contour : FindContours( Picture ) )
	{
		Outline.Contours.push_back( TraceContour( Contour ) );
		Points.Contours.push_back( std::move( Contour ) );
	}

	// Drawn in the size of the picture it has to look like the picture. Else keep the points as they are.
	std::vector<uint8_t> Drawn( (size_t)Width * Height, 0 );
	DrawOutline( Outline, Drawn.data(), Width, Width, Height );
	float Error = 0.f;
	for( int Y=0; Y<Height; Y++ )
		for( int X=0; X<Width; X++ )
		{
			const float Off = (float)Drawn[Y*Width+X] - Alpha[Y*Stride+X];
			Error += Off * Off;
		}
	if( Error > 30.f * 30.f * Width * Height )
		return Points;
	return Outline;
}

/*-----------------------------------------------------------------------------
	FTrueTypeFont.
-----------------------------------------------------------------------------*/

struct FTrueTypeFont::FData
{
	stbtt_fontinfo	Info;
	float			Scale;
};

FTrueTypeFont::FTrueTypeFont() {}
FTrueTypeFont::~FTrueTypeFont() {}

bool FTrueTypeFont::Load( const uint8_t* File, size_t Size )
{
	Data.reset();
	std::unique_ptr<FData> New( new FData );
	const int Start = Size > 12 ? stbtt_GetFontOffsetForIndex( File, 0 ) : -1;
	if( Start < 0 || !stbtt_InitFont( &New->Info, File, Start ) )
		return false;
	int X0, Y0, X1, Y1;
	if( !stbtt_GetCodepointBox( &New->Info, 'H', &X0, &Y0, &X1, &Y1 ) || Y1 <= 0 )
		return false;
	New->Scale = 1.f / Y1;
	Data = std::move( New );
	return true;
}

bool FTrueTypeFont::GetOutline( int Character, FOutline& Outline, float& Advance ) const
{
	Outline.Contours.clear();
	Advance = 0.f;
	const int Glyph = Data ? stbtt_FindGlyphIndex( &Data->Info, Character ) : 0;
	if( !Glyph )
		return false;

	int Width, Left;
	stbtt_GetGlyphHMetrics( &Data->Info, Glyph, &Width, &Left );
	Advance = Width * Data->Scale;
	stbtt_vertex* Vertices = nullptr;
	const int Num = stbtt_GetGlyphShape( &Data->Info, Glyph, &Vertices );
	const float Scale = Data->Scale;
	const auto Point = [Scale]( float X, float Y ) { return FPoint{ X * Scale, -Y * Scale }; };
	for( int i=0; i<Num; i++ )
	{
		const stbtt_vertex& V = Vertices[i];
		const FPoint To = Point( V.x, V.y );
		if( V.type == STBTT_vmove )
			Outline.Contours.push_back( {} );
		if( Outline.Contours.empty() )
			break;
		std::vector<FPoint>& Contour = Outline.Contours.back();
		if( V.type == STBTT_vcurve )
		{
			const FPoint From = Contour.back(), Handle = Point( V.cx, V.cy );
			const FPoint P[] = { From, From + (Handle - From) * (2.f/3.f), To + (Handle - To) * (2.f/3.f), To };
			AddCubic( Contour, P, 12 );
		}
		else if( V.type == STBTT_vcubic )
		{
			const FPoint P[] = { Contour.back(), Point( V.cx, V.cy ), Point( V.cx1, V.cy1 ), To };
			AddCubic( Contour, P, 12 );
		}
		else
			Contour.push_back( To );
	}
	stbtt_FreeShape( &Data->Info, Vertices );
	for( auto& Contour : Outline.Contours )
		while( Contour.size() > 1 && Length( Contour.front() - Contour.back() ) < 1e-5f )
			Contour.pop_back();
	return true;
}
