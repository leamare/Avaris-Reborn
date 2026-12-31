// The UC2 material and vertex layer. Copied from the Vulkan renderer of this project on 2026-12-27 and
// independent of it since; a change of a material formula has to be made in both.
#include "D3D11Library.h"
#include "Engine.h"
#include "D3D11Drv.h"
#include "D3D11RenderInterface.h"
#include "EnlargedPictures.h"
#include "MoviePlayback.h"
#include "FFmpegMoviePlayer.h"
#include "RenderTrace.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

static INT D3D11TraceIndexCount(EPrimitiveType Primitive, INT NumPrimitives)
{
	switch (Primitive)
	{
	case PT_PointList: return NumPrimitives;
	case PT_LineList: return NumPrimitives * 2;
	case PT_LineStrip: return NumPrimitives + 1;
	case PT_TriangleList: return NumPrimitives * 3;
	case PT_TriangleStrip:
	case PT_TriangleFan: return NumPrimitives + 2;
	case PT_QuadList: return NumPrimitives * 4;
	default: return 0;
	}
}

static D3D11_COMPARISON_FUNC D3D11CompareOp(ECompareFunction Compare)
{
	switch (Compare)
	{
	case CF_Never: return D3D11_COMPARISON_NEVER;
	case CF_Less: return D3D11_COMPARISON_LESS;
	case CF_Equal: return D3D11_COMPARISON_EQUAL;
	case CF_LessEqual: return D3D11_COMPARISON_LESS_EQUAL;
	case CF_Greater: return D3D11_COMPARISON_GREATER;
	case CF_NotEqual: return D3D11_COMPARISON_NOT_EQUAL;
	case CF_GreaterEqual: return D3D11_COMPARISON_GREATER_EQUAL;
	default: return D3D11_COMPARISON_ALWAYS;
	}
}

static D3D11_STENCIL_OP D3D11StencilOp(EStencilOp Op)
{
	switch (Op)
	{
	case SO_Zero: return D3D11_STENCIL_OP_ZERO;
	case SO_Replace: return D3D11_STENCIL_OP_REPLACE;
	case SO_IncrementSat: return D3D11_STENCIL_OP_INCR_SAT;
	case SO_DecrementSat: return D3D11_STENCIL_OP_DECR_SAT;
	case SO_Invert: return D3D11_STENCIL_OP_INVERT;
	case SO_Increment: return D3D11_STENCIL_OP_INCR;
	case SO_Decrement: return D3D11_STENCIL_OP_DECR;
	default: return D3D11_STENCIL_OP_KEEP;
	}
}

FD3D11RenderInterface::FD3D11RenderInterface(UD3D11RenderDevice* InDevice)
	: FNullRenderInterface(InDevice), Device(InDevice), DefaultTarget(nullptr)
{
}

void FD3D11RenderInterface::Locked(UViewport* InViewport, BYTE* InHitData, INT* InHitSize)
{
	Viewport = InViewport;
	HitData = InHitData;
	HitSize = InHitSize;
	Hits.clear();
	OpenHits.clear();
	PoppedHits.clear();
	if (HitData)
		Pending = false;
	DefaultTarget = FViewportRenderTarget(InViewport);
	if (!Pending && HasDefaultFrame)
	{
		DefaultFrame = FD3D11Frame();
		HasDefaultFrame = false;
	}
	if (!Pending)
	{
		BeginFrame();
		UseUpscaledTextures();
		RenderTrace::BeginFrame("D3D11", InViewport ? InViewport->FrameCount : 0);
	}
	ResetViewport();
}

// A frame that looks for hits is not shown.
void FD3D11RenderInterface::Unlocked()
{
	if (!HitData)
		return;
	std::vector<uint8_t> Visible;
	if (!Device->GetContext()->FindVisibleHits(Frame, Viewport->HitX, Viewport->HitY, Viewport->HitXL, Viewport->HitYL, Visible))
		GLog->Logf(TEXT("Direct3D 11 hit test failed: %s"), appFromAnsi(Device->GetContext()->GetError()));
	INT Count = 0;
	for (INT Index = PoppedHits.size() - 1; Index >= 0; --Index)
	{
		const FHit& Hit = Hits[PoppedHits[Index]];
		if (!Hit.Forced && (PoppedHits[Index] >= (INT)Visible.size() || !Visible[PoppedHits[Index]]))
			continue;
		if ((INT)Hit.Data.size() <= *HitSize)
		{
			Count = Hit.Data.size();
			appMemcpy(HitData, Hit.Data.data(), Count);
		}
		break;
	}
	*HitSize = Count;
	HitData = nullptr;
	HitSize = nullptr;
	DiscardFrame();
}

void FD3D11RenderInterface::PushHit(const BYTE* Data, INT Count)
{
	FHit Hit;
	if (!OpenHits.empty())
		Hit.Data = Hits[OpenHits.back()].Data;
	Hit.Start = Hit.Data.size();
	Hit.Data.insert(Hit.Data.end(), Data, Data + Count);
	OpenHits.push_back(Hits.size());
	Hits.push_back(std::move(Hit));
}

void FD3D11RenderInterface::PopHit(INT Count, UBOOL Force)
{
	check(!OpenHits.empty());
	FHit& Hit = Hits[OpenHits.back()];
	check(Hit.Data.size() - Hit.Start == Count);
	Hit.Forced = Force != 0;
	PoppedHits.push_back(OpenHits.back());
	OpenHits.pop_back();
}

void FD3D11RenderInterface::BeginFrame()
{
	Frame.Vertices.clear();
	Frame.Indices.clear();
	Frame.DrawCalls.clear();
	Frame.Views.clear();
	Frame.Continues = false;
	Frame.Jitter[0] = Frame.Jitter[1] = 0.f;
	if (Device && !CurrentTarget)
		Device->GetContext()->GetJitter(Frame.Jitter);
	ActiveOcclusionFirst = -1;
	memcpy(Frame.ClearColor, FD3D11Frame().ClearColor, sizeof(Frame.ClearColor));
	PreserveVertexBindings();
	PreserveIndexBinding();
	Streams.clear();
	StreamCacheValid = false;
	SharedDecodedVertices.reset();
	DecodedVerticesValid = false;
	Indices.clear();
	IndexCacheValid = false;
	IndexSize = 0;
	BaseVertex = 0;
	Pending = true;
	State.Stencil = FStencilState();
	StencilStack.clear();
}

// The light of a map is calculated from the pictures of thousands of scenes, which all go into one frame.
void FD3D11RenderInterface::DrawLargeFrame()
{
	const size_t Limit = 64 * 1024 * 1024;
	FD3D11Context* Context = Device ? Device->GetContext() : nullptr;
	if (Frame.Vertices.size() * sizeof(FD3D11Vertex) < Limit || HitData || CurrentTarget || ActiveOcclusionFirst >= 0 || !Context || !Context->CanDrawInParts())
		return;
	if (!Context->Render(Frame, false))
		GLog->Logf(TEXT("Direct3D 11 large frame failed: %s"), appFromAnsi(Context->GetError()));
	Frame.Vertices.clear();
	Frame.Indices.clear();
	Frame.DrawCalls.clear();
	Frame.Views.clear();
	Frame.Continues = true;
	StreamCacheValid = false;
	SharedDecodedVertices.reset();
	DecodedVerticesValid = false;
}

void FD3D11RenderInterface::PushState()
{
	StateStack.push_back({State, Material, TraceMaterialName});
}

void FD3D11RenderInterface::PreserveVertexBindings()
{
	if (StateStack.empty() || StateStack.back().Vertices)
		return;
	StateStack.back().Vertices.emplace(FVertexBindings{std::move(Streams), std::move(DecodedVertices),
		std::move(SharedDecodedVertices), CurrentVertexShaderEnum, DecodedVerticesValid});
}

void FD3D11RenderInterface::PreserveIndexBinding()
{
	if (StateStack.empty() || StateStack.back().Index)
		return;
	StateStack.back().Index.emplace(FIndexBinding{std::move(Indices), IndexSize, BaseVertex});
}

void FD3D11RenderInterface::PopState()
{
	if (StateStack.empty())
		return;
	FSavedState& Saved = StateStack.back();
	State = Saved.State;
	Material = Saved.Material;
	TraceMaterialName = std::move(Saved.TraceMaterialName);
	if (Saved.Vertices)
	{
		Streams = std::move(Saved.Vertices->Streams);
		DecodedVertices = std::move(Saved.Vertices->Decoded);
		SharedDecodedVertices = std::move(Saved.Vertices->SharedDecoded);
		CurrentVertexShaderEnum = Saved.Vertices->Shader;
		DecodedVerticesValid = Saved.Vertices->DecodedValid;
		StreamCacheValid = false;
	}
	if (Saved.Index)
	{
		Indices = std::move(Saved.Index->Bytes);
		IndexSize = Saved.Index->Size;
		BaseVertex = Saved.Index->BaseVertex;
		IndexCacheValid = false;
	}
	StateStack.pop_back();
}

UBOOL FD3D11RenderInterface::SetRenderTarget(FRenderTarget* RenderTarget)
{
	if (CurrentTarget == RenderTarget)
		return 1;
	if (CurrentTarget)
	{
		const FD3D11Texture* Target = RenderTargets[CurrentTarget];
		if (Pending && !Frame.Vertices.empty() && !Device->GetContext()->RenderToTexture(Target, Frame))
			return 0;
	}
	else if (Pending)
	{
		DefaultFrame = Frame;
		HasDefaultFrame = true;
	}
	if (!CurrentTarget)
		GetViewport(&DefaultViewport[0], &DefaultViewport[1], &DefaultViewport[2], &DefaultViewport[3]);
	CurrentTarget = RenderTarget;
	if (RenderTarget)
	{
		if (!RenderTargets.count(RenderTarget))
		{
			const FD3D11Texture* Target = Device->GetContext()->CreateRenderTarget(RenderTarget->GetWidth(), RenderTarget->GetHeight());
			if (!Target)
			{
				CurrentTarget = nullptr;
				return 0;
			}
			RenderTargets[RenderTarget] = Target;
			const_cast<FD3D11Texture*>(Target)->DebugName = RenderTrace::NativeTexture(
				RenderTarget, RenderTarget->GetWidth(), RenderTarget->GetHeight(), RenderTarget->GetFormat());
		}
		BeginFrame();
	}
	else if (HasDefaultFrame)
	{
		Frame = DefaultFrame;
		Pending = true;
		HasDefaultFrame = false;
	}
	else
		BeginFrame();
	// Drawing starts on the whole target; the window gets back the part that was set before.
	if (RenderTarget)
		SetViewport(0, 0, RenderTarget->GetWidth(), RenderTarget->GetHeight());
	else
		SetViewport(DefaultViewport[0], DefaultViewport[1], DefaultViewport[2], DefaultViewport[3]);
	return 1;
}

void FD3D11RenderInterface::ResetRenderTarget()
{
	SetRenderTarget(nullptr);
}

UBOOL FD3D11RenderInterface::BeginOcclusionQuery()
{
	if (ActiveOcclusionFirst >= 0)
		return 0;
	ActiveOcclusionFirst = Frame.DrawCalls.size();
	return 1;
}

UBOOL FD3D11RenderInterface::EndOcclusionQuery(DWORD Query)
{
	if (Query >= 4096 || ActiveOcclusionFirst < 0)
	{
		ActiveOcclusionFirst = -1;
		return 0;
	}
	if (ActiveOcclusionFirst >= (INT)Frame.DrawCalls.size())
	{
		FallbackVisibleQueries.insert(Query);
		ActiveOcclusionFirst = -1;
		return 1;
	}
	const INT Layer = Frame.DrawCalls[ActiveOcclusionFirst].Layer;
	for (INT Index = ActiveOcclusionFirst + 1; Index < (INT)Frame.DrawCalls.size(); ++Index)
		if (Frame.DrawCalls[Index].Layer != Layer)
		{
			FallbackVisibleQueries.insert(Query);
			ActiveOcclusionFirst = -1;
			return 1;
		}
	const INT First = ActiveOcclusionFirst;
	Frame.DrawCalls[First].OcclusionQueryStart = Query;
	Frame.DrawCalls.back().OcclusionQuery = Query;
	ActiveOcclusionFirst = -1;
	if (Device && Device->GetContext()->BeginOcclusionQuery(Query))
		return 1;
	Frame.DrawCalls[First].OcclusionQueryStart = -1;
	Frame.DrawCalls.back().OcclusionQuery = -1;
	FallbackVisibleQueries.insert(Query);
	return 1;
}

UBOOL FD3D11RenderInterface::GetOcclusionQueryResults(DWORD Query, DWORD& Pixels)
{
	if (FallbackVisibleQueries.erase(Query))
	{
		Pixels = 1;
		return 1;
	}
	uint64_t Result = 0;
	if (!Device->GetContext()->GetOcclusionQueryResults(Query, Result))
		return 0;
	Pixels = Result > MAXDWORD ? MAXDWORD : DWORD(Result);
	return 1;
}

FRenderTarget* FD3D11RenderInterface::GetRenderTarget()
{
	return CurrentTarget ? CurrentTarget : &DefaultTarget;
}

UBOOL FD3D11RenderInterface::IsDefaultRenderTarget()
{
	return CurrentTarget == nullptr;
}

void FD3D11RenderInterface::SetViewport(INT X, INT Y, INT Width, INT Height)
{
	State.ViewportX = X;
	State.ViewportY = Y;
	State.ViewportWidth = Width;
	State.ViewportHeight = Height;
}

void FD3D11RenderInterface::SetScreenSpaceOffset(FLOAT OffsetX, FLOAT OffsetY)
{
	State.OffsetX = OffsetX;
	State.OffsetY = OffsetY;
}

void FD3D11RenderInterface::ResetViewport()
{
	if (CurrentTarget)
	{
		SetViewport(0, 0, CurrentTarget->GetWidth(), CurrentTarget->GetHeight());
		return;
	}
	if (Viewport)
		SetViewport(Viewport->OffsetX, Viewport->OffsetY, Viewport->SizeX, Viewport->SizeY);
	else
		SetViewport(0, 0, 0, 0);
}

void FD3D11RenderInterface::GetViewport(INT* X, INT* Y, INT* Width, INT* Height)
{
	if (X) *X = State.ViewportX;
	if (Y) *Y = State.ViewportY;
	if (Width) *Width = State.ViewportWidth;
	if (Height) *Height = State.ViewportHeight;
}

void FD3D11RenderInterface::Clear(UBOOL UseColor, FColor Color, UBOOL UseDepth, FLOAT Depth, UBOOL UseStencil, DWORD Stencil)
{
	if (UseColor)
	{
		Frame.ClearColor[0] = Color.R / 255.f;
		Frame.ClearColor[1] = Color.G / 255.f;
		Frame.ClearColor[2] = Color.B / 255.f;
		Frame.ClearColor[3] = CurrentTarget ? Color.A / 255.f : 0.f;
	}
	if (UseDepth || UseStencil)
	{
		FD3D11DrawCall Call;
		Call.Viewport[0] = State.ViewportX;
		Call.Viewport[1] = State.ViewportY;
		Call.Viewport[2] = State.ViewportWidth;
		Call.Viewport[3] = State.ViewportHeight;
		Call.ClearDepth = UseDepth != 0;
		Call.ClearDepthValue = Depth;
		Call.ClearStencil = UseStencil != 0;
		Call.ClearStencilValue = Stencil;
		Call.ColorWriteEnable = 0;
		Call.DepthTest = 0;
		Call.DepthWrite = 1;
		Frame.DrawCalls.push_back(Call);
	}
}

void FD3D11RenderInterface::SetStencilOp(ECompareFunction Test, DWORD Ref, DWORD Mask, EStencilOp FailOp, EStencilOp ZFailOp, EStencilOp PassOp, DWORD WriteMask)
{
	StencilStack.push_back(State.Stencil);
	State.Stencil.Test = 1;
	State.Stencil.Compare = Test;
	State.Stencil.Reference = Ref & 0xff;
	State.Stencil.Mask = Mask & 0xff;
	State.Stencil.FailOp = FailOp;
	State.Stencil.ZFailOp = ZFailOp;
	State.Stencil.PassOp = PassOp;
	State.Stencil.WriteMask = WriteMask & 0xff;
}

void FD3D11RenderInterface::ResetStencilOp()
{
	if (!StencilStack.empty())
	{
		State.Stencil = StencilStack.back();
		StencilStack.pop_back();
	}
	else
		State.Stencil = FStencilState();
}

void FD3D11RenderInterface::EnableStencil(UBOOL Enable)
{
	State.Stencil.Test = Enable != 0;
}

void FD3D11RenderInterface::SetLight(INT LightIndex, FDynamicLight* Light, FLOAT Scale)
{
	if (Light && Light->LightEffect == LE_Ambient)
	{
		State.Ambient = State.Ambient + FColor(Light->Color * (Light->Alpha * 0.5f * Scale));
		return;
	}
	if (LightIndex == 0)
		State.NumLights = 0;
	if (LightIndex < 0 || LightIndex >= ARRAY_COUNT(State.Lights))
		return;
	if (State.LightingModulate2X)
		Scale *= 0.5f;
	FD3D11Light& Entry = State.Lights[LightIndex];
	Entry = FD3D11Light();
	Entry.Light = Light;
	Entry.Scale = Scale;
	if (!Light)
		return;
	State.NumLights = Max(State.NumLights, LightIndex + 1);
	if (Light->LightEffect == LE_Sunlight || Light->LightEffect == LE_Directional)
	{
		Entry.Directional = true;
		Entry.Direction = Light->Direction;
		if (Light->LightEffect == LE_Sunlight)
			Entry.Scale *= 1.75f;
	}
	else if (State.LitSphere != GMath.ZeroSphere)
	{
		Entry.Directional = true;
		Entry.Direction = (FVector(State.LitSphere) - Light->Position).SafeNormal();
		Entry.Scale *= Light->SampleLightAtten(State.LitSphere);
	}
}

void FD3D11RenderInterface::EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL Modulate2X, FBaseTexture* Lightmap, UBOOL LightingOnly, const FSphere& LitSphere)
{
	State.LightmapTexture = Lightmap ? GetTexture(Lightmap) : nullptr;
	State.UseDynamicLighting = UseDynamic;
	State.UseStaticLighting = UseStatic;
	State.LightingModulate2X = Modulate2X;
	State.LightingOnly = LightingOnly;
	State.LitSphere = LitSphere;
}

void FD3D11RenderInterface::SetDistanceFog(UBOOL Enable, FLOAT FogStart, FLOAT FogEnd, FColor Color)
{
	State.DistanceFogEnabled = Enable != 0;
	if (!Enable)
		return;
	State.DistanceFogColor = Color;
	State.DistanceFogStart = FogStart;
	State.DistanceFogEnd = FogEnd;
	if (Abs(FogStart - FogEnd) < 1.f)
		State.DistanceFogStart = Max(0.f, FogEnd - 1.f);
}

void FD3D11RenderInterface::SetTransform(ETransformType Type, const FMatrix& Matrix)
{
	if (Type == TT_LocalToWorld)
		State.Local = Matrix;
	else if (Type == TT_WorldToCamera)
		State.Camera = Matrix;
	else if (Type == TT_CameraToScreen)
		State.Projection = Matrix;
}

static bool IsCombinerBitmap(UMaterial* Input)
{
	while (UModifier* Modifier = Cast<UModifier>(Input))
		Input = Modifier->Material;
	return Input && !Cast<UCombiner>(Input) && !Cast<UConstantMaterial>(Input) && !Cast<UVertexColor>(Input);
}

void FD3D11RenderInterface::ApplyTint(FColor Color)
{
	Material.UsesGlobalColor = true;
	Material.MaterialColor.R = Clamp<INT>(Material.MaterialColor.R * Color.R / 255, 0, 255);
	Material.MaterialColor.G = Clamp<INT>(Material.MaterialColor.G * Color.G / 255, 0, 255);
	Material.MaterialColor.B = Clamp<INT>(Material.MaterialColor.B * Color.B / 255, 0, 255);
	Material.MaterialColor.A = Clamp<INT>(Material.MaterialColor.A * Color.A / 255, 0, 255);
}

// Only particles have this mode: source and target exclude each other, black changes nothing.
static constexpr INT BLEND_SourceDarken = FB_MAX;

void FD3D11RenderInterface::SetBlend(INT Blend)
{
	Material.BlendMode = Blend;
	Material.BlendExplicit = true;
	Material.OverrideFogColor = 0;
	switch (Blend)
	{
	case FB_AlphaModulate_MightNotFogCorrectly:
	case FB_Translucent:
	case FB_Darken:
	case FB_Brighten:
	case FB_Invisible:
	case FB_ShadowBlend:
	case BLEND_SourceDarken:
		Material.OverrideFogColor = 1;
		Material.OverriddenFogColor = FColor(0, 0, 0, 0);
		break;
	case FB_Modulate:
		Material.OverrideFogColor = 1;
		Material.OverriddenFogColor = FColor(127, 127, 127, 0);
		break;
	}
}

// Where the coordinates of a texture come from: 0 its own, 1 the place in the world, 2 and 3 further sets of the mesh.
static INT CoordinateSource(BYTE Source)
{
	return Source == TCS_WorldCoords ? 1 : Source == TCS_Stream1 ? 2 : Source == TCS_Stream2 ? 3 : 0;
}

static bool ModifierColor(UMaterial* Input, FColor& Color)
{
	bool Found = false;
	Color = FColor(255, 255, 255, 255);
	for (UModifier* Modifier = Cast<UModifier>(Input); Modifier; Modifier = Cast<UModifier>(Modifier->Material))
		if (UColorModifier* ColorModifier = Cast<UColorModifier>(Modifier))
		{
			const FColor Other = ColorModifier->Color;
			Color = FColor(Color.R * Other.R / 255, Color.G * Other.G / 255, Color.B * Other.B / 255, Color.A * Other.A / 255);
			Found = true;
		}
	return Found;
}

static UMaterial* WithoutModifiers(UMaterial* Input)
{
	while (UModifier* Modifier = Cast<UModifier>(Input))
		Input = Modifier->Material;
	return Input;
}

void FD3D11RenderInterface::ApplyFinalBlend(UFinalBlend* FinalBlend)
{
	Material.TwoSided = FinalBlend->TwoSided;
	Material.HasFinalBlend = true;
	SetBlend(FinalBlend->FrameBufferBlending);
	Material.ColorWriteEnable = FinalBlend->ColorWriteEnable ? (FinalBlend->AlphaWriteEnable ? 1 : 2) : (FinalBlend->AlphaWriteEnable ? 3 : 0);
	Material.Emissive |= FinalBlend->AlphaWriteEnable != 0;
	Material.ZTest = FinalBlend->ZTest != 0;
	Material.ZWrite = FinalBlend->ZWrite != 0;
	Material.AlphaTest = FinalBlend->AlphaTest != 0;
	Material.AlphaRef = FinalBlend->AlphaRef / 255.f;
}

