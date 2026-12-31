// The level as a light sees it through a window of the size of a wall: black where something stands in between.
#ifndef AVARIS_LIGHTVIEW_H
#define AVARIS_LIGHTVIEW_H

// The part of a light map that is near enough to a light.
FLightBitmap MakeLightBitmap(AActor* Light, const FLightMap& LightMap, const FPlane& Wall);

class FLightView : public FLevelSceneNode
{
public:
	// Draws into a rectangle of the viewport that has one pixel for each texel of the bitmap.
	FLightView(UViewport* Viewport, const FBspSurf& Surf, const FLightMap& LightMap, const FLightBitmap& Bitmap);

	virtual FConvexVolume GetViewFrustum()		{ return Frustum; }
	virtual UBOOL FilterActor(AActor* Actor, UBOOL DrawAttached = 0);
	virtual void Render(FRenderInterface* RI);

private:
	FConvexVolume	Frustum;

	void AddSide(const FVector& Point, FVector Normal, const FVector& Inside);
};

#endif
