// The shadow of an actor: its silhouette from the side of the light, blurred, as a texture for a projector.
#include "Engine.h"

IMPLEMENT_CLASS(UShadowBitmapMaterial);

namespace
{

const INT ShadowSize = 256;
const INT Border = 2;		// Stays clear, or the filter would draw the edge of the shadow out over the whole wall.

// Handles of the two pictures in TextureInterfaces.
enum { SHADOW_Blurred, SHADOW_Sharp };

FAuxRenderTarget* GetTarget(const UShadowBitmapMaterial* Shadow, INT Which)
{
	return static_cast<FAuxRenderTarget*>(appPointerFromIndex(Shadow->TextureInterfaces[Which]));
}

FAuxRenderTarget* NeedTarget(UShadowBitmapMaterial* Shadow, INT Which)
{
	FAuxRenderTarget* Target = GetTarget(Shadow, Which);
	if (!Target)
	{
		Target = NEW FAuxRenderTarget(ShadowSize, ShadowSize, (ETextureFormat)Shadow->Format, FRenderTarget::RT_CREATE_COLOR);
		Shadow->TextureInterfaces[Which] = appPointerIndex(Target);
	}
	return Target;
}

// Everything that is drawn through it comes out in one plain colour.
class FSilhouetteInterface : public FRenderInterface
{
public:
	FSilhouetteInterface(FRenderInterface* InRI, BYTE InBrightness) : RI(InRI), Brightness(InBrightness)
	{
		RI->PushState();
		RI->EnableLighting(0, 0);
		RI->SetCullMode(CM_CCW);
	}
	~FSilhouetteInterface()																{ RI->PopState(); }

	INT SetMaterial(UMaterial*, FString*, UMaterial**, INT*) override
	{
		DECLARE_STATIC_UOBJECT(UConstantColor, Colour, {});
		DECLARE_STATIC_UOBJECT(UFinalBlend, Plain,
		{
			Plain->FrameBufferBlending = FB_Overwrite;
			Plain->ZWrite = 0;
			Plain->ZTest = 0;
			Plain->Material = Colour;
		});
		Colour->Color = FColor(Brightness, Brightness, Brightness, 255);
		return RI->SetMaterial(Plain);
	}

	// Nothing of this changes a silhouette.
	void SetCullMode(ECullMode) override												{}
	ECullMode GetCullMode() override													{ return CM_None; }
	void SetAmbientLight(FColor) override												{}
	void EnableLighting(UBOOL, UBOOL, UBOOL, FBaseTexture*, UBOOL, const FSphere&) override {}
	void SetLight(INT, FDynamicLight*, FLOAT) override									{}
	void SetNPatchTesselation(FLOAT) override											{}
	void SetDistanceFog(UBOOL, FLOAT, FLOAT, FColor) override							{}
	void SetGlobalColor(FColor) override												{}
	DWORD GetMaterialVertexShaderType(UMaterial*) override								{ return 0; }
	UBOOL IsDefaultRenderTarget() override												{ return 0; }

