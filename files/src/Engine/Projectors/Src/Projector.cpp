// Projectors: where their light goes and which surfaces and actors it reaches.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(AProjector);
IMPLEMENT_CLASS(AShadowProjector);

namespace
{

struct FProjectorAxes
{
	FVector Forward, Up, Left;

	explicit FProjectorAxes(const FRotator& Rotation)
	{
		const FCoords Axes = GMath.UnitCoords / Rotation;
		Forward = Axes.XAxis;
		Up = Axes.ZAxis;
		Left = -Axes.YAxis;
	}
};

FLOAT HalfAngle(INT Degrees)
{
	return Degrees * (FLOAT)PI / 360.f;
}

// The point from which the light spreads.
FVector LightSource(const AProjector& Projector, const FVector& Forward)
{
	const FLOAT Width = Projector.DrawScale * Projector.ProjTexture->MaterialUSize();
	return Projector.Location - Forward * (0.5f * Width / appTan(HalfAngle(Projector.FOV)));
}

// World to picture: u and v from 0 to 1 after the division by z.
FMatrix WideningMatrix(const FVector& Source, const FProjectorAxes& Axes, FLOAT Tangent)
{
	const FLOAT Scale = 0.5f / Tangent;
	const FMatrix Picture(FPlane(Scale, 0, 0, 0), FPlane(0, Scale, 0, 0), FPlane(0.5f, 0.5f, 1, 0), FPlane(0, 0, 0, 1));
	return FCoords(Source, -Axes.Left, -Axes.Up, Axes.Forward).Matrix() * Picture;
}

}

void AProjector::CalcMatrix()
{
	guard(AProjector::CalcMatrix);

	if (!ProjTexture)
		return;

	const FProjectorAxes Axes(Rotation);
	const FLOAT Width = DrawScale * ProjTexture->MaterialUSize(), Height = DrawScale * ProjTexture->MaterialVSize();

	// The corners at the projector lie on the circle around the picture. One that turns by itself reaches further.
	const FLOAT Radius = 0.5f * appSqrt(Width * Width + Height * Height);
	const FVector Corners[4] = {Axes.Up + Axes.Left, Axes.Up - Axes.Left, -Axes.Up - Axes.Left, -Axes.Up + Axes.Left};
	for (INT Corner = 0; Corner < 4; ++Corner)
		FrustumVertices[Corner] = Location + Radius * (Physics == PHYS_Rotating ? Corners[Corner] : Corners[Corner].SafeNormal());

	FrustumPlanes[0] = FPlane(Location, Axes.Forward);
	if (FOV == 0)
	{
		// A shaft with its sides across the diagonals of the picture.
		for (INT Corner = 0; Corner < 4; ++Corner)
		{
			FrustumPlanes[1 + Corner] = FPlane(FrustumVertices[Corner], -Corners[Corner].SafeNormal());
			FrustumVertices[4 + Corner] = FrustumVertices[Corner] + MaxTraceDistance * Axes.Forward;
		}
		Matrix = FCoords(Location + 0.5f * Width * Axes.Left + 0.5f * Height * Axes.Up,
			-Axes.Left / Width, -Axes.Up / Height, Axes.Forward).Matrix();
	}
	else
	{
		const FLOAT Angle = HalfAngle(FOV);
		const FVector Source = LightSource(*this, Axes.Forward);
		const FLOAT Reach = MaxTraceDistance / appCos(Angle);
		for (INT Corner = 0; Corner < 4; ++Corner)
		{
			FrustumPlanes[1 + Corner] = FPlane(Source, FrustumVertices[(Corner + 1) % 4], FrustumVertices[Corner]);
			FrustumVertices[4 + Corner] = FrustumVertices[Corner] + Reach * (FrustumVertices[Corner] - Source).SafeNormal();
		}
		Matrix = WideningMatrix(Source, Axes, appTan(Angle));
	}
	FrustumPlanes[5] = FPlane(FrustumVertices[7], -Axes.Forward);

	if (bGradient && GradientTexture)
	{
		// The first and the last row of the picture stay outside.
		const FLOAT Rows = GradientTexture->VSize;
		GradientMatrix = FCoords(Location - Axes.Forward * (MaxTraceDistance / Rows), FVector(0, 0, 0),
			Axes.Forward / (MaxTraceDistance * Rows / (Rows - 2.f)), FVector(0, 0, 0)).Matrix();
	}

	Box.Init();
	for (const FVector& Corner : FrustumVertices)
		Box += Corner;

	if (RenderInfo)
		RenderInfo->Matrix = Matrix;

	unguard;
}

