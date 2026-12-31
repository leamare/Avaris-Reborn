// A band behind something that moves, a blade for example: it keeps where the edge was in the last moments.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ParticleDrawing.h"

IMPLEMENT_CLASS(UUCRibbonEmitter);

void UUCRibbonEmitter::PostLoad()
{
	guard(UUCRibbonEmitter::PostLoad);
	MaxParticles = 1;
	Super::PostLoad();
	unguard;
}

void UUCRibbonEmitter::PostEditChange()
{
	guard(UUCRibbonEmitter::PostEditChange);
	MaxParticles = 1;
	Super::PostEditChange();
	unguard;
}

void UUCRibbonEmitter::StartTimers()
{
	RealSampleRate = 1.f / SampleRate;		// Seconds between two points.
	RealDecayRate = 1.f / DecayRate;
	RealNumPoints = NumPoints;
	SampleTimer = RealSampleRate;
	DecayTimer = -RealSampleRate;
}

void UUCRibbonEmitter::Initialize(INT InMaxParticles)
{
	guard(UUCRibbonEmitter::Initialize);
	Super::Initialize(InMaxParticles);
	StartTimers();
	SheetsUsed = Max(NumSheets, 1);
	unguard;
}

void UUCRibbonEmitter::CleanUp()
{
	guard(UUCRibbonEmitter::CleanUp);
	Super::CleanUp();
	if (bSamplePoints)
		RibbonPoints.Empty();
	unguard;
}

void UUCRibbonEmitter::SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset)
{
	guard(UUCRibbonEmitter::SpawnParticle);
	Super::SpawnParticle(Index, SpawnTime, Flags, SpawnFlags, LocalLocationOffset);
	if (bSamplePoints)
		RibbonPoints.Empty();
	StartTimers();
	unguard;
}

// The actor to which a relative ribbon belongs.
AActor* UUCRibbonEmitter::GetReference() const
{
	const UBOOL OnBones = GetPointAxisFrom == PAXIS_BoneNormal || GetPointAxisFrom == PAXIS_StartBoneDirection;
	return OnBones && Owner->Owner ? Owner->Owner : Owner;
}

FVector UUCRibbonEmitter::GetFixedAxis() const
{
	const FCoords Turned = GMath.UnitCoords / Owner->Rotation;
	switch (GetPointAxisFrom)
	{
	case PAXIS_OwnerX:
		return Turned.XAxis;
	case PAXIS_OwnerY:
		return Turned.YAxis;
	case PAXIS_OwnerZ:
		return Turned.ZAxis;
	case PAXIS_AxisNormal:
		return AxisNormal.SafeNormal();
	default:
		return FVector(0, 0, 1);
	}
}

// Where the edge is now. 0 if it cannot be found.
UBOOL UUCRibbonEmitter::SamplePoint(FRibbonPoint& Point)
{
	guard(UUCRibbonEmitter::SamplePoint);

	const UBOOL Relative = CoordinateSystem == PTCS_Relative;
	const AActor* const Reference = GetReference();
	const FCoords ToReference = GMath.UnitCoords / Reference->Rotation;
	AActor* const Carrier = Owner->Owner;
	Point.Width = RibbonWidth;

	const UBOOL OnBones = bUseBones && Carrier && Carrier->Mesh && Carrier->Mesh->IsA(USkeletalMesh::StaticClass()) && BoneNameStart != NAME_None;
	USkeletalMeshInstance* const Skeleton = OnBones ? Cast<USkeletalMeshInstance>(Carrier->Mesh->MeshGetInstance(Carrier)) : NULL;
	if (OnBones && !Skeleton)
		return 0;

	const INT StartBone = Skeleton ? Skeleton->MatchRefBone(BoneNameStart) : -1;
	const INT EndBone = Skeleton ? Skeleton->MatchRefBone(BoneNameEnd) : -1;
	if (Skeleton && StartBone < 0)
	{
		warnf(TEXT("Bone %s of a ribbon is not in mesh %s of %s, the axis of the ribbon is used"), *BoneNameStart, Carrier->Mesh->GetName(), Carrier->GetName());
		bUseBones = 0;
		GetPointAxisFrom = PAXIS_AxisNormal;
	}
	else if (Skeleton && EndBone < 0 && GetPointAxisFrom == PAXIS_BoneNormal)
	{
		warnf(TEXT("Bone %s of a ribbon is not in mesh %s of %s, the direction of bone %s is used"), *BoneNameEnd, Carrier->Mesh->GetName(), Carrier->GetName(), *BoneNameStart);
		GetPointAxisFrom = PAXIS_StartBoneDirection;
	}

	FVector Axis = GetFixedAxis();
	if (StartBone < 0)
	{
		Point.Location = Owner->Location + StartLocationOffset;
		if (Relative)
			Point.Location -= Reference->Location;
		Point.AxisNormal = Axis.TransformVectorBy(GMath.UnitCoords * RotationOffset);
		return !Point.AxisNormal.IsZero();
	}

	auto FromBone = [&](INT Bone, const FVector& Offset)
	{
		return Skeleton->GetBoneCoords(Bone).Origin + Offset.TransformVectorBy(GMath.UnitCoords * Skeleton->GetBoneRotation(Bone, 1));
	};
	auto Turn = [&](const FVector& Direction)
	{
		const FVector Local = Relative ? Direction.TransformVectorBy(ToReference) : Direction;
		return Local.TransformVectorBy(GMath.UnitCoords * RotationOffset);
	};

	Point.Location = FromBone(StartBone, StartBoneOffset);
	if (EndBone >= 0)
	{
		const FVector Between = FromBone(EndBone, EndBoneOffset) - Point.Location;
		const FLOAT Distance = Between.Size();
		if (bUseBoneDistance)
			Point.Width = Distance;
		if (!Relative)
			Point.Location += Turn(Between.SafeNormal()) * Distance / 2.f;
		if (GetPointAxisFrom == PAXIS_BoneNormal)
			Axis = Between.SafeNormal();
	}
	else if (GetPointAxisFrom == PAXIS_StartBoneDirection)
		Axis = Skeleton->GetBoneRotation(StartBone, 1).Vector().SafeNormal();
	if (Relative)
		Point.Location = (Point.Location - Reference->Location).TransformVectorBy(ToReference);
	Point.AxisNormal = Turn(Axis);
	return !Point.AxisNormal.IsZero();

	unguard;
}

