// A path between two navigation points, and the pawn that tries it out.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) and
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// were used as closest reference implementation.

#include "Engine.h"
#include "Navigation.h"

/*-----------------------------------------------------------------------------
	UReachSpec.
-----------------------------------------------------------------------------*/

UBOOL UReachSpec::supports(INT Radius, INT Height, INT Abilities, INT MaxFallSpeed) const
{
	return Radius <= CollisionRadius && Height <= CollisionHeight && !(reachFlags & ~Abilities)
		&& (IsForced() || MaxLandingVelocity <= MaxFallSpeed);
}

UBOOL UReachSpec::IsForced() const
{
	return (reachFlags & R_FORCED) != 0;
}

void UReachSpec::execIsForced(FFrame& Stack, RESULT_DECL)
{
	P_FINISH;
	*(UBOOL*)Result = IsForced();
}

UBOOL UReachSpec::IsAsEasyAs(const UReachSpec* Other) const
{
	return Other->supports(0, 0, Other->reachFlags, MAXINT)
		&& supports(Other->CollisionRadius, Other->CollisionHeight, Other->reachFlags, MAXINT)
		&& MaxLandingVelocity <= Max<INT>(Other->MaxLandingVelocity, TESTSTANDARDFALLSPEED);
}

UReachSpec* UReachSpec::Add(ANavigationPoint* From, ANavigationPoint* To, INT Flags, INT Distance)
{
	UReachSpec* const Path = ConstructObject<UReachSpec>(UReachSpec::StaticClass(), From->GetLevel()->GetOuter(), NAME_None, RF_Public);
	Path->Start = From;
	Path->End = To;
	Path->reachFlags = Flags;
	Path->Distance = Distance;
	Path->CollisionRadius = Path->CollisionHeight = Path->MaxLandingVelocity = 0;
	From->PathList.AddItem(Path);
	return Path;
}

UBOOL UReachSpec::Measure(AScout* Scout)
{
	// From the size of a crouching player on. The first one that gets stuck ends the row.
	static const struct { INT Radius, Height; } Sizes[] =
	{
		{ HUMANRADIUS, 43 }, { HUMANRADIUS, HUMANHEIGHT }, { 52, 28 }, { COMMONRADIUS, 28 }, { COMMONRADIUS, COMMONHEIGHT },
		{ MAXCOMMONRADIUS, COMMONHEIGHT }, { MAXCOMMONRADIUS, MAXCOMMONHEIGHT },
	};

	Start->PrePath();
	End->PrePath();
	Scout->ResetAbilities();
	INT NumFitting = 0;
	for (; NumFitting < ARRAY_COUNT(Sizes); ++NumFitting)
	{
		Scout->SetCollisionSize(Sizes[NumFitting].Radius, Sizes[NumFitting].Height);
		if (!Scout->StandAtNode(Start))
			break;
		if (NumFitting == 0)
		{
			// Where nothing can be seen nobody needs to walk.
			Scout->MaxLandingVelocity = 0.f;
			FCheckResult Hit(1.f);
			const FVector Eyes = Start->Location + FVector(0.f, 0.f, Start->CollisionHeight);
			if (!Scout->GetLevel()->SingleLineCheck(Hit, Scout, End->Location, Eyes, TRACE_World)
				&& !Scout->GetLevel()->SingleLineCheck(Hit, Scout, End->Location, Scout->Location, TRACE_World))
				break;
		}
		const INT Needed = Scout->actorReachable(End, 1, 1);
		if (!Needed)
			break;
		if (NumFitting == 0)
		{
			reachFlags = Needed;
			MaxLandingVelocity = appTrunc(Scout->MaxLandingVelocity);
		}
	}
	Start->PostPath();
	End->PostPath();
	if (!NumFitting)
		return 0;

	CollisionRadius = Sizes[NumFitting - 1].Radius;
	CollisionHeight = Sizes[NumFitting - 1].Height;
	Distance = appTrunc((End->Location - Start->Location).Size());
	if (reachFlags & R_SWIM)
		Distance *= 2;
	return 1;
}

