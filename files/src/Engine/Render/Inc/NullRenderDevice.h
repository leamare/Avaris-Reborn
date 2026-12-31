// A renderer that draws nothing. The real ones take from here what they do not need.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_NULLRENDERDEVICE_H
#define AVARIS_NULLRENDERDEVICE_H

class UNullRenderDevice;

class ENGINE_API FNullRenderInterface : public FRenderInterface
{
public:
	explicit FNullRenderInterface(UNullRenderDevice*) {}

	virtual void PushState() {}
	virtual void PopState() {}

	virtual UBOOL SetRenderTarget(FRenderTarget*)				{ return 1; }
	virtual void ResetRenderTarget() {}
	virtual FRenderTarget* GetRenderTarget()					{ return NULL; }
	virtual UBOOL IsDefaultRenderTarget()						{ return 0; }
	virtual void SetViewport(INT, INT, INT, INT) {}
	virtual void ResetViewport() {}
	virtual void GetViewport(INT* X, INT* Y, INT* Width, INT* Height)	{ *X = *Y = *Width = *Height = 0; }
	virtual void Clear(UBOOL, FColor, UBOOL, FLOAT, UBOOL, DWORD) {}
	virtual void EnableColorWrites(UBOOL) {}

	virtual void PushHit(const BYTE*, INT) {}
	virtual void PopHit(INT, UBOOL) {}

	virtual void SetAmbientLight(FColor) {}
	virtual void EnableLighting(UBOOL, UBOOL, UBOOL, FBaseTexture*, UBOOL, const FSphere&) {}
	virtual void SetLight(INT, FDynamicLight*, FLOAT) {}
	virtual void SetDistanceFog(UBOOL, FLOAT, FLOAT, FColor) {}
	virtual void SetGlobalColor(FColor) {}

	virtual void SetTransform(ETransformType, const FMatrix&) {}
	virtual void SetCullMode(ECullMode) {}
	virtual ECullMode GetCullMode()								{ return CM_None; }
	virtual void SetZBias(INT) {}
	virtual void SetStencilOp(ECompareFunction, DWORD, DWORD, EStencilOp, EStencilOp, EStencilOp, DWORD) {}
	virtual void ResetStencilOp() {}
	virtual void EnableStencil(UBOOL) {}
	virtual INT SetMaterial(UMaterial*, FString*, UMaterial**, INT*)	{ return 0; }

	virtual INT SetVertexStreams(QWORD, FVertexStream**, INT)	{ return 0; }
	virtual INT SetIndexBuffer(FIndexBuffer*, INT)				{ return 0; }
	virtual INT SetDynamicStream(QWORD, FVertexStream*)			{ return 0; }
	virtual INT SetDynamicIndexBuffer(FIndexBuffer*, INT)		{ return 0; }
	virtual void DrawPrimitive(EPrimitiveType, INT, INT, INT, INT) {}

	virtual UBOOL BeginOcclusionQuery()							{ return 0; }
	virtual UBOOL EndOcclusionQuery(DWORD)						{ return 0; }
	virtual UBOOL GetOcclusionQueryResults(DWORD, DWORD&)		{ return 0; }
};

class ENGINE_API UNullRenderDevice : public URenderDevice
{
	DECLARE_CLASS(UNullRenderDevice,URenderDevice,CLASS_Config,Engine)

	FNullRenderInterface	RenderInterface;
	FRenderCaps				RenderCaps;

	UNullRenderDevice() : RenderInterface(this) {}
	void StaticConstructor() {}

	virtual UBOOL Init()										{ return 1; }
	virtual UBOOL SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes = 0, UBOOL bSaveSize = true);
	virtual void Exit(UViewport*) {}
	virtual UBOOL Exec(const TCHAR*, FOutputDevice&)			{ return 0; }
	virtual FRenderCaps* GetRenderCaps()						{ return &RenderCaps; }

	virtual FRenderInterface* Lock(UViewport*, BYTE*, INT*)		{ return &RenderInterface; }
	virtual void Unlock(FRenderInterface*) {}
	virtual void Present(UViewport*) {}
	virtual void ReadPixels(UViewport*, FColor*) {}

	virtual void UpdateGamma(UViewport*) {}
	virtual void RestoreGamma() {}

	virtual void Flush(UViewport*) {}
	virtual void FlushResource(_WORD, ECacheHint) {}
};

#endif