// A bitmap scales the alpha so far. A constant replaces it, a color modifier around the bitmap moves the alpha of the
// bitmap up or down: that is how things dissolve.
void FD3D11RenderInterface::ApplyOpacity(UMaterial* Opacity, FLOAT Time, const FTerrainLayerOverride* TerrainLayer)
{
	UMaterial* Base = WithoutModifiers(Opacity);
	if (Cast<UVertexColor>(Base))
	{
		Material.MaterialFlags |= DMF_VertexOpacity;
		return;
	}
	if (UConstantMaterial* Constant = Cast<UConstantMaterial>(Base))
	{
		Material.OpacityTexture = nullptr;
		Material.OpacityShifted = true;
		Material.OpacityScale = Constant->GetColor(Time).A / 255.f - 1.f;
		return;
	}
	ApplyMaterialTexture(Opacity, Time, Material.OpacityTexture, Material.OpacityTextureTransform, nullptr, &Material.OpacityWorldPosition, TerrainLayer);
	FColor Color;
	if (ModifierColor(Opacity, Color))
	{
		Material.OpacityShifted = true;
		Material.OpacityScale = (Color.A - 127) / 255.f;
	}
}

// Turns a skin that has been applied into the one that dissolves.
void FD3D11RenderInterface::ApplySkinOpacity(UPSSkinShader* Skin, UMaterial* Opacity, FLOAT Time)
{
	const bool Team = Cast<UPSTeamSkinShader>(Skin) || Cast<UPSTeamSkinShaderOpacity>(Skin);
	Material.ShaderType = (Team ? PS_TeamSkinShaderOpacity : PS_SkinShaderOpacity) + (Skin->bUseLightingForSpecular ? 1 : 0);
	ApplyMaterialTexture(Opacity, Time, Material.MaskTexture, Material.MaskTextureTransform, &Material.MaskEnvMap, &Material.MaskWorldPosition);
	FColor Color;
	if (ModifierColor(Opacity, Color))
	{
		FColor& Shader = Material.ShaderColor;
		Shader = FColor(Shader.R * Color.R / 255, Shader.G * Color.G / 255, Shader.B * Color.B / 255, Shader.A * Color.A / 255);
	}
	Material.ColorWriteEnable = 1;
	SetBlend(FB_Overwrite);
	Material.AlphaTest = true;
	Material.AlphaRef = 127.f / 255.f;
	Material.ZTest = Material.ZWrite = 1;
}

void FD3D11RenderInterface::AddPass(const FMaterialState& Pass)
{
	std::vector<FMaterialState> Passes;
	if (Material.NextPasses)
		Passes = *Material.NextPasses;
	Passes.push_back(Pass);
	Passes.back().NextPasses.reset();
	Passes.back().Pass = Passes.size();
	if (Pass.NextPasses)
		for (const FMaterialState& Next : *Pass.NextPasses)
		{
			Passes.push_back(Next);
			Passes.back().Pass = Passes.size();
		}
	Material.NextPasses = std::make_shared<const std::vector<FMaterialState>>(std::move(Passes));
}

// What a shader adds to its first pass: unlit, over the same triangles.
void FD3D11RenderInterface::StartShaderPass(UShader* Shader)
{
	const FMaterialState Outer = Material;
	Material = FMaterialState();
	Material.TextureTransform = Outer.TextureTransform;
	Material.TextureWorldPosition = Outer.TextureWorldPosition;
	Material.TextureEnvMap = Outer.TextureEnvMap;
	Material.TwoSided = Shader->TwoSided;
	Material.ZWrite = 0;
	Material.ColorWriteEnable = 2;
	Material.MaterialFlags = DMF_Unlit | DMF_IgnoreVertexColor | DMF_CombinerLit;
	Material.BlendExplicit = true;
}

void FD3D11RenderInterface::AddSelfIlluminationPass(UShader* Shader, FLOAT Time)
{
	FMaterialState Base = Material;
	StartShaderPass(Shader);
	ApplyMaterial(Shader->SelfIllumination, Time);
	ApplyMaterialTexture(Shader->SelfIlluminationMask, Time, Material.OpacityTexture, Material.OpacityTextureTransform, nullptr, &Material.OpacityWorldPosition);
	Material.OpacityShifted = true;
	Material.OpacityScale = 0.f;
	Material.MaterialFlags |= DMF_AlphaMask;
	ApplyMaterialTexture(Shader->Opacity, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform, &Material.SpecularMaskEnvMap, &Material.SpecularMaskWorldPosition);
	SetBlend(FB_AlphaBlend);
	std::swap(Base, Material);
	AddPass(Base);
}

void FD3D11RenderInterface::AddSpecularPass(UShader* Shader, FLOAT Time)
{
	FMaterialState Base = Material;
	StartShaderPass(Shader);
	UConstantMaterial* ConstantMask = Cast<UConstantMaterial>(WithoutModifiers(Shader->SpecularityMask));
	UTexEnvMap* Environment = Cast<UTexEnvMap>(Shader->Specular);
	UTexture* Source = Environment ? Cast<UTexture>(Environment->Material) : nullptr;
	FBaseTexture* Resource = Source ? Source->GetRenderInterface() : nullptr;
	if (Resource && Resource->GetCubemapInterface())
	{
		// Black, on which the reflection is added.
		Material.MaterialColor = FColor(0, 0, 0, 255);
		Material.MaterialFlags |= DMF_Specular | DMF_CubeSpecular;
		Material.ReflectionCubeTexture = GetTexture(Resource);
		Material.SpecularEnvMap = Environment->EnvMapType;
		if (FMatrix* Matrix = Environment->GetMatrix(Time))
			Material.SpecularTextureTransform = *Matrix;
		if (ConstantMask)
		{
			Material.MaterialFlags |= DMF_SpecularMaskConstant;
			Material.Specularity = ConstantMask->GetColor(Time).A / 255.f;
		}
		else if (Shader->SpecularityMask)
		{
			Material.MaterialFlags |= DMF_SpecularMaskTexture;
			ApplyMaterialTexture(Shader->SpecularityMask, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform, &Material.SpecularMaskEnvMap, &Material.SpecularMaskWorldPosition);
		}
		else
			Material.MaterialFlags |= DMF_SpecularUnmasked;
		SetBlend(FB_Translucent);
	}
	else
	{
		ApplyMaterial(Shader->Specular, Time);
		if (Shader->SpecularityMask)
		{
			ApplyOpacity(Shader->SpecularityMask, Time);
			if (!Material.OpacityShifted)
			{
				Material.OpacityShifted = true;
				Material.OpacityScale = 0.f;
			}
		}
		SetBlend(Shader->SpecularityMask ? FB_ShadowBlend : FB_Translucent);
	}
	std::swap(Base, Material);
	AddPass(Base);
}

// Each entry is a pass of its own with its own blending.
void FD3D11RenderInterface::ApplyMultiPass(UMultiPassMaterial* MultiPass, FLOAT Time)
{
	const FMaterialState Outer = Material;
	std::vector<FMaterialState> Passes;
	for (INT Index = 0; Index < MultiPass->MaterialPasses.Num(); ++Index)
	{
		const FMaterialPassItem Entry = MultiPass->MaterialPasses(Index);
		UMaterial* Base = WithoutModifiers(Entry.Material);
		if (!Base)
			continue;
		Material = Outer;
		if (Cast<UPixelShaderMaterial>(Base))
		{
			Material.MaterialColor = FColor(255, 255, 255, 255);
			Material.HasColorModifier = false;
			ApplyMaterial(Entry.Material, Time);
			if (UPSSkinShader* Skin = Cast<UPSSkinShader>(Base); Skin && Entry.Opacity)
				ApplySkinOpacity(Skin, Entry.Opacity, Time);
		}
		else if (UShader* Shader = Cast<UShader>(Entry.Material))
		{
			UMaterial* const Specular = Shader->Specular;
			UMaterial* const Opacity = Shader->Opacity;
			const BYTE OutputBlending = Shader->OutputBlending;
			Shader->Specular = nullptr;
			Shader->Opacity = Entry.Opacity;
			Shader->OutputBlending = Entry.ShaderOutputBlending;
			ApplyMaterial(Shader, Time);
			Shader->Specular = Specular;
			Shader->Opacity = Opacity;
			Shader->OutputBlending = OutputBlending;
		}
		else
		{
			Material.PlainBitmap = Cast<UBitmapMaterial>(Entry.Material) != nullptr;
			Material.WrappedBitmap = !Material.PlainBitmap && Cast<UBitmapMaterial>(Base) != nullptr;
			Material.MaterialFlags |= DMF_CombinerLit;
			if (!State.UseStaticLighting && !State.UseDynamicLighting)
				Material.MaterialFlags |= DMF_IgnoreVertexColor;
			else if (State.LightingModulate2X)
				Material.MaterialFlags |= DMF_DiffuseLighting2X;
			Material.BlendExplicit = true;
			ApplyMaterial(Entry.Material, Time);
			if (Entry.Opacity)
				ApplyOpacity(Entry.Opacity, Time);
			SetBlend(FB_Overwrite);
			Material.AlphaTest = false;
		}
		if (Entry.FinalBlend)
			ApplyFinalBlend(Entry.FinalBlend);
		else if (Passes.size())
			Material.ZTest = 0;
		Passes.push_back(Material);
	}
	Material = Outer;
	if (Passes.empty())
		return;
	Material = Passes[0];
	for (size_t Index = 1; Index < Passes.size(); ++Index)
		AddPass(Passes[Index]);
}

static UMaterial* ProjectorOpacity(UMaterial* Current)
{
	for (INT Depth = 0; Current && Depth < 12; ++Depth)
	{
		if (UShader* Shader = Cast<UShader>(Current))
			Current = Shader->Opacity;
		else if (UTexture* Texture = Cast<UTexture>(Current))
			return Texture->bMasked || Texture->bAlphaTexture ? Texture : nullptr;
		else if (UColorModifier* Modifier = Cast<UColorModifier>(Current))
			Current = Modifier->Material;
		else if (UTexModifier* Modifier = Cast<UTexModifier>(Current))
			Current = Modifier->Material;
		else if (UFinalBlend* FinalBlend = Cast<UFinalBlend>(Current))
			Current = FinalBlend->Material;
		else
			return nullptr;
	}
	return nullptr;
}

FMatrix FD3D11RenderInterface::SphereMapTransform(const FMatrix& Modifier)
{
	FMatrix Transform = FMatrix::Identity;
	if (Viewport && Viewport->LodSceneNode && Viewport->LodSceneNode->GetCameraSceneNode())
	{
		FCameraSceneNode* Camera = Viewport->LodSceneNode->GetCameraSceneNode();
		FVector ObjectPos(State.Local.M[3][0], State.Local.M[3][1], State.Local.M[3][2]);
		if (State.LitSphere != GMath.ZeroSphere)
			ObjectPos = State.LitSphere;
		const FVector CameraPos(Camera->CameraToWorld.M[3][0], Camera->CameraToWorld.M[3][1], Camera->CameraToWorld.M[3][2]);
		FVector ViewObjDir = ObjectPos - CameraPos;
		ViewObjDir.Normalize();
		FCoords ViewObjDirCoords = GMath.UnitCoords / ViewObjDir.Rotation();
		ViewObjDirCoords.ZAxis = -ViewObjDirCoords.ZAxis;
		FMatrix ViewObjectMatrix = FMatrix::Identity;
		ViewObjectMatrix.M[0][0] = ViewObjDirCoords.YAxis.X;
		ViewObjectMatrix.M[1][0] = ViewObjDirCoords.YAxis.Y;
		ViewObjectMatrix.M[2][0] = ViewObjDirCoords.YAxis.Z;
		ViewObjectMatrix.M[3][0] = -(ViewObjDirCoords.YAxis | CameraPos);
		ViewObjectMatrix.M[0][1] = ViewObjDirCoords.ZAxis.X;
		ViewObjectMatrix.M[1][1] = ViewObjDirCoords.ZAxis.Y;
		ViewObjectMatrix.M[2][1] = ViewObjDirCoords.ZAxis.Z;
		ViewObjectMatrix.M[3][1] = -(ViewObjDirCoords.ZAxis | CameraPos);
		ViewObjectMatrix.M[0][2] = ViewObjDirCoords.XAxis.X;
		ViewObjectMatrix.M[1][2] = ViewObjDirCoords.XAxis.Y;
		ViewObjectMatrix.M[2][2] = ViewObjDirCoords.XAxis.Z;
		ViewObjectMatrix.M[3][2] = -(ViewObjDirCoords.XAxis | CameraPos);
		Transform = Camera->CameraToWorld * ViewObjectMatrix;
	}
	return Transform * Modifier;
}

