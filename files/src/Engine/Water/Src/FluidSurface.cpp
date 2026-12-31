// The waves of a fluid surface, what makes them and what collides with the water.
//
// WebGL Water by Evan Wallace (https://github.com/evanw/webgl-water, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(AFluidSurfaceInfo);
IMPLEMENT_CLASS(UFluidSurfacePrimitive);
IMPLEMENT_CLASS(AFluidSurfaceOscillator);

SCRIPT_NATIVE(AFluidSurfaceInfo, CheckTouch)

IMPLEMENT_FUNCTION(AFluidSurfaceInfo, -1, execPling);
void AFluidSurfaceInfo::execPling(FFrame& Stack, RESULT_DECL)
{
	guard(AFluidSurfaceInfo::execPling);
	P_GET_VECTOR(Position);
	P_GET_FLOAT(Strength);
	P_GET_FLOAT_OPTX(Radius, 0.f);
	P_FINISH;
	Pling(Position, Strength, Radius);
	unguardexec;
}

namespace
{

const FLOAT HexagonRowStep = 0.866025f;	// Half the root of three: the height of a triangle with equal sides.
const FLOAT HalfThickness = 5.f;
const INT LargestSide = 255;			// The indices have 16 bits.

}

FLOAT AFluidSurfaceInfo::RowStep() const
{
	return FluidGridType == FGT_Hexagonal ? HexagonRowStep * FluidGridSpacing : FluidGridSpacing;
}

void AFluidSurfaceInfo::Init()
{
	guard(AFluidSurfaceInfo::Init);

	FluidXSize = Clamp(FluidXSize, 0, LargestSide);
	FluidYSize = Clamp(FluidYSize, 0, LargestSide);

	const INT NumPoints = FluidXSize * FluidYSize;
	if (NumPoints != Verts0.Num())
	{
		// The still points come from the file of the level, so they are only lost when the size is changed later.
		if (Verts0.Num())
			ClampBitmap.Empty();
		Verts0.Empty();
		Verts1.Empty();
		VertAlpha.Empty();
		Verts0.AddZeroed(NumPoints);
		Verts1.AddZeroed(NumPoints);
		VertAlpha.AddZeroed(NumPoints);
		LatestVerts = 0;
	}
	const INT NumWords = (NumPoints + 31) / 32;
	if (ClampBitmap.Num() > NumWords)
		ClampBitmap.Remove(NumWords, ClampBitmap.Num() - NumWords);
	else
		ClampBitmap.AddZeroed(NumWords - ClampBitmap.Num());

	const FVector Corner(0.5f * (FluidXSize - 1) * FluidGridSpacing, 0.5f * (FluidYSize - 1) * RowStep(), 0.f);
	const FVector Height(0.f, 0.f, HalfThickness);
	FluidOrigin = -Corner;
	FluidBoundingBox.Init();
	FluidBoundingBox += -Corner - Height;
	FluidBoundingBox += Corner + Height;

	if (GetLevel())
		ClearRenderData();

	unguard;
}

void AFluidSurfaceInfo::PostLoad()
{
	Super::PostLoad();
	Init();
}

void AFluidSurfaceInfo::PostEditChange()
{
	Super::PostEditChange();
	Init();
}

void AFluidSurfaceInfo::PostEditMove()
{
	Super::PostEditMove();
	Init();
}

void AFluidSurfaceInfo::Spawned()
{
	Super::Spawned();
	Init();
}

UPrimitive* AFluidSurfaceInfo::GetPrimitive()
{
	if (!Primitive)
	{
		Primitive = ConstructObject<UFluidSurfacePrimitive>(UFluidSurfacePrimitive::StaticClass(), GetOuter());
		Primitive->FluidInfo = this;
	}
	return Primitive;
}

// Where a wave looks for its points. The columns are moved here and not the rows, unlike in the picture: the still
// points in the levels were found this way.
FVector AFluidSurfaceInfo::PointPosition(INT X, INT Y) const
{
	const FLOAT Shift = FluidGridType == FGT_Hexagonal && (X & 1) ? 0.5f : 0.f;
	return FluidOrigin + FVector((X + Shift) * FluidGridSpacing, Y * RowStep(), 0.f);
}

FVector AFluidSurfaceInfo::PointInWorld(INT X, INT Y) const
{
	return LocalToWorld().TransformFVector(PointPosition(X, Y));
}

void AFluidSurfaceInfo::NearestPoint(const FVector& Position, INT& X, INT& Y) const
{
	const FVector Local = WorldToLocal().TransformFVector(Position) - FluidOrigin;
	X = Clamp(appRound(Local.X / FluidGridSpacing), 0, FluidXSize - 1);
	Y = Clamp(appRound(Local.Y / RowStep()), 0, FluidYSize - 1);
}

