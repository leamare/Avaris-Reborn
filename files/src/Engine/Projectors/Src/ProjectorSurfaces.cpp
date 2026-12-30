// The triangles of static meshes that a projector covers.
#include "Engine.h"

namespace
{

// Corners this close to an edge of the picture still count as inside.
const FLOAT EdgeTolerance = 0.001f;
const INT Sides = 6;

// A corner of the mesh, or one that a cut has added.
struct FCorner
{
	FVector	World, Normal, Projected;
	FLOAT	Strength;
	FLOAT	U, V;
	DWORD	Outside;	// One bit for each side of the volume.
	INT		Slot;		// Its number in the current surface.
};

class FMeshCutter
{
public:
	FMeshCutter(AActor* InActor, FProjectorRenderInfo* InRenderInfo);
	void CoverSection(INT Index);

private:
	AActor*					Actor;
	UStaticMesh*			Mesh;
	FProjectorRenderInfo*	RenderInfo;
	AProjector*				Projector;
	FLOAT					MinZ, MaxZ;
	UBOOL					Mirrored;
	TArray<FCorner>			Corners;
	TArray<INT>				Used;		// The corners of the current surface by slot.
	TArray<_WORD>			Indices;

	FLOAT DistanceOutside(const FVector& Point, INT Side) const;
	void Classify(FCorner& Corner) const;
	INT Cut(INT From, INT To, INT Side);
	void Emit(INT Corner);
	void Clip(const INT* Triangle);
	void CoverTriangle(INT A, INT B, INT C);
	void ChooseMaterial(FStaticProjectorInfo& Surface, UMaterial* Skin) const;
};

// Inside of the volume are 0 <= x <= z, 0 <= y <= z and MinZ <= z <= MaxZ.
FLOAT FMeshCutter::DistanceOutside(const FVector& Point, INT Side) const
{
	switch (Side)
	{
	case 0:		return -Point.X;
	case 1:		return Point.X - Point.Z;
	case 2:		return -Point.Y;
	case 3:		return Point.Y - Point.Z;
	case 4:		return MinZ - Point.Z;
	default:	return Point.Z - MaxZ;
	}
}

void FMeshCutter::Classify(FCorner& Corner) const
{
	Corner.Outside = 0;
	Corner.Slot = INDEX_NONE;
	for (INT Side = 0; Side < Sides; ++Side)
		if (DistanceOutside(Corner.Projected, Side) > EdgeTolerance)
			Corner.Outside |= 1 << Side;
}

FMeshCutter::FMeshCutter(AActor* InActor, FProjectorRenderInfo* InRenderInfo)
:	Actor(InActor)
,	Mesh(InActor->StaticMesh)
,	RenderInfo(InRenderInfo)
,	Projector(InRenderInfo->Projector)
{
	const FDynamicActor* Shown = Actor->GetActorRenderData();
	const FMatrix ToWorld = Shown->LocalToWorld, ToLocal = ToWorld.Inverse(), NormalToWorld = ToLocal.Transpose();
	Mirrored = Shown->Determinant < 0.f;

	const FVector Direction = Projector->Rotation.Vector();
	const FVector TowardsLight = ToLocal.TransformNormal(-Direction).SafeNormal();
	const FLOAT Reach = Projector->MaxTraceDistance;
	const FLOAT Width = Projector->DrawScale * RenderInfo->Material->MaterialUSize();
	MinZ = 0.5f * Width / appTan(Projector->FOV * (FLOAT)PI / 360.f);
	MaxZ = MinZ + Reach;

	const TArray<FStaticMeshVertex>& Vertices = Mesh->VertexStream.Vertices;
	const FStaticMeshUVStream* Places = Mesh->UVStreams.Num() ? &Mesh->UVStreams(0) : NULL;
	Corners.Add(Vertices.Num());
	for (INT Index = 0; Index < Vertices.Num(); ++Index)
	{
		const FStaticMeshVertex& Vertex = Vertices(Index);
		FCorner& Corner = Corners(Index);
		Corner.World = ToWorld.TransformFVector(Vertex.Position);
		Corner.Normal = NormalToWorld.TransformNormal(Vertex.Normal);
		Corner.Projected = RenderInfo->Matrix.TransformFVector(Corner.World);

		Corner.Strength = 1.f;
		if (!(RenderInfo->ProjectorFlags & PRF_ProjectOnBackfaces))
			Corner.Strength = Max(Vertex.Normal | TowardsLight, 0.f);
		if (RenderInfo->ProjectorFlags & PRF_Gradient)
			Corner.Strength *= Clamp(1.f - ((Corner.World - Projector->Location) | Direction) / Reach, 0.f, 1.f);

		const UBOOL Placed = Places && Index < Places->UVs.Num();
		Corner.U = Placed ? Places->UVs(Index).U : 0.f;
		Corner.V = Placed ? Places->UVs(Index).V : 0.f;
		Classify(Corner);
	}
}

// Adds the corner where an edge meets a side of the volume.
INT FMeshCutter::Cut(INT From, INT To, INT Side)
{
	const INT Result = Corners.Add();
	const FCorner& A = Corners(From);
	const FCorner& B = Corners(To);
	FCorner& Corner = Corners(Result);

	const FLOAT Start = DistanceOutside(A.Projected, Side), End = DistanceOutside(B.Projected, Side);
	const FLOAT Part = -Start / (End - Start);
	Corner.World = A.World + Part * (B.World - A.World);
	Corner.Projected = A.Projected + Part * (B.Projected - A.Projected);
	Corner.Strength = A.Strength + Part * (B.Strength - A.Strength);
	Corner.Normal = A.Normal + Part * (B.Normal - A.Normal);
	Corner.Normal.Normalize();
	Corner.U = A.U + Part * (B.U - A.U);
	Corner.V = A.V + Part * (B.V - A.V);
	Classify(Corner);
	return Result;
}

void FMeshCutter::Emit(INT Corner)
{
	INT& Slot = Corners(Corner).Slot;
	if (Slot == INDEX_NONE)
		Slot = Used.AddItem(Corner);
	Indices.AddItem(Slot);
}

// Sutherland-Hodgman: what is left after one side goes to the next.
void FMeshCutter::Clip(const INT* Triangle)
{
	INT Buffers[2][3 + Sides + 1];
	INT* Shape = Buffers[0];
	INT* Rest = Buffers[1];
	INT Count = 3;
	appMemcpy(Shape, Triangle, 3 * sizeof(INT));

	for (INT Side = 0; Side < Sides && Count; ++Side)
	{
		const DWORD Bit = 1 << Side;
		INT Left = 0;
		for (INT Index = 0; Index < Count && Left + 2 <= ARRAY_COUNT(Buffers[0]); ++Index)
		{
			const INT Previous = Shape[(Index + Count - 1) % Count], Current = Shape[Index];
			const UBOOL WasOutside = (Corners(Previous).Outside & Bit) != 0, IsOutside = (Corners(Current).Outside & Bit) != 0;
			if (WasOutside != IsOutside)
				Rest[Left++] = Cut(Previous, Current, Side);
			if (!IsOutside)
				Rest[Left++] = Current;
		}
		Exchange(Shape, Rest);
		Count = Left;
	}

	for (INT Index = 2; Index < Count; ++Index)
	{
		Emit(Shape[0]);
		Emit(Shape[Index - 1]);
		Emit(Shape[Index]);
	}
}

void FMeshCutter::CoverTriangle(INT A, INT B, INT C)
{
	const FCorner &First = Corners(A), &Second = Corners(B), &Third = Corners(C);
	if ((First.Outside & Second.Outside & Third.Outside) || First.Strength + Second.Strength + Third.Strength == 0.f)
		return;

	const UBOOL Crosses = (First.Outside | Second.Outside | Third.Outside) != 0;
	const INT Triangle[3] = {Mirrored ? C : A, B, Mirrored ? A : C};
	if (Crosses && Projector->bClipStaticMesh)
		Clip(Triangle);
	else
		for (INT Corner : Triangle)
			Emit(Corner);
}

// The own material of a surface matters only where it has holes.
void FMeshCutter::ChooseMaterial(FStaticProjectorInfo& Surface, UMaterial* Skin) const
{
	if (RenderInfo->MaterialBlendingOp != PB_None)
		Surface.BaseMaterial = Skin;
	else if (UTexture* Texture = Cast<UTexture>(Skin))
	{
		if (Texture->bMasked || Texture->bAlphaTexture)
			Surface.BaseMaterial = Skin;
	}
	else if (UShader* Shader = Cast<UShader>(Skin))
	{
		if (Shader->Opacity)
			Surface.BaseMaterial = Skin;
		Surface.TwoSided = Shader->TwoSided;
	}
	else if (UFinalBlend* Blend = Cast<UFinalBlend>(Skin))
	{
		if (Blend->FrameBufferBlending == FB_AlphaBlend)
		{
			Surface.BaseMaterial = Skin;
			Surface.TwoSided = Blend->TwoSided;
		}
	}
}

void FMeshCutter::CoverSection(INT Index)
{
	const FStaticMeshSection& Section = Mesh->Sections(Index);
	const TArray<_WORD>& Source = Mesh->IndexBuffer.Indices;

	Indices.Empty();
	for (INT Triangle = 0; Triangle < Section.NumPrimitives; ++Triangle)
	{
		const INT First = Section.FirstIndex + (Section.IsStrip ? Triangle : 3 * Triangle);
		if (First + 2 >= Source.Num())
			break;
		INT A = Source(First), B = Source(First + 1);
		const INT C = Source(First + 2);
		if (Section.IsStrip)
		{
			// Every second triangle of a strip runs the other way, the empty ones only join its parts.
			if (A == B || B == C || A == C)
				continue;
			if (Triangle & 1)
				Exchange(A, B);
		}
		CoverTriangle(A, B, C);
	}

	if (Indices.Num())
	{
		FStaticProjectorInfo* Surface = NEW FStaticProjectorInfo;
		ChooseMaterial(*Surface, Mesh->GetSkin(Actor, Index));
		Surface->Indices = Indices;
		Surface->Vertices.Add(Used.Num());
		if (Surface->BaseMaterial)
			Surface->BaseUVs.Add(Used.Num());
		for (INT Slot = 0; Slot < Used.Num(); ++Slot)
		{
			const FCorner& Corner = Corners(Used(Slot));
			FStaticProjectorVertex& Vertex = Surface->Vertices(Slot);
			Vertex.WorldPosition = Corner.World;
			Vertex.Normal = Corner.Normal;
			Vertex.Attenuation = Corner.Strength;
			Vertex.ProjectedPosition = Corner.Projected;
			if (Surface->BaseMaterial)
			{
				Surface->BaseUVs(Slot).U = Corner.U;
				Surface->BaseUVs(Slot).V = Corner.V;
			}
		}
		Surface->RenderInfo = RenderInfo->AddReference();
		Actor->StaticMeshProjectors.AddItem(Surface);
	}

	for (INT Slot = 0; Slot < Used.Num(); ++Slot)
		Corners(Used(Slot)).Slot = INDEX_NONE;
	Used.Empty();
}

}

void ProjectOnStaticMesh(AActor* Actor, FProjectorRenderInfo* RenderInfo)
{
	guard(ProjectOnStaticMesh);

	// A picture that does not widen never reached static meshes, the maps are made with that.
	if (!RenderInfo->Projector->FOV)
		return;

	FMeshCutter Cutter(Actor, RenderInfo);
	for (INT Section = 0; Section < Actor->StaticMesh->Sections.Num(); ++Section)
		Cutter.CoverSection(Section);

	unguard;
}