INT UUCRibbonEmitter::UpdateParticles(FLOAT DeltaTime)
{
	guard(UUCRibbonEmitter::UpdateParticles);

	const INT Alive = Super::UpdateParticles(DeltaTime);
	FParticle* const Particle = Owner && Particles.Num() ? GetActiveParticle(0) : NULL;
	if (!Particle || !Owner->Base || Owner->Base->bDeleteMe)
		return Alive;

	Particle->Location = Owner->Location;
	RibbonWidth -= WidthDecay * DeltaTime;
	for (INT Index = 0; Index < RibbonPoints.Num(); ++Index)
	{
		const FRibbonPoint& Point = RibbonPoints(Index);
		const FVector Edge = Point.AxisNormal * Point.Width;
		BoundingBox += Point.Location + Edge * (1.f - PointOriginOffset);
		BoundingBox += Point.Location - Edge * PointOriginOffset;
	}

	FRibbonPoint Now;
	if (!bSamplePoints || !SamplePoint(Now))
		return RibbonPoints.Num();

	// The first point stays at the edge.
	const UBOOL IsFirst = !RibbonPoints.Num();
	if (IsFirst)
		RibbonPoints.Insert(0);
	RibbonPoints(0) = Now;

	const FVector Drift = Particle->Velocity.TransformVectorBy(GMath.UnitCoords * Owner->Rotation) * DeltaTime;
	for (INT Index = 1; Index < RibbonPoints.Num(); ++Index)
		RibbonPoints(Index).Location += Drift;
	LastSampledPoint.Location += Drift;

	SampleTimer += DeltaTime;
	if (SampleTimer >= RealSampleRate && (IsFirst || FDist(LastSampledPoint.Location, Now.Location) >= MinSampleDist
		|| (LastSampledPoint.AxisNormal | Now.AxisNormal) <= MinSampleDot))
	{
		RibbonPoints.Insert(1);
		RibbonPoints(1) = Now;
		LastSampledPoint = Now;
		SampleTimer = 0.f;
		bDecaying = 0;
	}
	if (RibbonPoints.Num() > RealNumPoints)
		RibbonPoints.Remove(RibbonPoints.Num() - 1);

	if (KillPending && bDecayPoints && RealDecayRate > 0)
	{
		DecayTimer += DeltaTime;
		if (DecayTimer >= RealDecayRate && RibbonPoints.Num() > 1)
		{
			for (; RibbonPoints.Num() && DecayTimer > 0; DecayTimer -= RealDecayRate)
				RibbonPoints.Remove(RibbonPoints.Num() - 1);
			DecayTimer = 0.f;
			bDecaying = 1;
		}
	}
	return RibbonPoints.Num();

	unguard;
}