void AFluidSurfaceInfo::PlingVertex(INT X, INT Y, FLOAT Strength)
{
	const INT Point = PointIndex(X, Y);
	if (!IsInside(X, Y) || IsClamped(Point))
		return;

	Newest()[Point] += Strength / UpdateRate;
}

void AFluidSurfaceInfo::Pling(const FVector& Position, FLOAT Strength, FLOAT Radius)
{
	guard(AFluidSurfaceInfo::Pling);

	if (UpdateRate <= 0.f || FluidGridSpacing <= 0.f)
		return;

	INT HitX, HitY;
	NearestPoint(Position, HitX, HitY);
	if (Radius <= 0.01f)
	{
		PlingVertex(HitX, HitY, Strength);
		return;
	}

	// The push has the shape of half a ball.
	const FVector Center = WorldToLocal().TransformFVector(Position);
	const INT Columns = appCeil(Radius / FluidGridSpacing), Rows = appCeil(Radius / RowStep());
	for (INT Y = Max(HitY - Rows, 1); Y <= Min(HitY + Rows, FluidYSize - 2); ++Y)
		for (INT X = Max(HitX - Columns, 1); X <= Min(HitX + Columns, FluidXSize - 2); ++X)
		{
			const FLOAT Left = Square(Radius) - (PointPosition(X, Y) - Center).SizeSquared2D();
			if (Left > 0.f)
				PlingVertex(X, Y, appSqrt(Left) / Radius * Strength);
		}

	unguard;
}

// One step of the waves: every point is pulled towards the height of its neighbours.
void AFluidSurfaceInfo::Spread(FLOAT DeltaTime)
{
	guard(AFluidSurfaceInfo::Spread);

	// The new heights are written over the ones of one step before.
	const FLOAT* Now = Newest();
	LatestVerts = !LatestVerts;
	FLOAT* Next = Newest();

	const UBOOL bHexagonal = FluidGridType == FGT_Hexagonal;
	const INT NumNeighbours = bHexagonal ? 6 : 4;
	const FLOAT Kept = 1.f - FluidDamping * DeltaTime;
	const FLOAT Pull = Square(FluidSpeed * DeltaTime);
	const FLOAT PerArea = 1.f / Square(FluidGridSpacing);

	for (INT Y = 1; Y < FluidYSize - 1; ++Y)
	{
		// The neighbours in the other rows: straight across, and the one beside it to which the row is moved.
		const INT Across = FluidXSize, Beside = bHexagonal ? ((Y & 1) ? 1 : -1) : 0;
		for (INT Point = PointIndex(1, Y), End = Point + FluidXSize - 2; Point < End; ++Point)
		{
			if (IsClamped(Point))
				continue;

			const FLOAT Height = Now[Point];
			FLOAT Sum = Now[Point - 1] + Now[Point + 1] + Now[Point - Across] + Now[Point + Across];
			if (bHexagonal)
				Sum += Now[Point - Across + Beside] + Now[Point + Across + Beside];
			const FLOAT Curve = PerArea * (Sum - NumNeighbours * Height);

			Next[Point] = Kept * (Pull * Curve + 2.f * Height - Next[Point]);
			VertAlpha(Point) = Clamp<INT>(appRound(Curve * AlphaCurveScale + Next[Point] * AlphaHeightScale), 0, AlphaMax);
		}
	}

	unguard;
}

void AFluidSurfaceInfo::Step(FLOAT DeltaTime)
{
	guard(AFluidSurfaceInfo::Step);
	FUNC_CLOCK(Simulate, GStats.DWORDStats(GEngineStats.STATS_Fluid_SimulateCycles));

	// Whoever moves through the water stirs it.
	for (INT Index = 0; Index < Touching.Num(); ++Index)
	{
		AActor* Other = Touching(Index);
		if (Other && Other->bDisturbFluidSurface && !Other->bDeleteMe)
			Pling(Other->Location, RippleVelocityFactor * Other->Velocity.TransformVectorBy(ToLocal()).Size2D(), Other->CollisionRadius);
	}

	for (INT Left = appFloor(FluidNoiseFrequency * DeltaTime); Left > 0; --Left)
	{
		const INT X = 1 + appRand() % (FluidXSize - 2);
		const INT Y = 1 + appRand() % (FluidYSize - 2);
		if (!IsClamped(PointIndex(X, Y)))
			PlingVertex(X, Y, FluidNoiseStrength.GetRand());
	}

	// In the editor something runs in a circle, to see what the water does.
	if (GIsEditor && TestRipple)
	{
		TestRippleAng += DeltaTime * TestRippleSpeed * (2.f * PI / 65536.f);
		const FLOAT Radius = 0.3f * Max((FluidXSize - 1) * FluidGridSpacing, (FluidYSize - 1) * RowStep());
		Pling(LocalToWorld().TransformFVector(FVector(Radius * appSin(TestRippleAng), Radius * appCos(TestRippleAng), 0.f)), TestRippleStrength, TestRippleRadius);
	}

	for (INT Index = 0; Index < Oscillators.Num(); ++Index)
		if (Oscillators(Index))
			Oscillators(Index)->UpdateOscillation(DeltaTime);

	Spread(DeltaTime);

	unguard;
}

