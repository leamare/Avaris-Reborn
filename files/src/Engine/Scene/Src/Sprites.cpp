// Flat pictures in the world that always look at the camera.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "SceneParts.h"

FSpriteCorners::FSpriteCorners(const FVector& Middle, const FVector& Right, const FVector& Down, FColor Color)
{
	for (INT Index = 0; Index < 4; ++Index)
	{
		const UBOOL bRight = Index == 1 || Index == 2, bDown = Index >= 2;
		FCorner& Corner = Corners[Index];
		Corner.Position = Middle + (bRight ? Right : -Right) + (bDown ? Down : -Down);
		Corner.Normal = FVector(0.f, 0.f, 0.f);
		Corner.Diffuse = Color;
		Corner.U = bRight ? 1.f : 0.f;
		Corner.V = bDown ? 1.f : 0.f;
	}
}

INT FSpriteCorners::GetComponents(FVertexComponent* Components)
{
	static const FVertexComponent Parts[] =
	{
		{CT_Float3, FVF_Position}, {CT_Float3, FVF_Normal}, {CT_Color, FVF_Diffuse}, {CT_Float2, FVF_TexCoord0}
	};
	for (INT Index = 0; Index < ARRAY_COUNT(Parts); ++Index)
		Components[Index] = Parts[Index];
	return ARRAY_COUNT(Parts);
}

void FSpriteCorners::Draw(FRenderInterface* RI, UMaterial* Material)
{
	const INT First = RI->SetDynamicStream(VS_FixedFunction, this);
	RI->SetMaterial(Material);
	RI->SetIndexBuffer(NULL, 0);
	RI->DrawPrimitive(PT_TriangleFan, First, 2);
}

namespace
{

// How the picture and what is behind it come together.
struct FBlend
{
	BYTE	Mode;			// EFrameBufferBlending
	UBOOL	ZWrite;
	INT		AlphaRef;		// What is not above it is a hole; -1 for no holes.
};

FBlend GetBlend(const AActor* Actor, const UTexture* Texture)
{
	const FBlend Solid = {FB_Overwrite, 1, -1}, Holes = {FB_Overwrite, 1, 127}, Alpha = {FB_AlphaBlend, 0, 0};
	const auto Blended = [](BYTE Mode) { const FBlend Result = {Mode, 0, -1}; return Result; };
	if (Texture->bMasked || Actor->Style == STY_Masked)
		return Holes;
	if (Texture->bAlphaTexture)
		return Alpha;
	switch (Actor->Style)
	{
		case STY_Translucent:	return Blended(FB_Translucent);
		case STY_Modulated:		return Blended(FB_Modulate);
		case STY_Additive:		return Blended(FB_Brighten);
		case STY_Subtractive:	return Blended(FB_Darken);
		default:				return Solid;
	}
}

FColor GetEditorColor(const AActor* Actor, const UViewport* Viewport)
{
	if (Actor->bSelected && (Viewport->Actor->ShowFlags & SHOW_SelectionHighlight))
		return FColor(FPlane(0.5f, 0.9f, 0.5f, 1.f));
	if (Actor->LightType != LT_None)
		return FColor(FGetHSV(Actor->LightHue, Actor->LightSaturation, 255));
	return FColor(255, 255, 255, 255);
}

}

void DrawActorSprite(AActor* Actor, FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	guard(DrawActorSprite);
	UMaterial* Material = Actor->Texture;
	// The width of the picture counts for both.
	const FLOAT Size = Actor->DrawScale * Material->MaterialUSize() / 2.f;
	FSpriteCorners Corners(Actor->Location, SceneNode->CameraX.SafeNormal() * (Size * Actor->DrawScale3D.X),
		SceneNode->CameraY.SafeNormal() * (-Size * Actor->DrawScale3D.Y),
		GIsEditor ? GetEditorColor(Actor, SceneNode->Viewport) : FColor(255, 255, 255, 255));

	if (UTexture* const Texture = Cast<UTexture>(Material))
	{
		DECLARE_STATIC_UOBJECT(UFinalBlend, Sprite, {});
		const FBlend Blend = GetBlend(Actor, Texture);
		Sprite->Material = Texture;
		Sprite->TwoSided = 1;
		Sprite->FrameBufferBlending = Blend.Mode;
		Sprite->ZTest = 1;
		Sprite->ZWrite = Blend.ZWrite;
		Sprite->AlphaTest = Blend.AlphaRef >= 0;
		Sprite->AlphaRef = Max(Blend.AlphaRef, 0);
		Material = Sprite;
	}
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	RI->EnableLighting(0, 1);
	Corners.Draw(RI, Material);
	unguard;
}
