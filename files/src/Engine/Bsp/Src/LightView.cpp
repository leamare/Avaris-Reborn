// The level as a light sees it.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "RenderFilter.h"
#include "LightView.h"

namespace
{

// The sun stands this far away from the plane of a wall.
const FLOAT SunDistance = 65536.f;

// The real materials, for the holes in them, but without any light.
class FDarkness : public FRenderFilter
{
public:
	FDarkness(FRenderInterface* InRI) : FRenderFilter(InRI)
	{
		RI->EnableLighting(1, 0);
		RI->SetAmbientLight(FColor(0, 0, 0));
	}
};

// The camera measures along an axis in steps of its length.
FVector AsUnit(const FVector& Axis)
{
	return Axis / Axis.SizeSquared();
}

}

FLightView::FLightView(UViewport* InViewport, const FBspSurf& Surf, const FLightMap& LightMap, const FLightBitmap& Bitmap)
:	FLevelSceneNode(InViewport, &InViewport->RenderTarget)
{
	guard(FLightView::FLightView);

	AActor* Light = Bitmap.LightActor;
	const UBOOL Sun = Light->LightEffect == LE_Sunlight;

	// The window lies on the wall.
	const FMatrix ToWorld = LightMap.WorldToLightMap.Inverse();
	FVector Center = ToWorld.TransformFVector(FVector(Bitmap.MinX + 0.5f * (Bitmap.SizeX + 1), Bitmap.MinY + 0.5f * (Bitmap.SizeY + 1), 0));
	FVector HalfX = ToWorld.TransformNormal(FVector(0.5f * Bitmap.SizeX, 0, 0));
	FVector HalfY = ToWorld.TransformNormal(FVector(0, 0.5f * Bitmap.SizeY, 0));
	FProjectTextureToPlane(Center, HalfX, HalfY, Surf.Plane);

	const FVector ToSun = -Light->Rotation.Vector().SafeNormal();
	const FVector ToLight = Sun ? ToSun : Light->Location - Center;
	const FVector Forward = (ToLight | Surf.Plane) > 0.f ? -FVector(Surf.Plane) : FVector(Surf.Plane);
	const FVector Eye = Sun ? Center + ToSun * (SunDistance / Max(-(ToSun | Forward), DELTA)) : Light->Location;

	// In the eyes of the camera the window reaches from Seen - 1 to Seen + 1.
	WorldToCamera = FTranslationMatrix(-Eye) * FCoords(FVector(0, 0, 0), AsUnit(HalfX), AsUnit(HalfY), AsUnit(Forward)).Matrix();
	const FVector Seen = WorldToCamera.TransformFVector(Center);

	// What touches the light is the lamp itself and throws no shadow. If the wall is that near, nothing does.
	const FLOAT Far = Max(Seen.Z, DELTA), Near = Min(1.f, 0.99f * Far), Depth = Far - Near;
	if (Sun)
		CameraToScreen = FMatrix(
			FPlane(1, 0, 0, 0),
			FPlane(0, -1, 0, 0),
			FPlane(-Seen.X / Far, Seen.Y / Far, 1.f / Depth, 0),
			FPlane(0, 0, -Near / Depth, 1));
	else
		CameraToScreen = FMatrix(
			FPlane(Far, 0, 0, 0),
			FPlane(0, -Far, 0, 0),
			FPlane(-Seen.X, Seen.Y, Far / Depth, 1),
			FPlane(0, 0, -Near * Far / Depth, 0));

	CameraToWorld = WorldToCamera.Inverse();
	ScreenToCamera = CameraToScreen.Inverse();
	WorldToScreen = WorldToCamera * CameraToScreen;
	ScreenToWorld = ScreenToCamera * CameraToWorld;
	Determinant = WorldToScreen.Determinant();

	ViewActor = Light;
	ViewOrigin = Light->Location;
	ViewZone = Sun ? 0 : Model->PointRegion(Light->Level, Light->Location).ZoneNumber;

	// The room between the light and the window.
	const FVector Corners[4] = {Center - HalfX - HalfY, Center + HalfX - HalfY, Center + HalfX + HalfY, Center - HalfX + HalfY};
	const FVector Inside = Sun ? Center + ToSun : 0.5f * (Center + Eye);
	for (INT Side = 0; Side < 4; ++Side)
	{
		const FVector Edge = Corners[(Side + 1) % 4] - Corners[Side];
		AddSide(Corners[Side], Edge ^ (Sun ? ToSun : Eye - Corners[Side]), Inside);
	}
	AddSide(Center, Forward, Inside);
	if (Sun)
		AddSide(Eye + Forward * Near, Forward, Inside);

	unguard;
}

// The planes of a volume point out of it.
void FLightView::AddSide(const FVector& Point, FVector Normal, const FVector& Inside)
{
	Normal.Normalize();
	FPlane Side(Point, Normal);
	Frustum.BoundingPlanes[Frustum.NumPlanes++] = Side.PlaneDot(Inside) > 0.f ? Side.Flip() : Side;
}

UBOOL FLightView::FilterActor(AActor* Actor, UBOOL DrawAttached)
{
	if ((GRebuildTools.GetCurrent()->Options & REBUILD_OnlyVisible) && (Actor->bHiddenEd || Actor->bHiddenEdGroup))
		return 0;
	return Actor->bShadowCast;
}

void FLightView::Render(FRenderInterface* RI)
{
	RI->Clear(1, FColor(255, 255, 255), 1, 1.f - 1.f / 65536.f, 1, ~DEPTH_COMPLEXITY_MASK(Viewport));
	FDarkness Darkness(RI);
	FLevelSceneNode::Render(&Darkness);
}
