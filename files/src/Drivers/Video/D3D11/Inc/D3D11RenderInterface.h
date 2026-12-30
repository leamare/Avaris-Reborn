// The UC2 material and vertex layer. Copied from the Vulkan renderer of this project on 2026-12-27 and
// independent of it since; a change of a material formula has to be made in both.
#pragma once

#include "UnNullRenderDevice.h"
#include "TextureUpscale.h"
#include "D3D11Frame.h"
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

class UD3D11RenderDevice;
struct FProjectorRenderInfo;

class FD3D11RenderInterface : public FNullRenderInterface
{
public:
	explicit FD3D11RenderInterface(UD3D11RenderDevice* InDevice);

	void Locked(UViewport* InViewport, BYTE* InHitData, INT* InHitSize);
	void Unlocked();
	const FD3D11Frame& GetFrame() { Pending = false; return Frame; }
	// There is a frame that was not shown yet.
	bool HasPendingFrame() const { return Pending; }
	void DrawLargeFrame();
	void PushHit(const BYTE* Data, INT Count);
	void PopHit(INT Count, UBOOL Force);

	void PushState();
	void PopState();
	UBOOL SetRenderTarget(FRenderTarget* RenderTarget);
	void ResetRenderTarget();
	FRenderTarget* GetRenderTarget();
	FRenderTargetPool* GetRenderTargetPool() { return &TargetPool; }
	UBOOL IsDefaultRenderTarget();
	UBOOL BeginOcclusionQuery();
	UBOOL EndOcclusionQuery(DWORD Query);
	UBOOL GetOcclusionQueryResults(DWORD Query, DWORD& Pixels);
	void SetViewport(INT X, INT Y, INT Width, INT Height);
	void SetScreenSpaceOffset(FLOAT OffsetX, FLOAT OffsetY);
	void ResetViewport();
	void GetViewport(INT* X, INT* Y, INT* Width, INT* Height);
	UViewport* GetCurViewportPtr() { return Viewport; }
	void Clear(UBOOL UseColor, FColor Color, UBOOL UseDepth, FLOAT Depth, UBOOL UseStencil, DWORD Stencil);
	void SetStencilOp(ECompareFunction Test, DWORD Ref, DWORD Mask, EStencilOp FailOp, EStencilOp ZFailOp, EStencilOp PassOp, DWORD WriteMask);
	void ResetStencilOp();
	void EnableStencil(UBOOL Enable);
	void SetCullMode(ECullMode Mode) { State.CullMode = Mode; }
	ECullMode GetCullMode() { return State.CullMode; }
	void SetAmbientLight(FColor Color) { State.Ambient = Color; }
	void SetLight(INT LightIndex, FDynamicLight* Light, FLOAT Scale = 1.f);
	void SetDistanceFog(UBOOL Enable, FLOAT FogStart, FLOAT FogEnd, FColor Color);
	void EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL Modulate2X, FBaseTexture* Lightmap, UBOOL LightingOnly, const FSphere& LitSphere = FSphere(FVector(0.f, 0.f, 0.f), 0.f));
	void SetGlobalColor(FColor Color) { State.GlobalColor = Color; }
	void SetZBias(INT ZBias) { State.ZBias = ZBias; }
	void SetTransform(ETransformType Type, const FMatrix& Matrix);
	INT SetMaterial(UMaterial* Material, FString* ErrorString, UMaterial** ErrorMaterial, INT* NumPasses);
	UBOOL SetScreenEffect(const FScreenEffect& Effect);
	const TArray<BYTE>& GetSceneSamples();
	DWORD GetMaterialVertexShaderType(UMaterial*) { return VS_FixedFunction; }
	INT SetVertexStreams(QWORD VertexShaderEnum, FVertexStream** Streams, INT NumStreams);
	INT SetDynamicStream(QWORD VertexShaderEnum, FVertexStream* Stream);
	INT SetIndexBuffer(FIndexBuffer* Buffer, INT BaseVertexIndex);
	INT SetDynamicIndexBuffer(FIndexBuffer* Buffer, INT BaseVertexIndex);
	void DrawPrimitive(EPrimitiveType PrimitiveType, INT FirstIndex, INT NumPrimitives, INT MinIndex = INDEX_NONE, INT MaxIndex = INDEX_NONE);
	UBOOL ResourceCached(_WORD CacheId) const { return TextureIds.find(CacheId) != TextureIds.end(); }
	UBOOL ResourceCached(_WORD CacheId, ECacheHint Hint) const;
	void FlushResource(_WORD CacheId);
	void FlushResource(_WORD CacheId, ECacheHint Hint);
	void FlushResources();
	void TextureSettingsChanged();
	void DiscardFrame();