void FD3D11RenderInterface::ApplyMaterial(UMaterial* Input, FLOAT Time, const FTerrainLayerOverride* TerrainLayer)
{
	UMaterial* Current = Input;
	bool NeedTexCoordSource = true;
	bool InParticle = false;
	if (TerrainLayer && TerrainLayer->Transform)
	{
		Material.TextureTransform = *TerrainLayer->Transform;
		Material.TextureWorldPosition = 1;
	}
	for (INT Depth = 0; Current && Depth < 12; ++Depth)
	{
		Current->PreSetMaterial(Time);
		if (UMaterialSequence* Sequence = Cast<UMaterialSequence>(Current))
		{
			Current = Sequence->Material;
			continue;
		}
		if (UMaterialSwitch* Switch = Cast<UMaterialSwitch>(Current))
		{
			Current = Switch->Materials.IsValidIndex(Switch->Current) ? Switch->Materials(Switch->Current) : nullptr;
			continue;
		}
		if (UFinalBlend* FinalBlend = Cast<UFinalBlend>(Current))
		{
			// A particle blends by its own style, whatever is around its texture.
			if (!InParticle)
				ApplyFinalBlend(FinalBlend);
			Current = FinalBlend->Material;
			continue;
		}
		if (UColorModifier* ColorModifier = Cast<UColorModifier>(Current))
		{
			Material.TwoSided |= ColorModifier->RenderTwoSided;
			Material.ModifierAlphaBlend |= ColorModifier->AlphaBlend;
			Material.HasColorModifier = true;
			ApplyTint(ColorModifier->Color);
			Current = ColorModifier->Material;
			continue;
		}
		if (UTexModifier* TexModifier = Cast<UTexModifier>(Current))
		{
			if (TerrainLayer)
			{
				if (FMatrix* Matrix = TexModifier->GetMatrix(Time))
					Material.TextureTransform = Material.TextureTransform * *Matrix;
				Material.TextureWorldPosition = 1;
			}
			else
			{
				UTexEnvMap* Environment = Cast<UTexEnvMap>(Current);
				FMatrix* Matrix = TexModifier->GetMatrix(Time);
				const bool SelectSource = NeedTexCoordSource && TexModifier->TexCoordSource != TCS_NoChange;
				if (SelectSource)
				{
					NeedTexCoordSource = false;
					Material.TextureWorldPosition = CoordinateSource(TexModifier->TexCoordSource);
					if (Environment)
						Material.TextureEnvMap = Environment->EnvMapType;
				}
				if (Matrix)
					Material.TextureTransform = Material.TextureTransform *
						(SelectSource && Environment && Environment->EnvMapType == EM_SphereMap ? SphereMapTransform(*Matrix) : *Matrix);
			}
			Current = TexModifier->Material;
			continue;
		}
		if (UTerrainMaterial* Terrain = Cast<UTerrainMaterial>(Current))
		{
			const INT Count = Terrain->Layers.Num();
			if (Count < 1 || Count > 4 || Terrain->RenderMethod > RM_AlphaMap || (Terrain->RenderMethod == RM_CombinedWeightMap && Count < 3))
			{
				if (ReportedMaterials.insert(Current).second)
					GLog->Logf(TEXT("Direct3D 11 unsupported terrain layer count %d: %s"), Count, Current->GetFullName());
				Material.Invalid = 1;
				return;
			}
			UMaterial* LayerBase = Terrain->Layers(0).Texture;
			while (UModifier* Modifier = Cast<UModifier>(LayerBase))
				LayerBase = Modifier->Material;
			if (Terrain->RenderMethod == RM_AlphaMap && Cast<UShader>(LayerBase))
			{
				Material.ZTest = 1;
				FTerrainLayerOverride Override;
				Override.Transform = &Terrain->Layers(0).TextureMatrix;
				Override.OverrideOpacity = !Terrain->FirstPass;
				Override.OverrideOpacityTransform = true;
				Override.Opacity = Terrain->Layers(0).AlphaWeight;
				ApplyMaterial(Terrain->Layers(0).Texture, Time, &Override);
				if (!Material.Texture || (!Terrain->FirstPass && !Material.OpacityTexture))
					Material.Invalid = 1;
				if (State.LightingModulate2X && (State.UseStaticLighting || State.UseDynamicLighting) && !(Material.MaterialFlags & DMF_Unlit))
					Material.MaterialFlags |= DMF_DiffuseLighting2X;
				return;
			}
			Material.TerrainLayerCount = Terrain->RenderMethod == RM_AlphaMap ? 1 : Count;
			Material.ShaderType = Terrain->RenderMethod == RM_CombinedWeightMap
				? Count == 3 ? PS_Terrain3Layer : PS_Terrain4Layer
				: Terrain->RenderMethod == RM_WeightMap ? 100 : 101;
			for (INT Layer = 0; Layer < Material.TerrainLayerCount; ++Layer)
			{
				if (!Terrain->Layers(Layer).Texture || ((Terrain->RenderMethod != RM_CombinedWeightMap || Layer == 0) && !Terrain->Layers(Layer).AlphaWeight))
				{
					Material.Invalid = 1;
					return;
				}
				const INT TextureSlot = Terrain->RenderMethod == RM_CombinedWeightMap ? Layer + 1
					: Terrain->RenderMethod == RM_WeightMap ? Layer * 2 : 0;
				ApplyMaterialTexture(Terrain->Layers(Layer).Texture, Time,
					Material.TerrainTextures[TextureSlot], Material.TerrainTransforms[TextureSlot]);
				if (!Material.TerrainTextures[TextureSlot])
				{
					Material.Invalid = 1;
					return;
				}
				Material.TerrainTransforms[TextureSlot] = Terrain->Layers(Layer).TextureMatrix;
				Material.TerrainWorldCoordinates |= 1 << TextureSlot;
				if (Terrain->RenderMethod != RM_CombinedWeightMap || Layer == 0)
				{
					const INT WeightSlot = Terrain->RenderMethod == RM_WeightMap ? Layer * 2 + 1
						: Terrain->RenderMethod == RM_AlphaMap ? 1 : 0;
					ApplyMaterialTexture(Terrain->Layers(Layer).AlphaWeight, Time,
						Material.TerrainTextures[WeightSlot], Material.TerrainTransforms[WeightSlot]);
					if (!Material.TerrainTextures[WeightSlot])
					{
						Material.Invalid = 1;
						return;
					}
					Material.TerrainTransforms[WeightSlot] = FMatrix::Identity;
				}
			}
			if (Terrain->RenderMethod == RM_AlphaMap)
			{
				if (Terrain->Layers(0).Texture && Terrain->Layers(0).Texture->IsTransparent())
					Material.MaterialFlags |= DMF_TerrainLayerTransparent;
				SetBlend(Terrain->FirstPass ? FB_Overwrite : FB_AlphaBlend);
				Material.AlphaTest = !Terrain->FirstPass;
				Material.ZWrite = 1;
			}
			else
			{
				SetBlend(Terrain->FirstPass ? FB_Overwrite : FB_Translucent);
				Material.AlphaTest = false;
				Material.ZWrite = Terrain->FirstPass ? 1 : 0;
			}
			Material.AlphaRef = 0.f;
			Material.ZTest = 1;
			return;
		}
		if (UPixelShaderMaterial* PixelShader = Cast<UPixelShaderMaterial>(Current))
		{
			if (PixelShader->IsPostProcess() == POSTPROCESS_NONE)
			{
				PixelShader->PreRender(this);
				const bool ExplicitBlend = Material.BlendExplicit;
				const INT ExplicitBlendMode = Material.BlendMode;
				const INT ExplicitFogOverride = Material.OverrideFogColor;
				const FColor ExplicitFogColor = Material.OverriddenFogColor;
				const bool ExplicitAlphaTest = Material.AlphaTest;
				const FLOAT ExplicitAlphaRef = Material.AlphaRef;
				Material.ShaderType = PixelShader->PixelShaderType;
				if (UPSBaseShader* Shader = Cast<UPSBaseShader>(Current))
				{
					Material.HasOptimizedShader = true;
					Material.OptimizedShaderTwoSided = Shader->bIsTwoSided;
				}
				if (UPSDistortionMaterial* Distortion = Cast<UPSDistortionMaterial>(Current); Distortion && Material.ShaderType == PS_Distortion)
				{
					ApplyMaterialTexture(Distortion->Mask, Time, Material.MaskTexture, Material.MaskTextureTransform, &Material.MaskEnvMap);
					const FLOAT DistortionLimit = UTexture::__Client && UTexture::__Client->MaxDistortion > 0.f ? UTexture::__Client->MaxDistortion : UTexture::__Client ? 35.f : 20.f;
					Material.DistortionAmount = Min<FLOAT>(Distortion->DistortionAmount, DistortionLimit * 3.f);
					SetBlend(FB_Overwrite);
					Material.AlphaTest = true;
					Material.AlphaRef = 0.f;
					Material.ZTest = 1;
					Material.ZWrite = 0;
				}
				if (UPSBlendedDistortionMaterial* Blended = Cast<UPSBlendedDistortionMaterial>(Current); Blended && Blended->DistortionMaterial && Blended->Diffuse)
				{
					// The color is blended by DiffuseBlendMode, the type of the shader only tells whether alpha scales it.
					static const INT BlendShaders[DIST_MAX] = {PS_AdditiveDistortion, PS_ModulatedDistortion, PS_SubtractiveDistortion};
					const bool ScaledByAlpha = Material.ShaderType != PS_ModulatedDistortion;
					Material.ShaderType = !Blended->ConstantColor.A ? PS_Distortion :
						BlendShaders[Blended->DiffuseBlendMode < DIST_MAX ? Blended->DiffuseBlendMode : DIST_Add];
					Material.ShaderColor = Blended->ConstantColor;
					Material.ShaderColor.A = ScaledByAlpha ? 255 : 0;
					ApplyMaterialTexture(Blended->Diffuse, Time, Material.MaskTexture, Material.MaskTextureTransform, &Material.MaskEnvMap);
					const FLOAT DistortionLimit = UTexture::__Client && UTexture::__Client->MaxDistortion > 0.f ? UTexture::__Client->MaxDistortion : UTexture::__Client ? 35.f : 20.f;
					Material.DistortionAmount = Min<FLOAT>(Blended->DistortionAmount, DistortionLimit * 3.f);
					Material.TwoSided |= Blended->bTwoSided;
					SetBlend(FB_Overwrite);
					Material.AlphaTest = true;
					Material.AlphaRef = 0.f;
					Material.ZTest = 1;
					Material.ZWrite = 0;
				}
				if (UPSColorRemapMaterial* Remap = Cast<UPSColorRemapMaterial>(Current); Remap && Remap->RemapTexture && !Remap->bGrayScaleOnly)
				{
					Material.ShaderType = Remap->Mask ? PS_ColorRemapMasked : PS_ColorRemap;
					Material.ShaderColor = FColor(255, 255, 255, (BYTE)appRound(Clamp(Remap->BlendAmount, 0.f, 1.f) * 255.f));
					ApplyMaterialTexture(Remap->RemapTexture, Time, Material.Texture, Material.TextureTransform);
					ApplyMaterialTexture(Remap->Mask, Time, Material.MaskTexture, Material.MaskTextureTransform);
					Material.TextureTransform = SceneFromView();
					SetBlend(FB_Overwrite);
					Material.AlphaTest = false;
					Material.ZTest = Remap->bUseZ;
					Material.ZWrite = Remap->bUseZ;
					return;
				}
				if (UPSPlayerCamMaterial* Camera = Cast<UPSPlayerCamMaterial>(Current))
				{
					// What a camera sees with noise over it. It shows the present view, like on the Xbox.
					Material.ShaderType = !Camera->NoiseMask ? PS_PlayerCam : !Camera->Noise2 ? PS_PlayerCamNoise : PS_PlayerCamTwoNoise;
					ApplyMaterialTexture(Camera->NoiseMask, Time, Material.MaskTexture, Material.MaskTextureTransform, &Material.MaskEnvMap);
					ApplyMaterialTexture(Camera->Noise1, Time, Material.SpecularTexture, Material.SpecularTextureTransform, &Material.SpecularEnvMap);
					ApplyMaterialTexture(Camera->Noise2, Time, Material.SelfIlluminationTexture, Material.SelfIlluminationTextureTransform, &Material.SelfIllumEnvMap);
					Material.TextureTransform = SceneFromView();
					Material.TwoSided |= Camera->bIsTwoSided;
					SetBlend(FB_Overwrite);
					Material.AlphaTest = false;
					Material.ZTest = Material.ZWrite = 1;
					return;
				}
				if (UPSBackBufferEffect* Effect = Cast<UPSBackBufferEffect>(Current))
				{
					Material.ShaderType = PS_MaskedLuminance;
					ApplyMaterialTexture(Effect->Mask, Time, Material.MaskTexture, Material.MaskTextureTransform, &Material.MaskEnvMap);
					Material.TwoSided = Effect->bIsTwoSided;
					SetBlend(FB_AlphaBlend);
					Material.ZTest = Material.ZWrite = 1;
					return;
				}
				if (UPSDiffuseOpacitySpecularMask* Glass = Cast<UPSDiffuseOpacitySpecularMask>(Current))
				{
					ApplyMaterialTexture(Glass->Specular, Time, Material.SpecularTexture, Material.SpecularTextureTransform, &Material.SpecularEnvMap);
					ApplyMaterialTexture(Glass->SpecMask, Time, Material.MaskTexture, Material.MaskTextureTransform);
					if (!ExplicitBlend)
					{
						SetBlend(FB_AlphaBlend);
						Material.AlphaTest = false;
					}
				}
				if (UPSDiffuseOpacity* Glass = Cast<UPSDiffuseOpacity>(Current))
				{
					ApplyMaterialTexture(Glass->Opacity, Time, Material.OpacityTexture, Material.OpacityTextureTransform);
					if (!ExplicitBlend)
					{
						SetBlend(FB_AlphaBlend);
						Material.AlphaTest = true;
						Material.AlphaRef = 0.f;
					}
				}
				if (UPSTeamShader* Team = Cast<UPSTeamShader>(Current))
				{
					Material.ShaderType = Team->PixelShaderType;
					Material.ShaderColor = Team->Color;
					if (Material.HasColorModifier)
					{
						Material.ShaderColor = Material.MaterialColor;
						Material.MaterialColor = FColor(255, 255, 255, 255);
					}
					ApplyMaterialTexture(Team->Specular, Time, Material.SpecularTexture, Material.SpecularTextureTransform, &Material.SpecularEnvMap);
					ApplyMaterialTexture(Team->SpecularMask, Time, Material.SelfIlluminationTexture, Material.SelfIlluminationTextureTransform);
					ApplyMaterialTexture(Team->TeamMask, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform);
					if (!ExplicitBlend)
						SetBlend(Material.ShaderColor.A != 255 || Team->bIsTranslucent ? FB_AlphaBlend : FB_Overwrite);
				}
				if (UPSSkinShader* Skin = Cast<UPSSkinShader>(Current))
				{
					FColor EffectiveSkinColor = Skin->Color;
					const bool ColorModified = Material.HasColorModifier;
					if (ColorModified)
					{
						EffectiveSkinColor = Material.MaterialColor;
						Material.MaterialColor = FColor(255, 255, 255, 255);
					}
					Material.TwoSided |= Skin->bIsTwoSided;
					if (Cast<UPSTeamSkinShader>(Current) && !(ColorModified && EffectiveSkinColor.A == 255))
						Skin->PixelShaderType = PS_TeamSkinShaderSpecLightAlpha;
					else if (Cast<UPSEmissiveSkinShader>(Current) && ColorModified && EffectiveSkinColor.A != 255)
						Skin->PixelShaderType = PS_EmissiveSkinShaderSpecLightAlpha;
					else if (Cast<UPSEmissiveSkinShader>(Current))
						Skin->PixelShaderType = PS_EmissiveSkinShader + (Skin->bUseLightingForSpecular ? 1 : 0);
					else
						Skin->PixelShaderType = Skin->BaseShaderType + (Skin->bUseLightingForSpecular ? 1 : 0);
					Material.ShaderType = Skin->PixelShaderType;
					Material.ShaderColor = EffectiveSkinColor;
					ApplyMaterialTexture(Skin->Specular, Time, Material.SpecularTexture, Material.SpecularTextureTransform, &Material.SpecularEnvMap);
					ApplyMaterialTexture(Skin->RimLight, Time, Material.SelfIlluminationTexture, Material.SelfIlluminationTextureTransform, &Material.SelfIllumEnvMap);
					if (UPSTeamSkinShaderOpacity* Team = Cast<UPSTeamSkinShaderOpacity>(Current))
						ApplyMaterialTexture(Team->SpecularMask, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform);
					else if (UPSTeamSkinShader* Team = Cast<UPSTeamSkinShader>(Current))
						ApplyMaterialTexture(Team->SpecularMask, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform);
					if (UPSSkinShaderOpacity* Opacity = Cast<UPSSkinShaderOpacity>(Current))
						ApplySkinOpacity(Skin, Opacity->Opacity, Time);
					else if (Cast<UPSTeamSkinShader>(Current))
						SetBlend(Material.ShaderType == PS_TeamSkinShaderSpecLightAlpha ? FB_AlphaBlend : FB_Overwrite);
					else
						SetBlend(EffectiveSkinColor.A == 255 || (Cast<UPSEmissiveSkinShader>(Current) && !ColorModified) ? FB_Overwrite : FB_AlphaBlend);
					// These two take no blending from outside: "Don't change my render states on me damnit!" in D3DPSMaterialState.cpp.
					const bool OwnBlend = Cast<UPSEmissiveSkinShader>(Current) ||
						(Cast<UPSTeamSkinShader>(Current) && !Cast<UPSSkinShaderOpacity>(Current));
					if (OwnBlend)
					{
						Material.AlphaTest = false;
						Material.ZTest = Material.ZWrite = 1;
						if (Material.ShaderType == PS_EmissiveSkinShaderSpecLightAlpha || Material.ShaderType == PS_TeamSkinShaderSpecLightAlpha)
							Material.ColorWriteEnable = 2;
					}
					else if (ExplicitBlend)
					{
						Material.BlendMode = ExplicitBlendMode;
						Material.OverrideFogColor = ExplicitFogOverride;
						Material.OverriddenFogColor = ExplicitFogColor;
						Material.AlphaTest = ExplicitAlphaTest;
						Material.AlphaRef = ExplicitAlphaRef;
					}
					if (UPSEmissiveSkinShader* EmissiveSkin = Cast<UPSEmissiveSkinShader>(Current))
						ApplyMaterialTexture(EmissiveSkin->EmissiveMask, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform);
				}
				if (UPSEmissiveShader* Emissive = Cast<UPSEmissiveShader>(Current))
				{
					Material.ShaderColor = Emissive->EmissiveColor;
					if (Material.HasColorModifier)
					{
						Material.ShaderColor = Material.MaterialColor;
						Material.MaterialColor = FColor(255, 255, 255, 255);
					}
					ApplyMaterialTexture(Emissive->SpecularMask, Time, Material.SelfIlluminationTexture, Material.SelfIlluminationTextureTransform);
					ApplyMaterialTexture(Emissive->EmissiveMask, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform);
					if (Emissive->Specular)
						ApplyMaterialTexture(Emissive->Specular, Time, Material.SpecularTexture, Material.SpecularTextureTransform, &Material.SpecularEnvMap);
					// A FinalBlend around it has the last word, like in ApplyFinalBlend of Direct3D 8.
					if (!ExplicitBlend) switch (Emissive->EmissiveBlendMode)
					{
					case EBM_Additive: SetBlend(FB_Brighten); break;
					case EBM_Subtractive: SetBlend(FB_Darken); break;
					case EBM_Modulate: SetBlend(FB_Modulate); break;
					default: SetBlend(FB_Overwrite); break;
					}
				}
				UMaterial* EmissiveMask = PixelShader->TextureStage1 ? PixelShader->TextureStage1 :
					PixelShader->TextureStage2 ? PixelShader->TextureStage2 : PixelShader->TextureStage3;
				if (Material.ShaderType == PS_EmissiveShaderDiffuseOnly && EmissiveMask)
				{
					const FMaterialState Saved = Material;
					Material.Texture = nullptr;
					Material.TextureTransform = FMatrix::Identity;
					ApplyMaterial(EmissiveMask, Time);
					const FD3D11Texture* ResolvedMask = Material.Texture;
					const FMatrix ResolvedMaskTransform = Material.TextureTransform;
					Material = Saved;
					Material.MaskTexture = ResolvedMask;
					Material.MaskTextureTransform = ResolvedMaskTransform;
				}
				if (!ReadsScene(Material.ShaderType) && Material.ShaderType != PS_EmissiveSpecular && ReportedMaterials.insert(Current).second)
					GLog->Logf(TEXT("Direct3D 11 pixel shader approximation: %s"), Current->GetFullName());
				Current = PixelShader->TextureStage0;
				continue;
			}
			if (ReportedMaterials.insert(Current).second)
				GLog->Logf(TEXT("Direct3D 11 postprocess material fallback: %s"), Current->GetFullName());
			return;
		}
		if (UShader* Shader = Cast<UShader>(Current))
		{
			Material.TwoSided |= Shader->TwoSided;
			UMaterial* Diffuse = Shader->Diffuse;
			UMaterial* Opacity = Shader->Opacity;
			const FTerrainLayerOverride* OpacityLayer = TerrainLayer;
			if (TerrainLayer && TerrainLayer->OverrideOpacity)
			{
				Opacity = TerrainLayer->Opacity;
				if (TerrainLayer->OverrideOpacityTransform)
					OpacityLayer = nullptr;
			}
			static const INT BlendModes[] = {FB_Overwrite, FB_Overwrite, FB_Modulate, FB_Translucent, FB_Invisible, FB_Brighten, FB_Darken};
			if (!Material.BlendExplicit)
			{
				if (Shader->OutputBlending < ARRAY_COUNT(BlendModes))
				{
					INT Blend = BlendModes[Shader->OutputBlending];
					if (Shader->OutputBlending == OB_Normal && Opacity)
						Blend = FB_AlphaBlend;
					SetBlend(Blend);
				}
				Material.AlphaTest = Opacity != nullptr || Shader->OutputBlending == OB_Masked;
				Material.AlphaRef = Shader->OutputBlending == OB_Masked ? 127.f / 255.f : 0.f;
				Material.ZWrite = Shader->OutputBlending == OB_Normal ? !Opacity : Shader->OutputBlending == OB_Masked;
			}
			if (Opacity && Opacity != Diffuse)
				ApplyOpacity(Opacity, Time, OpacityLayer);
			// Both cannot share the pass of a transparent surface: they would fade with it, and the frame would shine through.
			UMaterial* SelfIllumination = Shader->SelfIllumination;
			UMaterial* Specular = Shader->Specular;
			if (!TerrainLayer && !Material.SingleTexture)
			{
				if (Opacity && SelfIllumination && Shader->SelfIlluminationMask)
				{
					AddSelfIlluminationPass(Shader, Time);
					SelfIllumination = nullptr;
				}
				if (Specular && (Opacity || Cast<UCombiner>(WithoutModifiers(Specular))))
				{
					AddSpecularPass(Shader, Time);
					Specular = nullptr;
				}
			}
			if (!TerrainLayer && !SelfIllumination && Material.ShaderType < 0 &&
				State.LightingModulate2X && (State.UseStaticLighting || State.UseDynamicLighting))
			{
				UMaterial* DiffuseBase = Diffuse;
				while (UModifier* Modifier = Cast<UModifier>(DiffuseBase))
					DiffuseBase = Modifier->Material;
				if (Cast<UBitmapMaterial>(DiffuseBase))
					Material.MaterialFlags |= DMF_DiffuseLighting2X;
			}
			if (!TerrainLayer && !Opacity && !SelfIllumination && !Specular && !Shader->Detail &&
				!State.LightmapTexture && Material.ShaderType < 0)
			{
				UMaterial* DiffuseBase = Diffuse;
				while (UTexModifier* Modifier = Cast<UTexModifier>(DiffuseBase))
					DiffuseBase = Modifier->Material;
				if (UCombiner* Combiner = Cast<UCombiner>(DiffuseBase); Combiner &&
					Combiner->CombineOperation == CO_Add_With_Mask_Modulation && Combiner->AlphaOperation == AO_Use_Mask &&
					!Combiner->InvertMask && Combiner->Mask == Combiner->Material2 && Cast<UBitmapMaterial>(Combiner->Material2))
				{
					UMaterial* First = Combiner->Material1;
					while (UTexModifier* Modifier = Cast<UTexModifier>(First))
						First = Modifier->Material;
					if (Cast<UBitmapMaterial>(First))
					{
						Material.MaterialFlags |= DMF_MaskedAdd;
						if (State.UseStaticLighting || State.UseDynamicLighting)
						{
							if (State.LightingModulate2X)
								Material.MaterialFlags |= DMF_DiffuseLighting2X;
						}
						else
							Material.MaterialFlags |= DMF_IgnoreVertexColor;
					}
				}
			}
			if (SelfIllumination && !Shader->SelfIlluminationMask)
			{
				Material.MaterialFlags |= DMF_Unlit;
				Diffuse = SelfIllumination;
			}
			if (!TerrainLayer && !(Material.MaterialFlags & DMF_MaskedAdd))
			{
				UMaterial* DiffuseBase = Diffuse;
				while (UTexModifier* Modifier = Cast<UTexModifier>(DiffuseBase))
					DiffuseBase = Modifier->Material;
				if (Cast<UCombiner>(DiffuseBase))
				{
					// D3D8 SetShaderMaterial combines the operands first and lights the result.
					Material.MaterialFlags |= DMF_CombinerLit;
					if ((Material.MaterialFlags & DMF_Unlit) || (!State.UseStaticLighting && !State.UseDynamicLighting))
						Material.MaterialFlags |= DMF_IgnoreVertexColor;
					else if (State.LightingModulate2X)
						Material.MaterialFlags |= DMF_DiffuseLighting2X;
				}
			}
			if (SelfIllumination && Shader->SelfIlluminationMask)
			{
				Material.MaterialFlags |= DMF_SelfIlluminationMask;
				INT SelfIlluminationWorld = 0, MaskWorld = 0;
				ApplyMaterialTexture(SelfIllumination, Time, Material.SelfIlluminationTexture, Material.SelfIlluminationTextureTransform, &Material.SelfIllumEnvMap, &SelfIlluminationWorld, TerrainLayer);
				ApplyMaterialTexture(Shader->SelfIlluminationMask, Time, Material.MaskTexture, Material.MaskTextureTransform, &Material.MaskEnvMap, &MaskWorld, TerrainLayer);
				Material.SelfIlluminationWorldPosition = SelfIlluminationWorld;
				Material.MaskWorldPosition = MaskWorld;
			}
			if (Specular)
			{
				Material.MaterialFlags |= DMF_Specular;
				INT SpecularWorld = 0;
				bool CubeResolved = false;
				if (!TerrainLayer)
				{
					UTexEnvMap* Environment = Cast<UTexEnvMap>(Specular);
					UTexture* Source = Environment ? Cast<UTexture>(Environment->Material) : nullptr;
					FBaseTexture* Resource = Source ? Source->GetRenderInterface() : nullptr;
					if (Environment && Resource && Resource->GetCubemapInterface())
					{
						Material.ReflectionCubeTexture = GetTexture(Resource);
						Material.SpecularEnvMap = Environment->EnvMapType;
						if (FMatrix* Matrix = Environment->GetMatrix(Time))
							Material.SpecularTextureTransform = *Matrix;
						CubeResolved = Material.ReflectionCubeTexture != nullptr;
						if (CubeResolved)
							Material.MaterialFlags |= DMF_CubeSpecular | DMF_SpecularUnmasked;
					}
				}
				if (!CubeResolved)
				ApplyMaterialTexture(Specular, Time, Material.SpecularTexture, Material.SpecularTextureTransform, &Material.SpecularEnvMap, &SpecularWorld, TerrainLayer);
				Material.SpecularWorldPosition = SpecularWorld;
				if (Shader->SpecularityMask == Shader->Diffuse)
					Material.MaterialFlags |= DMF_SpecularMaskDiffuse;
				else if (!Shader->SpecularityMask)
					Material.MaterialFlags |= DMF_SpecularUnmasked;
				else if (UConstantMaterial* Constant = Cast<UConstantMaterial>(Shader->SpecularityMask))
				{
					Material.MaterialFlags |= DMF_SpecularMaskConstant;
					Material.Specularity = Constant->GetColor(Time).A / 255.f;
				}
				else
				{
					Material.MaterialFlags |= DMF_SpecularMaskTexture;
					INT SpecularMaskWorld = 0;
					ApplyMaterialTexture(Shader->SpecularityMask, Time, Material.SpecularMaskTexture, Material.SpecularMaskTextureTransform, &Material.SpecularMaskEnvMap, &SpecularMaskWorld, TerrainLayer);
					Material.SpecularMaskWorldPosition = SpecularMaskWorld;
				}
				if (Shader->PerformLightingOnSpecularPass && !State.UseStaticLighting && !State.UseDynamicLighting)
					Material.MaterialFlags |= DMF_SpecularLighting;
			}
			if (Device && Device->DetailTextures && !Opacity)
			{
				UMaterial* DetailBase = Diffuse;
				while (UModifier* Modifier = Cast<UModifier>(DetailBase))
					DetailBase = Modifier->Material;
				UMaterial* DetailMaterial = Shader->Detail;
				FLOAT DetailScale = Shader->Detail ? Shader->DetailScale : 8.f;
				if (!DetailMaterial)
					if (UTexture* DiffuseTexture = Cast<UTexture>(DetailBase))
					{
						DetailMaterial = DiffuseTexture->Detail;
						DetailScale = DiffuseTexture->DetailScale;
					}
				if (DetailMaterial)
				{
					FMatrix DetailTransform = FMatrix::Identity;
					INT DetailWorld = 0;
					ApplyMaterialTexture(DetailMaterial, Time, Material.Texture2, DetailTransform, nullptr, &DetailWorld, nullptr, Device ? Device->DetailTexMipBias : 0.f);
					FMatrix Scale = FMatrix::Identity;
					Scale.M[0][0] = DetailScale;
					Scale.M[1][1] = DetailScale;
					Material.Texture2Transform = Material.TextureTransform * Scale * DetailTransform;
					Material.Texture2WorldPosition = TerrainLayer ? 1 : Material.TextureWorldPosition ? Material.TextureWorldPosition : DetailWorld;
					if (!Cast<UCombiner>(DetailBase))
						Material.DetailEnabled = Material.Texture2 != nullptr;
					else
					{
						Material.DetailMultiPass = Material.Texture2 != nullptr;
						Material.DetailPassTexture = Material.Texture2;
						Material.DetailPassTransform = Material.Texture2Transform;
						Material.DetailPassWorldPosition = Material.Texture2WorldPosition;
					}
				}
			}
			Current = Diffuse;
			continue;
		}
		if (UProjectorMultiMaterial* Projector = Cast<UProjectorMultiMaterial>(Current))
		{
			if (!Projector->RenderEntries.Num() || !Projector->RenderEntries(0).Get())
				return;
			UMaterial* Opacity = ProjectorOpacity(Projector->BaseMaterial);
			ApplyMaterialTexture(Opacity ? Opacity : Projector->DefaultOpacity, Time, Material.Texture, Material.TextureTransform);
			Material.ShaderType = 90;
			Material.ProjectionCount = Min(3, Projector->RenderEntries.Num());
			Material.ProjectorMode = Projector->FrameBufferBlending;
			for (INT Index = 0; Index < Material.ProjectionCount; ++Index)
			{
				FProjectorRenderInfo* Entry = Projector->RenderEntries(Index).Get();
				if (!Entry)
					continue;
				Material.ProjectorEntries[Index] = Entry;
				if (Index == 0)
					ApplyMaterialTexture(Entry->Material, Time, Material.Texture2, Material.Texture2Transform);
				else if (Index == 1)
					ApplyMaterialTexture(Entry->Material, Time, Material.MaskTexture, Material.MaskTextureTransform);
				else
					ApplyMaterialTexture(Entry->Material, Time, Material.ProjectedTexture, Material.ProjectedTextureTransform);
			}
			for (UMaterial* Base = Projector->BaseMaterial; Base; Base = Cast<UModifier>(Base) ? ((UModifier*)Base)->Material : nullptr)
				if (UShader* BaseShader = Cast<UShader>(Base))
					Material.TwoSided |= BaseShader->TwoSided;
				else if (UColorModifier* Modifier = Cast<UColorModifier>(Base))
					Material.TwoSided |= Modifier->RenderTwoSided;
				else if (UFinalBlend* FinalBlend = Cast<UFinalBlend>(Base))
					Material.TwoSided |= FinalBlend->TwoSided;
			Material.ZWrite = 0;
			Material.AlphaTest = true;
			Material.AlphaRef = 0.f;
			SetBlend(Projector->FrameBufferBlending == PB_Add ? FB_Translucent : Projector->FrameBufferBlending == PB_AlphaBlend ? FB_AlphaBlend : FB_Modulate);
			return;
		}
		if (UProjectorMaterial* Projector = Cast<UProjectorMaterial>(Current))
		{
			Material.SingleProjector = !Projector->bStaticProjector;
			Material.SingleProjectorStatic = Projector->bStaticProjector != 0;
			Material.SingleProjectorMatrix = Projector->Matrix;
			Material.SingleProjectorPerspective = Projector->bProjected;
			UMaterial* BaseDiffuse = Projector->BaseMaterial;
			UMaterial* BaseOpacity = nullptr;
			if (UShader* BaseShader = Cast<UShader>(BaseDiffuse))
			{
				BaseDiffuse = BaseShader->Diffuse;
				BaseOpacity = BaseShader->Opacity;
			}
			else if (UTexture* BaseBitmap = Cast<UTexture>(BaseDiffuse); BaseBitmap && (BaseBitmap->bMasked || BaseBitmap->bAlphaTexture))
				BaseOpacity = BaseBitmap;
			Material.SingleProjectorHasBase = Projector->BaseMaterialBlending != PB_None && BaseDiffuse;
			// The transparent parts of the surface stay as they are.
			if (BaseOpacity && (Projector->bStaticProjector || Projector->bProjectOnAlpha))
				ApplyMaterialTexture(BaseOpacity, Time, Material.OpacityTexture, Material.OpacityTextureTransform);
			if (Projector->BaseMaterialBlending == PB_None && Projector->FrameBufferBlending == PB_Modulate)
			{
				UMaterial* ProjectedBitmap = Projector->Projected;
				for (INT Depth = 0; Depth < 12; ++Depth)
				{
					UModifier* Modifier = Cast<UModifier>(ProjectedBitmap);
					if (!Modifier)
						break;
					ProjectedBitmap = Modifier->Material;
				}
				if (Cast<UBitmapMaterial>(ProjectedBitmap))
				{
					Material.MaterialFlags |= DMF_Unlit | (Material.SingleProjectorStatic ? DMF_StaticProjectorModulate : DMF_DynamicProjectorModulate);
					if (Material.SingleProjector)
					{
						if (Projector->bGradient && Projector->Gradient)
						{
							ApplyMaterialTexture(Projector->Gradient, Time, Material.Texture2, Material.Texture2Transform);
							Material.SingleProjectorGradientMatrix = Projector->GradientMatrix;
						}
						Material.SingleProjectorFadeBackfaces = !Projector->bProjectOnBackfaces;
						Material.OverrideFogColor = 1;
						Material.OverriddenFogColor = FColor(127, 127, 127, 0);
					}
				}
			}
			if (Projector->BaseMaterialBlending != PB_None && BaseDiffuse)
				ApplyMaterialTexture(BaseDiffuse, Time, Material.Texture, Material.TextureTransform);
			else
				ApplyMaterialTexture(Projector->Projected, Time, Material.Texture, Material.TextureTransform);
			if (Projector->BaseMaterialBlending != PB_None && BaseDiffuse)
			{
				ApplyMaterialTexture(Projector->Projected, Time, Material.Texture2, Material.Texture2Transform);
				Material.CombineOperation = Projector->BaseMaterialBlending == PB_AlphaBlend ? 5 : Projector->BaseMaterialBlending == PB_Modulate ? 2 : -1;
				if (Projector->BaseMaterialBlending == PB_AlphaBlend)
					Material.MaterialFlags |= DMF_ProjectorAlphaBlend;
				Material.AlphaOperation = Projector->BaseMaterialBlending == PB_AlphaBlend ? 4 : 0;
			}
			Material.ZWrite = 0;
			SetBlend(Projector->FrameBufferBlending == PB_Add ? FB_Brighten : Projector->FrameBufferBlending == PB_AlphaBlend ? FB_AlphaBlend : Projector->FrameBufferBlending == PB_Modulate ? FB_Modulate : FB_Overwrite);
			return;
		}
		if (UParticleMaterial* Particle = Cast<UParticleMaterial>(Current))
		{
			if (Cast<UPixelShaderMaterial>(WithoutModifiers(Particle->BitmapMaterial)))
			{
				// Such a material blends by itself.
				ApplyMaterial(Particle->BitmapMaterial, Time);
				Material.ZTest = Particle->ZTest != 0;
				Material.ZWrite = Particle->ZWrite != 0;
				Material.TwoSided = Material.OptimizedShaderTwoSided = Particle->RenderTwoSided;
				return;
			}
			Material.TwoSided |= Particle->RenderTwoSided;
			switch (Particle->ParticleBlending)
			{
			case PTDS_Modulated: SetBlend(FB_Modulate); break;
			case PTDS_AlphaBlend: SetBlend(FB_AlphaBlend); break;
			case PTDS_AlphaModulate_MightNotFogCorrectly: SetBlend(FB_AlphaModulate_MightNotFogCorrectly); break;
			case PTDS_Translucent: SetBlend(FB_Translucent); break;
			case PTDS_Darken: SetBlend(FB_Darken); break;
			case PTDS_Brighten: SetBlend(FB_Brighten); break;
			case PTDS_SourceDarken: SetBlend(BLEND_SourceDarken); break;
			default: SetBlend(FB_Overwrite); break;
			}
			Material.ZTest = Particle->ZTest != 0;
			Material.ZWrite = Particle->ZWrite != 0;
			UMaterial* Bitmap = Particle->BitmapMaterial;
			while (UModifier* Modifier = Cast<UModifier>(Bitmap))
				Bitmap = Modifier->Material;
			const bool BlendSubdivisions = Particle->BlendBetweenSubdivisions && Cast<UBitmapMaterial>(Bitmap);
			if (BlendSubdivisions)
				Material.MaterialFlags |= DMF_ParticleSubdivisionBlend;
			else if (Particle->ParticleBlending == PTDS_Modulated && Cast<UBitmapMaterial>(Bitmap))
				Material.MaterialFlags |= DMF_BlendByVertexAlpha;
			Material.ParticleUseTFactor = !BlendSubdivisions && Particle->UseTFactor ? 1 : 0;
			Material.UsesGlobalColor |= Material.ParticleUseTFactor == 1;
			Material.AlphaTest = Particle->AlphaTest != 0;
			Material.AlphaRef = Particle->AlphaRef / 255.f;
			InParticle = true;
			Current = Particle->BitmapMaterial;
			continue;
		}
		if (UMultiPassMaterial* MultiPass = Cast<UMultiPassMaterial>(Current))
		{
			if (!Material.SingleTexture)
			{
				ApplyMultiPass(MultiPass, Time);
				return;
			}
			Current = MultiPass->MaterialPasses.Num() ? MultiPass->MaterialPasses(0).Material : nullptr;
			continue;
		}
		if (UCombiner* Combiner = Cast<UCombiner>(Current))
		{
			if (Material.SingleTexture)
			{
				Current = Cast<UConstantMaterial>(Combiner->Material1) || Cast<UVertexColor>(Combiner->Material1) ? Combiner->Material2 : Combiner->Material1;
				continue;
			}
			// Like D3D8 HandleCombinedMaterial: one operand has to be a bitmap, the other one may be a
			// combiner or a constant color and is evaluated first. Each operand gets the enclosing modifiers.
			// Two bitmaps are swapped if the alpha of Material2 is an inverted mask.
			const bool Swapped = IsCombinerBitmap(Combiner->Material1) &&
				(!IsCombinerBitmap(Combiner->Material2) || (Combiner->InvertMask && Combiner->Mask == Combiner->Material2));
			UMaterial* Operand = Swapped ? Combiner->Material1 : Combiner->Material2;
			UMaterial* Inner = Swapped ? Combiner->Material2 : Combiner->Material1;
			if (!Material.NumCombinerSteps)
			{
				Material.CombineOperation = Combiner->CombineOperation;
				Material.AlphaOperation = Combiner->AlphaOperation;
				Material.ModulateScale = Combiner->Modulate4X ? 4.f : Combiner->Modulate2X ? 2.f : 1.f;
				Material.InvertMask = Combiner->InvertMask != 0;
			}
			Material.MaterialFlags |= DMF_Combiner;
			// Only a plain texture brings its own blending, see D3D8 SetSimpleMaterial.
			Material.BlendExplicit = true;
			const INT Slot = Material.NumCombinerSteps < MAX_COMBINER_STEPS ? ApplyCombinerTexture(Operand, Time, TerrainLayer, false) : 0;
			if (Slot)
			{
				INT MaskSource = CMS_Current, MaskValue = 0;
				if (Combiner->Mask && Combiner->Mask == Operand)
					MaskSource = CMS_Operand;
				else if (Cast<UVertexColor>(Combiner->Mask))
					MaskSource = CMS_Vertex;
				else if (UConstantMaterial* ConstantMask = Cast<UConstantMaterial>(Combiner->Mask))
				{
					if (ConstantMask != Inner)
					{
						MaskSource = CMS_Constant;
						MaskValue = ConstantMask->GetColor(Time).A;
					}
				}
				else if (Combiner->Mask != Inner && IsCombinerBitmap(Combiner->Mask))
				{
					MaskValue = ApplyCombinerTexture(Combiner->Mask, Time, TerrainLayer, true);
					if (MaskValue)
						MaskSource = CMS_Texture;
				}
				Material.CombinerSteps[Material.NumCombinerSteps++] = D3D11CombinerStep(Combiner->CombineOperation, Combiner->AlphaOperation, Slot,
					Combiner->Modulate4X ? 2 : Combiner->Modulate2X ? 1 : 0, Swapped,
					Combiner->InvertMask && Combiner->Mask && !Cast<UVertexColor>(Combiner->Mask) && !Cast<UConstantMaterial>(Combiner->Mask), MaskSource, MaskValue);
			}
			else if (ReportedMaterials.insert(Combiner).second)
				GLog->Logf(TEXT("Direct3D 11 has no texture slot left for combiner: %s"), Combiner->GetFullName());
			Current = Inner;
			continue;
		}
		if (UConstantMaterial* Constant = Cast<UConstantMaterial>(Current))
		{
			ApplyTint(Constant->GetColor(Time));
			return;
		}
		if (Cast<UVertexColor>(Current))
			return;
		if (UMovieMaterial* Movie = Cast<UMovieMaterial>(Current))
		{
			if (UpdateMovieMaterial(Movie, Time, TEXT("D3D11")))
			{
				Material.Texture = GetTexture(Movie->GetRenderInterface(), Movie);
				Material.Movie = true;
				if (Movie->Mask)
				{
					ApplyMaterialTexture(Movie->Mask, Time, Material.MaskTexture, Material.MaskTextureTransform);
					Material.AlphaOperation = 0;
				}
				SetBlend(Movie->bAdditive ? FB_Brighten : FB_AlphaBlend);
				return;
			}
			Current = Movie->LoadingFallback ? Movie->LoadingFallback : Movie->DefaultMaterial;
			continue;
		}
		if (UBitmapMaterial* Bitmap = Cast<UBitmapMaterial>(Current))
		{
			Bitmap = Bitmap->Get(Time, Viewport);
			if (Bitmap)
			{
				Material.Texture = GetTexture(Bitmap->GetRenderInterface(), nullptr, CurrentTextureLodBias);
				if (UTexture* Texture = Cast<UTexture>(Bitmap); Texture && (Material.PlainBitmap || Material.WrappedBitmap) && !Material.HasFinalBlend)
					Material.TwoSided |= Texture->bTwoSided;
				if (UTexture* Texture = Cast<UTexture>(Bitmap); Texture && !Material.BlendExplicit)
				{
					if (Texture->bMasked)
					{
						Material.AlphaTest = true;
						Material.AlphaRef = 127.f / 255.f;
						SetBlend(FB_Overwrite);
					}
					else if (Texture->bAlphaTexture)
					{
						Material.AlphaTest = true;
						Material.AlphaRef = 0.f;
						SetBlend(FB_AlphaBlend);
					}
				}
			}
			return;
		}
		if (ReportedMaterials.insert(Current).second)
			GLog->Logf(TEXT("Direct3D 11 material fallback: %s"), Current->GetFullName());
		return;
	}
}

