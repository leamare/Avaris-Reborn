// A renderer that draws with another one, for pictures of which only the shape counts. The shapes go through as they
// are, light and colour do not.
#ifndef AVARIS_RENDERFILTER_H
#define AVARIS_RENDERFILTER_H

class FRenderFilter : public FRenderInterface
{
public:
	FRenderFilter(FRenderInterface* InRI) : RI(InRI)									{ RI->PushState(); }
	~FRenderFilter()																	{ RI->PopState(); }
	FRenderFilter(const FRenderFilter&) = delete;
	FRenderFilter& operator=(const FRenderFilter&) = delete;

	// Nothing of this changes a shape.
	void SetCullMode(ECullMode) override												{}
	ECullMode GetCullMode() override													{ return CM_None; }
	void SetAmbientLight(FColor) override												{}
	void EnableLighting(UBOOL, UBOOL, UBOOL, FBaseTexture*, UBOOL, const FSphere&) override {}
	void SetLight(INT, FDynamicLight*, FLOAT) override									{}
	void SetDistanceFog(UBOOL, FLOAT, FLOAT, FColor) override							{}
	void SetGlobalColor(FColor) override												{}

	// The rest goes on as it is.
	void PushState() override															{ RI->PushState(); }
	void PopState() override															{ RI->PopState(); }
	UBOOL SetRenderTarget(FRenderTarget* Target) override								{ return RI->SetRenderTarget(Target); }
	void ResetRenderTarget() override													{ RI->ResetRenderTarget(); }
	FRenderTarget* GetRenderTarget() override											{ return RI->GetRenderTarget(); }
	UBOOL IsDefaultRenderTarget() override												{ return RI->IsDefaultRenderTarget(); }
	void SetViewport(INT X, INT Y, INT Width, INT Height) override						{ RI->SetViewport(X, Y, Width, Height); }
	void ResetViewport() override														{ RI->ResetViewport(); }
	void GetViewport(INT* X, INT* Y, INT* Width, INT* Height) override					{ RI->GetViewport(X, Y, Width, Height); }
	void Clear(UBOOL UseColor, FColor Color, UBOOL UseDepth, FLOAT Depth, UBOOL UseStencil, DWORD Stencil) override
	{
		RI->Clear(UseColor, Color, UseDepth, Depth, UseStencil, Stencil);
	}
	void EnableColorWrites(UBOOL Enable) override										{ RI->EnableColorWrites(Enable); }
	void EnableOverlay(UBOOL Enable) override											{ RI->EnableOverlay(Enable); }
	void PushHit(const BYTE* Data, INT Count) override									{ RI->PushHit(Data, Count); }
	void PopHit(INT Count, UBOOL Force) override										{ RI->PopHit(Count, Force); }
	INT SetMaterial(UMaterial* Material, FString* Error, UMaterial** ErrorMaterial, INT* Passes) override
	{
		return RI->SetMaterial(Material, Error, ErrorMaterial, Passes);
	}
	void SetTransform(ETransformType Type, const FMatrix& Matrix) override				{ RI->SetTransform(Type, Matrix); }
	void SetZBias(INT ZBias) override													{ RI->SetZBias(ZBias); }
	void SetStencilOp(ECompareFunction Test, DWORD Ref, DWORD Mask, EStencilOp Fail, EStencilOp ZFail, EStencilOp Pass, DWORD WriteMask) override
	{
		RI->SetStencilOp(Test, Ref, Mask, Fail, ZFail, Pass, WriteMask);
	}
	void ResetStencilOp() override														{ RI->ResetStencilOp(); }
	void EnableStencil(UBOOL Enable) override											{ RI->EnableStencil(Enable); }
	INT SetVertexStreams(QWORD Layout, FVertexStream** Streams, INT Count) override		{ return RI->SetVertexStreams(Layout, Streams, Count); }
	INT SetDynamicStream(QWORD Layout, FVertexStream* Stream) override					{ return RI->SetDynamicStream(Layout, Stream); }
	INT SetIndexBuffer(FIndexBuffer* Buffer, INT Base) override							{ return RI->SetIndexBuffer(Buffer, Base); }
	INT SetDynamicIndexBuffer(FIndexBuffer* Buffer, INT Base) override					{ return RI->SetDynamicIndexBuffer(Buffer, Base); }
	void DrawPrimitive(EPrimitiveType Type, INT First, INT Count, INT Min, INT Max) override { RI->DrawPrimitive(Type, First, Count, Min, Max); }
	UBOOL BeginOcclusionQuery() override												{ return RI->BeginOcclusionQuery(); }
	UBOOL EndOcclusionQuery(DWORD Query) override										{ return RI->EndOcclusionQuery(Query); }
	UBOOL GetOcclusionQueryResults(DWORD Query, DWORD& Pixels) override					{ return RI->GetOcclusionQueryResults(Query, Pixels); }

protected:
	FRenderInterface* const RI;
};

#endif
