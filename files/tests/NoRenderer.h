// A renderer that draws nothing. Tests take from it what they want to look at.
#pragma once

class FNoRenderer : public FRenderInterface
{
public:
	INT SetMaterial(UMaterial*, FString*, UMaterial**, INT*)					{ return 1; }
	INT SetDynamicStream(QWORD, FVertexStream*)									{ return 0; }
	void SetTransform(ETransformType, const FMatrix&) {}
	void DrawPrimitive(EPrimitiveType, INT, INT, INT, INT) {}
	void PushState() {}
	void PopState() {}
	UBOOL SetRenderTarget(FRenderTarget*)										{ return 1; }
	void ResetRenderTarget() {}
	FRenderTarget* GetRenderTarget()											{ return NULL; }
	void SetViewport(INT, INT, INT, INT) {}
	void ResetViewport() {}
	void GetViewport(INT*, INT*, INT*, INT*) {}
	void Clear(UBOOL, FColor, UBOOL, FLOAT, UBOOL, DWORD) {}
	void EnableColorWrites(UBOOL) {}
	void PushHit(const BYTE*, INT) {}
	void PopHit(INT, UBOOL) {}
	void SetCullMode(ECullMode) {}
	ECullMode GetCullMode()														{ return CM_None; }
	void SetAmbientLight(FColor) {}
	void EnableLighting(UBOOL, UBOOL, UBOOL, FBaseTexture*, UBOOL, const FSphere&) {}
	void SetLight(INT, FDynamicLight*, FLOAT) {}
	void SetDistanceFog(UBOOL, FLOAT, FLOAT, FColor) {}
	void SetGlobalColor(FColor) {}
	void SetStencilOp(ECompareFunction, DWORD, DWORD, EStencilOp, EStencilOp, EStencilOp, DWORD) {}
	void ResetStencilOp() {}
	UBOOL IsDefaultRenderTarget()												{ return 1; }
	void EnableStencil(UBOOL) {}
	void SetZBias(INT) {}
	INT SetVertexStreams(QWORD, FVertexStream**, INT)							{ return 0; }
	INT SetIndexBuffer(FIndexBuffer*, INT)										{ return 0; }
	INT SetDynamicIndexBuffer(FIndexBuffer*, INT)								{ return 0; }
	UBOOL BeginOcclusionQuery()													{ return 0; }
	UBOOL EndOcclusionQuery(DWORD)												{ return 0; }
	UBOOL GetOcclusionQueryResults(DWORD, DWORD&)								{ return 0; }
};