void AProjector::Attach()
{
	guard(AProjector::Attach);
	FUNC_CLOCK(AttachCyc, GStats.DWORDStats(GEngineStats.STATS_Projector_AttachCycles));

	if (!ProjTexture || Level->NetMode == NM_DedicatedServer)
		return;

	CalcMatrix();
	if (GIsEditor)
	{
		OldLocation = Location;
		SetZone(0, 1);
	}

	// Maps of the console hide the projector behind its stored triangles.
	if (StaticPrims.Num())
	{
		const AActor* Default = GetClass()->GetDefaultActor();
		StaticPrims.Empty();
		bHidden = Default->bHidden;
		DrawType = Default->DrawType;
	}

	if (!RenderInfo)
	{
		RenderInfo = NEW FProjectorRenderInfo(this);
		RenderInfo->AddReference();
	}

	if (bDynamicAttach)
	{
		XLevel->DynamicProjectors.AddItem(RenderInfo->AddReference());
		return;
	}
	if (bProjectTerrain)
		ProjectOnTerrain();
	if (bProjectBSP)
		ProjectOnBsp();
	if (bProjectStaticMesh || bProjectActor)
		ProjectOnActors();

	unguard;
}

void AProjector::ProjectOnTerrain()
{
	guard(AProjector::ProjectOnTerrain);

	for (INT Index = 0; Index < Region.Zone->Terrains.Num(); ++Index)
	{
		ATerrainInfo* Terrain = Region.Zone->Terrains(Index);
		if (!Terrain->bAcceptsProjectors)
			continue;

		const INT Size = Terrain->TerrainSectorSize;
		const FBox Reach = Box.TransformBy(Terrain->ToHeightmap);
		const INT MinX = appFloor(Reach.Min.X), MaxX = appFloor(Reach.Max.X);
		const INT MinY = appFloor(Reach.Min.Y), MaxY = appFloor(Reach.Max.Y);

		for (INT Y = Max(MinY / Size, 0); Y <= Min(MaxY / Size, Terrain->SectorsY - 1); ++Y)
		{
			for (INT X = Max(MinX / Size, 0); X <= Min(MaxX / Size, Terrain->SectorsX - 1); ++X)
			{
				UTerrainSector* Sector = Terrain->Sectors(X + Y * Terrain->SectorsX);
				if (!Sector->BoundingBox.Intersect(Box))
					continue;
				const INT LastX = Sector->QuadsX - 1, LastY = Sector->QuadsY - 1;
				Sector->AttachProjector(this, RenderInfo,
					Clamp(MinX - X * Size, 0, LastX), Clamp(MinY - Y * Size, 0, LastY),
					Clamp(MaxX - X * Size, 0, LastX), Clamp(MaxY - Y * Size, 0, LastY));
			}
		}
	}

	unguard;
}

void AProjector::ProjectOnBsp()
{
	guard(AProjector::ProjectOnBsp);

	UModel* Model = XLevel->Model;
	TArray<INT> Nodes;
	Model->ConvexVolumeMultiCheck(Box, FrustumPlanes, 6, Rotation.Vector(), Nodes);
	for (INT Index = 0; Index < Nodes.Num(); ++Index)
		Model->AttachProjector(Nodes(Index), RenderInfo, bClipBSP ? FrustumPlanes : NULL);

	unguard;
}

void AProjector::ProjectOnActors()
{
	guard(AProjector::ProjectOnActors);

	if (!XLevel->Hash)
		return;

	FMemMark Mark(GMem);
	for (FCheckResult* Hit = XLevel->Hash->ActorEncroachmentCheck(GMem, this, Location, Rotation, TRACE_AcceptProjectors, 0); Hit; Hit = Hit->GetNext())
	{
		AActor* Actor = Hit->Actor;
		if (!Actor->bAcceptsProjectors || (ProjectTag != NAME_None && Actor->Tag != ProjectTag))
			continue;
		if (Actor->StaticMesh ? !bProjectStaticMesh : !bProjectActor)
			continue;

		// What stays in its place gets the triangles that are lit, everything else is lit as a whole.
		if (Actor->StaticMesh && Actor->bStatic && Actor->StaticMesh->IndexBuffer.Indices.Num())
		{
			RemoveExpiredProjections(Actor->StaticMeshProjectors, Level->TimeSeconds);
			ProjectOnStaticMesh(Actor, RenderInfo);
		}
		else
			Actor->AttachProjector(this);
	}
	Mark.Pop();

	unguard;
}

void AProjector::Detach(UBOOL Force)
{
	guard(AProjector::Detach);

	if (RenderInfo)
	{
		// The surfaces let go of it when they are drawn the next time.
		RenderInfo->Expires = Level->TimeSeconds ? Level->TimeSeconds : -1;
		if (Force)
			RenderInfo->LastRenderTime = 0;
		Abandon();
	}
	StaticPrims.Empty();

	unguard;
}

// The picture stays where it is, without the projector.
void AProjector::Abandon()
{
	guard(AProjector::Abandon);

	if (RenderInfo)
	{
		RenderInfo->Projector = NULL;
		RenderInfo->RemoveReference();
		RenderInfo = NULL;
	}

	unguard;
}