	// The rest goes on as it is.
	void PushState() override															{ RI->PushState(); }
	void PopState() override															{ RI->PopState(); }
	UBOOL SetRenderTarget(FRenderTarget* Target) override								{ return RI->SetRenderTarget(Target); }
	void ResetRenderTarget() override													{ RI->ResetRenderTarget(); }
	FRenderTarget* GetRenderTarget() override											{ return RI->GetRenderTarget(); }
	void SetViewport(INT X, INT Y, INT Width, INT Height) override						{ RI->SetViewport(X, Y, Width, Height); }
	void ResetViewport() override														{ RI->ResetViewport(); }
	void GetViewport(INT* X, INT* Y, INT* Width, INT* Height) override					{ RI->GetViewport(X, Y, Width, Height); }
	void SetScreenSpaceOffset(FLOAT X, FLOAT Y) override								{ RI->SetScreenSpaceOffset(X, Y); }
	void Clear(UBOOL UseColor, FColor Color, UBOOL UseDepth, FLOAT Depth, UBOOL UseStencil, DWORD Stencil) override
	{
		RI->Clear(UseColor, Color, UseDepth, Depth, UseStencil, Stencil);
	}
	void PushHit(const BYTE* Data, INT Count) override									{ RI->PushHit(Data, Count); }
	void PopHit(INT Count, UBOOL Force) override										{ RI->PopHit(Count, Force); }
	void SetTransform(ETransformType Type, const FMatrix& Matrix) override				{ RI->SetTransform(Type, Matrix); }
	void SetZBias(INT ZBias) override													{ RI->SetZBias(ZBias); }
	void SetStencilOp(ECompareFunction Test, DWORD Ref, DWORD Mask, EStencilOp Fail, EStencilOp ZFail, EStencilOp Pass, DWORD WriteMask) override
	{
		RI->SetStencilOp(Test, Ref, Mask, Fail, ZFail, Pass, WriteMask);
	}
	void ResetStencilOp() override														{ RI->ResetStencilOp(); }
	void EnableStencil(UBOOL Enable) override											{ RI->EnableStencil(Enable); }
	void EnableDepth(UBOOL Enable) override												{ RI->EnableDepth(Enable); }
	void SetRenderStateDirect(BYTE State, DWORD Value) override							{ RI->SetRenderStateDirect(State, Value); }
	void SetVertexShaderConstant(INT Register, const void* Data, DWORD Count) override	{ RI->SetVertexShaderConstant(Register, Data, Count); }
	void SetPrecacheMode(EPrecacheMode Mode) override									{ RI->SetPrecacheMode(Mode); }
	void AddVertexShaderEnum(QWORD Layout) override										{ RI->AddVertexShaderEnum(Layout); }
	INT SetVertexStreams(QWORD Layout, FVertexStream** Streams, INT Count) override		{ return RI->SetVertexStreams(Layout, Streams, Count); }
	INT SetDynamicStream(QWORD Layout, FVertexStream* Stream) override					{ return RI->SetDynamicStream(Layout, Stream); }
	INT SetIndexBuffer(FIndexBuffer* Buffer, INT Base) override							{ return RI->SetIndexBuffer(Buffer, Base); }
	INT SetDynamicIndexBuffer(FIndexBuffer* Buffer, INT Base) override					{ return RI->SetDynamicIndexBuffer(Buffer, Base); }
	void DrawPrimitive(EPrimitiveType Type, INT First, INT Count, INT Min, INT Max) override { RI->DrawPrimitive(Type, First, Count, Min, Max); }
	void SetSkinBones(INT First, FCoords* Bones, INT Count) override					{ RI->SetSkinBones(First, Bones, Count); }
	UBOOL BeginOcclusionQuery() override												{ return RI->BeginOcclusionQuery(); }
	UBOOL EndOcclusionQuery(DWORD Query) override										{ return RI->EndOcclusionQuery(Query); }
	UBOOL GetOcclusionQueryResults(DWORD Query, DWORD& Pixels) override					{ return RI->GetOcclusionQueryResults(Query, Pixels); }

private:
	FRenderInterface*	RI;
	const BYTE			Brightness;
};

class FShadowSceneNode : public FActorSceneNode
{
public:
	FShadowSceneNode(UViewport* Viewport, FRenderTarget* Target, AActor* Caster, FLOAT Angle)
	:	FActorSceneNode(Viewport, Target, Caster, Viewport->Actor, Viewport->Actor->Location, Viewport->Actor->Rotation, Angle)
	{}

	UBOOL FilterAttachment(AActor* Attached) override
	{
		return Attached && Attached->bActorShadows && !Attached->bDeleteMe
			&& Attached->GetActorRenderData()->IsPostProcess == POSTPROCESS_NONE
			&& FActorSceneNode::FilterAttachment(Attached);
	}

