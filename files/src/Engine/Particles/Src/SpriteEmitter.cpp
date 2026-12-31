// Particles that are flat pictures.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ParticleDrawing.h"

IMPLEMENT_CLASS(USpriteEmitter);

struct FSpriteParticleVertex
{
	FVector	Position;
	FColor	Color;
	FLOAT	U, V;
	FLOAT	U2, V2;			// The next part of the texture, for a soft change.

	static INT GetComponents(FVertexComponent* Out)
	{
		Out[0] = FVertexComponent(CT_Float3, FVF_Position);
		Out[1] = FVertexComponent(CT_Color, FVF_Diffuse);
		Out[2] = FVertexComponent(CT_Float2, FVF_TexCoord0);
		Out[3] = FVertexComponent(CT_Float2, FVF_TexCoord1);
		return 4;
	}
};

namespace
{

// The camera, as the particles see it.
struct FSpriteView
{
	FVector Eye, Up, Right, Front;

	FSpriteView(const USpriteEmitter& Emitter, FLevelSceneNode* SceneNode)
	{
		const FVector Middle = SceneNode->Deproject(FPlane(0, 0, 0, 1));
		Eye = SceneNode->ViewOrigin;
		Up = SceneNode->Deproject(FPlane(0, -1000, 0, 1)) - Middle;
		Right = SceneNode->Deproject(FPlane(1000, 0, 0, 1)) - Middle;
		Front = Right ^ Up;
		if (Emitter.CoordinateSystem == PTCS_Relative)
		{
			const FCoords Turned = GMath.UnitCoords / Emitter.Owner->Rotation;
			Eye = Eye.TransformPointBy(Turned / Emitter.Owner->Location);
			Up = Up.TransformVectorBy(Turned);
			Right = Right.TransformVectorBy(Turned);
			Front = Front.TransformVectorBy(Turned);
		}
		Up.Normalize();
		Right.Normalize();
		Front.Normalize();
	}
};

// Half of the height and of the width of a sprite, and the axis around which it spins.
struct FSpriteFrame
{
	FVector Up, Right, Axis;

	FSpriteFrame(const USpriteEmitter& Emitter, const FParticle& Particle, const FSpriteView& View, const FVector& Normal)
	:	Axis(View.Front)
	{
		const FLOAT Width = Particle.Size.X, Height = Particle.Size.Y;
		FVector Direction = (Particle.Location - Particle.OldLocation).SafeNormal();
		switch (Emitter.UseDirectionAs)
		{
		case PTDU_None:
			Up = View.Up * Width;
			Right = View.Right * Width;
			break;
		case PTDU_Scale:
			Up = View.Up * Height;
			Right = View.Right * Width;
			break;
		case PTDU_Right:
			Up = FaceEye(Direction, Particle, View) * Height;
			Right = Direction * Width;
			break;
		case PTDU_RightAndNormal:
			Up = (Direction ^ Emitter.RealProjectionNormal) * Height;
			Right = Direction * Width;
			break;
		case PTDU_UpAndNormal:
			Up = Direction * Height;
			Right = (Direction ^ Emitter.RealProjectionNormal) * Width;
			break;
		case PTDU_Forward:
		case PTDU_Normal:
			Axis = Emitter.UseDirectionAs == PTDU_Normal ? Normal : Direction;
			Up = (Axis ^ Axis.GetNonParallel()) * Height;
			Right = (Axis ^ Up).SafeNormal() * Width;
			break;
		default:
			if (Emitter.UseDirectionAs == PTDU_NormalAndUp)
				Direction = Emitter.RealProjectionNormal;
			else if (Emitter.UseDirectionAs == PTDU_EmitterRotationAndUp)
				Direction = Emitter.Owner->Rotation.Vector().SafeNormal();
			Up = Direction * Height;
			Right = FaceEye(Direction, Particle, View) * Width;
			break;
		}

		if (Emitter.SpinParticles)
		{
			const FLOAT Speed = Particle.SpinsPerSecond.X;
			INT Angle = appRound(Particle.StartSpin.X + Particle.Time * Abs(Speed)) & 0xFFFF;
			if (Speed < 0)
				Angle = 0xFFFF - Angle;
			Up = Up.RotateAngleAxis(Angle, Axis);
			Right = Right.RotateAngleAxis(Angle, Axis);
		}
	}

private:
	static FVector FaceEye(const FVector& Direction, const FParticle& Particle, const FSpriteView& View)
	{
		FVector Side = Direction ^ (Particle.Location - View.Eye);
		Side.Normalize();
		return Side;
	}
};

// A part of a texture. They are counted down the columns.
struct FTexturePart
{
	FLOAT U0 = 0, V0 = 0, U1 = 1, V1 = 1;

