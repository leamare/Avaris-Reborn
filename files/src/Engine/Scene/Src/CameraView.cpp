// The view of a camera: its matrices, and how often each pixel was drawn.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "CameraView.h"

namespace
{

// The game was made for a television of 4:3; its cutscenes have black bars above and below a wider picture.
// A wide window shows as much above and below as the television did, and more at the sides. For a cutscene it has only
// the bars that it needs for the same picture.
const FLOAT TelevisionAspect = 4.f / 3.f;

UBOOL ShowsWideView(const UViewport* Viewport)
{
	const UClient* const Client = Viewport->GetOuterUClient();
	return !GIsEditor && Client && Client->WideView;
}

// What is right, up and ahead on the screen, as columns.
FMatrix GetAxes(INT RendMap, const FVector& Eye, FLOAT ScaleX, FLOAT ScaleY)
{
	const auto Axes = [](FVector X, FVector Y, FVector Z, FLOAT Depth)
	{
		return FMatrix(FPlane(X, 0.f), FPlane(Y, 0.f), FPlane(Z, 0.f), FPlane(0.f, 0.f, Depth, 1.f));
	};
	const FVector Right(ScaleX, 0.f, 0.f), Up(0.f, ScaleY, 0.f), Ahead(0.f, 0.f, 1.f);
	switch (RendMap)
	{
		// In the flat views the depth is a place in the level, no matter where the camera is.
		case REN_OrthXY:	return Axes(Right, -Up, -Ahead, -Eye.Z);
		case REN_OrthXZ:	return Axes(Right, -Ahead, Up, -Eye.Y);
		case REN_OrthYZ:	return Axes(Ahead, Right, Up, Eye.X);
		default:			return Axes(Ahead, Right, Up, 0.f);
	}
}

}

FLOAT GetCinematicHeight(const UViewport* Viewport)
{
	const FLOAT Least = 1.f / Viewport->CinematicsRatio;
	return ShowsWideView(Viewport) ? Clamp(Viewport->SizeX / (Viewport->SizeY * TelevisionAspect * Viewport->CinematicsRatio), Least, 1.f) : Least;
}

/*-----------------------------------------------------------------------------
	FCameraSceneNode.
-----------------------------------------------------------------------------*/

FCameraSceneNode::FCameraSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* CameraActor, FVector Location, FRotator Rotation, FLOAT FOV)
:	FLevelSceneNode(InViewport, InRenderTarget), ViewRotation(Rotation), ViewFOV(FOV), TelevisionPart(1.f)
{
	guard(FCameraSceneNode::FCameraSceneNode);
	ViewOrigin = Location;
	ViewActor = CameraActor;
	ViewZone = (GIsEditor && Viewport->IsWire()) || Viewport->Precaching ? 0 : Model->PointRegion(CameraActor->Level, Location).ZoneNumber;
	UpdateMatrices();
	unguard;
}

