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
#include <initializer_list>
#include <utility>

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

// Outlines may come from damaged files. This is far outside of every picture, and what is no number goes there too.
static FPoint Limit( FPoint A )
{
	const auto One = []( float Value ) { return Value > -1e6f ? (std::min)( Value, 1e6f ) : -1e6f; };
	return { One( A.X ), One( A.Y ) };
}

// Adds the part of the row right of a line, as differences between neighbours.
static void AddLine( std::vector<float>& Cover, int Width, int Height, FPoint A, FPoint B )
{
	A = Limit( A );
	B = Limit( B );
	if( A.Y == B.Y )
		return;
	const float Direction = A.Y < B.Y ? 1.f : -1.f;
	if( A.Y > B.Y )
		std::swap( A, B );
	// Not the slope: the height can be so small that it is infinite.
	const float Tall = B.Y - A.Y, Wide = B.X - A.X;
	const int Last = std::min( Height, (int)std::ceil( B.Y ) );
	for( int Y=std::max( 0, (int)std::floor( A.Y ) ); Y<Last; Y++ )
	{
		const float Top = std::max( A.Y, float(Y) ), Bottom = std::min( B.Y, float(Y+1) );
		if( Bottom <= Top )
			continue;
		float* Row = &Cover[size_t(Y) * (Width+2)];
		const float High = (Bottom - Top) * Direction;
		float X0 = A.X + (Top - A.Y) / Tall * Wide, X1 = A.X + (Bottom - A.Y) / Tall * Wide;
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

		// Of something thinner than a pixel, which covers no pixel by half: it is less covered on both sides.
		bool IsThin( int X, int Y ) const
		{
			const float Own = At( X, Y );
			return Own >= 0.25f && ((Own > At( X-1, Y ) && Own > At( X+1, Y )) || (Own > At( X, Y-1 ) && Own > At( X, Y+1 )));
		}
	};

	struct FLine
	{
		size_t	First, Count;	// Points of the contour.
		FPoint	Middle, Direction;
		float	Cost;
		float	Doubt;		// Of short slanted ones, which may be a piece of a round corner.
		bool	Level;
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
	Line = { First, Count, Middle, Direction, 0.f, 0.f, Level };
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

// Whether an outline that is drawn in the size of the picture looks like it.
static bool LooksLike( const FOutline& Outline, const FPicture& Picture, float Limit )
{
	const int Width = Picture.Width, Height = Picture.Height;
	std::vector<uint8_t> Drawn( (size_t)Width * Height, 0 );
	DrawOutline( Outline, Drawn.data(), Width, Width, Height );
	float Error = 0.f;
	for( int Y=0; Y<Height; Y++ )
		for( int X=0; X<Width; X++ )
		{
			const float Off = (float)Drawn[Y*Width+X] - Picture.Alpha[Y*Picture.Stride+X];
			Error += Off * Off;
		}
	return Error <= Limit * Limit * Width * Height;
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
	return LooksLike( Outline, Picture, 30.f ) ? Outline : Points;
}

/*-----------------------------------------------------------------------------
	Tracing of small drawings, whose slanted and round edges are steps of
	whole pixels. The steps are not part of the drawing: the edge is the
	polygon with the fewest sides that has them, where a slanted side has
	steps of the same length, and its corners are round unless they are large.
-----------------------------------------------------------------------------*/

//
// The contours of the pixels that belong to the drawing. Pixels that only touch at a corner are connected, thin slanted lines
// consist of them.
//
namespace
{
	struct FDrawnContour
	{
		std::vector<FPoint>		Points;
		std::vector<uint8_t>	Ways;		// To the right, down, left or up, for each point.
	};
}
static std::vector<FDrawnContour> FindDrawnContours( const FPicture& Picture )
{
	const int Width = Picture.Width, Height = Picture.Height;
	std::vector<uint8_t> Drawn( size_t(Width) * Height ), Used( size_t(Width) * Height, 0 );
	for( int Y=0; Y<Height; Y++ )
		for( int X=0; X<Width; X++ )
			Drawn[size_t(Y) * Width + X] = Picture.Inside( X, Y ) || Picture.IsThin( X, Y );
	const auto Inside = [&]( int X, int Y ) { return X >= 0 && Y >= 0 && X < Width && Y < Height && Drawn[size_t(Y) * Width + X]; };

	// Like in FindContours.
	static const int StepX[] = { 1, 0, -1, 0 }, StepY[] = { 0, 1, 0, -1 }, OutX[] = { 0, 1, 0, -1 }, OutY[] = { -1, 0, 1, 0 };
	std::vector<FDrawnContour> Contours;
	for( int StartY=0; StartY<Height; StartY++ ) for( int StartX=0; StartX<Width; StartX++ )
	{
		if( !Inside( StartX, StartY ) || Inside( StartX, StartY-1 ) || (Used[size_t(StartY) * Width + StartX] & 1) )
			continue;
		FDrawnContour Contour;
		int X = StartX, Y = StartY, Side = 0;
		do
		{
			Used[size_t(Y) * Width + X] |= 1 << Side;
			const float Own = Picture.At( X, Y ), Beside = Picture.At( X + OutX[Side], Y + OutY[Side] );
			float Out = Own + Beside - 0.5f;
			if( !Inside( X - OutX[Side], Y - OutY[Side] ) )
			{
				// Both sides of a thin line: its middle is in the pixel, and it does not get too thin to be seen.
				const float Behind = Picture.At( X - OutX[Side], Y - OutY[Side] );
				Out = std::max( (Own + Beside + Behind) * 0.5f, 0.4f ) + (Beside - Behind) * 0.5f;
			}
			Contour.Points.push_back( { X + 0.5f + OutX[Side] * Out, Y + 0.5f + OutY[Side] * Out } );
			Contour.Ways.push_back( uint8_t(Side) );

			const int AheadX = X + StepX[Side], AheadY = Y + StepY[Side];
			if( Inside( AheadX + OutX[Side], AheadY + OutY[Side] ) )
			{
				X = AheadX + OutX[Side];
				Y = AheadY + OutY[Side];
				Side = (Side + 3) & 3;
			}
			else if( Inside( AheadX, AheadY ) )
				X = AheadX, Y = AheadY;
			else
				Side = (Side + 1) & 3;
		}
		while( X != StartX || Y != StartY || Side != 0 );
		Contours.push_back( std::move( Contour ) );
	}
	return Contours;
}

//
// The sides of the polygon, which divide the points between them. Empty if there is none.
//
static std::vector<FLine> FindSides( const FDrawnContour& Contour )
{
	const std::vector<FPoint>& Points = Contour.Points;
	const size_t Num = Points.size(), MaxCount = std::min( Num - 1, size_t(160) );
	const auto Way = [&]( size_t At ) { return Contour.Ways[At % Num]; };

	// Points in a row that go the same way, and how many of them follow. Level is a row at one exact height, without the shades
	// of a slanted line.
	struct FRow
	{
		size_t	First, Count;
		bool	Level, Tip;
	};
	std::vector<FRow> Rows( Num );
	size_t Begin = 0;
	while( Begin < Num && Way( Begin ) == Way( Begin + Num - 1 ) )
		Begin++;
	if( Begin == Num )
		return std::vector<FLine>();
	for( size_t First=Begin, End; First<Begin+Num; First=End )
	{
		float Low = 1e9f, High = -1e9f;
		for( End=First; End<Begin+Num && Way( End )==Way( First ); End++ )
		{
			const float Place = Way( First ) & 1 ? Points[End % Num].X : Points[End % Num].Y;
			Low = std::min( Low, Place );
			High = std::max( High, Place );
		}
		// At the end of something the contour comes back.
		const bool Tip = ((Way( First + Num - 1 ) + 2) & 3) == Way( End );
		for( size_t i=First; i<End; i++ )
			Rows[i % Num] = { First % Num, End - First, High - Low < 0.1f, Tip };
	}

	// All that may be a side, by the first point.
	static const FPoint Ways[] = { { 1.f, 0.f }, { 0.f, 1.f }, { -1.f, 0.f }, { 0.f, -1.f } };
	std::vector<std::vector<FLine>> Sides( Num );
	for( size_t First=0; First<Num; First++ )
	{
		const FRow& Own = Rows[First];
		const size_t Left = Own.Count - (First + Num - Own.First) % Num;
		for( size_t Count=1; Count<=(Own.Level ? std::min( Left, MaxCount ) : 1); Count++ )
		{
			FLine Line;
			FitLine( Points, First, Count, true, Line );
			Line.Direction = Ways[Way( First )];
			// A short one is rather a step, except at the end of something.
			Line.Cost = Own.Tip ? 1.1f : Count == 1 ? 1.7f : Count == 2 ? 1.3f : 1.f;
			Sides[First].push_back( Line );
		}

		// Slanted sides go at most two ways. All their whole steps are equally long, but for one pixel.
		int Other = -1;
		size_t Shortest[2] = { Num, Num }, Longest[2] = { 0, 0 }, Whole[2] = { 0, 0 };
		bool Exact = Own.Level;
		for( size_t Count=1, Bad=0; Count<=MaxCount && Bad<4; Count++ )
		{
			const size_t Last = (First + Count - 1) % Num;
			const FRow& Row = Rows[Last];
			Exact = Exact && Row.Level;
			if( Way( Last ) != Way( First ) )
			{
				if( Other < 0 )
					Other = Way( Last );
				if( Way( Last ) != Other || ((Other + 2) & 3) == Way( First ) )
					break;
			}
			if( Count < 2 || (Other < 0 && Own.Level) )
				continue;
			// The steps at both ends may be cut off.
			const size_t Done = (Last + Num - Row.First) % Num + 1;
			const size_t Ends[2] = { std::min( Left, Count ), std::min( Done, Count ) };
			bool Good = true;
			size_t Steps[2] = { Longest[0], Longest[1] };
			for( int Kind=0; Kind<2; Kind++ )
			{
				size_t Most = Longest[Kind] ? Shortest[Kind] + 1 : 3;
				// A long row is a level edge, unless there are more of them.
				Good = Good && (!Longest[Kind] || (Longest[Kind] <= Most && Longest[Kind] <= (Whole[Kind] > 1 ? 8 : 4)));
				for( int End=0; End<2; End++ )
				{
					const size_t At = End ? Last : First;
					if( (Way( At ) != Way( First )) == (Kind == 1) && Rows[At].Level )
					{
						Good = Good && Ends[End] <= Most;
						Steps[Kind] = std::max( Steps[Kind], Ends[End] );
					}
				}
			}
			// Steps are long only one way.
			Good = Good && (Steps[0] < 2 || Steps[1] < 2);
			FLine Line;
			const float Error = FitLine( Points, First, Count, false, Line );
			if( Done == Row.Count && Row.Level && Done < Count && Left != Count )
			{
				const int Kind = Way( Last ) != Way( First );
				Shortest[Kind] = std::min( Shortest[Kind], Row.Count );
				Longest[Kind] = std::max( Longest[Kind], Row.Count );
				Whole[Kind]++;
			}
			// Shades tell exactly where the edge is.
			const float Most = Exact ? 0.55f : 0.35f;
			if( Error > Most || !Good )
			{
				Bad += Error > Most;
				continue;
			}
			Bad = 0;
			float Sum = 0.f;
			for( size_t i=0; i<Count; i++ )
				Sum += Off( Line, Points[(First+i) % Num] ) * Off( Line, Points[(First+i) % Num] );
			// The number of sides counts first, then how close they are. Two points alone do not say much.
			Line.Cost = 1.f + std::sqrt( Sum / Count ) + (Count == 2 ? 0.3f : 0.f);
			Sides[First].push_back( Line );
		}
	}

	// The cheapest way around, first from any point and then from where a side of that way starts.
	std::vector<FLine> Result;
	size_t Start = 0;
	for( int Round=0; Round<3; Round++ )
	{
		std::vector<float> Cost( Num + 1, 1e9f );
		std::vector<const FLine*> Last( Num + 1, nullptr );
		Cost[0] = 0.f;
		for( size_t i=0; i<Num; i++ )
			if( Cost[i] < 1e9f )
				for( const FLine& Line : Sides[(Start+i) % Num] )
					if( i + Line.Count <= Num && Cost[i] + Line.Cost < Cost[i + Line.Count] )
					{
						Cost[i + Line.Count] = Cost[i] + Line.Cost;
						Last[i + Line.Count] = &Line;
					}
		Result.clear();
		if( !Last[Num] )
			return Result;
		for( size_t At=Num; At>0; At-=Last[At]->Count )
			Result.push_back( *Last[At] );
		std::reverse( Result.begin(), Result.end() );
		Start = Result[Result.size() / 2].First;
	}
	return Result;
}

static std::vector<FPoint> TraceDrawnContour( const FDrawnContour& Contour )
{
	const std::vector<FPoint>& Points = Contour.Points;
	const std::vector<FLine> Sides = Points.size() > 4 ? FindSides( Contour ) : std::vector<FLine>();
	const size_t Num = Sides.size();
	if( Num < 3 )
		return Points;

	// Where two sides meet, but not far from the points between which they do.
	std::vector<FPoint> Corners( Num );
	for( size_t i=0; i<Num; i++ )
	{
		const FLine &A = Sides[i], &B = Sides[(i+1) % Num];
		const FPoint Near = (Points[(A.First+A.Count-1) % Points.size()] + Points[B.First % Points.size()]) * 0.5f;
		float XX = 0.02f, XY = 0.f, YY = 0.02f, X = 0.f, Y = 0.f;
		for( const FLine* Line : { &A, &B } )
		{
			const FPoint Across = { -Line->Direction.Y, Line->Direction.X };
			const float Away = Dot( Across, Line->Middle - Near );
			XX += Across.X * Across.X;
			XY += Across.X * Across.Y;
			YY += Across.Y * Across.Y;
			X += Across.X * Away;
			Y += Across.Y * Away;
		}
		const float Scale = 1.f / (XX * YY - XY * XY);
		FPoint Move = { (YY * X - XY * Y) * Scale, (XX * Y - XY * X) * Scale };
		const float Far = Length( Move );
		Corners[i] = Near + (Far > 1.f ? Move * (1.f / Far) : Move);
	}

	std::vector<FPoint> Result;
	for( size_t i=0; i<Num; i++ )
	{
		const FPoint Corner = Corners[i], Before = Corners[(i+Num-1) % Num] - Corner, After = Corners[(i+1) % Num] - Corner;
		const FPoint Chord = Normal( After - Before );
		// A curve from the middle of one side to the middle of the other that comes within half a pixel of the corner.
		const float High = std::fabs( Cross( Chord, Before ) ) * 0.5f, Reach = 0.5f * (std::fabs(Chord.X) + std::fabs(Chord.Y));
		const float Pull = High > Reach ? (1.f - Reach / High) / 0.75f : 0.f;
		// Two level edges that meet have a corner in the drawing, a round one would have steps.
		const FLine &In = Sides[i], &Out = Sides[(i+1) % Num];
		const bool Square = In.Level && Out.Level && In.Count > 1 && Out.Count > 1 && In.Count + Out.Count > 4;
		if( Pull >= 1.f || Square )
		{
			Result.push_back( Corner );
			continue;
		}
		// Long sides stay straight for the most part.
		const float Longest = 2.5f;
		const auto Half = [&]( FPoint Side ) { return Side * std::min( 0.5f, Longest / std::max( Length( Side ), 0.001f ) ); };
		const FPoint From = Corner + Half( Before ), To = Corner + Half( After );
		const float Handle = std::max( Pull, 0.55f );
		const FPoint P[] = { From, From + (Corner - From) * Handle, To + (Corner - To) * Handle, To };
		Result.push_back( From );
		AddCubic( Result, P, 6 );
	}
	return Result;
}

FOutline TraceDrawing( const uint8_t* Alpha, int Stride, int Width, int Height )
{
	const FPicture Picture = { Alpha, Stride, Width, Height };
	FOutline Outline, Points;
	for( auto& Contour : FindDrawnContours( Picture ) )
	{
		Outline.Contours.push_back( TraceDrawnContour( Contour ) );
		Points.Contours.push_back( std::move( Contour.Points ) );
	}
	return LooksLike( Outline, Picture, 45.f ) ? Outline : Points;
}

// How deep a point is inside, negative outside.
static float FindDepth( const FOutline& Outline, FPoint At )
{
	float Best = 1e12f;
	int Winding = 0;
	for( const auto& Contour : Outline.Contours )
		for( size_t i=0; i<Contour.size(); i++ )
		{
			const FPoint A = Contour[i], B = Contour[(i+1) % Contour.size()], Along = B - A, To = At - A;
			const float Square = Dot( Along, Along ), T = Square > 0.f ? std::min( std::max( Dot(To,Along) / Square, 0.f ), 1.f ) : 0.f;
			const FPoint Off = To - Along * T;
			Best = std::min( Best, Dot(Off,Off) );
			if( (A.Y <= At.Y) != (B.Y <= At.Y) && (Cross(Along,To) > 0.f) == (B.Y > A.Y) )
				Winding += B.Y > A.Y ? 1 : -1;
		}
	return Winding ? std::sqrt(Best) : -std::sqrt(Best);
}

void BalanceOutline( FOutline& Outline, bool HalfTurn )
{
	const int Fine = 4, Border = 2;
	float MinX, MinY, MaxX, MaxY;
	Outline.GetBounds( MinX, MinY, MaxX, MaxY );
	if( Outline.IsEmpty() || !(MaxX - MinX < 200.f) || !(MaxY - MinY < 200.f) )
		return;
	const int Width = (int)std::ceil( (MaxX - MinX + 2 * Border) * Fine ), Height = (int)std::ceil( (MaxY - MinY + 2 * Border) * Fine );

	// The upper and lower ends are in the middle of the picture, so a turned row is just the opposite one.
	const float MoveX = Border - MinX, MoveY = Height * 0.5f / Fine - (MinY + MaxY) * 0.5f;
	FOutline Large = Outline;
	Large.Transform( Fine, Fine, MoveX * Fine, MoveY * Fine );
	std::vector<uint8_t> Alpha( size_t(Width) * Height );
	DrawOutline( Large, Alpha.data(), Width, Width, Height );

	// The axis is where the halves cover each other best. The middle of the letter is not it if one side is cut off.
	double Ink = 0, Best = -1;
	for( uint8_t Value : Alpha )
		Ink += Value;
	int Sum = 0;
	for( int Try=Width*3/4; Try<=Width*5/4; Try++ )
	{
		double Shared = 0;
		for( int Y=0; Y<Height; Y++ )
			for( int X=std::max( 0, Try-Width+1 ); X<Width && X<=Try; X++ )
				Shared += std::min( Alpha[size_t(Y) * Width + X], Alpha[size_t(HalfTurn ? Height-1-Y : Y) * Width + Try - X] );
		if( Shared > Best )
			Best = Shared, Sum = Try;
	}
	if( Best < Ink * 0.85 )
		return;

	const float Axis = (Sum + 1) * 0.5f;	// In fine pixels, from the left side of the first one.
	Large.GetBounds( MinX, MinY, MaxX, MaxY );
	const float Longer = (MaxX - Axis) - (Axis - MinX);
	const int Whole = std::fabs(Longer) < 0.7f * Fine ? 0 : Longer > 0.f ? 1 : -1;

	// New outlines from the depth, which is exact between the pixels. One more pixel at each side for a mirrored half.
	const int Half = (int)std::ceil( std::max( MaxX - Axis, Axis - MinX ) ) + Border;
	std::vector<uint8_t> Even( size_t(2 * Half) * Height );
	for( int Y=0; Y<Height; Y++ )
		for( int X=0; X<2*Half; X++ )
		{
			const float Off = X + 0.5f - Half, Row = Y + 0.5f, Other = HalfTurn ? Height - Row : Row;
			float Depth;
			if( Whole )
				Depth = FindDepth( Large, Off * Whole >= 0.f ? FPoint{ Axis + Off, Row } : FPoint{ Axis - Off, Other } );
			else
				Depth = 0.5f * (FindDepth( Large, { Axis + Off, Row } ) + FindDepth( Large, { Axis - Off, Other } ));
			Even[size_t(Y) * (2 * Half) + X] = (uint8_t)(std::min( std::max( Depth + 0.5f, 0.f ), 1.f ) * 255.f + 0.5f);
		}
	FOutline Result = TraceOutline( Even.data(), 2 * Half, 2 * Half, Height );
	if( Result.IsEmpty() )
		return;
	Result.Transform( 1.f / Fine, 1.f / Fine, (Axis - Half) / Fine - MoveX, -MoveY );
	Outline = std::move( Result );
}

void SharpenSlants( FOutline& Outline, float Longest )
{
	for( auto& Contour : Outline.Contours )
		for( size_t Start=0; Start<Contour.size(); Start++ )
		{
			// From the end of a level line to the start of a slanted one, or the other way.
			const size_t Num = Contour.size();
			const FPoint A = Contour[Start], B = Contour[(Start+1) % Num], First = B - A;
			const auto IsLevel = [&]( FPoint Line ) { return std::fabs(Line.Y) < 0.02f * std::fabs(Line.X) && std::fabs(Line.X) > Longest * 0.4f; };
			const auto IsSlanted = [&]( FPoint Line ) { return std::fabs(Line.Y) > 0.4f * std::fabs(Line.X) && std::fabs(Line.X) > 0.15f * std::fabs(Line.Y) && Length( Line ) > Longest; };
			const bool Level = IsLevel( First );
			if( !Level && !IsSlanted( First ) )
				continue;
			float Path = 0.f;
			for( size_t Count=1; Count+3<=Num && Path<=Longest; Count++ )
			{
				const FPoint C = Contour[(Start+Count+1) % Num], D = Contour[(Start+Count+2) % Num], Second = D - C;
				Path += Length( C - Contour[(Start+Count) % Num] );
				if( Path > Longest || !(Level ? IsSlanted( Second ) : IsLevel( Second )) )
					continue;
				const float Turn = Cross( First, Second );
				const float T = Cross( C - A, Second ) / Turn, U = Cross( C - A, First ) / Turn;
				// Behind the end of the one and before the start of the other: a corner that was cut, not one that was filled.
				if( T <= 1.f || U >= 0.f )
					break;
				const FPoint Corner = A + First * T;
				if( Length( Corner - B ) > Longest || Length( Corner - C ) > Longest )
					break;
				std::vector<FPoint> Whole;
				for( size_t i=Count+2; i<=Num; i++ )
					Whole.push_back( Contour[(Start+i) % Num] );
				Whole.push_back( Corner );
				Contour.swap( Whole );
				Start = size_t(-1);		// The points have other numbers now. There is one gap less.
				break;
			}
		}
}

namespace
{
	struct FEdge
	{
		float	Left, Right, Y;
		bool	Forward;
		float	Move = 0.f;
	};
}

// The level edges that are longer than this. One may consist of many pieces if curves are at its ends.
static std::vector<FEdge> FindEdges( const FOutline& Outline, float Longer, float Uneven )
{
	std::vector<FEdge> Edges;
	for( const auto& Contour : Outline.Contours )
	{
		const size_t Num = Contour.size();
		const auto Way = [&]( size_t i )
		{
			const FPoint Step = Contour[(i+1) % Num] - Contour[i % Num];
			return std::fabs(Step.Y) > Uneven || std::fabs(Step.Y) > std::fabs(Step.X) * 0.1f ? 0 : Step.X > 0.f ? 1 : -1;
		};
		size_t Begin = 0;
		while( Begin < Num && Way( Begin ) && Way( Begin ) == Way( Begin + Num - 1 ) )
			Begin++;
		for( size_t First=Begin, End; First<Begin+Num; First=End )
		{
			End = First + 1;
			if( !Way( First ) )
				continue;
			while( End < Begin + Num && Way( End ) == Way( First ) )
				End++;
			const FPoint A = Contour[First % Num], B = Contour[End % Num];
			if( std::fabs(B.X - A.X) <= Longer )
				continue;
			// Where most of it is.
			float Sum = 0.f;
			for( size_t i=First; i<End; i++ )
				Sum += (Contour[i % Num].Y + Contour[(i+1) % Num].Y) * 0.5f * std::fabs( Contour[(i+1) % Num].X - Contour[i % Num].X );
			Edges.push_back( { std::min( A.X, B.X ), std::max( A.X, B.X ), Sum / std::fabs( B.X - A.X ), B.X > A.X } );
		}
	}
	return Edges;
}

// Finds strokes between two level edges, not those at the ends of the letter, and moves their edges to what the function says.
template<class F> static void ChangeBars( FOutline& Outline, float Highest, float Closest, float Uneven, F Change )
{
	std::vector<FEdge> Edges = FindEdges( Outline, Highest * 1.5f, Uneven );
	float MinX, MinY, MaxX, MaxY;
	Outline.GetBounds( MinX, MinY, MaxX, MaxY );
	for( FEdge& Top : Edges )
		for( FEdge& Bottom : Edges )
		{
			const float High = Bottom.Y - Top.Y, Middle = (Top.Y + Bottom.Y) * 0.5f;
			const float Both = std::min( Top.Right, Bottom.Right ) - std::max( Top.Left, Bottom.Left );
			if( Top.Forward == Bottom.Forward || High <= 0.f || High >= Highest || Both < Highest * 1.5f )
				continue;
			// What is between the edges has to be the stroke and not a gap, and the ends of the letter stay in line.
			const float X = std::max( Top.Left, Bottom.Left ) + Both * 0.5f;
			if( FindDepth( Outline, { X, Middle } ) <= 0.f || Top.Y < MinY + Highest * 0.5f || Bottom.Y > MaxY - Highest * 0.5f )
				continue;
			float NewTop = Top.Y, NewBottom = Bottom.Y;
			Change( NewTop, NewBottom );
			Top.Move = NewTop - Top.Y;
			Bottom.Move = NewBottom - Bottom.Y;
		}

	// All that lies between two edges moves with them, or the ends of a stroke would stay behind and stick out.
	Edges.push_back( { MinX, MaxX, MinY, true } );
	Edges.push_back( { MinX, MaxX, MaxY, true } );
	std::sort( Edges.begin(), Edges.end(), []( const FEdge& A, const FEdge& B ) { return A.Y < B.Y; } );
	std::vector<FEdge> Levels;
	for( const FEdge& Edge : Edges )
		if( Levels.empty() || Edge.Y - Levels.back().Y > Highest * 0.1f )
			Levels.push_back( Edge );
		else if( std::fabs(Edge.Move) > std::fabs(Levels.back().Move) )
			Levels.back() = Edge;
	for( size_t i=1; i<Levels.size(); i++ )
		if( Levels[i].Y + Levels[i].Move <= Levels[i-1].Y + Levels[i-1].Move + Closest )
			return;
	for( auto& Contour : Outline.Contours )
		for( FPoint& Point : Contour )
		{
			size_t i = 1;
			while( i + 1 < Levels.size() && Point.Y > Levels[i].Y )
				i++;
			if( i >= Levels.size() )
				continue;
			const FEdge &A = Levels[i-1], &B = Levels[i];
			const float Part = std::min( std::max( (Point.Y - A.Y) / (B.Y - A.Y), 0.f ), 1.f );
			Point.Y += A.Move + (B.Move - A.Move) * Part;
		}
}

void ThickenBars( FOutline& Outline, float Least )
{
	ChangeBars( Outline, Least, 0.f, 0.05f, [&]( float& Top, float& Bottom )
	{
		const float More = (Least - (Bottom - Top)) * 0.5f;
		Top -= More;
		Bottom += More;
	} );
}

void SnapBars( FOutline& Outline )
{
	float MinX, MinY, MaxX, MaxY;
	Outline.GetBounds( MinX, MinY, MaxX, MaxY );
	const float High = MaxY - MinY;
	if( Outline.IsEmpty() || High > 40.f )
		return;
	ChangeBars( Outline, High * 0.3f, 0.6f, High * 0.02f, []( float& Top, float& Bottom )
	{
		const float Whole = std::max( std::round( Bottom - Top ), 1.f );
		Top = std::round( (Top + Bottom - Whole) * 0.5f );
		Bottom = Top + Whole;
	} );
}

/*-----------------------------------------------------------------------------
	FTrueTypeFont, after the OpenType specification. The file may come from a
	mod or be damaged: what is outside of it reads as zero, and a letter has a
	limited number of points and parts.
-----------------------------------------------------------------------------*/

struct FTrueTypeFont::FData
{
	struct FTable
	{
		const uint8_t*	Start = nullptr;
		size_t			Size = 0;

		int Byte( size_t At ) const { return At < Size ? Start[At] : 0; }
		int Word( size_t At ) const { return Byte( At ) << 8 | Byte( At + 1 ); }
		int Short( size_t At ) const { return int16_t( Word( At ) ); }
		uint32_t Long( size_t At ) const { return uint32_t( Word( At ) ) << 16 | uint32_t( Word( At + 2 ) ); }

		// What is left from a place on.
		FTable From( size_t At ) const { return Part( At, Size ); }
		FTable Part( size_t At, size_t Length ) const
		{
			FTable Result;
			if( At < Size )
			{
				Result.Start = Start + At;
				Result.Size = (std::min)( Length, Size - At );
			}
			return Result;
		}
	};
	struct FGlyphPoint
	{
		FPoint	At;
		bool	OnCurve, Last;
	};
	enum { MaxPoints = 4096, MaxParts = 256, MaxDepth = 8 };

	FTable	Characters, Glyphs, Places, Widths;
	int		NumGlyphs = 0, NumWidths = 0;
	bool	LongPlaces = false;
	float	Scale = 1.f;
	uint32_t Revision = 0;
	int		CapitalHeight = 0;

	bool Read( FTable File );
	int FindGlyph( uint32_t Character ) const;
	FTable GetGlyph( int Glyph ) const;
	bool AddPoints( int Glyph, std::vector<FGlyphPoint>& Points, int Depth, int& Parts ) const;
};

bool FTrueTypeFont::FData::Read( FTable File )
{
	// The first font of a collection.
	const size_t Start = File.Long( 0 ) == 0x74746366 ? File.Long( 12 ) : 0;
	const uint32_t Kind = File.Long( Start );
	if( Kind != 0x00010000 && Kind != 0x74727565 )
		return false;
	const auto Find = [&]( const char* Name )
	{
		const uint32_t Tag = uint32_t(Name[0]) << 24 | uint32_t(Name[1]) << 16 | uint32_t(Name[2]) << 8 | uint32_t(Name[3]);
		for( int i=0, Num=File.Word( Start + 4 ); i<Num; i++ )
		{
			const size_t Entry = Start + 12 + size_t(i) * 16;
			if( File.Long( Entry ) != Tag )
				continue;
			// A table that is cut off counts as missing.
			const FTable Table = File.Part( File.Long( Entry + 8 ), File.Long( Entry + 12 ) );
			return Table.Size == File.Long( Entry + 12 ) ? Table : FTable();
		}
		return FTable();
	};
	const FTable Head = Find( "head" ), Horizontal = Find( "hhea" ), Limits = Find( "maxp" ), Maps = Find( "cmap" );
	Glyphs = Find( "glyf" );
	Places = Find( "loca" );
	Widths = Find( "hmtx" );
	if( Head.Size < 54 || Horizontal.Size < 36 || Limits.Size < 6 || !Maps.Size || !Glyphs.Size || !Places.Size || !Widths.Size )
		return false;
	LongPlaces = Head.Word( 50 ) != 0;
	Revision = Head.Long( 4 );
	const FTable Metrics = Find( "OS/2" );
	CapitalHeight = Metrics.Word( 0 ) >= 2 ? Metrics.Short( 88 ) : 0;
	NumGlyphs = Limits.Word( 4 );
	NumWidths = Horizontal.Word( 34 );

	// Unicode. Format 12 has characters above 65535 as well.
	int Best = -1;
	for( int i=0, Num=Maps.Word( 2 ); i<Num; i++ )
	{
		const int Platform = Maps.Word( 4 + i * 8 ), Encoding = Maps.Word( 6 + i * 8 );
		if( Platform != 0 && !(Platform == 3 && (Encoding == 1 || Encoding == 10)) )
			continue;
		const FTable Map = Maps.From( Maps.Long( 8 + i * 8 ) );
		const int Format = Map.Size ? Map.Word( 0 ) : -1;
		if( (Format == 0 || Format == 4 || Format == 6 || Format == 12) && Format > Best )
		{
			Best = Format;
			Characters = Map;
		}
	}
	return Best >= 0 && NumWidths > 0;
}

int FTrueTypeFont::FData::FindGlyph( uint32_t Character ) const
{
	const int Format = Characters.Word( 0 );
	int Glyph = 0;
	if( Format == 12 )
	{
		// Groups in the order of their characters.
		size_t First = 0, End = (std::min)( size_t(Characters.Long( 12 )), Characters.Size / 12 );
		while( First < End )
		{
			const size_t Middle = (First + End) / 2, Group = 16 + Middle * 12;
			if( Character < Characters.Long( Group ) )
				End = Middle;
			else if( Character > Characters.Long( Group + 4 ) )
				First = Middle + 1;
			else
			{
				const uint32_t Found = Characters.Long( Group + 8 ) + (Character - Characters.Long( Group ));
				return Found < uint32_t(NumGlyphs) ? int(Found) : 0;
			}
		}
	}
	else if( Character > 0xFFFF )
		return 0;
	else if( Format == 4 )
	{
		const size_t Bytes = Characters.Word( 6 ) & ~1, Ends = 14, Starts = Ends + Bytes + 2, Deltas = Starts + Bytes, Offsets = Deltas + Bytes;
		for( size_t i=0; i<Bytes; i+=2 )
		{
			if( int(Character) > Characters.Word( Ends + i ) )
				continue;
			const int Start = Characters.Word( Starts + i ), Offset = Characters.Word( Offsets + i );
			if( int(Character) < Start )
				break;
			Glyph = Offset ? Characters.Word( Offsets + i + Offset + (Character - Start) * 2 ) : int(Character);
			if( Glyph || !Offset )
				Glyph = (Glyph + Characters.Word( Deltas + i )) & 0xFFFF;
			break;
		}
	}
	else if( Format == 6 )
	{
		const int Index = int(Character) - Characters.Word( 6 );
		Glyph = Index >= 0 && Index < Characters.Word( 8 ) ? Characters.Word( 10 + Index * 2 ) : 0;
	}
	else
		Glyph = Character < 256 ? Characters.Byte( 6 + Character ) : 0;
	return Glyph < NumGlyphs ? Glyph : 0;
}

FTrueTypeFont::FData::FTable FTrueTypeFont::FData::GetGlyph( int Glyph ) const
{
	const size_t Entry = LongPlaces ? 4 : 2;
	if( Glyph < 0 || Glyph >= NumGlyphs || (size_t(Glyph) + 2) * Entry > Places.Size )
		return FTable();
	const size_t Start = LongPlaces ? Places.Long( Glyph * Entry ) : Places.Word( Glyph * Entry ) * 2;
	const size_t End = LongPlaces ? Places.Long( (Glyph + 1) * Entry ) : Places.Word( (Glyph + 1) * Entry ) * 2;
	return End > Start && End <= Glyphs.Size ? Glyphs.Part( Start, End - Start ) : FTable();
}

// Returns false if the glyph is damaged.
bool FTrueTypeFont::FData::AddPoints( int Glyph, std::vector<FGlyphPoint>& Points, int Depth, int& Parts ) const
{
	if( Depth > MaxDepth || ++Parts > MaxParts )
		return false;
	const FTable Data = GetGlyph( Glyph );
	if( !Data.Size )
		return true;
	const int NumContours = Data.Short( 0 );
	size_t At = 10;
	if( NumContours >= 0 )
	{
		if( !NumContours )
			return true;
		const size_t Ends = At;
		const int Num = Data.Word( Ends + (NumContours - 1) * 2 ) + 1;
		At += NumContours * 2;
		At += 2 + Data.Word( At );
		if( At >= Data.Size || Points.size() + Num > MaxPoints )
			return false;

		std::vector<uint8_t> Flags;
		while( int(Flags.size()) < Num )
		{
			if( At >= Data.Size )
				return false;
			const uint8_t Flag = uint8_t( Data.Byte( At++ ) );
			Flags.insert( Flags.end(), Flag & 8 ? 1 + Data.Byte( At++ ) : 1, Flag );
		}

		const size_t First = Points.size();
		Points.resize( First + Num );
		for( int Axis=0; Axis<2; Axis++ )
		{
			const int IsByte = 2 << Axis, IsSame = 16 << Axis;
			int Value = 0;
			for( int i=0; i<Num; i++ )
			{
				if( Flags[i] & IsByte )
					Value += Flags[i] & IsSame ? Data.Byte( At ) : -Data.Byte( At );
				else if( !(Flags[i] & IsSame) )
					Value += Data.Short( At );
				At += Flags[i] & IsByte ? 1 : Flags[i] & IsSame ? 0 : 2;
				(Axis ? Points[First + i].At.Y : Points[First + i].At.X) = float( Value );
			}
		}
		if( At > Data.Size )
			return false;
		for( int i=0; i<Num; i++ )
		{
			Points[First + i].OnCurve = (Flags[i] & 1) != 0;
			Points[First + i].Last = false;
		}
		for( int i=0, Before=-1; i<NumContours; i++ )
		{
			const int End = Data.Word( Ends + i * 2 );
			if( End < Before || End >= Num )
				return false;
			Points[First + End].Last = true;
			Before = End;
		}
		return true;
	}

	// Put together from other glyphs.
	const size_t Own = Points.size();
	for( int Flags=32; Flags & 32; )
	{
		if( At + 4 > Data.Size )
			return false;
		Flags = Data.Word( At );
		const int Part = Data.Word( At + 2 );
		At += 4;
		int Move[2];
		for( int& Value : Move )
		{
			const bool IsPlace = (Flags & 2) != 0;
			if( Flags & 1 )
				Value = IsPlace ? Data.Short( At ) : Data.Word( At );
			else
				Value = IsPlace ? int8_t( Data.Byte( At ) ) : Data.Byte( At );
			At += Flags & 1 ? 2 : 1;
		}
		float Matrix[4] = { 1.f, 0.f, 0.f, 1.f };
		const auto Next = [&] { At += 2; return Data.Short( At - 2 ) / 16384.f; };
		if( Flags & 8 )
			Matrix[0] = Matrix[3] = Next();
		else if( Flags & 64 )
		{
			Matrix[0] = Next();
			Matrix[3] = Next();
		}
		else if( Flags & 128 )
			for( float& Value : Matrix )
				Value = Next();
		if( At > Data.Size )
			return false;

		const size_t First = Points.size();
		if( !AddPoints( Part, Points, Depth + 1, Parts ) )
			return false;
		for( size_t i=First; i<Points.size(); i++ )
		{
			const FPoint P = Points[i].At;
			Points[i].At = { Matrix[0] * P.X + Matrix[2] * P.Y, Matrix[1] * P.X + Matrix[3] * P.Y };
		}
		FPoint Offset = { float( Move[0] ), float( Move[1] ) };
		if( !(Flags & 2) )
		{
			// A point of this part lies on one of the parts before.
			if( Own + Move[0] >= First || First + Move[1] >= Points.size() )
				return false;
			Offset = Points[Own + Move[0]].At - Points[First + Move[1]].At;
		}
		for( size_t i=First; i<Points.size(); i++ )
			Points[i].At = Points[i].At + Offset;
	}
	return true;
}

FTrueTypeFont::FTrueTypeFont() {}
FTrueTypeFont::~FTrueTypeFont() {}

bool FTrueTypeFont::Load( const uint8_t* File, size_t Size )
{
	Data.reset();
	std::unique_ptr<FData> New( new FData );
	FData::FTable Whole;
	Whole.Start = File;
	Whole.Size = Size;
	if( !New->Read( Whole ) )
		return false;
	int Height = New->GetGlyph( New->FindGlyph( 'H' ) ).Short( 8 );
	if( Height <= 0 )
		Height = New->CapitalHeight;
	if( Height <= 0 )
		return false;
	New->Scale = 1.f / Height;
	Data = std::move( New );
	return true;
}

bool FTrueTypeFont::GetOutline( int Character, FOutline& Outline, float& Advance ) const
{
	Outline.Contours.clear();
	Advance = 0.f;
	const int Glyph = Data ? Data->FindGlyph( Character ) : 0;
	if( !Glyph )
		return false;
	std::vector<FData::FGlyphPoint> Points;
	int Parts = 0;
	if( !Data->AddPoints( Glyph, Points, 0, Parts ) )
		return false;
	const float Scale = Data->Scale;
	Advance = Data->Widths.Word( (std::min)( Glyph, Data->NumWidths - 1 ) * 4 ) * Scale;
	for( FData::FGlyphPoint& P : Points )
		P.At = { P.At.X * Scale, -P.At.Y * Scale };

	for( size_t First=0, End; First<Points.size(); First=End )
	{
		for( End=First; End<Points.size() && !Points[End].Last; )
			End++;
		End = (std::min)( End + 1, Points.size() );
		const size_t Num = End - First;
		if( Num < 2 )
			continue;

		// Start on the curve. Between two points that are not on it, the middle is.
		size_t Start = 0;
		while( Start < Num && !Points[First + Start].OnCurve )
			Start++;
		const bool NoneOnCurve = Start == Num;
		if( NoneOnCurve )
			Start = 0;
		std::vector<FPoint> Contour;
		Contour.push_back( NoneOnCurve ? (Points[End - 1].At + Points[First].At) * 0.5f : Points[First + Start].At );
		const FPoint Begin = Contour[0];
		const FData::FGlyphPoint* Handle = nullptr;
		const auto Curve = [&]( FPoint To )
		{
			const FPoint From = Contour.back();
			const FPoint P[] = { From, From + (Handle->At - From) * (2.f/3.f), To + (Handle->At - To) * (2.f/3.f), To };
			AddCubic( Contour, P, 12 );
		};
		for( size_t i=NoneOnCurve ? 0 : 1; i<Num; i++ )
		{
			const FData::FGlyphPoint& P = Points[First + (Start + i) % Num];
			if( Handle )
				Curve( P.OnCurve ? P.At : (Handle->At + P.At) * 0.5f );
			else if( P.OnCurve )
				Contour.push_back( P.At );
			Handle = P.OnCurve ? nullptr : &P;
		}
		if( Handle )
			Curve( Begin );
		while( Contour.size() > 1 && Length( Contour.front() - Contour.back() ) < 1e-5f )
			Contour.pop_back();
		Outline.Contours.push_back( std::move( Contour ) );
	}
	return true;
}

uint32_t FTrueTypeFont::GetRevision() const
{
	return Data ? Data->Revision : 0;
}

/*-----------------------------------------------------------------------------
	SaveTrueType, after the OpenType specification.
-----------------------------------------------------------------------------*/

struct FTrueTypeTable
{
	std::vector<uint8_t> Bytes;

	void Word( int Value )
	{
		Bytes.push_back( uint8_t(Value >> 8) );
		Bytes.push_back( uint8_t(Value) );
	}
	void Long( uint32_t Value )
	{
		Word( Value >> 16 );
		Word( Value & 0xFFFF );
	}
	void Words( std::initializer_list<int> Values )
	{
		for( int Value : Values )
			Word( Value );
	}
	uint32_t Sum() const
	{
		uint32_t Result = 0;
		for( size_t i=0; i<Bytes.size(); i++ )
			Result += uint32_t(Bytes[i]) << (24 - 8 * (i & 3));
		return Result;
	}
};

std::vector<uint8_t> SaveTrueType( const std::vector<FOutlineLetter>& Letters, const char* Name, uint32_t Revision )
{
	const int Capital = 1400, Em = 2048, Num = int(Letters.size()) + 1;
	const auto Whole = []( float Value ) { return int(std::lround( (std::max)( -16000.f, (std::min)( 16000.f, Value * Capital ) ) )); };

	// The first glyph is the one for missing characters, which is empty here.
	FTrueTypeTable Glyphs, Places, Widths;
	int Bounds[4] = { 32767, 32767, -32768, -32768 }, MaxAdvance = Em / 2, MaxPoints = 0, MaxContours = 0, AdvanceSum = 0;
	Places.Long( 0 );
	Places.Long( 0 );
	Widths.Words( { Em / 2, 0 } );
	for( const FOutlineLetter& Letter : Letters )
	{
		std::vector<std::vector<std::pair<int,int>>> Contours;
		int Box[4] = { 32767, 32767, -32768, -32768 }, Points = 0;
		for( const auto& From : Letter.Outline.Contours )
		{
			std::vector<std::pair<int,int>> To;
			for( const FPoint& Point : From )
			{
				const std::pair<int,int> At( Whole( Point.X ), Whole( -Point.Y ) );
				if( To.empty() || (At != To.back() && At != To.front()) )
					To.push_back( At );
			}
			if( To.size() < 3 )
				continue;
			for( const auto& At : To )
			{
				Box[0] = (std::min)( Box[0], At.first );
				Box[1] = (std::min)( Box[1], At.second );
				Box[2] = (std::max)( Box[2], At.first );
				Box[3] = (std::max)( Box[3], At.second );
			}
			Points += int(To.size());
			Contours.push_back( std::move( To ) );
		}
		const int Advance = (std::max)( Whole( Letter.Advance ), 0 );
		Widths.Words( { Advance, Contours.empty() ? 0 : Box[0] } );
		MaxAdvance = (std::max)( MaxAdvance, Advance );
		AdvanceSum += Advance;
		if( !Contours.empty() )
		{
			Glyphs.Words( { int(Contours.size()), Box[0], Box[1], Box[2], Box[3] } );
			int End = -1;
			for( const auto& Contour : Contours )
				Glyphs.Word( End += int(Contour.size()) );
			Glyphs.Word( 0 );
			Glyphs.Bytes.insert( Glyphs.Bytes.end(), Points, 1 );		// All points are on the outline and take two bytes.
			int Last = 0;
			for( const auto& Contour : Contours )
				for( const auto& At : Contour )
				{
					Glyphs.Word( At.first - Last );
					Last = At.first;
				}
			Last = 0;
			for( const auto& Contour : Contours )
				for( const auto& At : Contour )
				{
					Glyphs.Word( At.second - Last );
					Last = At.second;
				}
			while( Glyphs.Bytes.size() & 3 )
				Glyphs.Bytes.push_back( 0 );
			for( int i=0; i<4; i++ )
				Bounds[i] = i < 2 ? (std::min)( Bounds[i], Box[i] ) : (std::max)( Bounds[i], Box[i] );
		}
		Places.Long( uint32_t(Glyphs.Bytes.size()) );
		MaxPoints = (std::max)( MaxPoints, Points );
		MaxContours = (std::max)( MaxContours, int(Contours.size()) );
	}
	if( Bounds[0] > Bounds[2] )
		Bounds[0] = Bounds[1] = Bounds[2] = Bounds[3] = 0;

	// Characters that follow each other are one segment.
	struct FSegment { int First, Last, Glyph; };
	std::vector<FSegment> Segments;
	for( int i=0; i<int(Letters.size()); i++ )
	{
		if( Segments.empty() || Letters[i].Character != Segments.back().Last + 1 )
			Segments.push_back( FSegment{ Letters[i].Character, Letters[i].Character, i + 1 } );
		Segments.back().Last = Letters[i].Character;
	}
	Segments.push_back( FSegment{ 0xFFFF, 0xFFFF, 0 } );
	const int NumSegments = int(Segments.size());
	int Power = 1, Log = 0;
	for( ; Power * 2 <= NumSegments; Power *= 2 )
		Log++;
	FTrueTypeTable Map;
	Map.Words( { 0, 1, 3, 1, 0, 12, 4, 16 + NumSegments * 8, 0, NumSegments * 2, Power * 2, Log, (NumSegments - Power) * 2 } );
	for( const FSegment& Segment : Segments )
		Map.Word( Segment.Last );
	Map.Word( 0 );
	for( const FSegment& Segment : Segments )
		Map.Word( Segment.First );
	for( const FSegment& Segment : Segments )
		Map.Word( Segment.Glyph ? Segment.Glyph - Segment.First : 1 );
	for( int i=0; i<NumSegments; i++ )
		Map.Word( 0 );

	const int Top = (std::max)( Bounds[3], Capital ), Bottom = (std::min)( Bounds[1], 0 );
	FTrueTypeTable Head, Horizontal, Limits, Metrics, Names, Post;
	Head.Long( 0x00010000 );
	Head.Long( Revision );
	Head.Long( 0 );
	Head.Long( 0x5F0F3CF5 );
	Head.Words( { 3, Em, 0, 0, 0, 0, 0, 0, 0, 0, Bounds[0], Bounds[1], Bounds[2], Bounds[3], 0, 8, 2, 1, 0 } );
	Horizontal.Words( { 1, 0, Top, Bottom, 0, MaxAdvance, 0, 0, Bounds[2], 1, 0, 0, 0, 0, 0, 0, 0, Num } );
	Limits.Words( { 1, 0, Num, MaxPoints, MaxContours, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0 } );
	Metrics.Words( { 2, AdvanceSum / (std::max)( Num - 1, 1 ), 400, 5, 0, 1300, 1400, 0, 0, 1300, 1400, 0, 900, 100, 600, 0 } );
	Metrics.Words( { 0, 0, 0, 0, 0 } );
	Metrics.Words( { 0, 3, 0, 0, 0, 0, 0, 0 } );
	Metrics.Words( { 0, 0, 64, Letters.empty() ? 0 : Letters.front().Character, Letters.empty() ? 0 : Letters.back().Character } );
	Metrics.Words( { Top, Bottom, 0, Top, -Bottom, 0, 1, 0, 0, Capital * 3 / 4, Capital, 0, 32, 0 } );
	const int NameLength = int(strlen( Name ));
	const std::pair<int,const char*> Texts[] = { { 1, Name }, { 2, "Regular" }, { 4, Name }, { 6, Name } };
	Names.Words( { 0, 4, 6 + 4 * 12 } );
	for( const auto& Text : Texts )
		Names.Words( { 3, 1, 0x409, Text.first, Text.first == 2 ? 14 : NameLength * 2, Text.first == 2 ? NameLength * 2 : 0 } );
	for( const char* Text : { Name, "Regular" } )
		for( ; *Text; Text++ )
			Names.Word( uint8_t(*Text) );
	Post.Long( 0x00030000 );
	Post.Words( { 0, 0, -Capital / 10, Capital / 14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } );

	const std::pair<const char*,const FTrueTypeTable*> Tables[] =
	{
		{ "OS/2", &Metrics }, { "cmap", &Map }, { "glyf", &Glyphs }, { "head", &Head }, { "hhea", &Horizontal }, { "hmtx", &Widths },
		{ "loca", &Places }, { "maxp", &Limits }, { "name", &Names }, { "post", &Post }
	};
	FTrueTypeTable File, Data;
	const int NumTables = int(sizeof(Tables) / sizeof(Tables[0]));
	size_t HeadAt = 0;
	File.Long( 0x00010000 );
	File.Words( { NumTables, 128, 3, NumTables * 16 - 128 } );
	for( const auto& Table : Tables )
	{
		const size_t At = 12 + NumTables * 16 + Data.Bytes.size();
		if( Table.second == &Head )
			HeadAt = At;
		File.Bytes.insert( File.Bytes.end(), Table.first, Table.first + 4 );
		File.Long( Table.second->Sum() );
		File.Long( uint32_t(At) );
		File.Long( uint32_t(Table.second->Bytes.size()) );
		Data.Bytes.insert( Data.Bytes.end(), Table.second->Bytes.begin(), Table.second->Bytes.end() );
		Data.Bytes.resize( (Data.Bytes.size() + 3) & ~size_t(3) );
	}
	File.Bytes.insert( File.Bytes.end(), Data.Bytes.begin(), Data.Bytes.end() );
	const uint32_t Adjust = 0xB1B0AFBA - File.Sum();
	for( int i=0; i<4; i++ )
		File.Bytes[HeadAt + 8 + i] = uint8_t(Adjust >> (24 - 8 * i));
	return File.Bytes;
}