// Puts an operand or mask of a combiner into a free texture slot and returns the slot, 0 if none is left.
INT FD3D11RenderInterface::ApplyCombinerTexture(UMaterial* Input, FLOAT Time, const FTerrainLayerOverride* TerrainLayer, bool Mask)
{
	static const INT Preferred[2][3] = {{1, 3, 2}, {2, 3, 1}};
	INT Slot = 0;
	for (const INT Candidate : Preferred[Mask])
		if (!(Material.CombinerSlots & (1 << Candidate)) && (Candidate != 2 || !(Material.MaterialFlags & DMF_SelfIlluminationMask)))
		{
			Slot = Candidate;
			break;
		}
	if (!Slot)
		return 0;
	const FMaterialState Saved = Material;
	const FColor GlobalColor = State.GlobalColor;
	Material.Texture = nullptr;
	ApplyMaterial(Input, Time, TerrainLayer);
	const FD3D11Texture* Texture = Material.Texture;
	const FMatrix Transform = Material.TextureTransform;
	const INT WorldPosition = Material.TextureWorldPosition;
	const INT EnvMap = Material.TextureEnvMap;
	const UBOOL Invalid = Material.Invalid;
	Material = Saved;
	State.GlobalColor = GlobalColor;
	Material.Invalid |= Invalid;
	Material.CombinerSlots |= 1 << Slot;
	(Slot == 1 ? Material.Texture2 : Slot == 2 ? Material.MaskTexture : Material.CombinerTexture) = Texture;
	(Slot == 1 ? Material.Texture2Transform : Slot == 2 ? Material.MaskTextureTransform : Material.CombinerTextureTransform) = Transform;
	(Slot == 1 ? Material.Texture2WorldPosition : Slot == 2 ? Material.MaskWorldPosition : Material.CombinerWorldPosition) = WorldPosition;
	(Slot == 1 ? Material.Texture2EnvMap : Slot == 2 ? Material.MaskEnvMap : Material.CombinerEnvMap) = EnvMap;
	return Slot;
}

void FD3D11RenderInterface::ApplyMaterialTexture(UMaterial* Input, FLOAT Time, const FD3D11Texture*& Texture, FMatrix& Transform, INT* EnvironmentMap, INT* WorldPosition, const FTerrainLayerOverride* TerrainLayer, FLOAT LodBias)
{
	const FMaterialState Saved = Material;
	const FColor GlobalColor = State.GlobalColor;
	const FLOAT SavedLodBias = CurrentTextureLodBias;
	CurrentTextureLodBias = LodBias;
	Material.SingleTexture = true;
	Material.Texture = nullptr;
	Material.TextureTransform = FMatrix::Identity;
	Material.TextureWorldPosition = 0;
	ApplyMaterial(Input, Time, TerrainLayer);
	const FD3D11Texture* ResolvedTexture = Material.Texture;
	const FMatrix ResolvedTransform = Material.TextureTransform;
	const INT ResolvedEnvironmentMap = Material.TextureEnvMap;
	const INT ResolvedWorldPosition = Material.TextureWorldPosition;
	Material = Saved;
	State.GlobalColor = GlobalColor;
	Texture = ResolvedTexture;
	Transform = ResolvedTransform;
	if (EnvironmentMap)
		*EnvironmentMap = ResolvedEnvironmentMap;
	if (WorldPosition)
		*WorldPosition = ResolvedWorldPosition;
	CurrentTextureLodBias = SavedLodBias;
}

// From coordinates that span the view to the target, of which it is a part on a split screen.
FMatrix FD3D11RenderInterface::SceneFromView()
{
	FMatrix Result = FMatrix::Identity;
	if (State.ViewportWidth > 0 && State.ViewportHeight > 0)
	{
		// The window as a whole, not only the part of the viewport.
		const FD3D11Context* Window = !CurrentTarget && Device ? Device->GetContext() : nullptr;
		const FLOAT TargetWidth = Max<INT>(Window ? Window->GetWidth() : GetRenderTarget()->GetWidth(), 1);
		const FLOAT TargetHeight = Max<INT>(Window ? Window->GetHeight() : GetRenderTarget()->GetHeight(), 1);
		Result.M[0][0] = State.ViewportWidth / TargetWidth;
		Result.M[1][1] = State.ViewportHeight / TargetHeight;
		Result.M[2][0] = State.ViewportX / TargetWidth;
		Result.M[2][1] = State.ViewportY / TargetHeight;
	}
	return Result;
}

UBOOL FD3D11RenderInterface::SetScreenEffect(const FScreenEffect& Effect)
{
	if (CurrentTarget || (Device && ((Effect.Kind == SE_Glow && !Device->Glow) || (Effect.Kind == SE_Levels && !Device->SceneContrast))))
		return 0;
	const FLOAT Time = Viewport ? Viewport->GetMaterialTime() : 0.f;
	Material = FMaterialState();
	TraceMaterialName = "";
	Material.ScreenEffect = true;
	Material.ShaderType = FIRST_SCREEN_EFFECT + Effect.Kind;
	Material.TextureTransform = SceneFromView();
	Material.EffectValues[0] = Effect.X;
	Material.EffectValues[1] = Effect.Y;
	Material.EffectValues[2] = Effect.Z;
	Material.EffectValues[3] = Effect.W;
	Material.ColorWriteEnable = 2;
	Material.ZTest = Material.ZWrite = 0;
	FMatrix Ignored;
	switch (Effect.Kind)
	{
	case SE_Remap:
		Material.ShaderType = Effect.Textures[1] ? PS_ColorRemapMasked : PS_ColorRemap;
		ApplyMaterialTexture(Effect.Textures[0], Time, Material.Texture, Ignored);
		ApplyMaterialTexture(Effect.Textures[1], Time, Material.MaskTexture, Ignored);
		return Material.Texture != nullptr;
	case SE_RadialBlur:
		ApplyMaterialTexture(Effect.Textures[1], Time, Material.MaskTexture, Ignored);
		return Material.MaskTexture != nullptr;
	case SE_Static:
		ApplyMaterialTexture(Effect.Textures[0], Time, Material.MaskTexture, Material.MaskTextureTransform);
		ApplyMaterialTexture(Effect.Textures[1], Time, Material.SpecularTexture, Material.SpecularTextureTransform);
		ApplyMaterialTexture(Effect.Textures[2], Time, Material.SelfIlluminationTexture, Material.SelfIlluminationTextureTransform);
		return Material.MaskTexture && Material.SpecularTexture && Material.SelfIlluminationTexture;
	case SE_Blur:
	{
		FMatrix* Transforms[4] = {&Material.TextureTransform, &Material.Texture2Transform, &Material.MaskTextureTransform, &Material.SpecularTextureTransform};
		for (INT Index = 0; Index < 4; ++Index)
		{
			UTexModifier* Offset = Cast<UTexModifier>(Effect.Textures[Index]);
			FMatrix* Matrix = Offset ? Offset->GetMatrix(Time) : nullptr;
			*Transforms[Index] = Matrix ? *Matrix * SceneFromView() : SceneFromView();
		}
		return 1;
	}
	default:
		return 1;
	}
}

const TArray<BYTE>& FD3D11RenderInterface::GetSceneSamples()
{
	const std::vector<uint8_t>& Samples = Device->GetContext()->GetSceneSamples();
	SceneSamples.Empty(Samples.size());
	SceneSamples.Add(Samples.size());
	if (Samples.size())
		appMemcpy(&SceneSamples(0), Samples.data(), Samples.size());
	return SceneSamples;
}

INT FD3D11RenderInterface::SetMaterial(UMaterial* Input, FString*, UMaterial**, INT* NumPasses)
{
	Material = FMaterialState();
	State.GlobalColor = FColor(255, 255, 255, 255);
	Material.PlainBitmap = Cast<UBitmapMaterial>(Input) != nullptr;
	UMaterial* BitmapCandidate = Input;
	for (INT Depth = 0; Depth < 12; ++Depth)
	{
		UModifier* Modifier = Cast<UFinalBlend>(BitmapCandidate);
		if (!Modifier)
			Modifier = Cast<UTexModifier>(BitmapCandidate);
		if (!Modifier)
			break;
		BitmapCandidate = Modifier->Material;
	}
	Material.WrappedBitmap = BitmapCandidate != Input && Cast<UBitmapMaterial>(BitmapCandidate) != nullptr;
	TraceMaterialName = RenderTrace::Active() && Input ? appToAnsi(Input->GetFullName()) : "";
	FLOAT Time = Viewport ? Viewport->GetMaterialTime() : 0.f;
	ApplyMaterial(Input, Time);
	Material.Emissive |= Input && Input->IsEmissive();
	if (Material.Invalid)
	{
		UMaterial* Defaults = Cast<UMaterial>(UMaterial::StaticClass()->GetDefaultObject());
		UMaterial* Fallback = Defaults ? Defaults->DefaultMaterial : nullptr;
		if (Fallback && Fallback != Input)
		{
			Material = FMaterialState();
			Material.PlainBitmap = Cast<UBitmapMaterial>(Fallback) != nullptr;
			ApplyMaterial(Fallback, Time);
		}
	}
	if (!Material.Invalid && Device && Device->DetailTextures)
	{
		UMaterial* Simple = Input;
		bool HasFinalBlend = false;
		while (UModifier* Modifier = Cast<UModifier>(Simple))
		{
			HasFinalBlend |= Cast<UFinalBlend>(Simple) != nullptr;
			Simple = Modifier->Material;
		}
		UTexture* Texture = Cast<UTexture>(Simple);
		if (Texture && !HasFinalBlend && Texture->Detail && Material.Texture && !Material.Texture2 && Material.CombineOperation == -1)
		{
			FMatrix DetailTransform = FMatrix::Identity;
			INT DetailWorld = 0;
			ApplyMaterialTexture(Texture->Detail, Time, Material.Texture2, DetailTransform, nullptr, &DetailWorld, nullptr, Device->DetailTexMipBias);
			FMatrix Scale = FMatrix::Identity;
			Scale.M[0][0] = Texture->DetailScale;
			Scale.M[1][1] = Texture->DetailScale;
			Material.Texture2Transform = Material.TextureTransform * Scale * DetailTransform;
			Material.Texture2WorldPosition = Material.TextureWorldPosition;
			Material.DetailEnabled = Material.Texture2 != nullptr;
		}
	}
	if (Device && Device->SurfaceDetail && !Material.Invalid && Material.Texture && !Material.Texture2 && !Material.DetailEnabled &&
		!Material.DetailMultiPass && Material.CombineOperation == -1 && Material.ShaderType == -1 && !Material.TerrainLayerCount &&
		Material.BlendMode == FB_Overwrite && !Material.AlphaTest && Material.TextureEnvMap == -1 &&
		!(Material.MaterialFlags & (DMF_Unlit | DMF_ParticleSubdivisionBlend)))
	{
		Material.SurfaceDetail = GetSurfaceDetailTexture();
		FMatrix Scale = FMatrix::Identity;
		Scale.M[0][0] = Scale.M[1][1] = 8.f;
		Material.Texture2Transform = Material.TextureTransform * Scale;
		Material.Texture2WorldPosition = Material.TextureWorldPosition;
	}
	if (!Material.Invalid && (Material.MaterialFlags & DMF_SelfIlluminationMask) && !(Material.MaterialFlags & DMF_Unlit) &&
		(Material.MaterialFlags & DMF_SpecularMaskTexture) && !(Material.MaterialFlags & DMF_SpecularLighting) &&
		Material.CombineOperation == -1 && Material.Texture && !Material.Texture2 && !Material.DetailEnabled && !Material.DetailMultiPass &&
		Material.SpecularTexture && Material.SpecularMaskTexture)
	{
		Material.SpecularMultiPass = 1;
		Material.MaterialFlags &= ~(DMF_Specular | DMF_SpecularMaskDiffuse | DMF_SpecularMaskTexture | DMF_SpecularUnmasked | DMF_SpecularMaskConstant);
	}
	if (Material.ModifierAlphaBlend && Material.BlendMode == FB_Overwrite)
		SetBlend(FB_AlphaBlend);
	const INT Result = Material.Invalid ? 0 : 1 + Material.SpecularMultiPass + (Material.NextPasses ? (INT)Material.NextPasses->size() : 0);
	if (NumPasses)
		*NumPasses = Result;
	return Result;
}