void UUCRibbonEmitter::FillVertices(FParticleStripVertex* Vertex, INT Sheet)
{
	const FParticle& Particle = *GetParticle(0);
	const INT Count = RibbonPoints.Num();
	const FLOAT Alpha = Clamp(SampleTimer, 0.f, RealSampleRate) / RealSampleRate;		// How far it is to the next point.
	const UBOOL Dying = bDecayPoints && bDecaying;
	const UBOOL Slides = bSamplePoints && (Count == RealNumPoints || Dying);
	const UBOOL Grows = bSamplePoints && !bDecaying && Count < RealNumPoints;

	FLOAT Scale = UseSizeScale ? Particle.Size.X : 1.f;
	if (bUseSheetScale && SheetScale.Num())
		Scale *= SheetScale(Sheet % SheetScale.Num());
	const INT Angle = 0x8000 * Sheet / SheetsUsed;

	// The edges. The second point and the last one slide, so that the ribbon does not jump with each new point.
	TArray<FVector> Top(Count), Bottom(Count);
	FLOAT TopLength = 0.f, BottomLength = 0.f;
	for (INT Index = 0; Index < Count; ++Index)
	{
		const FRibbonPoint& Point = RibbonPoints(Index);
		FVector Axis = Point.AxisNormal;
		if (Angle)
		{
			FVector Along(0, 0, 0);
			if (Index > 1)
				Along = (Point.Location - RibbonPoints(Index - 1).Location).SafeNormal();
			for (INT Next = Index + 1; Index <= 1 && Next <= Index + 2 && Next < Count && Along.IsZero(); ++Next)
				Along = (RibbonPoints(Next).Location - Point.Location).SafeNormal();
			if (!Along.IsZero())
				Axis = Axis.RotateAngleAxis(Angle, Along);
		}
		Axis *= Point.Width * Scale;
		Top(Index) = Point.Location + Axis * (1.f - PointOriginOffset);
		Bottom(Index) = Point.Location - Axis * PointOriginOffset;
		if (!Index)
			continue;
		if (Slides && ((Index == 1 && !bDecaying) || (Index == Count - 1 && !Grows)))
		{
			Top(Index) = Lerp(Top(Index), Top(Index - 1), Alpha);
			Bottom(Index) = Lerp(Bottom(Index), Bottom(Index - 1), Alpha);
		}
		TopLength += FDist(Top(Index), Top(Index - 1));
		BottomLength += FDist(Bottom(Index), Bottom(Index - 1));
	}

	// The texture goes from the first point to the last one. It slides too.
	FLOAT Step = 1.f / (Count - 1), Shift = Alpha;
	if (Slides && bDecaying)
	{
		if (Count > 2)
			Step = Lerp(Step, 1.f / (Count - 2), Alpha);
		Shift = 0.f;
	}
	else if (Grows)
		Step = Lerp(Step, 1.f / Count, Alpha);

	FLOAT TopWay = 0.f, BottomWay = 0.f;
	for (INT Index = 0; Index < Count; ++Index)
	{
		FLOAT TopU = 0.f, BottomU = 0.f;
		if (Index == Count - 1)
			TopU = BottomU = 1.f;
		else if (Index && bLengthBasedTextureU)
		{
			TopU = TopWay += FDist(Top(Index), Top(Index - 1)) / TopLength;
			BottomU = BottomWay += FDist(Bottom(Index), Bottom(Index - 1)) / BottomLength;
		}
		else if (Index)
			TopU = BottomU = Clamp(Step * Index + Shift * Step, 0.f, 1.f);

		FColor Color = Particle.Color;
		if (bFadeRibbonAlpha)
			Color.A = appTrunc(Color.A * (FLOAT)(Count - Index) / Count);
		(Vertex++)->Set(Top(Index), Color, TopU * RibbonTextureUScale, 0.f);
		(Vertex++)->Set(Bottom(Index), Color, BottomU * RibbonTextureUScale, RibbonTextureVScale);
	}
}

INT UUCRibbonEmitter::RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(UUCRibbonEmitter::RenderParticles);

	Super::RenderParticles(DynActor, SceneNode, Lights, RI);
	const INT PerSheet = 2 * RibbonPoints.Num();
	if (PerSheet < 4 || !Particles.Num() || !GetActiveParticle(0))
		return 0;

	const AActor* const Reference = GetReference();
	RI->SetTransform(TT_LocalToWorld, CoordinateSystem == PTCS_Relative
		? FRotationMatrix(Reference->Rotation) * FTranslationMatrix(Reference->Location) : FMatrix::Identity);
	RI->EnableLighting(0, 1);
	Particles::SetMaterial(*this, { Texture, BlendBetweenSubdivisions && !UseRandomSubdivision }, SceneNode, RI);

	auto Vertices = Particles::VertexSource<FParticleStripVertex>(SheetsUsed * PerSheet, [&](FParticleStripVertex* Target)
	{
		for (INT Sheet = 0; Sheet < SheetsUsed; ++Sheet)
			FillVertices(Target + Sheet * PerSheet, Sheet);
	});
	Particles::TIndexSource Indices(SheetsUsed * PerSheet, [&](_WORD* Target)
	{
		for (INT Index = 0; Index < SheetsUsed * PerSheet; ++Index)
			Target[Index] = Index;
	});
	const INT FirstVertex = RI->SetDynamicStream(0, &Vertices);
	const INT FirstIndex = RI->SetDynamicIndexBuffer(&Indices, FirstVertex);
	for (INT Sheet = 0; Sheet < SheetsUsed; ++Sheet)
		RI->DrawPrimitive(PT_TriangleStrip, FirstIndex + Sheet * PerSheet, PerSheet - 2, 0, SheetsUsed * PerSheet - 1);
	return 1;

	unguard;
}