	// The shadow has the detail that the player sees on the actor.
	FSceneNode* GetLodSceneNode() override		{ return Viewport->LodSceneNode ? Viewport->LodSceneNode : this; }
	UBOOL IsShadowSceneNode() override			{ return 1; }
};

// Makes the view of the player look from the light, until the end of the block.
class FLightView
{
public:
	FLightView(UViewport* InViewport, AActor* InCaster, const FVector& Location, const FRotator& Rotation)
	:	Viewport(*InViewport), Viewer(*InViewport->Actor), Caster(*InCaster)
	,	OldLocation(Viewer.Location), OldRotation(Viewer.Rotation)
	,	OldShowFlags(Viewer.ShowFlags), OldRendMap(Viewer.RendMap)
	,	OldSizeX(Viewport.SizeX), OldSizeY(Viewport.SizeY)
	,	OldScaleX(Viewport.ScaleX), OldScaleY(Viewport.ScaleY)
	,	OldScaleFOVX(Viewport.ScaleFOVX), OldScaleFOVY(Viewport.ScaleFOVY)
	,	OldCinematics(Viewport.bRenderCinematics), OldAcceptsProjectors(Caster.bAcceptsProjectors)
	,	OldRenderTime(Caster.LastRenderTime)
	{
		Viewer.Location = Location;
		Viewer.Rotation = Rotation;
		Viewer.ShowFlags &= ~SHOW_Projectors;
		Viewer.RendMap = REN_PlainTex;
		Viewport.SizeX = Viewport.SizeY = ShadowSize - 2 * Border;
		Viewport.ScaleX = Viewport.ScaleY = 1.f;
		Viewport.ScaleFOVX = Viewport.ScaleFOVY = 1.f;
		Viewport.bRenderCinematics = 0;
		Caster.bAcceptsProjectors = 0;
	}
	~FLightView()
	{
		Viewer.Location = OldLocation;
		Viewer.Rotation = OldRotation;
		Viewer.ShowFlags = OldShowFlags;
		Viewer.RendMap = OldRendMap;
		Viewport.SizeX = OldSizeX;
		Viewport.SizeY = OldSizeY;
		Viewport.ScaleX = OldScaleX;
		Viewport.ScaleY = OldScaleY;
		Viewport.ScaleFOVX = OldScaleFOVX;
		Viewport.ScaleFOVY = OldScaleFOVY;
		Viewport.bRenderCinematics = OldCinematics;
		Caster.bAcceptsProjectors = OldAcceptsProjectors;
		Caster.LastRenderTime = OldRenderTime;	// The shadow alone does not count as seen.
	}

private:
	UViewport&			Viewport;
	APlayerController&	Viewer;
	AActor&				Caster;
	const FVector		OldLocation;
	const FRotator		OldRotation;
	const DWORD			OldShowFlags;
	const INT			OldRendMap, OldSizeX, OldSizeY;
	const FLOAT			OldScaleX, OldScaleY, OldScaleFOVX, OldScaleFOVY;
	const UBOOL			OldCinematics, OldAcceptsProjectors;
	const FLOAT			OldRenderTime;
};

FVector CenterOf(AActor* Caster)
{
	USkeletalMeshInstance* Skeleton = Caster->IsDTMesh() && Caster->Mesh
		? Cast<USkeletalMeshInstance>(Caster->Mesh->MeshGetInstance(Caster)) : NULL;
	return Skeleton ? Skeleton->GetBoneCoords(0).Origin : Caster->Location + FVector(0, 0, 5);
}

UBOOL DrawSilhouette(UShadowBitmapMaterial* Shadow, UViewport* Viewport)
{
	FRenderInterface* RI = Viewport->RI;
	FAuxRenderTarget* Target = NeedTarget(Shadow, SHADOW_Sharp);
	const FLightView View(Viewport, Shadow->ShadowActor,
		CenterOf(Shadow->ShadowActor) + Shadow->LightDirection * Shadow->LightDistance, (-Shadow->LightDirection).Rotation());

	RI->PushState();
	const UBOOL Ready = RI->SetRenderTarget(Target);
	if (Ready)
	{
		RI->Clear(1, FColor(127, 127, 127, 255), 0, 1.f, 0, 0xFF);
		RI->SetViewport(Border, Border, ShadowSize - 2 * Border, ShadowSize - 2 * Border);
		{
			FSilhouetteInterface Silhouette(RI, 255 - Shadow->ShadowDarkness);
			FShadowSceneNode(Viewport, Target, Shadow->ShadowActor, Shadow->LightFOV).Render(&Silhouette);
		}
		RI->ResetViewport();
	}
	RI->PopState();
	return Ready;
}

// The filter of the console: four samples in a row with the weights 1, 2, 2, 1.
UBOOL Blur(UShadowBitmapMaterial* Shadow, FRenderInterface* RI)
{
	// Neutral grey stays neutral after the rounding of every sample.
	static const struct { FLOAT Offset; BYTE Weight; } Samples[] = {{1.f, 43}, {1.f / 3.f, 86}, {-1.f / 3.f, 86}, {-1.f, 43}};

	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Source, {});
	DECLARE_STATIC_UOBJECT(UFinalBlend, Sum,
	{
		Sum->FrameBufferBlending = FB_ShadowBlend;
		Sum->Material = Source;
		Sum->ZWrite = 0;
		Sum->ZTest = 0;
	});

