// Starting point: ArenaJumpPad.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// A jump pad that a level designer sets up by hand. Here it gets its place in the network of paths, and the editor shows
// where it throws a pawn.
#include "UCGameplay.h"
#include "UnPath.h"

IMPLEMENT_CLASS(AUCManualJumpPad);

static void ReportProblem(AActor* Actor, const TCHAR* Text)
{
	GWarn->MapCheck_Add(MCTYPE_ERROR, Actor, Text);
}

// Puts a navigation point on the ground of the pad and connects it with the targets. Returns whether there is one.
INT AUCManualJumpPad::AddMyMarker(AActor* Builder)
{
	AScout* const Scout = Cast<AScout>(Builder);
	UPrimitive* const Shape = GetPrimitive();
	if (!Scout || !Shape)
		return 0;

	const FVector Up(0.f, 0.f, 1000.f);
	FCheckResult Hit(1.f);
	if (Shape->LineCheck(Hit, this, this, Location - Up, Location + Up, FVector(0.f, 0.f, 0.f), 0, 0))
	{
		ReportProblem(this, TEXT("The jump pad has no surface for a NavigationPoint. Does it collide?"));
		return 0;
	}
	if (!Scout->findStart(Hit.Location) || Abs(Scout->Location.Z - Hit.Location.Z) > Scout->CollisionHeight)
		GetLevel()->FarMoveActor(Scout, Hit.Location + FVector(0.f, 0.f, Scout->CollisionHeight), 1, 1);

	if (myMarker && !myMarker->bDeleteMe)
		GetLevel()->FarMoveActor(myMarker, Scout->Location, 1, 1);
	else
	{
		myMarker = (ANavigationPoint*)GetLevel()->SpawnActor(ANavigationPoint::StaticClass(), NAME_None, Scout->Location);
		if (!myMarker)
		{
			ReportProblem(this, TEXT("There is no room for the NavigationPoint of the jump pad"));
			return 0;
		}
		myMarker->bHiddenEd = 1;
	}

	ConnectTargets(Scout);
	if (bAutomaticJumpVelocity)
		ChooseVelocity(Scout);
	return 1;
}

void AUCManualJumpPad::ConnectTargets(AScout* Scout)
{
	JumpTargets.RemoveItem(NAME_None);
	for (INT Index = 0; Index < JumpTargets.Num(); ++Index)
	{
		UObject* const Map = GetLevel()->GetOuter();
		ANavigationPoint* const Target = (ANavigationPoint*)StaticFindObjectFast(ANavigationPoint::StaticClass(), Map, JumpTargets(Index));
		if (!Target)
		{
			ReportProblem(this, *FString::Printf(TEXT("There is no jump target %s"), *JumpTargets(Index)));
			continue;
		}
		UReachSpec* const Path = ConstructObject<UReachSpec>(UReachSpec::StaticClass(), Map, NAME_None, RF_Public);
		Path->defineFor(myMarker, Target, Scout);
		Path->reachFlags = R_FORCED | R_JUMP;
		Path->CollisionRadius = Max(Path->CollisionRadius, COMMONRADIUS);
		Path->CollisionHeight = Max(Path->CollisionHeight, COMMONHEIGHT);
		Path->Distance = appTrunc((myMarker->Location - Target->Location).Size());
		myMarker->PathList.AddItem(Path);
		Target->SetupForcedPath(Scout, Path);
	}
}

// A throw that ends at the first target. The time grows with the difference in height.
void AUCManualJumpPad::ChooseVelocity(AScout* Scout)
{
	Scout->JumpZ = 10000.f;
	Scout->SetCollisionSize(HUMANRADIUS, HUMANHEIGHT);
	JumpVelocity = FVector(0.f, 0.f, 3.f * TESTJUMPZ);
	if (myMarker->PathList.Num() && GetLevel()->FarMoveActor(Scout, myMarker->Location))
	{
		const FLOAT Gravity = GetGravity().Z;
		const FVector Way = myMarker->PathList(0)->End->Location - myMarker->Location;
		const FLOAT Time = 2.5f * appSqrt(Abs(Way.Z / Gravity));
		JumpVelocity = Way / Time;
		JumpVelocity.Z -= 0.5f * Gravity * Time;
	}
	Scout->JumpZ = TESTJUMPZ;
}

// One coordinate of a pawn that steers to its target in the air. It stops there.
static FLOAT Approach(FLOAT Before, FLOAT After, FLOAT Goal)
{
	return (Before < Goal) == (After >= Goal) ? Goal : After;
}

// Draws the flight to each target in short steps.
void AUCManualJumpPad::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA)
{
	if (!myMarker)
		return;
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher Lines(RI, 0);

	const FLOAT Step = 0.03f;
	const FLOAT AirSpeed = APawn::StaticClass()->GetDefaultObject<APawn>()->AirSpeed;
	for (INT Index = 0; Index < myMarker->PathList.Num(); ++Index)
	{
		const UReachSpec* const Path = myMarker->PathList(Index);
		if (!Path || !Path->End || !(Path->reachFlags & R_FORCED))
			continue;

		const FVector Goal = Path->End->Location;
		const FVector Steer = (Goal - Location).SafeNormal() * AirSpeed * Step;
		FVector Speed = JumpVelocity + FVector(0.f, 0.f, TESTJUMPZ);
		FVector Place = Location;
		while (Speed.Z > 0.f || Place.Z > Goal.Z)
		{
			const FVector Before = Place;
			Place += Speed * Step;
			Place.X = Approach(Before.X, Place.X != Goal.X ? Place.X + Steer.X : Place.X, Goal.X);
			Place.Y = Approach(Before.Y, Place.Y != Goal.Y ? Place.Y + Steer.Y : Place.Y, Goal.Y);
			Speed += GetGravity() * Step;
			Lines.DrawLine(Place, Before, FColor(255, 64, 255));
		}
	}
}
