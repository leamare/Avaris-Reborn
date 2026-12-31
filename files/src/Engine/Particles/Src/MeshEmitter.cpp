// Particles that are meshes.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ParticleDrawing.h"

IMPLEMENT_CLASS(UMeshEmitter);

void UMeshEmitter::PostEditChange()
{
	guard(UMeshEmitter::PostEditChange);
	Super::PostEditChange();
	CleanUp();
	Initialize(MaxParticles);
	unguard;
}

void UMeshEmitter::Initialize(INT InMaxParticles)
{
	guard(UMeshEmitter::Initialize);
	Super::Initialize(InMaxParticles);
	if (StaticMesh)
	{
		const FBox& Box = StaticMesh->BoundingBox;
		MeshExtent = FVector(Max(Box.Min.X, Box.Max.X), Max(Box.Min.Y, Box.Max.Y), Max(Box.Min.Z, Box.Max.Z)) - Box.GetCenter();
	}
	RealExtentMultiplier = ExtentMultiplier * MeshExtent;
	unguard;
}

INT UMeshEmitter::UpdateParticles(FLOAT DeltaTime)
{
	guard(UMeshEmitter::UpdateParticles);

	if (!Owner || IsUpToDate())
		return 0;
	const INT Alive = Super::UpdateParticles(DeltaTime);

	if (!BoundingBox.IsValid())
		BoundingBox += CoordinateSystem == PTCS_Relative ? FVector(0, 0, 0) : Owner->Location;
	FLOAT Largest = StartSizeRange.X.GetMax();
	if (!UniformSize)
		Largest = Max3(Largest, StartSizeRange.Y.GetMax(), StartSizeRange.Z.GetMax());
	Largest *= MaxSizeScale;
	BoundingBox = BoundingBox.ExpandBy(Largest * Max3(MeshExtent.X, MeshExtent.Y, MeshExtent.Z));
	BoundingBox = BoundingBox.ExpandBy(Largest * Owner->PrePivot.Size());
	return Alive;

	unguard;
}

// Gives the number of passes.
INT UMeshEmitter::SetSectionMaterial(INT Section, FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	UMaterial* Material = Section < Skins.Num() ? Skins(Section) : NULL;
	if (!Material)
		Material = StaticMesh->GetSkin(Owner, Section);
	if (!Material)
		Material = CastChecked<UMaterial>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;

	if (!UseMeshBlendMode)
		return Particles::SetMaterial(*this, { Cast<UBitmapMaterial>(Material), 0, RenderTwoSided != 0, 1 }, SceneNode, RI);
	if (SceneNode->Viewport->IsWire())
	{
		DECLARE_STATIC_UOBJECT(UShader, WireframeShader, { WireframeShader->Wireframe = 1; });
		return RI->SetMaterial(WireframeShader);
	}
	if (UseParticleColor)
	{
		DECLARE_STATIC_UOBJECT(UColorModifier, ColorModifier, {});
		ColorModifier->Material = Material;
		return RI->SetMaterial(ColorModifier);
	}
	return RI->SetMaterial(Material);
}

FMatrix UMeshEmitter::GetTransform(const FParticle& Particle) const
{
	FVector Location = Particle.Location;
	FRotator Rotation(0, 0, 0);
	if (SpinParticles)
	{
		const FVector Spin = Particle.StartSpin + Particle.Time * Particle.SpinsPerSecond;
		Rotation = FRotator((INT)Spin.Y, (INT)Spin.X, (INT)Spin.Z);
	}
	else if (UseRotationFrom == PTRS_Actor && CoordinateSystem != PTCS_Relative)
		Rotation = Owner->Rotation;
	else if (UseRotationFrom == PTRS_Offset)
		Location = Location.TransformVectorBy(GMath.UnitCoords * RotationOffset);
	else if (UseRotationFrom == PTRS_Normal)
		Rotation = RotationNormal.Rotation();

	return FTranslationMatrix(-Owner->PrePivot) * FScaleMatrix(Particle.Size) * FRotationMatrix(Rotation) * FTranslationMatrix(Location)
		* Particles::GetLocalToWorld(*this, Owner->Rotation);
}

INT UMeshEmitter::RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(UMeshEmitter::RenderParticles);

	Super::RenderParticles(DynActor, SceneNode, Lights, RI);
	if (!StaticMesh)
		return 0;

	const UBOOL Lit = !bUnlit && SceneNode->Viewport->IsLit() && !SceneNode->Viewport->IsWire();
	RI->EnableLighting(Lit, 0, Lit, NULL, SceneNode->Viewport->Actor->RendMap == REN_LightingOnly, FSphere(&BoundingBox.Min, 2));
	if (Lit)
	{
		Owner->bUnlit = 0;
		RI->SetAmbientLight(DynActor->AmbientColor);
		INT Number = 0;
		for (TList<FDynamicLight*>* Light = Lights; Light; Light = Light->Next)
			RI->SetLight(Number++, Light->Element);
	}

	// Marks its place so that the picture of a player in berserk leaves it alone.
	const UBOOL Masks = bMaskBerserk && RI->IsDefaultRenderTarget();
	if (Masks)
		RI->SetStencilOp(CF_Always, 0xBE, 0xFFFFFFFF, SO_Keep, SO_Keep, SO_Replace, 0xFF);

	FVertexStream* Streams[9] = { &StaticMesh->VertexStream };
	INT NumStreams = 1;
	for (INT Index = 0; Index < StaticMesh->UVStreams.Num() && NumStreams < ARRAY_COUNT(Streams); ++Index)
		Streams[NumStreams++] = &StaticMesh->UVStreams(Index);
	RI->SetVertexStreams(0, Streams, NumStreams);
	RI->SetIndexBuffer(&StaticMesh->IndexBuffer, 0);

	INT Drawn = 0;
	for (INT SectionIndex = 0; SectionIndex < StaticMesh->Sections.Num(); ++SectionIndex)
	{
		const FStaticMeshSection& Section = StaticMesh->Sections(SectionIndex);
		if (!Section.NumPrimitives)
			continue;
		const INT Passes = SetSectionMaterial(SectionIndex, SceneNode, RI);

		// The game has always left out the one after each that it draws. All of them would be twice as many as it shows.
		for (INT Index = 0, Left = ActiveParticles; Left > 0 && Index < Particles.Num(); ++Index, --Left)
		{
			const FParticle* const Particle = GetActiveParticle(Index);
			if (!Particle)
				continue;
			RI->SetTransform(TT_LocalToWorld, GetTransform(*Particle));
			RI->SetGlobalColor(Particle->Color);
			RI->DrawPrimitive(Section.IsStrip ? PT_TriangleStrip : PT_TriangleList, Section.FirstIndex, Section.NumPrimitives, Section.MinVertexIndex, Section.MaxVertexIndex);
			STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_StaticMesh_Triangles), Section.NumTriangles * Passes);
			++Drawn;
			++Index;
		}
	}

	if (Masks)
		RI->ResetStencilOp();
	return Drawn;

	unguard;
}