	FTexturePart() = default;
	FTexturePart(const USpriteEmitter& Emitter, INT Part)
	{
		const FLOAT Width = 1.f / Emitter.TextureUSubdivisions, Height = 1.f / Emitter.TextureVSubdivisions;
		U0 = Part / Emitter.TextureVSubdivisions * Width;
		V0 = Part % Emitter.TextureVSubdivisions * Height;
		U1 = Min(U0 + Width, 1.f);
		V1 = Min(V0 + Height, 1.f);
	}
};

struct FSpritePicture
{
	FTexturePart	Now, Next;
	FLOAT			Change	= -1.f;		// How far it is on the way to the next part. Negative if it does not change softly.

	FSpritePicture(const USpriteEmitter& Emitter, const FParticle& Particle)
	{
		if (!Emitter.TextureUSubdivisions || !Emitter.TextureVSubdivisions)
			return;
		if (Particle.Subdivision != -1)
		{
			Now = FTexturePart(Emitter, Particle.Subdivision);
			return;
		}
		if (!Particle.MaxLifetime)
			return;

		FLOAT Age = Clamp(Particle.Time / Particle.MaxLifetime, 0.f, 1.f);
		if (Particle.SubdivisionPlayTime)
		{
			Age = Particle.Time / Particle.SubdivisionPlayTime;
			Age -= (INT)Age;
		}

		const TArray<FLOAT>& Ends = Emitter.SubdivisionScale;
		const INT All = Emitter.TextureUSubdivisions * Emitter.TextureVSubdivisions;
		INT Used = All, Part = 0;
		if (Emitter.UseSubdivisionScale)
			while (Part < Ends.Num() && Age > Ends(Part))
				++Part;
		else if (Emitter.SubdivisionEnd)
		{
			Used = Max(1, Emitter.SubdivisionEnd - Emitter.SubdivisionStart);
			Part = appFloor(Age * Used) + Emitter.SubdivisionStart;
		}
		else
			Part = appFloor(Age * Used);
		Part = Clamp(Part, 0, All - 1);
		Now = FTexturePart(Emitter, Part);

		if (Emitter.BlendBetweenSubdivisions)
		{
			INT Following = Part + 1;
			if (Emitter.UseSubdivisionScale && Ends.Num() > Used)
			{
				// With more ends than parts there is no soft change, both pictures are the same.
				const INT Before = Max(Part - 1, 0);
				const FLOAT Start = Before ? Ends(Before - 1) : 0.f;
				Change = (Age - Start) / (Min(1.f, Ends(Before)) - Start);
				Following = Part;
			}
			else
				Change = Age * Used - appFloor(Age * Used);
			Next = FTexturePart(Emitter, Following == Used ? 0 : Following);
		}
	}
};

}

void USpriteEmitter::PostEditChange()
{
	Super::PostEditChange();
	CleanUp();
	Initialize(MaxParticles);
}

void USpriteEmitter::Initialize(INT InMaxParticles)
{
	guard(USpriteEmitter::Initialize);
	Super::Initialize(InMaxParticles);
	RealProjectionNormal = ProjectionNormal.SafeNormal();
	if (UseDirectionAs == PTDU_None)
		UniformSize = 1;
	unguard;
}