void FCameraSceneNode::UpdateMatrices()
{
	const APlayerController* const Viewer = Viewport->Actor;
	const FLOAT Width = RenderTarget->GetWidth(), Height = RenderTarget->GetHeight();
	TelevisionPart = 1.f;

	WorldToCamera = FTranslationMatrix(-ViewOrigin);
	if (!Viewport->IsOrtho())
		WorldToCamera = WorldToCamera * FInverseRotationMatrix(ViewRotation);
	WorldToCamera = WorldToCamera * GetAxes(Viewer->RendMap, ViewOrigin, Viewport->ScaleX, Viewport->ScaleY);
	CameraToWorld = WorldToCamera.Inverse();

	if (Viewport->IsOrtho())
	{
		const FLOAT Zoom = Viewer->OrthoZoom / (Viewport->SizeX * 15.f);
		CameraToScreen = FOrthoMatrix(Zoom * Width / 2.f, Zoom * Height / 2.f, 0.5f / HALF_WORLD_MAX, HALF_WORLD_MAX);
	}
	else
	{
		FLOAT Aspect = (Width * Viewport->ScaleX) / (Height * Viewport->ScaleY);
		if (RenderTarget == &Viewport->RenderTarget && ShowsWideView(Viewport))
		{
			const UBOOL bCutscene = Viewport->bRenderCinematics && Viewport->ScaleFOVY != 1.f;
			const FLOAT Picture = bCutscene ? TelevisionAspect * Viewport->CinematicsRatio : TelevisionAspect;
			const FLOAT Window = bCutscene ? Aspect / GetCinematicHeight(Viewport) : Aspect;
			if (Window > Picture)
			{
				TelevisionPart = Picture / Window;
				Aspect = TelevisionAspect;
			}
		}
		const FLOAT HalfAngle = ViewFOV * PI / 360.f;
		CameraToScreen = FPerspectiveMatrix(HalfAngle * Viewport->ScaleFOVX, HalfAngle * Viewport->ScaleFOVY, TelevisionPart, Aspect,
			NEAR_CLIPPING_PLANE, FAR_CLIPPING_PLANE);
	}
	ScreenToCamera = CameraToScreen.Inverse();
	CombineMatrices();
}

void FCameraSceneNode::Render(FRenderInterface* RI)
{
	guard(FCameraSceneNode::Render);
	RI->PushState();
	{
		FOverdrawView Overdraw(Viewport, RI);
		if (!GIsEditor && Viewport->IsWire())
			RI->Clear();
		FLevelSceneNode::Render(RI);
		Overdraw.Show();
		UpdateVertexPools();
		FlushCanvas(Viewport);
	}
	RI->PopState();
	unguard;
}

/*-----------------------------------------------------------------------------
	REN_DepthComplexity.
-----------------------------------------------------------------------------*/

FOverdrawView::FOverdrawView(UViewport* InViewport, FRenderInterface* InRI)
:	Viewport(InViewport), RI(InRI), bCounting(InViewport->Actor->RendMap == REN_DepthComplexity)
{
	if (bCounting)
		RI->SetStencilOp(CF_Always, 0, 0, SO_Keep, SO_Keep, SO_Increment, DEPTH_COMPLEXITY_MASK(Viewport));
}

FOverdrawView::~FOverdrawView()
{
	if (bCounting)
		RI->ResetStencilOp();
}

// From green over yellow to red, with the colours one below the other at the right edge.
void FOverdrawView::Show()
{
	if (!bCounting)
		return;
	static FSolidColorTexture White(FColor(255, 255, 255));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, { Picture->SetTextureInterface(&White); });
	DECLARE_STATIC_UOBJECT(UFinalBlend, Flat,
	{
		Flat->ZTest = 0;
		Flat->Material = Picture;
	});

	const DWORD Mask = DEPTH_COMPLEXITY_MASK(Viewport);
	const FLOAT Right = Viewport->SizeX - 32.f, Step = Viewport->SizeY / 16.f;
	const auto Fill = [&](FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FColor Color)
	{
		FCanvasUtil(&Viewport->RenderTarget, RI).DrawTile(X1, Y1, X2, Y2, 0, 0, 0, 0, 0, Flat, Color);
		RI->ResetStencilOp();
	};
	for (INT Count = 1; Count <= 16; ++Count)
	{
		const FColor Color = Count <= 4 ? FColor((Count - 1) * 64, 255, 0) : FColor(255, 231 - (Count - 5) * 21, 0);
		RI->SetStencilOp(CF_Equal, Count | ~Mask, Mask, SO_Keep, SO_Keep, SO_Keep, 0);
		Fill(0, 0, Right, Viewport->SizeY, Color);
		RI->SetStencilOp(CF_Always, 0, 0, SO_Keep, SO_Keep, SO_Keep, 0);
		Fill(Right, (Count - 1) * Step, Viewport->SizeX, Count * Step, Color);
	}
}
