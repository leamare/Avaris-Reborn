/*=============================================================================
	OutlineShapes.h: Parts of the menus from shapes instead of their pictures.

	The frames, arrows and boxes of the menus are small pictures of simple
	shapes. Shapes.ini describes them, and they are drawn from this in the size
	the window needs. Places, sizes and colors stay those of the pictures.

	The shapes of the icons of weapons are found in their pictures. This is done
	once, the result is kept in TracedShapes.ini.
=============================================================================*/

struct ENGINE_API FOutlineShapes
{
	// Draws a part of a picture. Returns whether it did, else the picture is to be drawn.
	static UBOOL Draw( UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL,
		FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FPlane Color, UBOOL FlipX, UBOOL FlipY,
		const FMatrix* Transform=NULL );

	// Draws a picture that keeps its borders and is stretched in the middle.
	static UBOOL DrawStretched( UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FPlane Color );

	// The setting of the player.
	static UBOOL IsEnabled();

	// Pictures that no shapes can replace get larger instead, the renderers do that: 4 for one that is listed, else 1.
	static INT GetEnlargement( UTexture* Texture, FString& Name );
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
	// With a border scale above 0 the borders and corners get this scale, whatever the size is.
	void Render( INT Width, INT Height, TArray<FColor>& Colors, FLOAT Border=0.f ) const;

	// How much it differs from the real picture, from 0 to 1.
	FLOAT Compare( const TArray<FColor>& Colors ) const;

	// Whether the shape is for this picture: it is the one the shape replaces, or does not differ more than the limit.
	UBOOL IsFor( INT Width, INT Height, const TArray<FColor>& Colors, FLOAT Limit ) const;
	static DWORD GetChecksum( INT Width, INT Height, const TArray<FColor>& Colors );
	UBOOL KeepsBorders() const;

	// Traces the white icons of a picture. The one in cell 3 becomes the section Name.3, the list of those that worked is
	// the value Icons of the section Name. Does nothing if all of this is there already.
	static void TraceIcons( const TCHAR* Name, INT Width, INT Height, const TArray<FColor>& Colors, INT CellWidth, INT CellHeight, const TCHAR* Config );

private:
	struct FData;
	FData* Data;
};