void AProjector::UpdateParticleMaterial(UParticleMaterial* ParticleMaterial, INT ProjectorIndex)
{
	auto& Entry = ParticleMaterial->Projectors[ProjectorIndex];
	Entry.BitmapMaterial = Cast<UBitmapMaterial>(ProjTexture);
	Entry.Matrix = Matrix;
	Entry.Projected = FOV != 0;
	Entry.BlendMode = FrameBufferBlendingOp;
}

// Script functions.

void AProjector::AttachProjector()
{
	Attach();
}
SCRIPT_BODY(AProjector, AttachProjector)

void AProjector::DetachProjector(Script::Optional<UBOOL> Force)
{
	Detach(Force.Or(0));
}
SCRIPT_BODY(AProjector, DetachProjector)

void AProjector::AbandonProjector(Script::Optional<FLOAT> Lifetime)
{
	if (RenderInfo && Lifetime.Or(0.f) != 0.f)
		RenderInfo->Expires = Level->TimeSeconds + Lifetime.Value;
}
SCRIPT_BODY(AProjector, AbandonProjector)

// An actor keeps the projectors that shine on it. Those that are over leave the list when the next one comes.
void AActor::AttachProjector(AProjector* Projector)
{
	FProjectorRenderInfo* const Info = Projector->GetRenderInfo();
	if (!Info)
		return;
	for (INT Index = Projectors.Num() - 1; Index >= 0; --Index)
		if (!Projectors(Index)->Render(Level->TimeSeconds))
			Projectors.Remove(Index);

	if (Projectors.FindItemIndex(Info) == INDEX_NONE)
	{
		Projectors.AddItem(Info);
		Info->AddReference();
	}
}

void AActor::DetachProjector(AProjector* Projector)
{
	const INT Index = Projector->RenderInfo ? Projectors.FindItemIndex(Projector->RenderInfo) : INDEX_NONE;
	if (Index != INDEX_NONE)
	{
		Projectors.Remove(Index);
		Projector->RenderInfo->RemoveReference();
	}
}

// Whose list is used. What only decorates another actor has no light of its own.
AActor* AActor::GetProjectorBase()
{
	return !bCollideActors && bAcceptsProjectors && Base ? Base->GetProjectorBase() : this;
}

void AProjector::AttachActor(AActor* Actor)
{
	if (RenderInfo && Actor && UTexture::__Client->Projectors)
		Actor->AttachProjector(this);
}
SCRIPT_BODY(AProjector, AttachActor)

void AProjector::DetachActor(AActor* Actor)
{
	if (Actor)
		Actor->DetachProjector(this);
}
SCRIPT_BODY(AProjector, DetachActor)

void AProjector::Update()
{
	CalcMatrix();
}
SCRIPT_BODY(AProjector, Update)

// Actor interface.

UPrimitive* AProjector::GetPrimitive()
{
	return UProjectorPrimitive::GetStaticInstance();
}

UBOOL AProjector::ShouldTrace(AActor* SourceActor, DWORD TraceFlags)
{
	return (TraceFlags & TRACE_Projectors) || Super::ShouldTrace(SourceActor, TraceFlags);
}

void AProjector::TickSpecial(FLOAT DeltaSeconds)
{
	if (Physics == PHYS_Rotating)
		CalcMatrix();
}

void AProjector::Destroy()
{
	Detach(1);
	Super::Destroy();
}

void AProjector::PostEditChange()
{
	Super::PostEditChange();
	Detach(1);
	Attach();
}

void AProjector::PostEditLoad()
{
	Super::PostEditLoad();
	SetZone(0, 0);
	Attach();
}

void AProjector::PostEditMove()
{
	Super::PostEditMove();
	if (OldLocation != Location)
	{
		Detach(1);
		Attach();
	}
}

void AProjector::RenderWireframe(FRenderInterface* RI)
{
	guard(AProjector::RenderWireframe);

	const FColor Edge(0, 255, 255), Ray(0, 100, 255), Bounds(255, 255, 0);
	const UBOOL Widens = ProjTexture && FOV > 1;
	const FVector Source = Widens ? LightSource(*this, FProjectorAxes(Rotation).Forward) : Location;

	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher Lines(RI);
	for (INT Corner = 0; Corner < 4; ++Corner)
	{
		const INT Next = (Corner + 1) % 4;
		Lines.DrawLine(FrustumVertices[Corner], FrustumVertices[Next], Edge);
		Lines.DrawLine(FrustumVertices[4 + Corner], FrustumVertices[4 + Next], Edge);
		Lines.DrawLine(FrustumVertices[Corner], FrustumVertices[4 + Corner], Edge);
		if (Widens)
			Lines.DrawLine(FrustumVertices[Corner], Source, Ray);
	}
	Lines.DrawBox(Box, Bounds);

	unguard;
}

void AProjector::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	RenderWireframe(RI);
	Super::RenderEditorSelected(SceneNode, RI, FDA);
}
