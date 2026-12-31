// What the views of cameras and of players share.
#ifndef AVARIS_CAMERAVIEW_H
#define AVARIS_CAMERAVIEW_H

// The part of the window's height that a cutscene fills.
FLOAT GetCinematicHeight(const UViewport* Viewport);

// Draws what is waiting on the canvas.
inline void FlushCanvas(UViewport* Viewport)
{
	if (FCanvasUtil* const Tiles = Viewport->Canvas->GetCanvasUtil())
		Tiles->Flush();
}

// Counts in the stencil how often each pixel is drawn, if the view is for that.
class FOverdrawView
{
public:
	FOverdrawView(UViewport* InViewport, FRenderInterface* InRI);
	~FOverdrawView();
	void Show();

private:
	UViewport* const		Viewport;
	FRenderInterface* const	RI;
	const UBOOL				bCounting;
};

#endif