void FD3D11RenderInterface::TrackTexture(FBaseTexture* Texture)
{
	if (Texture->m_pRenDev && Texture->m_pRenDev != Device)
		Texture->Flush();
	if (Texture->m_pRenDev == Device && ResourceCached(Texture->GetCacheId()))
		return;
	if (Texture->m_pRenDev == Device)
		Texture->SetCacheId(INVALID_CACHEID, nullptr);
	for (INT Attempt = 0; Attempt < INVALID_CACHEID; ++Attempt)
	{
		const _WORD Candidate = NextCacheId;
		NextCacheId = (NextCacheId + 1) % INVALID_CACHEID;
		if (!ResourceCached(Candidate))
		{
			TextureIds[Candidate] = Texture;
			Texture->SetCacheId(Candidate, Device);
			return;
		}
	}
	GLog->Logf(TEXT("Direct3D 11 texture cache ID space exhausted; flushing textures"));
	FlushResources();
	TextureIds[NextCacheId] = Texture;
	Texture->SetCacheId(NextCacheId, Device);
	NextCacheId = (NextCacheId + 1) % INVALID_CACHEID;
}

void FD3D11RenderInterface::FMaterialState::ClearTexture(const FD3D11Texture* Candidate)
{
	const FD3D11Texture** Bindings[] = {&Texture, &Texture2, &MaskTexture, &SpecularTexture,
		&SelfIlluminationTexture, &SpecularMaskTexture, &OpacityTexture, &ProjectedTexture, &DetailPassTexture, &ReflectionCubeTexture, &CombinerTexture};
	for (auto Binding : Bindings)
		if (*Binding == Candidate)
			*Binding = nullptr;
	for (auto& TerrainTexture : TerrainTextures)
		if (TerrainTexture == Candidate)
			TerrainTexture = nullptr;
	if (NextPasses)
	{
		std::vector<FMaterialState> Passes = *NextPasses;
		for (FMaterialState& Pass : Passes)
			Pass.ClearTexture(Candidate);
		NextPasses = std::make_shared<const std::vector<FMaterialState>>(std::move(Passes));
	}
}

void FD3D11RenderInterface::ReleaseBoundTexture(const FD3D11Texture* Texture)
{
	if (!Texture)
		return;
	if (State.LightmapTexture == Texture)
		State.LightmapTexture = nullptr;
	Material.ClearTexture(Texture);
	for (FSavedState& Saved : StateStack)
	{
		if (Saved.State.LightmapTexture == Texture)
			Saved.State.LightmapTexture = nullptr;
		Saved.Material.ClearTexture(Texture);
	}
	if (Device)
		Device->GetContext()->ReleaseTexture(Texture);
}

// The upscaled texture takes the place of this one when it is ready.
void FD3D11RenderInterface::StartUpscale(FBaseTexture* Texture, const FD3D11Texture* Original, INT Width, INT Height, std::vector<std::vector<BYTE>>&& Mips, const TCHAR* Enlarged)
{
	const INT MaxSize = 1024;
	const_cast<FD3D11Texture*>(Original)->UpscaleId = ++LastUpscaleId;
	const UTexture* Source = Texture->GetTextureInterface()->GetUTexture();
	if (!Source || Source->bRealtime || Texture->GetFirstMip() > 0 || Texture->GetFormat() == TEXF_V8U8 ||
		Original->SamplerState.Nearest || Width > MaxSize || Height > MaxSize || Min(Width, Height) < 8)
		return;
	FTextureUpscaleJob Job;
	Job.Width = Width;
	Job.Height = Height;
	Job.Encoding = Original->Format == DXGI_FORMAT_BC1_UNORM ? ETextureEncoding::BC1Alpha :
		Original->Format == DXGI_FORMAT_BC2_UNORM ? ETextureEncoding::BC2 : Original->Format == DXGI_FORMAT_BC3_UNORM ? ETextureEncoding::BC3 : ETextureEncoding::RGBA8;
	Job.Result = Job.Encoding == ETextureEncoding::RGBA8 ? ETextureEncoding::RGBA8 : ETextureEncoding::BC7;
	Job.WrapU = Original->SamplerState.AddressU == D3D11_TEXTURE_ADDRESS_WRAP;
	Job.WrapV = Original->SamplerState.AddressV == D3D11_TEXTURE_ADDRESS_WRAP;
	Job.Mips = std::move(Mips);
	if (Enlarged)
	{
		Job.Passes = 2;
		Job.Result = ETextureEncoding::BC7;
		LoadEnlarged(Job, Enlarged);
	}
	Job.Source = Texture;
	Job.Id = Original->UpscaleId;
	Job.Revision = Original->Revision;
	Upscaler.Add(std::move(Job));
}

void FD3D11RenderInterface::UseUpscaledTextures()
{
	// Uploads take time as well, so they are spread over frames.
	size_t Budget = 8 << 20;
	FTextureUpscaleJob Job;
	while (Budget && Upscaler.Take(Job))
	{
		SaveEnlarged(Job);
		auto Entry = TextureCache.find((FBaseTexture*)Job.Source);
		if (Entry == TextureCache.end())
			continue;
		for (auto& Variant : Entry->second)
		{
			if (!Variant.second || Variant.second->UpscaleId != Job.Id || Variant.second->Revision != Job.Revision)
				continue;
			FD3D11Context* Context = Device->GetContext();
			const FD3D11Texture* Result = Job.Result == ETextureEncoding::RGBA8
				? Context->CreateTexture(Job.Width, Job.Height, Job.Mips[0].data(), Job.Mips[0].size(), Job.Revision, Variant.first)
				: Context->CreateCompressedTexture(Job.Width, Job.Height, DXGI_FORMAT_BC7_UNORM, Job.Mips[0].data(), Job.Mips[0].size(), Job.Revision, Variant.first);
			if (!Result)
				break;
			if (!Context->AddTextureMips(Result, Job.Mips))
			{
				Context->ReleaseTexture(Result);
				break;
			}
			const_cast<FD3D11Texture*>(Result)->DebugName = Variant.second->DebugName;
			const_cast<FD3D11Texture*>(Result)->UpscaleId = Job.Id;
			ReleaseBoundTexture(Variant.second);
			Variant.second = Result;
			Budget -= Min(Budget, Job.Mips[0].size());
			break;
		}
	}
}

// Uploaded textures have the old sampler and size.
void FD3D11RenderInterface::TextureSettingsChanged()
{
	const INT Anisotropy = Clamp<INT>(Device->LevelOfAnisotropy, 1, 16);
	if (UsedAnisotropy == Anisotropy && UsedMipBias == Device->DefaultTexMipBias && UsedSceneMipBias == Device->GetSceneMipBias() && UsedUpscale == Device->UpscaleTextures && UsedEnlarge == FOutlineShapes::IsEnabled() &&
		UsedSurfaceDetail == Device->SurfaceDetail)
		return;
	UsedAnisotropy = Anisotropy;
	UsedMipBias = Device->DefaultTexMipBias;
	UsedSceneMipBias = Device->GetSceneMipBias();
	UsedUpscale = Device->UpscaleTextures;
	UsedEnlarge = FOutlineShapes::IsEnabled();
	UsedSurfaceDetail = Device->SurfaceDetail;
	Device->Flush(nullptr);
}

// Fine grain around the gray that leaves a surface as it is, stronger with the setting.
const FD3D11Texture* FD3D11RenderInterface::GetSurfaceDetailTexture()
{
	if (SurfaceDetailTexture)
		return SurfaceDetailTexture;
	const INT Size = 256;
	const FLOAT Strength = Device->SurfaceDetail == 1 ? 24.f : 44.f;
	DWORD Seed = 1;
	std::vector<FLOAT> Grain(Size * Size, 0.f);
	const auto Blend = [](FLOAT A, FLOAT B, FLOAT Alpha) { return A + (B - A) * Alpha; };
	// Noise of several sizes, coarser to finer.
	for (INT Cell = 16; Cell >= 1; Cell /= 2)
	{
		const INT Cells = Size / Cell;
		std::vector<FLOAT> Noise(Cells * Cells);
		for (FLOAT& Value : Noise)
		{
			Seed = Seed * 1664525 + 1013904223;
			Value = (Seed >> 16) / 32767.5f - 1.f;
		}
		for (INT Y = 0; Y < Size; ++Y)
			for (INT X = 0; X < Size; ++X)
			{
				const INT CellX = X / Cell, CellY = Y / Cell, NextX = (CellX + 1) % Cells, NextY = (CellY + 1) % Cells;
				const FLOAT AlphaX = FLOAT(X % Cell) / Cell, AlphaY = FLOAT(Y % Cell) / Cell;
				Grain[Y * Size + X] += 0.35f * Blend(Blend(Noise[CellY * Cells + CellX], Noise[CellY * Cells + NextX], AlphaX),
					Blend(Noise[NextY * Cells + CellX], Noise[NextY * Cells + NextX], AlphaX), AlphaY);
			}
	}
	std::vector<std::vector<BYTE>> Mips;
	for (INT Width = Size; Width >= 1; Width /= 2)
	{
		// Grain smaller than a pixel would flicker, so it fades out with the distance.
		const FLOAT Fade = Strength * Width / Size;
		std::vector<BYTE> Level(Width * Width * 4, 255);
		for (INT Index = 0; Index < Width * Width; ++Index)
			Level[Index * 4] = Level[Index * 4 + 1] = Level[Index * 4 + 2] = BYTE(Clamp<FLOAT>(127.5f + Grain[Index] * Fade, 0.f, 255.f));
		Mips.push_back(std::move(Level));
		std::vector<FLOAT> Half(Max(1, Width / 2) * Max(1, Width / 2));
		for (INT Y = 0; Y < Width / 2; ++Y)
			for (INT X = 0; X < Width / 2; ++X)
				Half[Y * (Width / 2) + X] = (Grain[Y * 2 * Width + X * 2] + Grain[Y * 2 * Width + X * 2 + 1] +
					Grain[(Y * 2 + 1) * Width + X * 2] + Grain[(Y * 2 + 1) * Width + X * 2 + 1]) / 2.f;
		Grain = std::move(Half);
	}
	const FD3D11Texture* Result = Device->GetContext()->CreateTexture(Size, Size, Mips[0].data(), Mips[0].size(), 0);
	if (Result && Device->GetContext()->AddTextureMips(Result, Mips))
		SurfaceDetailTexture = Result;
	return SurfaceDetailTexture;
}

void FD3D11RenderInterface::FlushResource(_WORD CacheId)
{
	auto Found = TextureIds.find(CacheId);
	if (Found == TextureIds.end())
		return;
	FBaseTexture* Source = Found->second;
	TextureIds.erase(Found);
	auto Existing = TextureCache.find(Source);
	if (Existing != TextureCache.end())
	{
		for (const auto& Variant : Existing->second)
			ReleaseBoundTexture(Variant.second);
		TextureCache.erase(Existing);
	}
}

UBOOL FD3D11RenderInterface::ResourceCached(_WORD CacheId, ECacheHint Hint) const
{
	if (Hint == CH_Texture)
		return ResourceCached(CacheId);
	if (Hint == CH_VertexBuffer)
		return StreamResources.find(CacheId) != StreamResources.end();
	if (Hint == CH_IndexBuffer)
		return IndexResources.find(CacheId) != IndexResources.end();
	return false;
}

void FD3D11RenderInterface::FlushResource(_WORD CacheId, ECacheHint Hint)
{
	if (Hint == CH_Texture)
	{
		FlushResource(CacheId);
		return;
	}
	if (Hint == CH_VertexBuffer)
	{
		auto Found = StreamResources.find(CacheId);
		if (Found == StreamResources.end())
			return;
		FVertexStream* Source = Found->second;
		Source->SetCacheId(INVALID_CACHEID, nullptr);
		for (auto It = DecodedStreamCache.begin(); It != DecodedStreamCache.end();)
		{
			if (std::find(It->Sources.begin(), It->Sources.end(), Source) == It->Sources.end())
				++It;
			else if (It->Decoded.use_count() > 1)
				(It++)->Sources.clear();
			else
			{
				DecodedStreamBytes -= It->Bytes;
				It = DecodedStreamCache.erase(It);
			}
		}
		StreamResources.erase(Found);
		StreamCacheValid = false;
		return;
	}
	if (Hint == CH_IndexBuffer)
	{
		auto Found = IndexResources.find(CacheId);
		if (Found == IndexResources.end())
			return;
		Found->second->SetCacheId(INVALID_CACHEID, nullptr);
		IndexResources.erase(Found);
		IndexCacheValid = false;
	}
}

const FD3D11Texture* FD3D11RenderInterface::GetTexture(FBaseTexture* Texture, UMovieMaterial* Movie, FLOAT LodBias)
{
	if (!Texture)
		return nullptr;
	if (FRenderTarget* Target = Texture->GetRenderTargetInterface())
	{
		auto Existing = RenderTargets.find(Target);
		return Existing == RenderTargets.end() ? nullptr : Existing->second;
	}
	TrackTexture(Texture);
	if (FCubemap* Cubemap = Texture->GetCubemapInterface())
	{
		if (Texture->GetWidth() <= 0 || Texture->GetWidth() != Texture->GetHeight())
			return nullptr;
		const INT Width = Texture->GetWidth();
		const INT MipCount = Max(1, Texture->GetNumMips());
		const INT FirstMip = Clamp<INT>(Texture->GetFirstMip(), 0, MipCount - 1);
		const INT StoredMipCount = MipCount - FirstMip;
		const INT BaseWidth = Max(1, Width >> FirstMip);
		std::array<std::vector<std::vector<uint8_t>>, 6> Faces;
		for (INT Face = 0; Face < 6; ++Face)
		{
			FTexture* SourceFace = Cubemap->GetFace(Face);
			if (!SourceFace || SourceFace->GetNumMips() < FirstMip + StoredMipCount)
				return nullptr;
			Faces[Face].resize(StoredMipCount);
			for (INT Level = 0; Level < StoredMipCount; ++Level)
			{
				const INT FaceWidth = Max(1, BaseWidth >> Level);
				Faces[Face][Level].resize(size_t(FaceWidth) * FaceWidth * 4);
				SourceFace->GetTextureData(FirstMip + Level, Faces[Face][Level].data(), FaceWidth * 4, TEXF_RGBA8, 0);
			}
		}
		const INT Revision = Texture->GetRevision();
		auto ExistingCube = TextureCache.find(Texture);
		if (ExistingCube != TextureCache.end())
			for (auto& Variant : ExistingCube->second)
				if (Variant.second && Variant.first == FD3D11SamplerState() && Variant.second->Revision == Revision &&
					Variant.second->Width == BaseWidth && Variant.second->MipCount == (uint32_t)StoredMipCount)
					return Variant.second;
		const FD3D11Texture* UploadedCube = Device->GetContext()->CreateCubeTexture(BaseWidth, Faces, Revision);
		if (UploadedCube)
		{
			const_cast<FD3D11Texture*>(UploadedCube)->DebugName = Cubemap->GetUCubemap()
				? appToAnsi(Cubemap->GetUCubemap()->GetFullName()) : "native/cubemap";
			TextureCache[Texture].push_back(std::make_pair(FD3D11SamplerState(), UploadedCube));
		}
		return UploadedCube;
	}
	if (!Texture->GetTextureInterface())
		return nullptr;
	FD3D11SamplerState SamplerState;
	SamplerState.AddressU = Texture->GetUClamp() == TC_Clamp ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
	SamplerState.AddressV = Texture->GetVClamp() == TC_Clamp ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
	SamplerState.LodBias = Movie ? 0.f : LodBias > -1000.f ? LodBias : Device ? Device->DefaultTexMipBias : 0.f;
	// HUD and menus have the resolution of the window.
	if (!Movie && Device && State.Projection.M[2][3] != 0.f)
		SamplerState.LodBias += Device->GetSceneMipBias();
	const UBitmapMaterial* Bitmap = Movie;
	if (!Bitmap)
		Bitmap = Cast<UBitmapMaterial>(Texture->GetTextureInterface()->GetUTexture());
	if (Bitmap)
	{
		if (Bitmap->FilterMode == TF_NEAREST)
		{
			SamplerState.Nearest = true;
			SamplerState.MaxLod = 0.f;
		}
	}
	// 1 is for menus and the HUD only, which are drawn without perspective.
	const bool Upscale = Device && !Movie && (Device->UpscaleTextures > 1 || (Device->UpscaleTextures == 1 && State.Projection.M[2][3] == 0.f));
	auto Existing = TextureCache.find(Texture);
	if (Existing != TextureCache.end())
		for (auto& Variant : Existing->second)
		{
			if (!Variant.second || !(Variant.first == SamplerState))
				continue;
			// One that the world used first is loaded again to upscale it.
			if (Variant.second->Revision == Texture->GetRevision() && (!Upscale || Variant.second->UpscaleId))
				return Variant.second;
			if (Movie || Texture->GetTextureInterface()->GrowsInPlace())
			{
				const INT Width = Texture->GetWidth(), Height = Texture->GetHeight();
				if (Width > 0 && Height > 0)
				{
					std::vector<BYTE> Pixels(size_t(Width) * Height * 4);
					Texture->GetTextureInterface()->GetTextureData(0, Pixels.data(), Width * 4, TEXF_RGBA8, 0);
					if (Device->GetContext()->UpdateTexture(Variant.second, Width, Height, Pixels.data(), Pixels.size(), Texture->GetRevision()))
						return Variant.second;
				}
			}
			ReleaseBoundTexture(Variant.second);
			Variant.second = nullptr;
		}
	const INT SourceMipCount = Max(1, Texture->GetNumMips());
	const INT FirstMip = Clamp<INT>(Texture->GetFirstMip(), 0, SourceMipCount - 1);
	const INT MipCount = SourceMipCount - FirstMip;
	const INT Width = Max(1, Texture->GetWidth() >> FirstMip);
	const INT Height = Max(1, Texture->GetHeight() >> FirstMip);
	const ETextureFormat SourceFormat = Texture->GetFormat();
	std::vector<std::vector<BYTE>> Mips(MipCount);
	const FD3D11Texture* Result = nullptr;
	if (SourceFormat == TEXF_DXT1 || SourceFormat == TEXF_DXT3 || SourceFormat == TEXF_DXT5)
	{
		const DXGI_FORMAT Format = SourceFormat == TEXF_DXT1
			? DXGI_FORMAT_BC1_UNORM
			: SourceFormat == TEXF_DXT3 ? DXGI_FORMAT_BC2_UNORM : DXGI_FORMAT_BC3_UNORM;
		const INT BlockBytes = SourceFormat == TEXF_DXT1 ? 8 : 16;
		for (INT Level = 0; Level < MipCount; ++Level)
		{
			const INT MipWidth = Max(1, Width >> Level), MipHeight = Max(1, Height >> Level);
			const INT RowBytes = ((MipWidth + 3) / 4) * BlockBytes;
			Mips[Level].resize(size_t(RowBytes) * ((MipHeight + 3) / 4));
			Texture->GetTextureInterface()->GetTextureData(FirstMip + Level, Mips[Level].data(), RowBytes, SourceFormat, 0);
		}
		Result = Device->GetContext()->CreateCompressedTexture(Width, Height, Format, Mips[0].data(), Mips[0].size(), Texture->GetRevision(), SamplerState);
	}
	else
	{
		const bool Expand = SourceFormat == TEXF_V8U8 || SourceFormat == TEXF_RGB8 || SourceFormat == TEXF_RGB16 || SourceFormat == TEXF_L8 || SourceFormat == TEXF_A8;
		const INT BytesPerPixel = Expand ? GetBytesPerPixel(SourceFormat, 1) : 0;
		for (INT Level = 0; Level < MipCount; ++Level)
		{
			const INT MipWidth = Max(1, Width >> Level), MipHeight = Max(1, Height >> Level);
			Mips[Level].resize(size_t(MipWidth) * MipHeight * 4);
			if (!Expand)
			{
				Texture->GetTextureInterface()->GetTextureData(FirstMip + Level, Mips[Level].data(), MipWidth * 4, TEXF_RGBA8, 0);
				continue;
			}
			std::vector<BYTE> Source(size_t(MipWidth) * MipHeight * BytesPerPixel);
			Texture->GetTextureInterface()->GetTextureData(FirstMip + Level, Source.data(), MipWidth * BytesPerPixel, SourceFormat, 0);
			for (INT Index = 0; Index < MipWidth * MipHeight; ++Index)
			{
				if (SourceFormat == TEXF_V8U8)
				{
					Mips[Level][Index * 4] = Source[Index * 2];
					Mips[Level][Index * 4 + 1] = Source[Index * 2 + 1];
					Mips[Level][Index * 4 + 2] = 0;
					Mips[Level][Index * 4 + 3] = 255;
				}
				else if (SourceFormat == TEXF_RGB8)
				{
					Mips[Level][Index * 4] = Source[Index * 3];
					Mips[Level][Index * 4 + 1] = Source[Index * 3 + 1];
					Mips[Level][Index * 4 + 2] = Source[Index * 3 + 2];
					Mips[Level][Index * 4 + 3] = 255;
				}
				else if (SourceFormat == TEXF_RGB16)
				{
					_WORD Value = *(_WORD*)(Source.data() + Index * 2);
					Mips[Level][Index * 4] = (Value & 31) << 3;
					Mips[Level][Index * 4 + 1] = ((Value >> 5) & 63) << 2;
					Mips[Level][Index * 4 + 2] = ((Value >> 11) & 31) << 3;
					Mips[Level][Index * 4 + 3] = 255;
				}
				else if (SourceFormat == TEXF_L8)
				{
					Mips[Level][Index * 4] = Mips[Level][Index * 4 + 1] = Mips[Level][Index * 4 + 2] = Source[Index];
					Mips[Level][Index * 4 + 3] = 255;
				}
				else
				{
					Mips[Level][Index * 4] = Mips[Level][Index * 4 + 1] = Mips[Level][Index * 4 + 2] = 255;
					Mips[Level][Index * 4 + 3] = Source[Index];
				}
			}
		}
		Result = Device->GetContext()->CreateTexture(Width, Height, Mips[0].data(), Mips[0].size(), Texture->GetRevision(), SamplerState);
	}
	if (Result && MipCount > 1 && !Device->GetContext()->AddTextureMips(Result, Mips))
	{
		Device->GetContext()->ReleaseTexture(Result);
		return nullptr;
	}
	if (Result)
	{
		const_cast<FD3D11Texture*>(Result)->DebugName = Texture->GetTextureInterface()->GetUTexture()
			? Texture->GetTextureInterface()->GetUTexture()->GetFullName() : RenderTrace::NativeTexture(Texture, Texture->GetWidth(), Texture->GetHeight(), Texture->GetFormat());
		TextureCache[Texture].push_back(std::make_pair(SamplerState, Result));
		FString Name;
		const UBOOL Enlarge = Device && !Movie && FOutlineShapes::GetEnlargement(Texture->GetTextureInterface()->GetUTexture(), Name) > 1;
		if (Upscale || Enlarge)
			StartUpscale(Texture, Result, Width, Height, std::move(Mips), Enlarge ? *Name : nullptr);
	}
	return Result;
}