	FAuxRenderTarget* Target = NeedTarget(Shadow, SHADOW_Blurred);
	RI->PushState();
	const UBOOL Ready = RI->SetRenderTarget(Target);
	if (Ready)
	{
		RI->Clear(1, FColor(0, 0, 0), 0, 0.f, 0, 0xFF);
		RI->EnableLighting(0, 1);
		Source->SetTextureInterface(GetTarget(Shadow, SHADOW_Sharp));

		FCanvasUtil Canvas(Target, RI);
		for (const auto& Sample : Samples)
			Canvas.DrawTile(0, 0, ShadowSize, ShadowSize, Sample.Offset, 0, ShadowSize + Sample.Offset, ShadowSize, 1.f, Sum,
				FColor(255, 255, 255, Sample.Weight));
		Canvas.Flush();
		RI->SetMaterial(NULL);
	}
	RI->PopState();
	return Ready;
}

}

void UShadowBitmapMaterial::Destroy()
{
	guard(UShadowBitmapMaterial::Destroy);

	for (INT Which : {SHADOW_Blurred, SHADOW_Sharp})
	{
		FAuxRenderTarget* Target = GetTarget(this, Which);
		if (TextureInterfaces[Which])
			appPointerClear(TextureInterfaces[Which]);
		TextureInterfaces[Which] = 0;
		delete Target;
	}
	Super::Destroy();

	unguard;
}

FBaseTexture* UShadowBitmapMaterial::GetRenderInterface()
{
	static FSolidColorTexture Neutral(FColor(127, 127, 127));
	return Invalid ? static_cast<FBaseTexture*>(&Neutral) : GetTarget(this, SHADOW_Blurred);
}

UBitmapMaterial* UShadowBitmapMaterial::Get(FTime Time, UViewport* Viewport)
{
	guard(UShadowBitmapMaterial::Get);

	USize = VSize = UClamp = VClamp = ShadowSize;
	if (bBlobShadow || Invalid || Viewport->bForceBlobShadows)
		return BlobShadow;

	if (Dirty && ShadowActor)
	{
		FRenderInterface* RI = Viewport->RI;
		RI->PushState();
		RI->EnableDepth(0);
		RI->EnableStencil(0);
		Invalid = !(DrawSilhouette(this, Viewport) && Blur(this, RI));
		RI->ResetRenderTarget();
		RI->EnableStencil(1);
		RI->EnableDepth(1);
		RI->PopState();
		Dirty = 0;
	}
	return Invalid ? BlobShadow : this;

	unguard;
}