void AFluidSurfaceInfo::FindOscillators()
{
	ULevel* Level = GetLevel();
	for (INT Index = 0; Level && Index < Level->Actors.Num(); ++Index)
	{
		AFluidSurfaceOscillator* Oscillator = Cast<AFluidSurfaceOscillator>(Level->Actors(Index));
		if (Oscillator && !Oscillator->bDeleteMe && Oscillator->FluidInfo == this)
			Oscillators.AddUniqueItem(Oscillator);
	}
}

UBOOL AFluidSurfaceInfo::Tick(FLOAT DeltaTime, ELevelTick TickType)
{
	guard(AFluidSurfaceInfo::Tick);

	if (!Super::Tick(DeltaTime, TickType))
		return 0;
	if (bDeleteMe || (TickType == LEVELTICK_ViewportsOnly && !GIsEditor))
		return 1;
	if (FluidXSize < 3 || FluidYSize < 3 || FluidGridSpacing <= 0.f || UpdateRate <= 0.f)
		return 1;

	// The steps always have the same length, else the waves could grow without end.
	const FLOAT StepTime = 1.f / UpdateRate;
	if (!bHasWarmedUp)
	{
		FindOscillators();
		for (FLOAT Time = 0.f; Time < WarmUpTime; Time += StepTime)
			Step(StepTime);
		bHasWarmedUp = 1;
	}

	// Water that nobody sees stands still.
	if (Level->TimeSeconds - LastRenderTime > 1.f)
		return 1;

	for (TimeRollover += DeltaTime; TimeRollover > StepTime; TimeRollover -= StepTime)
		Step(StepTime);
	return 1;

	unguard;
}

UBOOL AFluidSurfaceInfo::CheckTouch(FVector PawnPos)
{
	guard(AFluidSurfaceInfo::CheckTouch);

	INT X, Y;
	NearestPoint(PawnPos, X, Y);
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck(Hit, this, PointInWorld(X, Y), PawnPos, TRACE_World, FVector(0.f, 0.f, 0.f));
	return !Hit.Actor;

	unguard;
}

// Whether the level or the terrain is over a point of the surface.
UBOOL AFluidSurfaceInfo::IsUnderGround(const FVector& Position)
{
	const FVector NoExtent(0.f, 0.f, 0.f);
	FCheckResult Hit(1.f);
	if (XLevel && XLevel->Model && !XLevel->Model->PointCheck(Hit, NULL, Position, NoExtent, 0))
		return 1;

	if (!ClampTerrain || ClampTerrain->bDeleteMe)
		return 0;
	const FVector Top(Position.X, Position.Y, WORLD_MAX), Bottom(Position.X, Position.Y, -WORLD_MAX);
	return !ClampTerrain->GetPrimitive()->LineCheck(Hit, ClampTerrain, NULL, Bottom, Top, NoExtent, TRACE_World, 0) && Hit.Location.Z > Position.Z;
}

void AFluidSurfaceInfo::FindSolidPoints()
{
	// Actors that hold the water back.
	TArray<AActor*> Solids;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
	{
		AActor* Actor = GetLevel()->Actors(Index);
		if (!Actor || Actor->bDeleteMe)
			continue;
		const ABlockingVolume* Volume = Cast<ABlockingVolume>(Actor);
		const UStaticMesh* Mesh = Actor->IsA(AStaticMeshActor::StaticClass()) ? Actor->StaticMesh : NULL;
		if ((Volume && Volume->bClampFluid) || (Mesh && Mesh->CollisionModel && Mesh->UseSimpleBoxCollision))
			Solids.AddItem(Actor);
	}

	// The border needs no bits, it never moves.
	for (INT Y = 1; Y < FluidYSize - 1; ++Y)
	{
		GWarn->StatusUpdatef(Y, FluidYSize, TEXT("Fluid Checking Against Level."));
		for (INT X = 1; X < FluidXSize - 1; ++X)
		{
			const FVector Position = PointInWorld(X, Y);
			UBOOL bSolid = IsUnderGround(Position);
			for (INT Index = 0; Index < Solids.Num() && !bSolid; ++Index)
			{
				FCheckResult Hit(1.f);
				bSolid = !Solids(Index)->GetPrimitive()->PointCheck(Hit, Solids(Index), Position, FVector(0.f, 0.f, 0.f), 0);
			}
			if (bSolid)
				HoldStill(PointIndex(X, Y));
		}
	}
}