void FD3D11RenderInterface::RegisterVertexStream(FVertexStream* Stream)
{
	if (!Device || !Stream)
		return;
	if (Stream->m_pRenDev && Stream->m_pRenDev != Device)
		Stream->Flush();
	if (Stream->m_pRenDev == Device && ResourceCached(Stream->GetCacheId(), CH_VertexBuffer))
		return;
	if (Stream->m_pRenDev == Device)
		Stream->SetCacheId(INVALID_CACHEID, nullptr);
	for (INT Attempt = 0; Attempt < INVALID_CACHEID; ++Attempt)
	{
		const _WORD Candidate = NextStreamCacheId;
		NextStreamCacheId = (NextStreamCacheId + 1) % INVALID_CACHEID;
		if (!ResourceCached(Candidate, CH_VertexBuffer))
		{
			StreamResources[Candidate] = Stream;
			Stream->SetCacheId(Candidate, Device);
			return;
		}
	}
	GLog->Logf(TEXT("Direct3D 11 vertex cache ID space exhausted; flushing resources"));
	FlushResources();
	RegisterVertexStream(Stream);
}

void FD3D11RenderInterface::RegisterIndexBuffer(FIndexBuffer* Buffer)
{
	if (!Device || !Buffer)
		return;
	if (Buffer->m_pRenDev && Buffer->m_pRenDev != Device)
		Buffer->Flush();
	if (Buffer->m_pRenDev == Device && ResourceCached(Buffer->GetCacheId(), CH_IndexBuffer))
		return;
	if (Buffer->m_pRenDev == Device)
		Buffer->SetCacheId(INVALID_CACHEID, nullptr);
	for (INT Attempt = 0; Attempt < INVALID_CACHEID; ++Attempt)
	{
		const _WORD Candidate = NextIndexCacheId;
		NextIndexCacheId = (NextIndexCacheId + 1) % INVALID_CACHEID;
		if (!ResourceCached(Candidate, CH_IndexBuffer))
		{
			IndexResources[Candidate] = Buffer;
			Buffer->SetCacheId(Candidate, Device);
			return;
		}
	}
	GLog->Logf(TEXT("Direct3D 11 index cache ID space exhausted; flushing resources"));
	FlushResources();
	RegisterIndexBuffer(Buffer);
}

INT FD3D11RenderInterface::SetVertexStreams(QWORD VertexShaderEnum, FVertexStream** InputStreams, INT NumStreams)
{
	bool Cacheable = NumStreams > 0;
	for (INT Index = 0; Index < NumStreams; ++Index)
		Cacheable &= InputStreams[Index] != nullptr;
	bool Reuse = Cacheable && StreamCacheValid && CachedStreamShader == VertexShaderEnum &&
		CachedStreamSources.size() == NumStreams && Streams.size() == NumStreams;
	if (Reuse)
		for (INT Index = 0; Index < NumStreams; ++Index)
		{
			FVertexStream* Stream = InputStreams[Index];
			if (Stream != CachedStreamSources[Index] || Stream->GetRevision() != CachedStreamRevisions[Index] ||
				Stream->GetStride() != Streams[Index].Stride || Stream->GetSize() != (INT)Streams[Index].Bytes.size())
			{
				Reuse = false;
				break;
			}
		}
	if (Reuse)
	{
		++ReusedStreamCopies;
		return 0;
	}
	PreserveVertexBindings();
	CurrentVertexShaderEnum = VertexShaderEnum;
	StreamCacheValid = false;
	SharedDecodedVertices.reset();
	DecodedVerticesValid = false;
	Streams.clear();
	CachedStreamSources.clear();
	CachedStreamRevisions.clear();
	for (INT Index = 0; Index < NumStreams; ++Index)
	{
		FVertexStream* Stream = InputStreams[Index];
		if (!Stream)
			continue;
		FStreamData Data;
		Data.Stride = Stream->GetStride();
		Data.Components = Stream->GetComponents(Data.Layout);
		Data.Bytes.resize(Stream->GetSize());
		Stream->GetStreamData(Data.Bytes.data());
		Streams.push_back(std::move(Data));
		if (Cacheable)
		{
			CachedStreamSources.push_back(Stream);
			CachedStreamRevisions.push_back(Stream->GetRevision());
		}
	}
	CachedStreamShader = VertexShaderEnum;
	StreamCacheValid = Cacheable;
	if (Cacheable && RegisterStreamResources)
		for (INT Index = 0; Index < NumStreams; ++Index)
			RegisterVertexStream(InputStreams[Index]);
	return 0;
}

INT FD3D11RenderInterface::SetDynamicStream(QWORD, FVertexStream* Stream)
{
	StreamCacheValid = false;
	RegisterStreamResources = false;
	const INT Result = SetVertexStreams(VS_FixedFunction, &Stream, 1);
	RegisterStreamResources = true;
	StreamCacheValid = false;
	return Result;
}

INT FD3D11RenderInterface::SetIndexBuffer(FIndexBuffer* Buffer, INT BaseVertexIndex)
{
	if (Buffer && IndexCacheValid && Buffer == CachedIndexBuffer && BaseVertexIndex == BaseVertex &&
		Buffer->GetRevision() == CachedIndexRevision && Buffer->GetIndexSize() == IndexSize && Buffer->GetSize() == (INT)Indices.size())
	{
		++ReusedIndexCopies;
		return 0;
	}
	PreserveIndexBinding();
	IndexCacheValid = false;
	Indices.clear();
	BaseVertex = BaseVertexIndex;
	IndexSize = 0;
	CachedIndexBuffer = Buffer;
	if (Buffer)
	{
		IndexSize = Buffer->GetIndexSize();
		Indices.resize(Buffer->GetSize());
		Buffer->GetContents(Indices.data());
		CachedIndexRevision = Buffer->GetRevision();
		IndexCacheValid = true;
		if (RegisterIndexResources)
			RegisterIndexBuffer(Buffer);
	}
	return 0;
}

INT FD3D11RenderInterface::SetDynamicIndexBuffer(FIndexBuffer* Buffer, INT BaseVertexIndex)
{
	IndexCacheValid = false;
	RegisterIndexResources = false;
	const INT Result = SetIndexBuffer(Buffer, BaseVertexIndex);
	RegisterIndexResources = true;
	IndexCacheValid = false;
	return Result;
}

INT FD3D11RenderInterface::IndexAt(const BYTE* Data, INT Index, INT Size) const
{
	if (!Data || Index < 0 || (Size != 2 && Size != 4))
		return Index;
	if (Size == 2)
		return *(const _WORD*)(Data + Index * 2);
	return *(const DWORD*)(Data + Index * 4);
}

void FD3D11RenderInterface::AppendIndices(const BYTE* Data, INT First, INT Count, INT Size, INT VertexBase)
{
	const INT Start = Frame.Indices.size();
	Frame.Indices.resize(Start + Count);
	uint32_t* Output = Frame.Indices.data() + Start;
	for (INT Index = 0; Index < Count; ++Index)
		Output[Index] = VertexBase + IndexAt(Data, First + Index, Size);
}

void FD3D11RenderInterface::AppendLineIndices(INT First, INT Count, INT Base)
{
	const INT Start = Frame.Indices.size();
	Frame.Indices.resize(Start + Count * 2);
	uint32_t* Output = Frame.Indices.data() + Start;
	for (INT Index = 0; Index < Count; ++Index)
	{
		Output[Index * 2] = Base + IndexAt(Indices.data(), First + Index, IndexSize);
		Output[Index * 2 + 1] = Base + IndexAt(Indices.data(), First + Index + 1, IndexSize);
	}
}

static INT ReadFloats(const FVertexComponent& Component, const BYTE* Data, FLOAT* Output)
{
	switch (Component.Type)
	{
	case CT_Float4: Output[0] = ((const FLOAT*)Data)[0]; Output[1] = ((const FLOAT*)Data)[1]; Output[2] = ((const FLOAT*)Data)[2]; Output[3] = ((const FLOAT*)Data)[3]; return 4;
	case CT_Float3: Output[0] = ((const FLOAT*)Data)[0]; Output[1] = ((const FLOAT*)Data)[1]; Output[2] = ((const FLOAT*)Data)[2]; return 3;
	case CT_Float2: Output[0] = ((const FLOAT*)Data)[0]; Output[1] = ((const FLOAT*)Data)[1]; return 2;
	case CT_Float1: Output[0] = *(const FLOAT*)Data; return 1;
	case CT_NormShort1: Output[0] = *(const SWORD*)Data / 32767.f; return 1;
	case CT_NormShort2: Output[0] = ((const SWORD*)Data)[0] / 32767.f; Output[1] = ((const SWORD*)Data)[1] / 32767.f; return 2;
	case CT_NormShort3: Output[0] = ((const SWORD*)Data)[0] / 32767.f; Output[1] = ((const SWORD*)Data)[1] / 32767.f; Output[2] = ((const SWORD*)Data)[2] / 32767.f; return 3;
	case CT_NormShort4: Output[0] = ((const SWORD*)Data)[0] / 32767.f; Output[1] = ((const SWORD*)Data)[1] / 32767.f; Output[2] = ((const SWORD*)Data)[2] / 32767.f; Output[3] = ((const SWORD*)Data)[3] / 32767.f; return 4;
	case CT_Short1: Output[0] = *(const SWORD*)Data; return 1;
	case CT_Short2: Output[0] = ((const SWORD*)Data)[0]; Output[1] = ((const SWORD*)Data)[1]; return 2;
	case CT_Short3: Output[0] = ((const SWORD*)Data)[0]; Output[1] = ((const SWORD*)Data)[1]; Output[2] = ((const SWORD*)Data)[2]; return 3;
	case CT_Short4: Output[0] = ((const SWORD*)Data)[0]; Output[1] = ((const SWORD*)Data)[1]; Output[2] = ((const SWORD*)Data)[2]; Output[3] = ((const SWORD*)Data)[3]; return 4;
	case CT_PByte1: Output[0] = *Data / 255.f; return 1;
	case CT_PByte2: Output[0] = Data[0] / 255.f; Output[1] = Data[1] / 255.f; return 2;
	case CT_PByte3: Output[0] = Data[0] / 255.f; Output[1] = Data[1] / 255.f; Output[2] = Data[2] / 255.f; return 3;
	case CT_PByte4: Output[0] = Data[0] / 255.f; Output[1] = Data[1] / 255.f; Output[2] = Data[2] / 255.f; Output[3] = Data[3] / 255.f; return 4;
	case CT_NormPacked3:
	{
		FPackedNormal Packed(*(const DWORD*)Data);
		const FVector Value = Packed.Unpack();
		Output[0] = Value.X;
		Output[1] = Value.Y;
		Output[2] = Value.Z;
		return 3;
	}
	case CT_RGBA4:
		Output[0] = Data[0] / 255.f;
		Output[1] = Data[1] / 255.f;
		Output[2] = Data[2] / 255.f;
		Output[3] = Data[3] / 255.f;
		return 4;
	default: return 0;
	}
}

bool FD3D11RenderInterface::CanCacheDecodedStreams() const
{
	return StreamCacheValid && !Streams.empty() && CachedStreamSources.size() == Streams.size();
}

bool FD3D11RenderInterface::RestoreDecodedStreams()
{
	for (auto It = DecodedStreamCache.begin(); It != DecodedStreamCache.end(); ++It)
	{
		if (It->Shader != CurrentVertexShaderEnum || It->Sources != CachedStreamSources || It->Revisions != CachedStreamRevisions)
			continue;
		bool Matches = true;
		for (size_t Index = 0; Index < Streams.size() && Matches; ++Index)
		{
			const FStreamData& Current = Streams[Index];
			const FStreamData& Cached = It->Raw[Index];
			Matches = Current.Stride == Cached.Stride && Current.Components == Cached.Components && Current.Bytes == Cached.Bytes;
			for (INT Component = 0; Component < Current.Components && Matches; ++Component)
				Matches = Current.Layout[Component].Type == Cached.Layout[Component].Type &&
					Current.Layout[Component].Function == Cached.Layout[Component].Function;
		}
		if (!Matches)
			continue;
		SharedDecodedVertices = It->Decoded;
		DecodedStreamCache.splice(DecodedStreamCache.begin(), DecodedStreamCache, It);
		return true;
	}
	return false;
}

void FD3D11RenderInterface::CacheDecodedStreams()
{
	size_t Bytes = sizeof(FDecodedStreamEntry) + DecodedVertices.capacity() * sizeof(FDecodedVertex) +
		CachedStreamSources.size() * sizeof(FVertexStream*) + CachedStreamRevisions.size() * sizeof(INT) +
		Streams.size() * sizeof(FStreamData);
	for (const FStreamData& Stream : Streams)
		Bytes += Stream.Bytes.size();
	if (Bytes > MaxDecodedStreamBytes)
		return;
	while (DecodedStreamCache.size() >= MaxDecodedStreamEntries || DecodedStreamBytes > MaxDecodedStreamBytes - Bytes)
	{
		auto It = DecodedStreamCache.end();
		while (It != DecodedStreamCache.begin())
			if ((--It)->Decoded.use_count() == 1)
				break;
		if (It->Decoded.use_count() != 1)
			return;
		DecodedStreamBytes -= It->Bytes;
		DecodedStreamCache.erase(It);
	}
	SharedDecodedVertices = std::make_shared<const std::vector<FDecodedVertex>>(std::move(DecodedVertices));
	DecodedStreamCache.push_front({CurrentVertexShaderEnum, CachedStreamSources, CachedStreamRevisions, Streams,
		SharedDecodedVertices, Bytes});
	DecodedStreamBytes += Bytes;
}

