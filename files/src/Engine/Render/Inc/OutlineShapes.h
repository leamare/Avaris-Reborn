/*=============================================================================
	OutlineShapes.h: Parts of the menus from shapes instead of their pictures.

	The frames, arrows and boxes of the menus are small pictures of simple
	shapes. Shapes.ini describes them, and they are drawn from this in the size
	the window needs. Places, sizes and colors stay those of the pictures.
=============================================================================*/

struct ENGINE_API FOutlineShapes
{
	// Draws a part of a picture. Returns whether it did, else the picture is to be drawn.
	static UBOOL Draw( UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL,
		FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FPlane Color, UBOOL FlipX, UBOOL FlipY );

	// Draws a picture that keeps its borders and is stretched in the middle.
	static UBOOL DrawStretched( UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FPlane Color );
};

// A picture as layers of shapes. The places are in pixels of the picture.
class ENGINE_API FShapePicture
{
public:
	FShapePicture();
	~FShapePicture();

	// Reads a section of a config file.
	UBOOL Load( const TCHAR* Section, const TCHAR* Config );

	INT GetWidth() const;
	INT GetHeight() const;

	// Draws it in a size. There is a border around the picture with the colors at its edge.
	void Render( INT Width, INT Height, TArray<FColor>& Colors ) const;

	// How much it differs from the real picture, from 0 to 1.
	FLOAT Compare( const TArray<FColor>& Colors ) const;

private:
	struct FData;
	FData* Data;
};