void UReachSpec::WidenToCommonSize()
{
	CollisionRadius = Max<INT>(CollisionRadius, COMMONRADIUS);
	CollisionHeight = Max<INT>(CollisionHeight, COMMONHEIGHT);
}

// The meaning of the colours is part of the editor's manual.
FPlane UReachSpec::PathColor() const
{
	const FPlane White(1.f, 1.f, 1.f, 0.f), Yellow(1.f, 1.f, 0.f, 0.f), Red(1.f, 0.f, 0.f, 0.f), Purple(1.f, 0.f, 1.f, 0.f),
		Green(0.f, 1.f, 0.f, 0.f), Blue(0.f, 0.f, 1.f, 0.f);
	if (reachFlags & R_FORCED)
		return Yellow;
	if (reachFlags & R_PROSCRIBED)
		return Red;
	if (reachFlags & R_SPECIAL)
		return Purple;
	if (reachFlags & R_FLY || CollisionRadius < COMMONRADIUS || CollisionHeight < 28)
		return Blue;
	return CollisionRadius >= MAXCOMMONRADIUS ? White : Green;
}

/*-----------------------------------------------------------------------------
	AScout.
-----------------------------------------------------------------------------*/

void AScout::ResetAbilities()
{
	Physics = PHYS_Walking;
	bJumpCapable = bCanJump = 1;
	bCanFly = 0;
	JumpZ = TESTJUMPZ;
	GroundSpeed = TESTGROUNDSPEED;
	MaxFallSpeed = TESTMAXFALLSPEED;
}

UBOOL AScout::StandOnFloor(const FVector& Place)
{
	ULevel* const World = GetLevel();
	if (!World->FarMoveActor(this, Place))
		return 0;

	// Falls in steps, and slides along what is too steep to stand on.
	const FVector Fall(0.f, 0.f, -100.f), Down(0.f, 0.f, -1.f);
	for (INT Step = 0; Step < 10; ++Step)
	{
		FCheckResult Hit(1.f);
		World->MoveActor(this, Fall, Rotation, Hit, 1, 1);
		if (Hit.Time >= 1.f)
			continue;
		if (Hit.Normal.Z >= UCONST_MINFLOORZ)
			return 1;

		FVector FirstWall = Hit.Normal;
		FVector Slide = (Fall - FirstWall * (Fall | FirstWall)) * (1.f - Hit.Time);
		if ((Slide | Fall) < 0.f)
			continue;
		World->MoveActor(this, Slide, Rotation, Hit, 1, 1);
		if (Hit.Time < 1.f && Hit.Normal.Z < UCONST_MINFLOORZ)
		{
			TwoWallAdjust(Down, Slide, Hit.Normal, FirstWall, Hit.Time);
			World->MoveActor(this, Slide, Rotation, Hit, 1, 1);
		}
		if (Hit.Time < 1.f && Hit.Normal.Z >= UCONST_MINFLOORZ)
			return 1;
	}
	return 0;
}

void AScout::StandAt(AActor* Actor)
{
	const FVector Place = Actor->Location;
	if (!StandOnFloor(Place) || Abs(Location.Z - Place.Z) > CollisionHeight)
		GetLevel()->FarMoveActor(this, Place + FVector(0.f, 0.f, HUMANRADIUS - Actor->CollisionHeight), 1, 1);
}

UBOOL AScout::StandAtNode(ANavigationPoint* Node)
{
	ULevel* const World = GetLevel();
	FCheckResult Hit(1.f);

	// A big one starts higher so that it does not touch a slope.
	const FVector Up(0.f, 0.f, CollisionHeight - Node->CollisionHeight + Max(0.f, CollisionRadius - Node->CollisionRadius));
	if (Node->Base && World->FarMoveActor(this, Node->Location + Up))
		World->MoveActor(this, -Up, Rotation, Hit);
	else if (!World->FarMoveActor(this, Node->Location))
		return 0;

	if (Physics == PHYS_Walking && !PhysicsVolume->bWaterVolume)
		World->MoveActor(this, FVector(0.f, 0.f, -Node->CollisionHeight), Rotation, Hit);
	return 1;
}
