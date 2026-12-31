// What all emitters do to draw their particles.
#include "Engine.h"
#include "ParticleDrawing.h"

INT Particles::CountActive(const UParticleEmitter& Emitter)
{
	INT Count = 0;
	for (INT Index = 0; Index < Emitter.ActiveParticles; ++Index)
		Count += Emitter.GetActiveParticle(Index) != NULL;
	return Count;
}

FVector Particles::GetPivot(const AActor& Owner)
{
	return Owner.Base && Owner.AttachmentBone == NAME_None ? Owner.PrePivot + Owner.Base->PrePivot : Owner.PrePivot;
}

FMatrix Particles::GetLocalToWorld(const UParticleEmitter& Emitter, const FRotator& Rotation)
{
	const AActor& Owner = *Emitter.Owner;
	if (Emitter.CoordinateSystem != PTCS_Relative)
		return FTranslationMatrix(GetPivot(Owner));
	return FRotationMatrix(Rotation) * FTranslationMatrix(Owner.Location + GetPivot(Owner));
}

INT Particles::SetMaterial(const UParticleEmitter& Emitter, const FLook& Look, FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	UParticleMaterial& Material = *Emitter.Owner->ParticleMaterial;
	Material.BitmapMaterial = SceneNode->Viewport->Actor->RendMap == REN_LightingOnly ? NULL : Look.Material;
	Material.ParticleBlending = Emitter.DrawStyle;
	Material.BlendBetweenSubdivisions = Look.BlendSubdivisions;
	Material.RenderTwoSided = Look.TwoSided;
	Material.UseTFactor = Look.GlobalColor;
	Material.AlphaTest = Emitter.AlphaTest;
	Material.AlphaRef = Emitter.AlphaRef;
	Material.AcceptsProjectors = Emitter.AcceptsProjectors;
	Material.ZTest = Emitter.ZTest;
	Material.ZWrite = Emitter.ZWrite;
	Material.Wireframe = SceneNode->Viewport->IsWire();
	return RI->SetMaterial(&Material);
}