INT USpriteEmitter::UpdateParticles(FLOAT DeltaTime)
{
	guard(USpriteEmitter::UpdateParticles);

	if (!Owner || IsUpToDate())
		return 0;
	const INT Alive = Super::UpdateParticles(DeltaTime);

	if (!BoundingBox.IsValid() && CoordinateSystem != PTCS_Relative)
		BoundingBox += Owner->Location;
	const FLOAT Largest = UniformSize ? StartSizeRange.X.GetMax() : Max(StartSizeRange.X.GetMax(), StartSizeRange.Y.GetMax());
	BoundingBox = BoundingBox.ExpandBy(MaxSizeScale * Largest);
	return Alive;

	unguard;
}

void USpriteEmitter::FillVertices(FSpriteParticleVertex* Vertex, FLevelSceneNode* SceneNode)
{
	FUNC_CLOCK(Setup, GStats.DWORDStats(GEngineStats.STATS_Particle_SpriteSetupCycles));

	const FSpriteView View(*this, SceneNode);
	const FVector Normal = UseRotationFrom == PTRS_Actor
		? RealProjectionNormal.TransformVectorBy(GMath.UnitCoords * Owner->Rotation) : RealProjectionNormal;

	for (INT Index = 0; Index < ActiveParticles; ++Index)
	{
		const FParticle* const Particle = GetActiveParticle(Index);
		if (!Particle)
			continue;

		const FSpriteFrame Frame(*this, *Particle, View, Normal);
		const FSpritePicture Picture(*this, *Particle);
		FColor Color = Particle->Color;
		if (Picture.Change >= 0.f)
			Color.A = (BYTE)(255 * Picture.Change);

		// Lower left, lower right, upper left, upper right.
		for (INT Corner = 0; Corner < 4; ++Corner, ++Vertex)
		{
			const UBOOL AtRight = Corner & 1, AtTop = Corner & 2;
			Vertex->Position = Particle->Location + (AtTop ? Frame.Up : -Frame.Up) + (AtRight ? Frame.Right : -Frame.Right);
			Vertex->Color = Color;
			Vertex->U = AtRight ? Picture.Now.U1 : Picture.Now.U0;
			Vertex->V = AtTop ? Picture.Now.V0 : Picture.Now.V1;
			Vertex->U2 = AtRight ? Picture.Next.U1 : Picture.Next.U0;
			Vertex->V2 = AtTop ? Picture.Next.V0 : Picture.Next.V1;
		}
	}
}

INT USpriteEmitter::RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(USpriteEmitter::RenderParticles);

	Super::RenderParticles(DynActor, SceneNode, Lights, RI);
	const INT Count = Texture ? Particles::CountActive(*this) : 0;
	if (!Count)
		return 0;

	RI->SetTransform(TT_LocalToWorld, Particles::GetLocalToWorld(*this, Owner->Rotation));
	RI->EnableLighting(0, 1);
	Particles::SetMaterial(*this, { Texture, BlendBetweenSubdivisions && !UseRandomSubdivision }, SceneNode, RI);

	auto Vertices = Particles::VertexSource<FSpriteParticleVertex>(4 * Count, [&](FSpriteParticleVertex* Target) { FillVertices(Target, SceneNode); });
	Particles::TIndexSource Indices(6 * Count, [&](_WORD* Target)
	{
		for (INT Index = 0; Index < Count; ++Index)
			Target = Particles::AddQuad(Target, 4 * Index);
	});
	const INT FirstVertex = RI->SetDynamicStream(0, &Vertices);
	const INT FirstIndex = RI->SetDynamicIndexBuffer(&Indices, FirstVertex);
	RI->DrawPrimitive(PT_TriangleList, FirstIndex, 2 * Count, 0, 4 * Count - 1);
	return Count;

	unguard;
}