void FD3D11RenderInterface::ReadStreams(const FMatrix& Transform, INT& FirstVertex)
{
	FirstVertex = Frame.Vertices.size();
	INT NumVertices = 0;
	for (const FStreamData& Stream : Streams)
		if (Stream.Stride)
			NumVertices = Max(NumVertices, (INT)Stream.Bytes.size() / Stream.Stride);
	FMatrix Identity = FMatrix::Identity;
	const bool IdentityTexture = Material.TextureTransform == Identity;
	const bool IdentityTexture2 = Material.Texture2Transform == Identity;
	const bool IdentityMask = Material.MaskTextureTransform == Identity;
	const bool IdentityCombiner = Material.CombinerTextureTransform == Identity;
	const bool IdentitySpecular = Material.SpecularTextureTransform == Identity;
	const bool IdentitySelfIllumination = Material.SelfIlluminationTextureTransform == Identity;
	const bool IdentitySpecularMask = Material.SpecularMaskTextureTransform == Identity;
	const bool IdentityOpacity = Material.OpacityTextureTransform == Identity;
	const FMatrix SingleProjector = Material.SingleProjectorMatrix * Material.TextureTransform;
	const FMatrix SingleProjector2 = Material.SingleProjectorMatrix * Material.Texture2Transform;
	FMatrix ProjectorFacingMatrix = FMatrix::Identity;
	FMatrix ProjectorNormalMatrix = FMatrix::Identity;
	if (Material.SingleProjectorFadeBackfaces)
	{
		FMatrix Camera = State.Camera;
		FMatrix CameraToProjector = Camera.Inverse() * Material.SingleProjectorMatrix;
		const FCoords Basis = CameraToProjector.Coords();
		const FVector Axes[] = {Basis.XAxis.SafeNormal(), Basis.YAxis.SafeNormal(), -Basis.ZAxis.SafeNormal()};
		for (INT Axis = 0; Axis < 3; ++Axis)
		{
			ProjectorFacingMatrix.M[0][Axis] = Axes[Axis].X;
			ProjectorFacingMatrix.M[1][Axis] = Axes[Axis].Y;
			ProjectorFacingMatrix.M[2][Axis] = Axes[Axis].Z;
		}
		FMatrix LocalToCamera = State.Local * State.Camera;
		ProjectorNormalMatrix = LocalToCamera.Inverse().Transpose();
	}
	const bool NeedsDepth = State.DistanceFogEnabled || ReadsScene(Material.ShaderType);
	const bool UseProjectedFogDepth = State.Projection.M[2][3] == 1.f;
	const FMatrix FogTransform = NeedsDepth && !UseProjectedFogDepth ? State.Local * State.Camera : FMatrix::Identity;
	FMatrix ProjectorTransforms[3] = {Material.Texture2Transform, Material.MaskTextureTransform, Material.ProjectedTextureTransform};
	if (Material.ShaderType == 90)
		for (INT Index = 0; Index < 3; ++Index)
			if (Material.ProjectorEntries[Index])
				ProjectorTransforms[Index] = Material.ProjectorEntries[Index]->Matrix * ProjectorTransforms[Index];
	const bool HasEnvironment = Material.TextureEnvMap >= 0 || Material.Texture2EnvMap >= 0 || Material.CombinerEnvMap >= 0 || Material.MaskEnvMap >= 0 || Material.SpecularEnvMap >= 0 ||
		Material.SelfIllumEnvMap >= 0 || Material.SpecularMaskEnvMap >= 0;
	const bool ReflectionCoordinates = Material.TextureEnvMap == EM_WorldSpace || Material.TextureEnvMap == EM_CameraSpace || Material.TextureEnvMap == EM_ProjectSpace ||
		Material.Texture2EnvMap == EM_WorldSpace || Material.Texture2EnvMap == EM_CameraSpace || Material.Texture2EnvMap == EM_ProjectSpace ||
		Material.CombinerEnvMap == EM_WorldSpace || Material.CombinerEnvMap == EM_CameraSpace || Material.CombinerEnvMap == EM_ProjectSpace ||
		Material.MaskEnvMap == EM_WorldSpace || Material.MaskEnvMap == EM_CameraSpace || Material.MaskEnvMap == EM_ProjectSpace ||
		Material.SpecularEnvMap == EM_WorldSpace || Material.SpecularEnvMap == EM_CameraSpace || Material.SpecularEnvMap == EM_ProjectSpace ||
		Material.SelfIllumEnvMap == EM_WorldSpace || Material.SelfIllumEnvMap == EM_CameraSpace || Material.SelfIllumEnvMap == EM_ProjectSpace ||
		Material.SpecularMaskEnvMap == EM_WorldSpace || Material.SpecularMaskEnvMap == EM_CameraSpace || Material.SpecularMaskEnvMap == EM_ProjectSpace;
	const FMatrix CameraTransform = HasEnvironment ? State.Local * State.Camera : FMatrix::Identity;
	const FMatrix CameraNormalTransform = CameraTransform;
	const bool NeedsWorldPosition = ReflectionCoordinates || (State.UseDynamicLighting && !(Material.MaterialFlags & DMF_Unlit)) || Material.SingleProjector ||
		Material.ShaderType == 90 || Material.TerrainWorldCoordinates != 0 || Material.TextureWorldPosition || Material.Texture2WorldPosition || Material.CombinerWorldPosition ||
		Material.MaskWorldPosition || Material.SpecularWorldPosition || Material.SelfIlluminationWorldPosition ||
		Material.SpecularMaskWorldPosition || Material.OpacityWorldPosition;
	const bool NeedsWorldNormal = HasEnvironment || (State.UseDynamicLighting && !(Material.MaterialFlags & DMF_Unlit)) || Material.SingleProjector || Material.ShaderType == 90;
	auto TransformTexture = [](const FMatrix& Matrix, bool IsIdentity, FLOAT InU, FLOAT InV, FLOAT* OutputUV)
	{
		if (IsIdentity)
		{
			OutputUV[0] = InU;
			OutputUV[1] = InV;
			return;
		}
		const FVector Transformed = Matrix.TransformFVector(FVector(InU, InV, 1.f));
		OutputUV[0] = Transformed.X;
		OutputUV[1] = Transformed.Y;
	};
	const FDecodedVertex* CurrentVertex = nullptr;
	auto TransformWorldTexture = [&](const FMatrix& Matrix, bool IsIdentity, INT Source, const FVector& WorldPosition, FLOAT InU, FLOAT InV, FLOAT* OutputUV)
	{
		if (Source == 2)
			TransformTexture(Matrix, IsIdentity, CurrentVertex->LightmapU, CurrentVertex->LightmapV, OutputUV);
		else if (Source == 3)
			TransformTexture(Matrix, IsIdentity, CurrentVertex->U3, CurrentVertex->V3, OutputUV);
		else if (Source)
		{
			const FPlane Transformed = Matrix.TransformFPlane(FPlane(WorldPosition, 1.f));
			OutputUV[0] = Transformed.X;
			OutputUV[1] = Transformed.Y;
		}
		else
			TransformTexture(Matrix, IsIdentity, InU, InV, OutputUV);
	};
	const bool Cacheable = NumVertices > 0 && CanCacheDecodedStreams();
	if (!DecodedVerticesValid && !(Cacheable && RestoreDecodedStreams()))
	{
		DecodedVertices.clear();
		DecodedVertices.resize(NumVertices);
		++DecodedStreamRebuilds;
		for (INT Vertex = 0; Vertex < NumVertices; ++Vertex)
		{
			FDecodedVertex& Decoded = DecodedVertices[Vertex];
			for (const FStreamData& Stream : Streams)
			{
				if (!Stream.Stride || Vertex >= (INT)Stream.Bytes.size() / Stream.Stride)
					continue;
				const BYTE* Source = Stream.Bytes.data() + Vertex * Stream.Stride;
				for (INT ComponentIndex = 0; ComponentIndex < Stream.Components; ++ComponentIndex)
				{
					const FVertexComponent& Component = Stream.Layout[ComponentIndex];
					FLOAT Values[4] = {0.f, 0.f, 0.f, 1.f};
					if ((Component.Function == FVF_Diffuse || Component.Function == FVF_Specular) && Component.Type == CT_Color)
					{
						if (Component.Function == FVF_Diffuse)
							memcpy(&Decoded.Color, Source, sizeof(Decoded.Color));
						else
							memcpy(&Decoded.Specular, Source, sizeof(Decoded.Specular));
						Source += sizeof(Decoded.Color);
						continue;
					}
					ReadFloats(Component, Source, Values);
					if (Component.Function == FVF_Position)
					{
						Decoded.Position.X = Values[0];
						Decoded.Position.Y = Values[1];
						Decoded.Position.Z = Values[2];
					}
					else if (Component.Function == FVF_TexCoord0)
					{
						Decoded.U = Values[0];
						Decoded.V = Values[1];
						Decoded.ProjectedW = Component.Type == CT_Float3 || Component.Type == CT_Float4 ? Values[2] : 1.f;
					}
					else if (Component.Function == FVF_Normal)
					{
						Decoded.Normal = FVector(Values[0], Values[1], Values[2]);
					}
					else if (Component.Function == FVF_TexCoord1)
					{
						Decoded.LightmapU = Values[0];
						Decoded.LightmapV = Values[1];
					}
					else if (Component.Function == FVF_TexCoord2)
					{
						Decoded.U3 = Values[0];
						Decoded.V3 = Values[1];
					}
					else if (Component.Function == FVF_Diffuse)
					{
						Decoded.Color = FColor(FPlane(Values[0], Values[1], Values[2], Values[3])).DWColor();
					}
					else if (Component.Function == FVF_Specular)
					{
						Decoded.Specular = FColor(FPlane(Values[0], Values[1], Values[2], Values[3])).DWColor();
					}
					INT Size = 0;
					switch (Component.Type)
					{
					case CT_Float1: Size = 4; break;
					case CT_Float2: Size = 8; break;
					case CT_Float3: Size = 12; break;
					case CT_Float4: Size = 16; break;
					case CT_PByte1: Size = 1; break;
					case CT_PByte2: Size = 2; break;
					case CT_PByte3: Size = 3; break;
					case CT_PByte4: Size = 4; break;
					case CT_NormShort1: case CT_Short1: Size = 2; break;
					case CT_NormShort2: case CT_Short2: Size = 4; break;
					case CT_NormShort3: case CT_Short3: Size = 6; break;
					case CT_NormShort4: case CT_Short4: Size = 8; break;
					case CT_Color: case CT_RGBA4: case CT_NormPacked3: Size = 4; break;
					}
					Source += Size;
				}
			}
		}
		if (Cacheable)
			CacheDecodedStreams();
	}
	DecodedVerticesValid = true;
	const FDecodedVertex* VertexData = SharedDecodedVertices ? SharedDecodedVertices->data() : DecodedVertices.data();
	for (INT Vertex = 0; Vertex < NumVertices; ++Vertex)
	{
		const FDecodedVertex& Decoded = VertexData[Vertex];
		CurrentVertex = &Decoded;
		const FVector& Position = Decoded.Position;
		const FVector& Normal = Decoded.Normal;
		const FLOAT U = Decoded.U, V = Decoded.V;
		const FLOAT ProjectedU = Decoded.U, ProjectedV = Decoded.V, ProjectedW = Decoded.ProjectedW;
		const FLOAT LightmapU = Decoded.LightmapU, LightmapV = Decoded.LightmapV;
		uint32_t Color = Decoded.Color;
		uint32_t Specular = Decoded.Specular;
		if (Material.ParticleUseTFactor == 1)
			Color = 0xffffffffU;
		const FVector WorldPosition = NeedsWorldPosition ? State.Local.TransformFVector(Position) : FVector(0.f, 0.f, 0.f);
		const FVector WorldNormal = NeedsWorldNormal ? State.Local.TransformNormal(Normal).SafeNormal() : FVector(0.f, 0.f, 0.f);
		if (State.UseDynamicLighting && !(Material.MaterialFlags & DMF_Unlit))
		{
			FVector Lighting(State.Ambient.R / 255.f, State.Ambient.G / 255.f, State.Ambient.B / 255.f);
			for (INT LightIndex = 0; LightIndex < State.NumLights; ++LightIndex)
			{
				const FD3D11Light& LightState = State.Lights[LightIndex];
				FDynamicLight* Light = LightState.Light;
				if (!Light)
					continue;
				const FLOAT Intensity = LightState.Directional ? Max(0.f, -(LightState.Direction | WorldNormal))
					: Light->SampleIntensity(WorldPosition, WorldNormal);
				Lighting += Light->Color * (Light->Alpha * LightState.Scale * Intensity);
			}
			const FColor VertexColor = (State.UseStaticLighting || (CurrentVertexShaderEnum & VS_StaticMeshVertexColor))
				? *(const FColor*)&Specular : FColor(255, 255, 255, 255);
			Lighting.X *= VertexColor.R / 255.f;
			Lighting.Y *= VertexColor.G / 255.f;
			Lighting.Z *= VertexColor.B / 255.f;
			if (State.UseStaticLighting)
			{
				const FColor EmissiveColor = *(const FColor*)&Color;
				Lighting.X += EmissiveColor.R / 255.f;
				Lighting.Y += EmissiveColor.G / 255.f;
				Lighting.Z += EmissiveColor.B / 255.f;
			}
			Color = FColor(FPlane(Clamp(Lighting.X, 0.f, 1.f), Clamp(Lighting.Y, 0.f, 1.f), Clamp(Lighting.Z, 0.f, 1.f), VertexColor.A / 255.f)).DWColor();
		}
		FPlane Projected = Transform.TransformFPlane(FPlane(Position, 1.f));
		FD3D11Vertex Output{};
		Output.Position[0] = Projected.X + State.OffsetX * 2.f / Max(1, State.ViewportWidth);
		Output.Position[1] = Projected.Y + State.OffsetY * 2.f / Max(1, State.ViewportHeight);
		Output.Position[2] = Projected.Z;
		Output.Position[3] = Projected.W;
		Output.FogDepth = NeedsDepth ? (UseProjectedFogDepth ? Projected.W : FogTransform.TransformFVector(Position).Z) : 0.f;
		Output.Color = Color;
		auto ProjectedStreamUV = [&](const FMatrix& Matrix, FLOAT* OutputUV)
		{
			const FPlane ProjectedUV = Matrix.TransformFPlane(FPlane(ProjectedU, ProjectedV, ProjectedW, 1.f));
			const FLOAT InvW = Abs(ProjectedUV.Z) > 0.000001f ? 1.f / ProjectedUV.Z : 1.f;
			OutputUV[0] = ProjectedUV.X * InvW;
			OutputUV[1] = ProjectedUV.Y * InvW;
		};
		if (Material.SingleProjector && !Material.SingleProjectorHasBase)
		{
			const FPlane ProjectedUV = SingleProjector.TransformFPlane(FPlane(WorldPosition, 1.f));
			const FLOAT InvW = Material.SingleProjectorPerspective && Abs(ProjectedUV.Z) > 0.000001f ? 1.f / ProjectedUV.Z : 1.f;
			Output.UV[0] = ProjectedUV.X * InvW;
			Output.UV[1] = ProjectedUV.Y * InvW;
		}
		else if (Material.SingleProjectorStatic && !Material.SingleProjectorHasBase)
			ProjectedStreamUV(Material.TextureTransform, Output.UV);
		else
		{
			const FLOAT BaseU = Material.SingleProjectorStatic && Material.SingleProjectorHasBase ? LightmapU : U;
			const FLOAT BaseV = Material.SingleProjectorStatic && Material.SingleProjectorHasBase ? LightmapV : V;
			TransformWorldTexture(Material.TextureTransform, IdentityTexture, Material.TextureWorldPosition, WorldPosition, BaseU, BaseV, Output.UV);
		}
		if (Material.ShaderType == 90)
		{
			for (INT Index = 0; Index < 3; ++Index)
			{
				FProjectorRenderInfo* Entry = Material.ProjectorEntries[Index];
				const FMatrix& Modifier = Index == 0 ? Material.Texture2Transform : Index == 1 ? Material.MaskTextureTransform : Material.ProjectedTextureTransform;
				FPlane ProjectedUV(0.f, 0.f, 0.f, 1.f);
				if (Entry)
				{
					ProjectedUV = ProjectorTransforms[Index].TransformFPlane(FPlane(WorldPosition, 1.f));
				}
				else
					ProjectedUV = Modifier.TransformFPlane(FPlane(U, V, 0.f, 1.f));
				const FLOAT InvW = Abs(ProjectedUV.Z) > 0.000001f ? 1.f / ProjectedUV.Z : 1.f;
				FLOAT* OutputUV = Index == 0 ? Output.UV2 : Index == 1 ? Output.UV3 : Output.UV4;
				OutputUV[0] = ProjectedUV.X * InvW;
				OutputUV[1] = ProjectedUV.Y * InvW;
				if (Entry && Entry->Projector)
				{
					AProjector* Projector = Entry->Projector;
					const FVector Direction = FVector(Entry->FrustumPlanes[0]).SafeNormal();
					const FLOAT Distance = (WorldPosition - Projector->Location) | Direction;
					const FLOAT MaxDistance = Max(0.1f, Projector->MaxTraceDistance * Projector->DistanceAttenScale);
					// The more a surface faces the projector the stronger, nothing behind the projector.
					FLOAT Attenuation = Distance > 0.f ? Clamp(1.f - Distance / MaxDistance, 0.f, 1.f) : 0.f;
					Attenuation *= Clamp(Max(-(WorldNormal | Direction), Projector->bProjectOnBackfaces ? 1.f : 0.f), 0.f, 1.f);
					if (Entry->Expires > 0.0)
						Attenuation *= Clamp<FLOAT>(Entry->Expires - Entry->LastRenderTime, 0.f, 1.f);
					Output.ProjectorAttenuation[Index] = Attenuation;
				}
			}
		}
		else
		{
			if (Material.SingleProjector && Material.SingleProjectorHasBase)
			{
				const FPlane ProjectedUV = SingleProjector2.TransformFPlane(FPlane(WorldPosition, 1.f));
				const FLOAT InvW = Material.SingleProjectorPerspective && Abs(ProjectedUV.Z) > 0.000001f ? 1.f / ProjectedUV.Z : 1.f;
				Output.UV2[0] = ProjectedUV.X * InvW;
				Output.UV2[1] = ProjectedUV.Y * InvW;
			}
			else if (Material.SingleProjectorStatic && Material.SingleProjectorHasBase)
				ProjectedStreamUV(Material.Texture2Transform, Output.UV2);
			else if (Material.MaterialFlags & DMF_DynamicProjectorModulate)
			{
				if (Material.Texture2)
				{
					const FVector UV = Material.SingleProjectorGradientMatrix.TransformFVector(WorldPosition);
					Output.UV2[0] = UV.X;
					Output.UV2[1] = UV.Y;
				}
				const FVector Facing = Material.SingleProjectorFadeBackfaces
					? FVector(ProjectorFacingMatrix.TransformNormal(FVector(ProjectorNormalMatrix.TransformNormal(Normal)).SafeNormal()))
					: FVector(0.f, 0.f, 1.f);
				Output.ProjectorAttenuation[0] = Facing.X;
				Output.ProjectorAttenuation[1] = Facing.Y;
				Output.ProjectorAttenuation[2] = Facing.Z;
			}
			else if (Material.MaterialFlags & DMF_ParticleSubdivisionBlend)
				TransformWorldTexture(Material.TextureTransform, IdentityTexture, 0, WorldPosition, LightmapU, LightmapV, Output.UV2);
			else
			{
				TransformWorldTexture(Material.Texture2Transform, IdentityTexture2, Material.Texture2WorldPosition, WorldPosition, U, V, Output.UV2);
			}
			TransformWorldTexture(Material.MaskTextureTransform, IdentityMask, Material.MaskWorldPosition, WorldPosition, U, V, Output.UV3);
			Output.UV4[0] = LightmapU;
			Output.UV4[1] = LightmapV;
		}
		TransformWorldTexture(Material.SpecularTextureTransform, IdentitySpecular, Material.SpecularWorldPosition, WorldPosition, U, V, Output.UV5);
		TransformWorldTexture(Material.SelfIlluminationTextureTransform, IdentitySelfIllumination, Material.SelfIlluminationWorldPosition, WorldPosition, U, V, Output.UV6);
		auto SphereMapUV = [&](const FMatrix& Matrix, FLOAT* OutputUV)
		{
			const FVector CameraNormal = CameraNormalTransform.TransformNormal(Normal).SafeNormal();
			const FVector Mapped = Matrix.TransformFVector(CameraNormal);
			OutputUV[0] = Mapped.X;
			OutputUV[1] = Mapped.Y;
		};
		auto EnvironmentUV = [&](INT Type, const FMatrix& Matrix, FLOAT* OutputUV)
		{
			if (Type == EM_WorldSpace || Type == EM_CameraSpace)
			{
				// Like D3D8 TexCamReflect.vsh, reflect the normalized eye vector.
				const FVector CameraPosition = CameraTransform.TransformFVector(Position).SafeNormal();
				const FVector CameraNormal = CameraNormalTransform.TransformNormal(Normal).SafeNormal();
				FVector Reflection = CameraPosition - CameraNormal * (2.f * (CameraPosition | CameraNormal));
				if (Type == EM_WorldSpace)
					Reflection = (State.Camera * Matrix).Transpose().TransformNormal(Reflection);
				else
					Reflection = Matrix.TransformFVector(Reflection);
				OutputUV[0] = Reflection.X;
				OutputUV[1] = Reflection.Y;
			}
			else if (Type == EM_ProjectSpace)
			{
				const FVector CameraPosition = CameraTransform.TransformFVector(Position);
				const FPlane Projected = (State.Projection * Matrix).TransformFPlane(FPlane(CameraPosition, 1.f));
				const FLOAT InvW = Abs(Projected.W) > 0.000001f ? 1.f / Projected.W : 1.f;
				OutputUV[0] = Projected.X * InvW;
				OutputUV[1] = Projected.Y * InvW;
			}
			else
				SphereMapUV(Matrix, OutputUV);
		};
		TransformWorldTexture(Material.SpecularMaskTextureTransform, IdentitySpecularMask, Material.SpecularMaskWorldPosition, WorldPosition, U, V, Output.UV7);
		if (Material.TextureEnvMap >= 0)
			EnvironmentUV(Material.TextureEnvMap, Material.TextureTransform, Output.UV);
		if (Material.Texture2EnvMap >= 0)
			EnvironmentUV(Material.Texture2EnvMap, Material.Texture2Transform, Output.UV2);
		if (Material.CombinerTexture)
			TransformWorldTexture(Material.CombinerTextureTransform, IdentityCombiner, Material.CombinerWorldPosition, WorldPosition, U, V, Output.UV9);
		if (Material.CombinerEnvMap >= 0)
			EnvironmentUV(Material.CombinerEnvMap, Material.CombinerTextureTransform, Output.UV9);
		if (Material.MaskEnvMap >= 0)
			EnvironmentUV(Material.MaskEnvMap, Material.MaskTextureTransform, Output.UV3);
		if (Material.SpecularEnvMap >= 0)
		{
			EnvironmentUV(Material.SpecularEnvMap, Material.SpecularTextureTransform, Output.UV5);
			if (Material.ReflectionCubeTexture && (Material.SpecularEnvMap == EM_WorldSpace || Material.SpecularEnvMap == EM_CameraSpace))
			{
				const FVector CameraPosition = CameraTransform.TransformFVector(Position).SafeNormal();
				const FVector CameraNormal = CameraNormalTransform.TransformNormal(Normal).SafeNormal();
				FVector Reflection = CameraPosition - CameraNormal * (2.f * (CameraPosition | CameraNormal));
				if (Material.SpecularEnvMap == EM_WorldSpace)
					Reflection = (State.Camera * Material.SpecularTextureTransform).Transpose().TransformNormal(Reflection);
				else
					Reflection = Material.SpecularTextureTransform.TransformNormal(Reflection);
				Output.ReflectionDirection[0] = Reflection.X;
				Output.ReflectionDirection[1] = Reflection.Y;
				Output.ReflectionDirection[2] = Reflection.Z;
			}
		}
		if (Material.SelfIllumEnvMap >= 0)
			EnvironmentUV(Material.SelfIllumEnvMap, Material.SelfIlluminationTextureTransform, Output.UV6);
		if (Material.SpecularMaskEnvMap >= 0)
			EnvironmentUV(Material.SpecularMaskEnvMap, Material.SpecularMaskTextureTransform, Output.UV7);
		TransformWorldTexture(Material.OpacityTextureTransform, IdentityOpacity, Material.OpacityWorldPosition, WorldPosition,
			Material.SingleProjectorStatic ? LightmapU : U, Material.SingleProjectorStatic ? LightmapV : V, Output.UV8);
		if (Material.TerrainLayerCount)
		{
			FLOAT* TerrainUVs[8] = {Output.UV, Output.UV2, Output.UV3, Output.UV4, Output.UV5, Output.UV6, Output.UV7, Output.UV8};
			for (INT Slot = 0; Slot < 8; ++Slot)
			{
				if (!Material.TerrainTextures[Slot])
					continue;
				if (Material.TerrainWorldCoordinates & (1 << Slot))
				{
					const FPlane Coordinates = Material.TerrainTransforms[Slot].TransformFPlane(FPlane(WorldPosition, 1.f));
					TerrainUVs[Slot][0] = Coordinates.X;
					TerrainUVs[Slot][1] = Coordinates.Y;
				}
				else
				{
					TerrainUVs[Slot][0] = U;
					TerrainUVs[Slot][1] = V;
				}
			}
		}
		Frame.Vertices.push_back(Output);
	}
}

// For the passes that need the camera of the scene.
void FD3D11RenderInterface::AddToView(FD3D11DrawCall& Call)
{
	if (CurrentTarget || Call.Layer != 0 || Call.Topology != 0 || State.Projection.M[2][3] == 0.f)
		return;
	const auto IsCurrent = [this](const FD3D11View& View)
	{
		return View.Viewport[0] == State.ViewportX && View.Viewport[1] == State.ViewportY &&
			View.Viewport[2] == State.ViewportWidth && View.Viewport[3] == State.ViewportHeight &&
			!memcmp(View.Projection, State.Projection.M, sizeof(View.Projection)) && !memcmp(View.WorldToCamera, State.Camera.M, sizeof(View.WorldToCamera));
	};
	INT Index = Frame.Views.size() - 1;
	while (Index >= 0 && !IsCurrent(Frame.Views[Index]))
		--Index;
	if (Index < 0)
	{
		FD3D11View View;
		memcpy(View.Projection, State.Projection.M, sizeof(View.Projection));
		memcpy(View.WorldToCamera, State.Camera.M, sizeof(View.WorldToCamera));
		View.Viewport[0] = State.ViewportX;
		View.Viewport[1] = State.ViewportY;
		View.Viewport[2] = State.ViewportWidth;
		View.Viewport[3] = State.ViewportHeight;
		Index = Frame.Views.size();
		Frame.Views.push_back(View);
	}
	Call.View = Index;
	const bool Solid = Call.DepthWrite && Call.ColorWriteEnable && (Call.BlendMode == FB_Overwrite || Call.BlendMode == FB_AlphaBlend);
	if (Solid)
		Frame.Views[Index].Indices += Call.IndexCount;
	const bool Lit = (State.UseDynamicLighting || State.UseStaticLighting || State.LightmapTexture) && !(Material.MaterialFlags & DMF_Unlit);
	Call.Occluded = Lit && (Solid || Call.ShaderType == 101);
}

