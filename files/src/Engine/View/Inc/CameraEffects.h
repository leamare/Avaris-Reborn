// Effects over the view of a player that have no class in the scripts.
#pragma once

// Mixes each picture with those before it.
class ENGINE_API UMotionBlur : public UCameraEffect
{
	DECLARE_CLASS(UMotionBlur, UCameraEffect, 0, Engine);

	BYTE		BlurAlpha GCC_PACK(4);
	INT			RenderTargets[2];						// The new picture and the mixed one, pointer numbers.
	FLOAT		LastFrameTime;

	void Destroy();
	virtual void PreRender(UViewport* Viewport, FRenderInterface* RI);
	virtual void PostRender(UViewport* Viewport, FRenderInterface* RI);

private:
	FAuxRenderTarget* GetTarget(INT Index)				{ return (FAuxRenderTarget*)appPointerFromIndex(RenderTargets[Index]); }
};

// Gives the player who watches a Matinee scene such an effect.
class ENGINE_API USubActionCameraEffect : public UMatSubAction
{
	DECLARE_CLASS(USubActionCameraEffect, UMatSubAction, 0, Engine);

	UCameraEffect*	CameraEffect;
	FLOAT			StartAlpha, EndAlpha;
	BITFIELD		DisableAfterDuration : 1 GCC_PACK(4);
	BITFIELD		AllowDuplicate : 1;

	virtual UBOOL Update(FLOAT Percent, class ASceneManager* SceneManager);
	virtual FString GetStatString();
};
