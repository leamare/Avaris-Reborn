// The rectangles and lines that make up everything flat on the screen: menus, the HUD, text, bars and fades.
#pragma once

class UCanvas;
class UFont;

class ENGINE_API FCanvasVertex
{
public:
	FVector	Position;
	FColor	Diffuse;
	FLOAT	U, V;

	FCanvasVertex() {}
	FCanvasVertex(FVector InPosition, FColor InDiffuse, FLOAT InU, FLOAT InV)
		: Position(InPosition), Diffuse(InDiffuse), U(InU), V(InV) {}
};

// Collects tiles in pixels of the screen and draws them together, those with the same material at once. A tile comes
// later than all that it covers, so the picture is the same as if they were drawn one by one.
class ENGINE_API FCanvasUtil : public FVertexStream
{
public:
	FRenderInterface*	RI;
	FMatrix				CanvasToScreen;
	FMatrix				ScreenToCanvas;
	UBOOL				bZTest;				// Only where the depth buffer lets it through, see UCanvas::SetCanvasMask.

	FCanvasUtil(FRenderTarget* RenderTarget, FRenderInterface* InRI);
	~FCanvasUtil();

	// The part of the screen that the pixels are counted in.
	void SetSize(FLOAT Width, FLOAT Height);

	// The places in a texture are in its pixels. A style of 0 leaves the blending to the material.
	void DrawTile(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, FLOAT Z, UMaterial* Material, FColor Color,
		BYTE RenderStyle = 0, UBOOL bFlipUVsHoriz = 0, UBOOL bFlipUVsVert = 0, FMatrix* Transform = NULL);
	void DrawLine(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FColor Color);
	// The outline of a rectangle.
	void DrawPoint(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z, FColor Color);
	// One line of text in the size of the font. '&' underlines the character after it. Returns the width.
	INT DrawString(INT StartX, INT StartY, const TCHAR* Text, UFont* Font, FColor Color);

	// Draws what was collected.
	void Flush();

	// Menus and the HUD are made for 640 x 480. Between these two the canvas has this size, in the middle of the screen
	// and as large as fits.
	UBOOL				bScaledCanvas;
	UBOOL				bHudCanvas;			// Between the two passes of the interactions, when the HUD draws.
	UBOOL				bMouseInitialized;
	FLOAT				VirtualScale;		// Pixels of the screen for one of the canvas.
	FLOAT				VirtualOffsetX;
	FLOAT				VirtualOffsetY;
	INT					Side;				// EHudSide

	void BeginScaledCanvas(UCanvas* Canvas, INT Width, INT Height);
	void EndScaledCanvas(UCanvas* Canvas);
	// Moves what follows to the left or right end of a window that is wider than the canvas, see FHudSide.
	void SetSide(INT NewSide);
	// The width of one bar beside the canvas, in units of the canvas.
	FLOAT GetSideBar() const;
	// Moves what follows sideways, until it is moved back.
	void Shift(FLOAT X);
	// Turns and scales what follows around the middle of the canvas.
	void SetTransform(const UCanvas* Canvas, const FVector& Scale, const FRotator& Rotation);

	void MapToLogical(FLOAT& X, FLOAT& Y) const;
	void MapToPhysical(FLOAT& X, FLOAT& Y) const;
	void ScaleLogicalDelta(FLOAT& X, FLOAT& Y) const;
	// The rectangle of the canvas that covers the whole screen, with the bars at the sides.
	void GetLogicalViewBounds(FLOAT& MinX, FLOAT& MinY, FLOAT& MaxX, FLOAT& MaxY) const;
	// A tile of the HUD that ends at an edge of the canvas goes on to the edge of the window.
	void ExtendToWindow(FLOAT& X, FLOAT& Y, FLOAT& XL, FLOAT& YL) const;

	// FVertexStream, for the batch that is being drawn.
	virtual INT GetRevision();
	virtual INT GetSize();
	virtual INT GetStride();
	virtual INT GetComponents(FVertexComponent* OutComponents);
	virtual void GetStreamData(void* Dest);
	virtual void GetRawStreamData(void** Dest, INT FirstVertex);

private:
	// A rectangle on the screen.
	struct FArea
	{
		FLOAT MinX, MinY, MaxX, MaxY;

		UBOOL Touches(const FArea& Other) const;
		void Include(const FArea& Other);
	};
	struct FBatch
	{
		EPrimitiveType			Primitive;
		UMaterial*				Material;
		BYTE					Style;
		INT						NumPrimitives;
		TArray<FCanvasVertex>	Vertices;
		TArray<FArea>			Areas;			// One for each tile.
		FArea					Bounds;			// Around all of them.
	};
	TArray<FBatch>				Batches;
	const FBatch*				Drawn;

	// What the canvas was before BeginScaledCanvas.
	FMatrix						SavedCanvasToScreen;
	INT							SavedSizeX, SavedSizeY;
	FLOAT						SavedClipX, SavedClipY, SavedOrgX, SavedOrgY, SavedCurX, SavedCurY;
	FLOAT						SideMargin;		// From the place in the canvas to that at the side.

	FBatch& AddTo(EPrimitiveType Primitive, UMaterial* Material, BYTE Style, const FArea& Area);
	void AddLines(const FVector* Points, INT Count, FColor Color);
	void SetCanvasToScreen(const FMatrix& Matrix);

	FCanvasUtil(const FCanvasUtil&);
	FCanvasUtil& operator=(const FCanvasUtil&);
};

// The HUD is laid out for a television. In a wide window a part that is made for one side of the picture is drawn at
// that side of the window: while an object of this class exists, all that the canvas draws is moved there.
enum EHudSide
{
	HUD_Left	= -1,
	HUD_Middle	= 0,
	HUD_Right	= 1,
};

class ENGINE_API FHudSide
{
public:
	FHudSide(UCanvas* Canvas, INT Side);
	~FHudSide();

private:
	FHudSide(const FHudSide&);
	FHudSide& operator=(const FHudSide&);

	FCanvasUtil*	Util;
	INT				Before;
};
