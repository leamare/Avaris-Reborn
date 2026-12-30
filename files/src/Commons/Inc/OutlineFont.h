/*=============================================================================
	OutlineFont.h: Letters as outlines, which can be drawn in any size.

	Outlines come from a TrueType font, or from the picture of a letter: the
	edge of a picture with smooth borders is known more exactly than its
	pixels, so straight lines, corners and curves can be found again.

	Nothing here depends on the engine, the installation window uses it too.
	The y axis points down, like in a picture.
=============================================================================*/

#ifndef OUTLINEFONT_H
#define OUTLINEFONT_H

#include <cstdint>
#include <memory>
#include <vector>

struct FOutlinePoint
{
	float X, Y;
};

struct FOutline
{
	// Closed. Holes run in the other direction than what surrounds them.
	std::vector<std::vector<FOutlinePoint>> Contours;

	bool IsEmpty() const { return Contours.empty(); }
	void GetBounds( float& MinX, float& MinY, float& MaxX, float& MaxY ) const;
	void Transform( float ScaleX, float ScaleY, float MoveX, float MoveY );

	// Move the edges outwards.
	void Embolden( float X, float Y );
};

// The outline of what is opaque in a picture, in pixels. Alpha has Width*Height values.
FOutline TraceOutline( const uint8_t* Alpha, int Stride, int Width, int Height );

// The same for a small drawing whose edges are steps of whole pixels, like an icon: the steps are smoothed.
FOutline TraceDrawing( const uint8_t* Alpha, int Stride, int Width, int Height );

// Makes both halves of a traced letter alike: the right one the mirror image of the left one, or that turned by half. Does
// nothing if they are too different for that. Where a picture cuts a letter off, the other half is taken.
void BalanceOutline( FOutline& Outline, bool HalfTurn );

// Lengthens slanted strokes to the level line at their end, where the corner between them is missing. Longest is the
// length of what may be missing.
void SharpenSlants( FOutline& Outline, float Longest );

// Makes level strokes inside of a letter at least this high.
void ThickenBars( FOutline& Outline, float Least );

// Puts level strokes inside of a small letter on whole pixels, so that they are not spread over two rows.
void SnapBars( FOutline& Outline );

// How much of each pixel an outline covers.
void DrawOutline( const FOutline& Outline, uint8_t* Alpha, int Stride, int Width, int Height );

// A letter in the units of FTrueTypeFont::GetOutline.
struct FOutlineLetter
{
	int			Character;		// In Unicode, up to 65534.
	FOutline	Outline;
	float		Advance;
};

// The data of a TrueType file with these letters, which are in the order of their characters.
std::vector<uint8_t> SaveTrueType( const std::vector<FOutlineLetter>& Letters, const char* Name, uint32_t Revision );

class FTrueTypeFont
{
public:
	FTrueTypeFont();
	~FTrueTypeFont();

	// The data is not copied and has to stay.
	bool Load( const uint8_t* Data, size_t Size );

	// For capitals that are one unit high, the line of the text is at 0. Returns false if the font does not have it.
	bool GetOutline( int Character, FOutline& Outline, float& Advance ) const;

	// The number SaveTrueType got, or the revision of another font.
	uint32_t GetRevision() const;

private:
	struct FData;
	std::unique_ptr<FData> Data;
};

#endif