private:
	struct FTerrainLayerOverride
	{
		const FMatrix* Transform = nullptr;
		UMaterial* Opacity = nullptr;
		bool OverrideOpacity = false;
		bool OverrideOpacityTransform = false;
	};
	struct FStreamData
	{
		std::vector<BYTE> Bytes;
		INT Stride = 0;
		INT Components = 0;
		FVertexComponent Layout[MAX_VERTEX_COMPONENTS];
	};
	struct FMaterialState
	{
		const FD3D11Texture* Texture = nullptr;
		const FD3D11Texture* Texture2 = nullptr;
		const FD3D11Texture* MaskTexture = nullptr;
		const FD3D11Texture* SpecularTexture = nullptr;
		const FD3D11Texture* SelfIlluminationTexture = nullptr;
		const FD3D11Texture* SpecularMaskTexture = nullptr;
		const FD3D11Texture* OpacityTexture = nullptr;
		const FD3D11Texture* ReflectionCubeTexture = nullptr;
		const FD3D11Texture* ProjectedTexture = nullptr;
		FMatrix ProjectedTextureTransform = FMatrix::Identity;
		FMatrix SingleProjectorMatrix = FMatrix::Identity;
		FMatrix SingleProjectorGradientMatrix = FMatrix::Identity;
		bool SingleProjectorFadeBackfaces = false;
		INT SingleProjector = 0;
		INT SingleProjectorStatic = 0;
		INT SingleProjectorHasBase = 0;
		INT SingleProjectorPerspective = 0;
		FProjectorRenderInfo* ProjectorEntries[3] = {};
		FMatrix SpecularTextureTransform = FMatrix::Identity;
		FMatrix SelfIlluminationTextureTransform = FMatrix::Identity;
		FMatrix SpecularMaskTextureTransform = FMatrix::Identity;
		INT MaterialFlags = 0;
		INT TwoSided = 0;
		INT OptimizedShaderTwoSided = 0;
		bool HasOptimizedShader = false;
		bool HasFinalBlend = false;
		INT PlainBitmap = 0;
		bool WrappedBitmap = false;
		INT OverrideFogColor = 0;
		FColor OverriddenFogColor = FColor(0, 0, 0, 0);
		FLOAT Specularity = 1.f;
		FLOAT OpacityScale = 1.f;
		FLOAT DistortionAmount = 0.f;
		INT DetailEnabled = 0;
		INT DetailMultiPass = 0;
		const FD3D11Texture* SurfaceDetail = nullptr;
		const FD3D11Texture* DetailPassTexture = nullptr;
		FMatrix DetailPassTransform = FMatrix::Identity;
		INT DetailPassWorldPosition = 0;
		FColor MaterialColor = FColor(255, 255, 255, 255);
		INT BlendMode = 0;
		bool BlendExplicit = false;
		bool ModifierAlphaBlend = false;
		INT ColorWriteEnable = 1;
		INT ZTest = 1;
		INT ZWrite = 1;
		FLOAT AlphaRef = 0.f;
		bool AlphaTest = false;
		UBOOL Invalid = 0;
		INT ShaderType = -1;
		const FD3D11Texture* TerrainTextures[8] = {};
		FMatrix TerrainTransforms[8] = {FMatrix::Identity, FMatrix::Identity, FMatrix::Identity, FMatrix::Identity,
			FMatrix::Identity, FMatrix::Identity, FMatrix::Identity, FMatrix::Identity};
		INT TerrainWorldCoordinates = 0;
		INT TerrainLayerCount = 0;
		INT ProjectionCount = 0;
		INT ProjectorMode = 0;
		INT ParticleUseTFactor = -1;
		bool UsesGlobalColor = false;
		FColor ShaderColor = FColor(255, 255, 255, 255);
		bool ScreenEffect = false;
		FLOAT EffectValues[4] = {};
		bool Emissive = false; // its alpha tells how much it glows
		INT CombineOperation = -1;
		INT AlphaOperation = 0;
		bool InvertMask = false;
		FLOAT ModulateScale = 1.f;
		FMatrix TextureTransform = FMatrix::Identity;
		INT TextureWorldPosition = 0;
		INT TextureEnvMap = -1;
		INT Texture2EnvMap = -1;
		const FD3D11Texture* CombinerTexture = nullptr;
		FMatrix CombinerTextureTransform = FMatrix::Identity;
		INT CombinerWorldPosition = 0;
		INT CombinerEnvMap = -1;
		INT CombinerSteps[MAX_COMBINER_STEPS] = {};
		INT NumCombinerSteps = 0;
		INT CombinerSlots = 0;
		bool SingleTexture = false; // resolving one input of a shader, where a combiner cannot be evaluated
		INT MaskEnvMap = -1;
		INT SpecularEnvMap = -1;
		INT SelfIllumEnvMap = -1;
		INT SpecularMaskEnvMap = -1;
		FMatrix Texture2Transform = FMatrix::Identity;
		INT Texture2WorldPosition = 0;
		FMatrix MaskTextureTransform = FMatrix::Identity;
		INT MaskWorldPosition = 0;
		FMatrix OpacityTextureTransform = FMatrix::Identity;
		INT OpacityWorldPosition = 0;
		INT SpecularWorldPosition = 0;
		INT SelfIlluminationWorldPosition = 0;
		INT SpecularMaskWorldPosition = 0;
		INT SpecularMultiPass = 0;
		INT Pass = 0;
		bool HasColorModifier = false;
		bool Movie = false; // enlarged with the edge-adaptive filter
		bool OpacityShifted = false; // the alpha is that of the opacity texture plus OpacityScale
		std::shared_ptr<const std::vector<FMaterialState>> NextPasses; // drawn over it with the same triangles
		void ClearTexture(const FD3D11Texture* Texture);
	};
	struct FD3D11Light
	{
		FDynamicLight* Light = nullptr;
		FLOAT Scale = 1.f;
		// An object is lit by each of its lights from one direction and with one strength, like on the Xbox.
		bool Directional = false;
		FVector Direction = FVector(0.f, 0.f, 0.f);
	};
	struct FStencilState
	{
		INT Test = 1;
		ECompareFunction Compare = CF_Always;
		EStencilOp FailOp = SO_Keep;
		EStencilOp ZFailOp = SO_Keep;
		EStencilOp PassOp = SO_Keep;
		DWORD Reference = 0;
		DWORD Mask = 0xff;
		DWORD WriteMask = 0xff;
	};
	struct FState
	{
		FMatrix Local = FMatrix::Identity;
		FMatrix Camera = FMatrix::Identity;
		FMatrix Projection = FMatrix::Identity;
		FColor GlobalColor = FColor(255, 255, 255, 255);
		FColor Ambient = FColor(0, 0, 0, 0);
		FColor ClearColor = FColor(0, 0, 0, 255);
		FColor DistanceFogColor = FColor(0, 0, 0, 0);
		FLOAT DistanceFogStart = 0.f;
		FLOAT DistanceFogEnd = 0.f;
		INT DistanceFogEnabled = 0;
		INT ViewportX = 0;
		INT ViewportY = 0;
		INT ViewportWidth = 0;
		INT ViewportHeight = 0;
		FLOAT OffsetX = 0.f;
		FLOAT OffsetY = 0.f;
		ECullMode CullMode = CM_None;
		INT ZBias = 0;
		const FD3D11Texture* LightmapTexture = nullptr;
		UBOOL UseDynamicLighting = 0;
		UBOOL UseStaticLighting = 0;
		FD3D11Light Lights[8];
		INT NumLights = 0;
		FSphere LitSphere = FSphere(FVector(0.f, 0.f, 0.f), 0.f);
		UBOOL LightingModulate2X = 0;
		UBOOL LightingOnly = 0;
		FStencilState Stencil;
	};

	struct FDecodedVertex
	{
		FVector Position = FVector(0.f, 0.f, 0.f);
		FVector Normal = FVector(0.f, 0.f, 0.f);
		FLOAT U = 0.f;
		FLOAT V = 0.f;
		FLOAT ProjectedW = 1.f;
		FLOAT LightmapU = 0.f;
		FLOAT LightmapV = 0.f;
		FLOAT U3 = 0.f;
		FLOAT V3 = 0.f;
		uint32_t Color = 0xffffffffU;
		uint32_t Specular = 0xffffffffU;
	};
	struct FDecodedStreamEntry
	{
		QWORD Shader;
		std::vector<FVertexStream*> Sources;
		std::vector<INT> Revisions;
		std::vector<FStreamData> Raw;
		std::shared_ptr<const std::vector<FDecodedVertex>> Decoded;
		size_t Bytes;
	};
	static constexpr size_t MaxDecodedStreamEntries = 64;
	static constexpr size_t MaxDecodedStreamBytes = 8 * 1024 * 1024;
	struct FVertexBindings
	{
		std::vector<FStreamData> Streams;
		std::vector<FDecodedVertex> Decoded;
		std::shared_ptr<const std::vector<FDecodedVertex>> SharedDecoded;
		QWORD Shader = 0;
		bool DecodedValid = false;
	};
	struct FIndexBinding
	{
		std::vector<BYTE> Bytes;
		INT Size = 0;
		INT BaseVertex = 0;
	};
	struct FSavedState
	{
		FState State;
		FMaterialState Material;
		std::string TraceMaterialName;
		std::optional<FVertexBindings> Vertices;
		std::optional<FIndexBinding> Index;
	};
	std::vector<FDecodedVertex> DecodedVertices;
	std::shared_ptr<const std::vector<FDecodedVertex>> SharedDecodedVertices;
	std::list<FDecodedStreamEntry> DecodedStreamCache;
	size_t DecodedStreamBytes = 0;
	bool DecodedVerticesValid = false;
	uint64_t DecodedStreamRebuilds = 0;

	// What the draw calls between a push and its pop belong to. The last one popped of those that can be seen counts.
	struct FHit
	{
		std::vector<BYTE> Data;		// Of itself and all it is in.
		size_t Start = 0;			// Of its own part.
		bool Forced = false;
	};
	std::vector<FHit> Hits;
	std::vector<INT> OpenHits;
	std::vector<INT> PoppedHits;
	BYTE* HitData = nullptr;
	INT* HitSize = nullptr;

	UD3D11RenderDevice* Device;
	UViewport* Viewport = nullptr;
	FViewportRenderTarget DefaultTarget;
	FRenderTargetPool TargetPool;
	FRenderTarget* CurrentTarget = nullptr;
	FState State;
	FMaterialState Material;
	std::vector<FSavedState> StateStack;
	std::vector<FStencilState> StencilStack;
	std::vector<FStreamData> Streams;
	std::vector<FVertexStream*> CachedStreamSources;
	std::vector<INT> CachedStreamRevisions;
	QWORD CachedStreamShader = 0;
	bool StreamCacheValid = false;
	FIndexBuffer* CachedIndexBuffer = nullptr;
	INT CachedIndexRevision = 0;
	bool IndexCacheValid = false;
	uint64_t ReusedStreamCopies = 0;
	uint64_t ReusedIndexCopies = 0;
	std::vector<BYTE> Indices;
	INT IndexSize = 0;
	INT BaseVertex = 0;
	QWORD CurrentVertexShaderEnum = 0;
	FD3D11Frame Frame;
	FD3D11Frame DefaultFrame;
	TArray<BYTE> SceneSamples;
	INT ActiveOcclusionFirst = -1;
	std::set<DWORD> FallbackVisibleQueries;
	std::map<FRenderTarget*, const FD3D11Texture*> RenderTargets;
	std::map<FBaseTexture*, std::vector<std::pair<FD3D11SamplerState, const FD3D11Texture*>>> TextureCache;
	std::map<_WORD, FBaseTexture*> TextureIds;
	std::map<_WORD, FVertexStream*> StreamResources;
	std::map<_WORD, FIndexBuffer*> IndexResources;
	FTextureUpscaler Upscaler;
	unsigned LastUpscaleId = 0;
	// Set up for these settings of the device.
	INT UsedAnisotropy = 1;
	FLOAT UsedMipBias = -0.5f;
	FLOAT UsedSceneMipBias = 0.f;
	INT UsedUpscale = 0;
	UBOOL UsedEnlarge = 0;
	INT UsedSurfaceDetail = 0;
	const FD3D11Texture* SurfaceDetailTexture = nullptr;
	_WORD NextStreamCacheId = 0;
	_WORD NextIndexCacheId = 0;
	bool RegisterStreamResources = true;
	bool RegisterIndexResources = true;
	_WORD NextCacheId = 0;
	std::set<UMaterial*> ReportedMaterials;
	std::string TraceMaterialName;
	FLOAT CurrentTextureLodBias = -1000.f;
	bool ReportedRenderTargets = false;
	bool Pending = false;
	bool HasDefaultFrame = false;
	INT DefaultViewport[4] = {};

	void ReleaseBoundTexture(const FD3D11Texture* Texture);
	void StartUpscale(FBaseTexture* Texture, const FD3D11Texture* Original, INT Width, INT Height, std::vector<std::vector<BYTE>>&& Mips, const TCHAR* Enlarged);
	void UseUpscaledTextures();
	const FD3D11Texture* GetSurfaceDetailTexture();
	void PreserveVertexBindings();
	void PreserveIndexBinding();
	void BeginFrame();
	void TrackTexture(FBaseTexture* Texture);
	void RegisterVertexStream(FVertexStream* Stream);
	void RegisterIndexBuffer(FIndexBuffer* Buffer);
	const FD3D11Texture* GetTexture(FBaseTexture* Texture, UMovieMaterial* Movie = nullptr, FLOAT LodBias = -1000.f);
	void ApplyMaterial(UMaterial* Input, FLOAT Time, const FTerrainLayerOverride* TerrainLayer = nullptr);
	void ApplyMaterialTexture(UMaterial* Input, FLOAT Time, const FD3D11Texture*& Texture, FMatrix& Transform, INT* EnvironmentMap = nullptr, INT* WorldPosition = nullptr, const FTerrainLayerOverride* TerrainLayer = nullptr, FLOAT LodBias = -1000.f);
	FMatrix SphereMapTransform(const FMatrix& Modifier);
	void SetBlend(INT Blend);
	void ApplyFinalBlend(UFinalBlend* FinalBlend);
	void ApplyOpacity(UMaterial* Opacity, FLOAT Time, const FTerrainLayerOverride* TerrainLayer = nullptr);
	void ApplySkinOpacity(UPSSkinShader* Skin, UMaterial* Opacity, FLOAT Time);
	void ApplyMultiPass(UMultiPassMaterial* MultiPass, FLOAT Time);
	void AddPass(const FMaterialState& Pass);
	void StartShaderPass(UShader* Shader);
	void AddSelfIlluminationPass(UShader* Shader, FLOAT Time);
	void AddSpecularPass(UShader* Shader, FLOAT Time);
	FMatrix SceneFromView();
	void AppendIndices(const BYTE* Data, INT First, INT Count, INT Size, INT VertexBase);
	void AppendLineIndices(INT First, INT Count, INT Base);
	INT IndexAt(const BYTE* Data, INT Index, INT Size) const;
	bool CanCacheDecodedStreams() const;
	bool RestoreDecodedStreams();
	void CacheDecodedStreams();
	void ReadStreams(const FMatrix& Transform, INT& FirstVertex);
	void AddToView(FD3D11DrawCall& Call);
	void ApplyTint(FColor Color);
	INT ApplyCombinerTexture(UMaterial* Input, FLOAT Time, const FTerrainLayerOverride* TerrainLayer, bool Mask);
};