void FD3D11RenderInterface::DrawPrimitive(EPrimitiveType PrimitiveType, INT FirstIndex, INT NumPrimitives, INT MinIndex, INT MaxIndex)
{
	if (NumPrimitives <= 0 || Material.Invalid)
		return;
	DrawLargeFrame();
	INT FirstVertex = 0;
	FMatrix Transform = State.Local * State.Camera * State.Projection;
	if (!CurrentTarget && !Material.ScreenEffect && State.Projection.M[2][3] != 0.f && State.ViewportWidth > 0 && State.ViewportHeight > 0)
		for (INT Row = 0; Row < 4; ++Row)
		{
			Transform.M[Row][0] += Transform.M[Row][3] * 2.f * Frame.Jitter[0] / State.ViewportWidth;
			Transform.M[Row][1] -= Transform.M[Row][3] * 2.f * Frame.Jitter[1] / State.ViewportHeight;
		}
	ReadStreams(Transform, FirstVertex);
	FD3D11DrawCall Call;
	if (!CurrentTarget && !OpenHits.empty())
		Call.Hit = OpenHits.back();
	Call.Texture = Material.Texture;
	Call.Texture2 = (Material.MaterialFlags & DMF_ParticleSubdivisionBlend) ? Material.Texture : Material.Texture2;
	Call.MaskTexture = Material.MaskTexture;
	Call.LightmapTexture = Material.ShaderType == 90 ? Material.ProjectedTexture : ((Material.MaterialFlags & DMF_Unlit) ? nullptr : State.LightmapTexture);
	Call.SpecularTexture = Material.SpecularTexture;
	Call.SelfIlluminationTexture = Material.SelfIlluminationTexture;
	Call.SpecularMaskTexture = Material.SpecularMaskTexture;
	Call.OpacityTexture = Material.OpacityTexture;
	Call.ReflectionCubeTexture = Material.ReflectionCubeTexture;
	Call.CombinerTexture = Material.CombinerTexture;
	// Pixel shaders of the game read black from a texture a material leaves out, white would add light.
	if (Material.ShaderType >= PS_SkinShader && Material.ShaderType < PS_MAX && Device)
	{
		if (!Call.SpecularTexture)
			Call.SpecularTexture = Device->GetContext()->GetBlackTexture();
		if (!Call.SelfIlluminationTexture)
			Call.SelfIlluminationTexture = Device->GetContext()->GetBlackTexture();
	}
	for (INT Step = 0; Step < MAX_COMBINER_STEPS; ++Step)
		Call.CombinerSteps[Step] = Material.CombinerSteps[Step];
	if (Material.TerrainLayerCount)
	{
		const FD3D11Texture* FD3D11DrawCall::* TerrainBindings[8] = {
			&FD3D11DrawCall::Texture, &FD3D11DrawCall::Texture2, &FD3D11DrawCall::MaskTexture, &FD3D11DrawCall::LightmapTexture,
			&FD3D11DrawCall::SpecularTexture, &FD3D11DrawCall::SelfIlluminationTexture, &FD3D11DrawCall::SpecularMaskTexture, &FD3D11DrawCall::OpacityTexture};
		for (INT Slot = 0; Slot < 8; ++Slot)
			Call.*TerrainBindings[Slot] = Material.TerrainTextures[Slot];
	}
	Call.OpacityScale = Material.OpacityScale;
	Call.OpacityShifted = Material.OpacityShifted;
	Call.Movie = Material.Movie;
	Call.DistortionAmount = Material.DistortionAmount;
	Call.DetailEnabled = Material.DetailEnabled;
	if (Material.SurfaceDetail && !FSkySceneNode::bDrawing && (State.UseStaticLighting || State.UseDynamicLighting || State.LightmapTexture) && State.Projection.M[2][3] != 0.f)
	{
		Call.Texture2 = Material.SurfaceDetail;
		Call.DetailEnabled = 1;
	}
	Call.MaterialFlags = Material.MaterialFlags;
	if (Material.PlainBitmap && !State.UseDynamicLighting && !State.UseStaticLighting)
		Call.MaterialFlags |= DMF_IgnoreVertexColor;
	else if ((Material.PlainBitmap || Material.WrappedBitmap) && State.LightingModulate2X &&
		(State.UseDynamicLighting || State.UseStaticLighting) && !State.LightmapTexture)
		Call.MaterialFlags |= DMF_DiffuseLighting2X;
	else if ((Material.MaterialFlags & DMF_Combiner) && !(Material.MaterialFlags & DMF_CombinerLit))
	{
		if (!State.UseDynamicLighting && !State.UseStaticLighting)
			Call.MaterialFlags |= DMF_IgnoreVertexColor;
		else if (State.LightingModulate2X)
			Call.MaterialFlags |= DMF_DiffuseLighting2X;
	}
	Call.Specularity = Material.Specularity;
	Call.TerrainLayerCount = Material.TerrainLayerCount;
	Call.LightmapScale = Material.TerrainLayerCount ? (Material.ShaderType == 101 && (State.UseStaticLighting || State.UseDynamicLighting) ? 2.f : 1.f)
		: State.LightingModulate2X && !State.UseStaticLighting ? 2.f : 1.f;
	Call.LightingOnly = State.LightingOnly;
	Call.ShaderType = Material.ShaderType;
	Call.ProjectionCount = Material.ProjectionCount;
	Call.ProjectorMode = Material.ProjectorMode;
	Call.ShaderColor[0] = Material.ShaderColor.R / 255.f;
	Call.ShaderColor[1] = Material.ShaderColor.G / 255.f;
	Call.ShaderColor[2] = Material.ShaderColor.B / 255.f;
	Call.ShaderColor[3] = Material.ShaderColor.A / 255.f;
	if (Material.ScreenEffect)
		std::copy(Material.EffectValues, Material.EffectValues + 4, Call.ShaderColor);
	Call.CombineOperation = Material.CombineOperation;
	Call.AlphaOperation = Material.AlphaOperation;
	Call.InvertMask = Material.InvertMask;
	Call.ModulateScale = Material.ModulateScale;
	Call.FirstVertex = FirstVertex;
	Call.FirstIndex = Frame.Indices.size();
	const bool EffectiveTwoSided = Material.HasFinalBlend ? Material.TwoSided != 0 :
		Material.HasOptimizedShader ? Material.OptimizedShaderTwoSided != 0 : Material.TwoSided != 0;
	Call.CullMode = EffectiveTwoSided ? CM_None : State.CullMode;
	Call.DepthBias = State.ZBias;
	Call.BlendMode = Material.BlendMode;
	Call.ColorWriteEnable = Material.ColorWriteEnable;
	// The alpha of the scene tells what glows.
	if (!CurrentTarget && !Material.Emissive && Call.ColorWriteEnable == 1)
		Call.ColorWriteEnable = 2;
	Call.DepthTest = Material.ZTest;
	Call.DepthWrite = Material.ZWrite;
	Call.AlphaTest = Material.AlphaTest;
	Call.AlphaRef = Material.AlphaRef;
	// As with the texture factor of Direct3D 8, only a material that asks for a color takes it.
	const FColor GlobalColor = Material.UsesGlobalColor ? State.GlobalColor : FColor(255, 255, 255, 255);
	Call.Tint[0] = (GlobalColor.R * Material.MaterialColor.R / 255) / 255.f;
	Call.Tint[1] = (GlobalColor.G * Material.MaterialColor.G / 255) / 255.f;
	Call.Tint[2] = (GlobalColor.B * Material.MaterialColor.B / 255) / 255.f;
	Call.Tint[3] = (GlobalColor.A * Material.MaterialColor.A / 255) / 255.f;
	Call.FogEnabled = State.DistanceFogEnabled && !ReadsScene(Material.ShaderType);
	Call.FogStart = State.DistanceFogStart;
	Call.FogEnd = State.DistanceFogEnd;
	const FColor FogColor = Material.OverrideFogColor ? Material.OverriddenFogColor : State.DistanceFogColor;
	Call.FogColor = FogColor.R | (FogColor.G << 8) | (FogColor.B << 16);
	if (Material.ParticleUseTFactor == 0)
		for (INT Index = 0; Index < 4; ++Index)
			Call.Tint[Index] = 1.f;
	Call.Viewport[0] = State.ViewportX;
	Call.Viewport[1] = State.ViewportY;
	Call.Viewport[2] = State.ViewportWidth;
	Call.Viewport[3] = State.ViewportHeight;
	Call.Layer = State.Projection.M[2][3] == 0.f && !(Call.BlendMode == FB_Invisible && Call.DepthWrite) && !Material.ScreenEffect ? 1 : 0;
	Call.StencilTest = State.Stencil.Test;
	Call.StencilCompare = D3D11CompareOp(State.Stencil.Compare);
	Call.StencilFail = D3D11StencilOp(State.Stencil.FailOp);
	Call.StencilDepthFail = D3D11StencilOp(State.Stencil.ZFailOp);
	Call.StencilPass = D3D11StencilOp(State.Stencil.PassOp);
	Call.StencilReference = State.Stencil.Reference;
	Call.StencilCompareMask = State.Stencil.Mask;
	Call.StencilWriteMask = State.Stencil.WriteMask;
	const BYTE* Data = Indices.data();
	const INT VertexBase = BaseVertex + FirstVertex;
	switch (PrimitiveType)
	{
	case PT_TriangleList:
		AppendIndices(Data, FirstIndex, NumPrimitives * 3, IndexSize, VertexBase);
		break;
	case PT_TriangleStrip:
		Frame.Indices.resize(Call.FirstIndex + NumPrimitives * 3);
		for (INT Index = 0; Index < NumPrimitives; ++Index)
		{
			const INT A = IndexAt(Data, FirstIndex + Index, IndexSize);
			const INT B = IndexAt(Data, FirstIndex + Index + 1, IndexSize);
			const INT C = IndexAt(Data, FirstIndex + Index + 2, IndexSize);
			uint32_t* Output = Frame.Indices.data() + Call.FirstIndex + Index * 3;
			Output[0] = VertexBase + A;
			Output[1] = VertexBase + (Index & 1 ? C : B);
			Output[2] = VertexBase + (Index & 1 ? B : C);
		}
		break;
	case PT_TriangleFan:
		Frame.Indices.resize(Call.FirstIndex + NumPrimitives * 3);
		for (INT Index = 0; Index < NumPrimitives; ++Index)
		{
			uint32_t* Output = Frame.Indices.data() + Call.FirstIndex + Index * 3;
			Output[0] = VertexBase + IndexAt(Data, FirstIndex, IndexSize);
			Output[1] = VertexBase + IndexAt(Data, FirstIndex + Index + 1, IndexSize);
			Output[2] = VertexBase + IndexAt(Data, FirstIndex + Index + 2, IndexSize);
		}
		break;
	case PT_QuadList:
		Frame.Indices.resize(Call.FirstIndex + NumPrimitives * 6);
		for (INT Index = 0; Index < NumPrimitives; ++Index)
		{
			const INT A = IndexAt(Data, FirstIndex + Index * 4, IndexSize);
			const INT B = IndexAt(Data, FirstIndex + Index * 4 + 1, IndexSize);
			const INT C = IndexAt(Data, FirstIndex + Index * 4 + 2, IndexSize);
			const INT D = IndexAt(Data, FirstIndex + Index * 4 + 3, IndexSize);
			uint32_t* Output = Frame.Indices.data() + Call.FirstIndex + Index * 6;
			Output[0] = VertexBase + A;
			Output[1] = VertexBase + B;
			Output[2] = VertexBase + C;
			Output[3] = VertexBase + A;
			Output[4] = VertexBase + C;
			Output[5] = VertexBase + D;
		}
		break;
	case PT_LineList:
		Call.Topology = 1;
		AppendIndices(Data, FirstIndex, NumPrimitives * 2, IndexSize, VertexBase);
		break;
	case PT_LineStrip:
		Call.Topology = 1;
		AppendLineIndices(FirstIndex, NumPrimitives, VertexBase);
		break;
	default:
		return;
	}
	Call.IndexCount = Frame.Indices.size() - Call.FirstIndex;
	AddToView(Call);
	Call.VertexCount = Frame.Vertices.size() - FirstVertex;
	Call.StreamStart = FirstVertex;
	if (Call.View >= 0 && StreamCacheValid)
	{
		// The streams tell a mesh, the range of the indices one of its parts.
		const auto Mix = [](uint64_t Hash, uint64_t Value) { return (Hash ^ Value) * 0x9e3779b97f4a7c15ULL ^ (Hash >> 29); };
		Call.MotionKey = Mix(Mix(Mix(1, FirstIndex), NumPrimitives), CurrentVertexShaderEnum);
		for (FVertexStream* Stream : CachedStreamSources)
			Call.MotionKey = Mix(Call.MotionKey, (uint64_t)(size_t)Stream);
		for (INT Revision : CachedStreamRevisions)
			Call.MotionRevision = Mix(Call.MotionRevision, Revision);
		memcpy(Call.Local, State.Local.M, sizeof(Call.Local));
	}
	Call.FirstVertex = Call.IndexCount ? 0 : FirstVertex;
	Frame.DrawCalls.push_back(Call);
	// The distortion of sprites that lie on each other adds up. Each one has to see what the others did to the scene.
	constexpr INT QuadIndices = 6, MaxDistortedQuads = 32;
	const INT Quads = Call.IndexCount / QuadIndices;
	if (Call.ShaderType >= PS_Distortion && Call.ShaderType <= PS_SubtractiveDistortion && Call.Topology == 0 &&
		Quads > 1 && Quads <= MaxDistortedQuads && Call.IndexCount % QuadIndices == 0 && Call.VertexCount == Quads * 4u)
	{
		Frame.DrawCalls.back().IndexCount = QuadIndices;
		for (INT Quad = 1; Quad < Quads; ++Quad)
		{
			Frame.DrawCalls.push_back(Frame.DrawCalls.back());
			Frame.DrawCalls.back().FirstIndex += QuadIndices;
		}
	}
	if (RenderTrace::Active())
	{
		FRenderTraceDraw Trace;
		Trace.Material = TraceMaterialName.c_str();
		Trace.Texture = Call.Texture ? Call.Texture->DebugName.c_str() : "";
		Trace.Textures[0] = Call.Texture2 ? Call.Texture2->DebugName.c_str() : "";
		Trace.Textures[1] = Call.MaskTexture ? Call.MaskTexture->DebugName.c_str() : "";
		Trace.Textures[2] = Call.LightmapTexture ? Call.LightmapTexture->DebugName.c_str() : "";
		Trace.Textures[3] = Call.SpecularTexture ? Call.SpecularTexture->DebugName.c_str() : "";
		Trace.Textures[4] = Call.SelfIlluminationTexture ? Call.SelfIlluminationTexture->DebugName.c_str() : "";
		Trace.Textures[5] = Call.SpecularMaskTexture ? Call.SpecularMaskTexture->DebugName.c_str() : "";
		Trace.Textures[6] = Call.OpacityTexture ? Call.OpacityTexture->DebugName.c_str() : "";
		Trace.Textures[7] = Call.ReflectionCubeTexture ? Call.ReflectionCubeTexture->DebugName.c_str() : "";
		Trace.Transform = &Transform.M[0][0];
		Trace.Pass = Material.Pass;
		Trace.Primitive = PrimitiveType;
		Trace.Shader = Call.ShaderType < 0 ? 0 : Call.ShaderType;
		Trace.MaterialFlags = Call.MaterialFlags;
		Trace.Blend = Call.BlendMode;
		Trace.DepthTest = Call.DepthTest;
		Trace.DepthWrite = Call.DepthWrite;
		Trace.AlphaTest = Call.AlphaTest;
		Trace.AlphaRef = Call.AlphaRef;
		Trace.ColorWrite = Call.ColorWriteEnable == 1 || Call.ColorWriteEnable == 2;
		Trace.CullMode = Call.CullMode;
		Trace.StencilTest = Call.StencilTest;
		Trace.StencilCompare = Call.StencilCompare;
		Trace.StencilReference = Call.StencilReference;
		Trace.Layer = Call.Layer;
		Trace.CombineOperation = Call.CombineOperation;
		Trace.AlphaOperation = Call.AlphaOperation;
		Trace.ProjectionCount = Call.ProjectionCount;
		Trace.ProjectorMode = Call.ProjectorMode;
		Trace.LightmapScale = Call.LightmapScale;
		Trace.OpacityScale = Call.OpacityScale;
		Trace.DistortionAmount = Call.DistortionAmount;
		for (INT Index = 0; Index < 4; ++Index)
		{
			Trace.ShaderColor[Index] = Call.ShaderColor[Index];
			Trace.Tint[Index] = Call.Tint[Index];
			Trace.Viewport[Index] = INT(Call.Viewport[Index]);
		}
		Trace.FirstIndex = Call.FirstIndex;
		Trace.PrimitiveCount = NumPrimitives;
		Trace.IndexCount = Call.IndexCount;
		Trace.FirstVertex = FirstVertex;
		Trace.VertexCount = Call.VertexCount;
		RenderTrace::SourceRange(Trace, IndexSize != 0, FirstIndex,
			IndexSize ? BaseVertex + MinIndex : FirstIndex,
			D3D11TraceIndexCount(PrimitiveType, NumPrimitives),
			IndexSize ? MaxIndex - MinIndex + 1 : D3D11TraceIndexCount(PrimitiveType, NumPrimitives), 0, 0);
		if (Call.VertexCount)
			Trace.VerticesHash = RenderTrace::Hash(Frame.Vertices.data() + FirstVertex, Call.VertexCount * sizeof(FD3D11Vertex));
		if (Call.IndexCount)
		{
			Trace.IndicesHash = RenderTrace::Hash(Frame.Indices.data() + Call.FirstIndex, Call.IndexCount * sizeof(uint32_t));
			Trace.IndexMin = (std::numeric_limits<INT>::max)();
			Trace.IndexMax = -1;
			for (uint32_t Index = 0; Index < Call.IndexCount; ++Index)
			{
				const uint32_t Value = Frame.Indices[Call.FirstIndex + Index];
				Trace.IndexMin = Min(Trace.IndexMin, INT(Value));
				Trace.IndexMax = Max(Trace.IndexMax, INT(Value));
				if (Value < uint32_t(FirstVertex) || Value >= uint32_t(FirstVertex + Call.VertexCount))
					++Trace.IndexOutOfRange;
			}
		}
		if (!Indices.empty())
			Trace.SourceIndicesHash = RenderTrace::Hash(Indices.data(), Indices.size());
		static const INT SourceFactors[10] = {2, 9, 5, 2, 2, 1, 2, 1, 5, 10};
		static const INT DestinationFactors[10] = {1, 3, 6, 6, 2, 4, 4, 2, 2, 4};
		if (Call.BlendMode >= 0 && Call.BlendMode < 10)
		{
			Trace.SourceBlend = SourceFactors[Call.BlendMode];
			Trace.DestinationBlend = DestinationFactors[Call.BlendMode];
			Trace.BlendOperation = 1;
		}
		Trace.VertexShader = CurrentVertexShaderEnum;
		const INT DrawId = RenderTrace::Draw(Trace);
		for (size_t StreamIndex = 0; StreamIndex < Streams.size(); ++StreamIndex)
		{
			const FStreamData& Stream = Streams[StreamIndex];
			std::string Layout;
			for (INT Component = 0; Component < Stream.Components; ++Component)
			{
				char Entry[32];
				std::snprintf(Entry, sizeof(Entry), "%d:%d;", Stream.Layout[Component].Function, Stream.Layout[Component].Type);
				Layout += Entry;
			}
			RenderTrace::Stream(DrawId, INT(StreamIndex), Stream.Stride, Layout.c_str(), Stream.Bytes.data(), Stream.Bytes.size());
		}
	}
	if (Material.DetailMultiPass && Material.DetailPassTexture)
	{
		const FMaterialState SavedMaterial = Material;
		const FColor SavedGlobalColor = State.GlobalColor;
		const FD3D11Texture* SavedLightmap = State.LightmapTexture;
		Material = FMaterialState();
		Material.Texture = SavedMaterial.DetailPassTexture;
		Material.TextureTransform = SavedMaterial.DetailPassTransform;
		Material.TextureWorldPosition = SavedMaterial.DetailPassWorldPosition;
		Material.MaterialFlags = DMF_IgnoreVertexColor;
		Material.ZWrite = 0;
		Material.ZTest = 1;
		Material.ColorWriteEnable = 2;
		SetBlend(FB_Modulate);
		State.GlobalColor = FColor(255, 255, 255, 255);
		State.LightmapTexture = nullptr;
		DrawPrimitive(PrimitiveType, FirstIndex, NumPrimitives, MinIndex, MaxIndex);
		State.GlobalColor = SavedGlobalColor;
		State.LightmapTexture = SavedLightmap;
		Material = SavedMaterial;
	}
	if (Material.SpecularMultiPass && Material.SpecularTexture && Material.SpecularMaskTexture)
	{
		const FMaterialState SavedMaterial = Material;
		const FColor SavedGlobalColor = State.GlobalColor;
		const FD3D11Texture* SavedLightmap = State.LightmapTexture;
		Material = FMaterialState();
		Material.Texture = SavedMaterial.SpecularTexture;
		Material.TextureTransform = SavedMaterial.SpecularTextureTransform;
		Material.TextureWorldPosition = SavedMaterial.SpecularWorldPosition;
		Material.TextureEnvMap = SavedMaterial.SpecularEnvMap;
		Material.MaskTexture = SavedMaterial.SpecularMaskTexture;
		Material.MaskTextureTransform = SavedMaterial.SpecularMaskTextureTransform;
		Material.MaskWorldPosition = SavedMaterial.SpecularMaskWorldPosition;
		Material.MaskEnvMap = SavedMaterial.SpecularMaskEnvMap;
		Material.MaterialFlags = DMF_IgnoreVertexColor;
		Material.TwoSided = SavedMaterial.TwoSided;
		Material.ZWrite = 0;
		Material.ZTest = SavedMaterial.ZTest;
		Material.ColorWriteEnable = 2;
		Material.Pass = 1;
		SetBlend(FB_ShadowBlend);
		State.GlobalColor = FColor(255, 255, 255, 255);
		State.LightmapTexture = nullptr;
		DrawPrimitive(PrimitiveType, FirstIndex, NumPrimitives, MinIndex, MaxIndex);
		State.GlobalColor = SavedGlobalColor;
		State.LightmapTexture = SavedLightmap;
		Material = SavedMaterial;
	}
	if (Material.NextPasses)
	{
		const FMaterialState SavedMaterial = Material;
		for (const FMaterialState& Pass : *SavedMaterial.NextPasses)
		{
			Material = Pass;
			DrawPrimitive(PrimitiveType, FirstIndex, NumPrimitives, MinIndex, MaxIndex);
		}
		Material = SavedMaterial;
	}
}

void FD3D11RenderInterface::DiscardFrame()
{
	Frame = FD3D11Frame();
	DefaultFrame = FD3D11Frame();
	HasDefaultFrame = false;
	Pending = false;
}

void FD3D11RenderInterface::FlushResources()
{
	for (const auto& Entry : RenderTargets)
		if (Device)
			Device->GetContext()->ReleaseTexture(Entry.second);
	const FD3D11Texture* ActiveTarget = Pending && CurrentTarget ? RenderTargets[CurrentTarget] : nullptr;
	RenderTargets.clear();
	if (ActiveTarget)
		RenderTargets[CurrentTarget] = ActiveTarget;
	else
		CurrentTarget = nullptr;
	for (const auto& Entry : TextureIds)
		Entry.second->SetCacheId(INVALID_CACHEID, nullptr);
	for (const auto& Entry : TextureCache)
	{
		Entry.first->SetCacheId(INVALID_CACHEID, nullptr);
		if (Device)
			for (const auto& Variant : Entry.second)
				Device->GetContext()->ReleaseTexture(Variant.second);
	}
	TextureIds.clear();
	TextureCache.clear();
	Upscaler.Clear();
	if (SurfaceDetailTexture && Device)
		Device->GetContext()->ReleaseTexture(SurfaceDetailTexture);
	SurfaceDetailTexture = nullptr;
	for (const auto& Entry : StreamResources)
		Entry.second->SetCacheId(INVALID_CACHEID, nullptr);
	for (const auto& Entry : IndexResources)
		Entry.second->SetCacheId(INVALID_CACHEID, nullptr);
	StreamResources.clear();
	IndexResources.clear();
	CachedStreamSources.clear();
	CachedStreamRevisions.clear();
	CachedIndexBuffer = nullptr;
	Material = FMaterialState();
	StreamCacheValid = false;
	SharedDecodedVertices.reset();
	DecodedVerticesValid = false;
	DecodedStreamCache.clear();
	DecodedStreamBytes = 0;
	IndexCacheValid = false;
	State.LightmapTexture = nullptr;
	for (FSavedState& Saved : StateStack)
	{
		if (Saved.Vertices && Saved.Vertices->SharedDecoded)
		{
			Saved.Vertices->SharedDecoded.reset();
			Saved.Vertices->DecodedValid = false;
		}
		Saved.State.LightmapTexture = nullptr;
		Saved.Material = FMaterialState();
		Saved.TraceMaterialName.clear();
	}
}