void AFluidSurfaceInfo::RebuildClampedBitmap()
{
	guard(AFluidSurfaceInfo::RebuildClampedBitmap);

	if (!GIsEditor || bHidden || !Verts0.Num())
		return;

	GWarn->BeginSlowTask(TEXT("Rebuilding Fluid Clamp Bitmap"), 1);
	appMemzero(&ClampBitmap(0), ClampBitmap.Num() * sizeof(DWORD));
	appMemzero(&Verts0(0), Verts0.Num() * sizeof(FLOAT));
	appMemzero(&Verts1(0), Verts1.Num() * sizeof(FLOAT));
	FindSolidPoints();
	GWarn->EndSlowTask();

	unguard;
}

/*-----------------------------------------------------------------------------
	Oscillators: something that shakes the water at one place all the time.
-----------------------------------------------------------------------------*/

void AFluidSurfaceOscillator::UpdateOscillation(FLOAT DeltaTime)
{
	guard(AFluidSurfaceOscillator::UpdateOscillation);

	if (bDeleteMe || !FluidInfo || FluidInfo->bDeleteMe)
		return;

	OscTime += DeltaTime;
	FLOAT Push = Strength;
	if (Frequency > 0.0001f)
		Push *= appSin(2.f * PI * (appFmod(OscTime, 1.f / Frequency) * Frequency + Phase / 255.f));
	FluidInfo->Pling(Location, Push, Radius);

	unguard;
}

void AFluidSurfaceOscillator::PostEditChange()
{
	guard(AFluidSurfaceOscillator::PostEditChange);

	// It may have belonged to other water before.
	ULevel* Level = GetLevel();
	if (!Level)
		return;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AFluidSurfaceInfo* Fluid = Cast<AFluidSurfaceInfo>(Level->Actors(Index));
		if (Fluid && !Fluid->bDeleteMe)
			Fluid->Oscillators.RemoveItem(this);
	}
	if (FluidInfo)
		FluidInfo->Oscillators.AddItem(this);

	unguard;
}

void AFluidSurfaceOscillator::Destroy()
{
	guard(AFluidSurfaceOscillator::Destroy);

	Super::Destroy();
	if (FluidInfo)
		FluidInfo->Oscillators.RemoveItem(this);

	unguard;
}

/*-----------------------------------------------------------------------------
	Collision.
-----------------------------------------------------------------------------*/

UBOOL UFluidSurfacePrimitive::LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start, const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	guard(UFluidSurfacePrimitive::LineCheck);

	const FMatrix ToFluid = Owner->WorldToLocal();
	const FVector LocalExtent = Extent.IsZero() ? Extent : FBox(-Extent, Extent).TransformBy(ToFluid).GetExtent();
	FVector Location, Normal;
	FLOAT Time;
	if (!FLineExtentBoxIntersection(FluidInfo->FluidBoundingBox, ToFluid.TransformFVector(Start), ToFluid.TransformFVector(End), LocalExtent, Location, Normal, Time))
		return 1;

	Result.Actor = FluidInfo;
	Result.Item = 0;
	Result.Location = Owner->LocalToWorld().TransformFVector(Location);
	Result.Normal = Normal.TransformVectorBy(GMath.UnitCoords * Owner->Rotation);
	Result.Time = Time;
	Result.Material = FluidInfo->Skins.Num() ? FluidInfo->Skins(0) : NULL;
	return 0;

	unguard;
}

UBOOL UFluidSurfacePrimitive::PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags)
{
	guard(UFluidSurfacePrimitive::PointCheck);

	if (!FluidInfo->FluidBoundingBox.Intersect(FBox(Location - Extent, Location + Extent).TransformBy(Owner->ToLocal())))
		return 1;

	Result.Actor = FluidInfo;
	Result.Normal = FVector(0.f, 0.f, 1.f);
	Result.Location = Location - FVector(0.f, 0.f, Extent.Z);
	return 0;

	unguard;
}

FBox UFluidSurfacePrimitive::GetRenderBoundingBox(const AActor* Owner)
{
	return FluidInfo->FluidBoundingBox;
}

FSphere UFluidSurfacePrimitive::GetRenderBoundingSphere(const AActor* Owner)
{
	return FSphere(&FluidInfo->FluidBoundingBox.Min, 2);
}

FBox UFluidSurfacePrimitive::GetCollisionBoundingBox(const AActor* Owner) const
{
	return FluidInfo->FluidBoundingBox.TransformBy(Owner->ToWorld());
}

UBOOL UFluidSurfacePrimitive::UseCylinderCollision(const AActor* Owner)
{
	return 0;
}
