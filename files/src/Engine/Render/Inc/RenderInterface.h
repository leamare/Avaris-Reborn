// What the engine asks of a renderer while a picture is drawn.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_RENDERINTERFACE_H
#define AVARIS_RENDERINTERFACE_H

#include "TextureSource.h"
#include "ScreenEffect.h"

// The side of a triangle that is left out.
enum ECullMode
{
	CM_CW,
	CM_CCW,
	CM_None
};

enum ETransformType
{
	TT_LocalToWorld,
	TT_WorldToCamera,
	TT_CameraToScreen
};

enum EPrimitiveType
{
	PT_PointList		= 1,
	PT_LineList			= 2,
	PT_LineStrip		= 3,
	PT_TriangleList		= 4,
	PT_TriangleStrip	= 5,
	PT_TriangleFan		= 6,
	PT_QuadList			= 7
};

enum EStencilOp
{
	SO_Keep				= 1,
	SO_Zero				= 2,
	SO_Replace			= 3,
	SO_IncrementSat		= 4,
	SO_DecrementSat		= 5,
	SO_Invert			= 6,
	SO_Increment		= 7,
	SO_Decrement		= 8
};

enum ECompareFunction
{
	CF_Never			= 1,
	CF_Less				= 2,
	CF_Equal			= 3,
	CF_LessEqual		= 4,
	CF_Greater			= 5,
	CF_NotEqual			= 6,
	CF_GreaterEqual		= 7,
	CF_Always			= 8
};

// How the vertices are to be read.
const QWORD VS_FixedFunction			= 0;
// The mesh has colours of its own, which count with the light of the level.
const QWORD VS_StaticMeshVertexColor	= (QWORD)1 << 45;

class ENGINE_API FRenderInterface
{
public:
	// Everything that is set below, except for the hits.
	virtual void PushState() = 0;
	virtual void PopState() = 0;

	/*---- The picture ----*/

	virtual UBOOL SetRenderTarget(FRenderTarget* RenderTarget) = 0;
	// Back to the window.
	virtual void ResetRenderTarget() = 0;
	virtual FRenderTarget* GetRenderTarget() = 0;
	virtual UBOOL IsDefaultRenderTarget() = 0;

	virtual void SetViewport(INT X, INT Y, INT Width, INT Height) = 0;
	virtual void ResetViewport() = 0;
	virtual void GetViewport(INT* X, INT* Y, INT* Width, INT* Height) = 0;

	virtual void Clear(UBOOL UseColor = 1, FColor Color = FColor(0, 0, 0), UBOOL UseDepth = 1, FLOAT Depth = 1.f, UBOOL UseStencil = 1, DWORD Stencil = 0) = 0;
	// Without it only depth and stencil change.
	virtual void EnableColorWrites(UBOOL Enable) = 0;
	// Things of the level that stand between the pictures of the HUD and the menus. Without it the level comes first.
	virtual void EnableOverlay(UBOOL Enable)					{}

	/*---- What is under the mouse, for the editor ----*/

	virtual void PushHit(const BYTE* Data, INT Count) = 0;
	virtual void PopHit(INT Count, UBOOL Force) = 0;

	/*---- Light ----*/

	virtual void SetAmbientLight(FColor Color) = 0;
	virtual void EnableLighting(UBOOL UseDynamic, UBOOL UseStatic = 1, UBOOL Modulate2X = 0, FBaseTexture* UseLightmap = NULL, UBOOL LightingOnly = 0, const FSphere& LitSphere = GMath.ZeroSphere) = 0;
	virtual void SetLight(INT LightIndex, class FDynamicLight* Light, FLOAT Scale = 1.f) = 0;
	virtual void SetDistanceFog(UBOOL Enable, FLOAT FogStart, FLOAT FogEnd, FColor Color) = 0;
	virtual void SetGlobalColor(FColor Color) = 0;

	/*---- How to draw ----*/

	virtual void SetTransform(ETransformType Type, const FMatrix& Matrix) = 0;
	virtual void SetCullMode(ECullMode CullMode) = 0;
	virtual ECullMode GetCullMode() = 0;
	// Nearer to the viewer than something else in the same plane.
	virtual void SetZBias(INT ZBias) = 0;

	virtual void SetStencilOp(ECompareFunction Test, DWORD Ref, DWORD Mask, EStencilOp FailOp, EStencilOp ZFailOp, EStencilOp PassOp, DWORD WriteMask) = 0;
	virtual void ResetStencilOp() = 0;
	virtual void EnableStencil(UBOOL Enable) = 0;

	// Returns the number of passes, 0 if the material cannot be drawn.
	virtual INT SetMaterial(class UMaterial* Material, FString* ErrorString = NULL, UMaterial** ErrorMaterial = NULL, INT* NumPasses = NULL) = 0;
	// Instead of a material, for a pass over the whole view. 0 if there is nothing to draw it with.
	virtual UBOOL SetScreenEffect(const FScreenEffect& Effect)	{ return 0; }
	// A small copy of the last picture as SE_Levels found it: red, green, blue and alpha of each pixel.
	virtual const TArray<BYTE>& GetSceneSamples()				{ static const TArray<BYTE> Nothing; return Nothing; }

	/*---- What to draw ----*/

	// The first ones keep their content on the video card and return the bytes that had to be sent there. Dynamic
	// ones are for this frame only and return where their content begins.
	virtual INT SetVertexStreams(QWORD Layout, FVertexStream** Streams, INT NumStreams) = 0;
	virtual INT SetIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseVertex) = 0;
	virtual INT SetDynamicStream(QWORD Layout, FVertexStream* Stream) = 0;
	virtual INT SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseVertex) = 0;

	virtual void DrawPrimitive(EPrimitiveType Type, INT FirstIndex, INT NumPrimitives, INT MinIndex = INDEX_NONE, INT MaxIndex = INDEX_NONE) = 0;

	/*---- How much of it is seen ----*/

	// All of them return 0 if it cannot be done, or not yet.
	virtual UBOOL BeginOcclusionQuery() = 0;
	virtual UBOOL EndOcclusionQuery(DWORD Query) = 0;
	virtual UBOOL GetOcclusionQueryResults(DWORD Query, DWORD& Pixels) = 0;
};

#endif
