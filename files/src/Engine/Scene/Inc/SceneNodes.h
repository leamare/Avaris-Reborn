// The views of a level: of a player, of a camera, of a single actor, of the sky, and in mirrors.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_SCENENODES_H
#define AVARIS_SCENENODES_H

// Memory for what is needed while a view is drawn.
class FSceneMemStack : public FMemStack
{
public:
	FSceneMemStack()							{ Init(32 * 1024); }
	~FSceneMemStack()							{ Exit(); }
};
extern FSceneMemStack GSceneMem;

// The bits of the stencil that count how often a pixel is drawn, see REN_DepthComplexity.
#define DEPTH_COMPLEXITY_MASK(Viewport)			((Viewport)->IsDepthComplexity() ? 0x0f : 0)

// How deep mirrors in mirrors go.
enum { MAX_RECURSION_DEPTH = 4 };

class FVisibilityInterface
{
public:
	virtual ~FVisibilityInterface() {}
	virtual UBOOL Visible(const FBox& Box) = 0;
	virtual UBOOL Visible(const FSphere& Sphere) = 0;
};

class ENGINE_API FSceneNode
{
public:
	UViewport*		Viewport;
	FRenderTarget*	RenderTarget;
	FSceneNode*		Parent;						// the picture that this one is a part of, or NULL
	INT				Recursion;

	FMatrix			WorldToCamera, CameraToWorld;
	FMatrix			CameraToScreen, ScreenToCamera;
	FMatrix			WorldToScreen, ScreenToWorld;
	FLOAT			Determinant;				// of WorldToScreen: the sign tells whether the picture is mirrored
	FVector			ViewOrigin;
	FVector			CameraX, CameraY;			// one pixel to the right, and one up

	FSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget);
	FSceneNode(FSceneNode* InParent);
	virtual ~FSceneNode() {}

	// On the screen X and Y go from -1 to 1. W is the depth, which the way back needs.
	FPlane Project(FVector Place);
	FVector Deproject(FPlane Place);

	virtual void Render(FRenderInterface* RI) = 0;

	// The view whose distances count for the choice of the detail.
	virtual FSceneNode* GetLodSceneNode()						{ return this; }
	virtual UBOOL CanUseHardwareOcclusion()						{ return 0; }

	virtual class FCameraSceneNode* GetCameraSceneNode()		{ return NULL; }
	virtual class FSkySceneNode* GetSkySceneNode()				{ return NULL; }
	virtual class FMirrorSceneNode* GetMirrorSceneNode()		{ return NULL; }

	UBOOL IsParentNode() const					{ return !Parent; }
	UBOOL IsChildNode() const					{ return Parent != NULL; }

protected:
	// The matrices that follow from the two of the camera.
	void CombineMatrices();
};

class ENGINE_API FLevelSceneNode : public FSceneNode
{
public:
	ULevel*			Level;
	UModel*			Model;
	AActor*			ViewActor;
	INT				ViewZone;
	INT				InvisibleZone;				// INDEX_NONE if there is none
	DWORD			StencilMask;				// marks where this picture belongs inside of its parent

	FLevelSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget);
	// Another part of the level that is seen inside of a picture.
	FLevelSceneNode(FLevelSceneNode* InParent, INT InViewZone, const FMatrix& LocalToParent);

	virtual void Render(FRenderInterface* RI);
	virtual UBOOL CanUseHardwareOcclusion()		{ return !GIsEditor && IsParentNode(); }

	virtual FConvexVolume GetViewFrustum();

	// Whether something is to be shown in this view. What a mesh carries is drawn with it, not on its own.
	virtual UBOOL FilterActor(AActor* Actor, UBOOL DrawAttached = 0);
	virtual UBOOL FilterAttachment(AActor* Attached)			{ return 1; }
	virtual UBOOL FilterProjector(AProjector* Projector);

private:
	struct FFog
	{
		UBOOL	bVisible;
		FLOAT	Start, End;
		FColor	Color;
	};
	FFog GetFog();
	void BlendFog(FFog& Fog, FLOAT BlendTime);
};

class ENGINE_API FCameraSceneNode : public FLevelSceneNode
{
public:
	FRotator		ViewRotation;
	FLOAT			ViewFOV;
	FLOAT			TelevisionPart;				// how much of the width belongs to what a television of 4:3 would show

	FCameraSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* CameraActor, FVector Location, FRotator Rotation, FLOAT FOV);

	virtual void Render(FRenderInterface* RI);
	// After a change of the camera or of the viewport.
	virtual void UpdateMatrices();

	virtual FCameraSceneNode* GetCameraSceneNode()				{ return this; }
	virtual UBOOL IsShadowSceneNode()							{ return 0; }
};

// All that a player sees: the level, the HUD and the menus.
class ENGINE_API FPlayerSceneNode : public FCameraSceneNode
{
public:
	FPlayerSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* CameraActor, FVector Location, FRotator Rotation, FLOAT FOV)
		: FCameraSceneNode(InViewport, InRenderTarget, CameraActor, Location, Rotation, FOV) {}

	virtual void Render(FRenderInterface* RI);

private:
	void RenderScene(FRenderInterface* RI);
};

// Only the menus and the effects of the camera, for the window over several views.
class ENGINE_API FInteractionRenderSceneNode : public FCameraSceneNode
{
public:
	FInteractionRenderSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* CameraActor, FVector Location, FRotator Rotation, FLOAT FOV)
		: FCameraSceneNode(InViewport, InRenderTarget, CameraActor, Location, Rotation, FOV) {}

	virtual void Render(FRenderInterface* RI);
};

// A single actor with what it carries, over a picture that is there already.
class ENGINE_API FActorSceneNode : public FCameraSceneNode
{
public:
	AActor*			RenderActor;

	FActorSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* InActor, AActor* CameraActor, FVector Location, FRotator Rotation, FLOAT FOV);

	virtual void Render(FRenderInterface* RI);

private:
	void FindLights(class FDynamicActor* Drawn);
	void FindProjectors(class FDynamicActor* Drawn);
};

// The zone of a sky, seen from its middle.
class ENGINE_API FSkySceneNode : public FLevelSceneNode
{
public:
	static UBOOL	bDrawing;					// The renderers want to know it.

	FSkySceneNode(FLevelSceneNode* InParent, INT InViewZone);

	virtual void Render(FRenderInterface* RI);
	virtual FSkySceneNode* GetSkySceneNode()					{ return this; }
};

class ENGINE_API FMirrorSceneNode : public FLevelSceneNode
{
public:
	INT				MirrorSurface;

	FMirrorSceneNode(FLevelSceneNode* InParent, const FPlane& Mirror, INT InViewZone, INT InMirrorSurface);

	virtual FMirrorSceneNode* GetMirrorSceneNode()				{ return this; }
};

#endif
