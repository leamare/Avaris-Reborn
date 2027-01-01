// Functions that scripts call for actors: place, looks and collision, traces, spawning, timers, colours and lines for debugging.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "ScriptTrust.h"

namespace Natives
{

/*-----------------------------------------------------------------------------
	Console and log.
-----------------------------------------------------------------------------*/

// The answer goes into the log or back to the script.
static FString ConsoleCommand(AActor* Actor, FString Command, UBOOL bWriteToLog, FFrame& Stack)
{
	const FCommandsOfScript Limits(Stack);
	FStringOutputDevice Answer;
	Actor->XLevel->Engine->Exec(*Command, bWriteToLog ? (FOutputDevice&)*GLog : Answer);
	return *Answer;
}

// The actor does not survive that.
static void Error(AActor* Actor, FString Message, FFrame& Stack)
{
	Stack.Log(*Message);
	Actor->XLevel->DestroyActor(Actor);
}

/*-----------------------------------------------------------------------------
	Place.
-----------------------------------------------------------------------------*/

static UBOOL Move(AActor* Actor, FVector Delta)
{
	FCheckResult Hit(1.f);
	return Actor->XLevel->MoveActor(Actor, Delta, Actor->Rotation, Hit);
}

static UBOOL Turn(AActor* Actor, const FRotator& NewRotation)
{
	FCheckResult Hit(1.f);
	return Actor->XLevel->MoveActor(Actor, FVector(0, 0, 0), NewRotation, Hit);
}

static UBOOL SetLocation(AActor* Actor, FVector NewLocation, Script::Optional<UBOOL> bDoChecks, UBOOL bKeepBase)
{
	return Actor->XLevel->FarMoveActor(Actor, NewLocation, 0, !bDoChecks.Or(1), bKeepBase);
}

static UBOOL SetRotation(AActor* Actor, FRotator NewRotation, UBOOL bUpdateAttachments)
{
	const UBOOL bTurned = Turn(Actor, NewRotation);
	if (bUpdateAttachments)
		Actor->UpdateAttachments();
	return bTurned;
}

// Whether the actor turns together with its base like a part of it.
static bool IsPartOfBase(const AActor* Actor)
{
	return Actor->bHardAttach && !Actor->bBlockActors && !Actor->bBlockPlayers;
}

// On a bone the relative place and rotation are settings that the renderer applies. Otherwise the actor moves.
static UBOOL SetRelativeLocation(AActor* Actor, FVector NewLocation)
{
	const AActor* const Base = Actor->Base;
	const UBOOL bOnBone = Actor->AttachmentBone != NAME_None;
	if (!bOnBone && !Base)
		return 0;
	Actor->RelativeLocation = NewLocation;
	if (bOnBone)
		return 1;
	if (IsPartOfBase(Actor))
		NewLocation = (FMatrix(NewLocation, Actor->RelativeRotation) * FMatrix(Base->Location, Base->Rotation)).GetOrigin();
	else
	{
		const FCoords Axes = GMath.UnitCoords / Base->Rotation;
		NewLocation = Base->Location + NewLocation.X * Axes.XAxis + NewLocation.Y * Axes.YAxis + NewLocation.Z * Axes.ZAxis;
	}
	return Actor->XLevel->FarMoveActor(Actor, NewLocation, 0, 0, 1);
}

static UBOOL SetRelativeRotation(AActor* Actor, FRotator NewRotation)
{
	const AActor* const Base = Actor->Base;
	if (Actor->AttachmentBone != NAME_None)
	{
		Actor->RelativeRotation = NewRotation;
		return 1;
	}
	if (Base && IsPartOfBase(Actor))
	{
		FMatrix Relation(Actor->RelativeLocation, NewRotation);
		Actor->RelativeRotation = Relation.Rotator();
		NewRotation = (Relation * FMatrix(Base->Location, Base->Rotation)).Rotator();
	}
	else if (Base)
		NewRotation = ((GMath.UnitCoords / NewRotation) * (GMath.UnitCoords / Base->Rotation).Transpose()).OrthoRotation();
	return Turn(Actor, NewRotation);
}

static void SetBase(AActor* Actor, AActor* NewBase, Script::Optional<FVector> Floor)
{
	Actor->SetBase(NewBase, Floor.Or(FVector(0, 0, 1)));
}

static INT ClampAngle(INT Angle, INT Upper, INT Lower)
{
	if (Upper >= 0)
		Angle = Min(Angle, Upper);
	if (Lower >= 0)
		Angle = Max(Angle, -Lower);
	return Angle;
}

// Keeps a rotation near to another one. A negative limit is none. Says whether it was within the limits.
static UBOOL ClampRotation(AActor* Actor, FRotator& Rotation, FRotator Center, FRotator Upper, FRotator Lower)
{
	FRotator Wanted = Rotation.Normalize();
	Center = Center.Normalize();
	FRotator Offset = (Wanted - Center).Normalize();
	Offset.Pitch = ClampAngle(Offset.Pitch, Upper.Pitch, Lower.Pitch);
	Offset.Yaw = ClampAngle(Offset.Yaw, Upper.Yaw, Lower.Yaw);
	Offset.Roll = ClampAngle(Offset.Roll, Upper.Roll, Lower.Roll);
	Rotation = (Offset + Center).Normalize();
	if (Rotation == Wanted)
		return 1;
	Actor->eventOverRotated(Wanted, Rotation);
	return 0;
}

/*-----------------------------------------------------------------------------
	Looks and collision.
-----------------------------------------------------------------------------*/

static void SetDrawType(AActor* Actor, BYTE NewDrawType)
{
	Actor->SetDrawType((EDrawType)NewDrawType);
}

// What is left out stays.
static void SetCollision(AActor* Actor, Script::Optional<UBOOL> bCollide, Script::Optional<UBOOL> bBlockActors, Script::Optional<UBOOL> bBlockPlayers)
{
	Actor->SetCollision(bCollide.Or(Actor->bCollideActors), bBlockActors.Or(Actor->bBlockActors), bBlockPlayers.Or(Actor->bBlockPlayers));
}

static UBOOL SetCollisionSize(AActor* Actor, FLOAT NewRadius, FLOAT NewHeight)
{
	Actor->SetCollisionSize(NewRadius, NewHeight);
	return 1;
}

// The octree sorts such actors elsewhere, so the actor leaves it meanwhile.
static void OnlyAffectPawns(AActor* Actor, UBOOL bOnlyPawns)
{
	if (!Actor->bCollideActors || !bOnlyPawns == !Actor->bOnlyAffectPawns)
		return;
	Actor->SetCollision(0, Actor->bBlockActors, Actor->bBlockPlayers);
	Actor->bOnlyAffectPawns = bOnlyPawns;
	Actor->SetCollision(1, Actor->bBlockActors, Actor->bBlockPlayers);
}

static FSphere GetRenderBoundingSphere(AActor* Actor)
{
	const FMatrix ToWorld = Actor->IsDTMesh() && Actor->Mesh ? Actor->Mesh->MeshGetInstance(Actor)->MeshToWorld() : Actor->LocalToWorld();
	return Actor->GetPrimitive()->GetRenderBoundingSphere(Actor).TransformBy(ToWorld);
}

static UBOOL Encompasses(AVolume* Volume, AActor* Other)
{
	return Other && Volume->Encompasses(Other->Location);
}

/*-----------------------------------------------------------------------------
	Traces.
-----------------------------------------------------------------------------*/

static DWORD ExtraTraceFlags(INT Flags)
{
	return (Flags & UCONST_TRACEFLAG_BULLETWHIP ? TRACE_BulletTrace : 0)
		| (Flags & UCONST_TRACEFLAG_IGNOREEXTENT ? TRACE_IgnoreExtent : 0)
		| (Flags & UCONST_TRACEFLAG_CAMERA ? TRACE_Camera : 0)
		| (Flags & UCONST_TRACEFLAG_MELEE ? TRACE_Melee : 0)
		| (Flags & UCONST_TRACEFLAG_WEAPON ? TRACE_Weapon : 0);
}

// The first thing on a line. A controller looks with the eyes of its pawn, which it does not hit.
static AActor* Trace(AActor* Actor, FVector& HitLocation, FVector& HitNormal, FVector End, Script::Optional<FVector> Start,
	Script::Optional<UBOOL> bTraceActors, FVector Extent, UMaterial*& Material, INT ExtraFlags)
{
	AController* const Controller = Cast<AController>(Actor);
	AActor* const Source = Controller && Controller->Pawn ? Controller->Pawn : Actor;
	const DWORD Targets = bTraceActors.Or(Actor->bCollideActors) ? TRACE_ProjTargets : TRACE_World;
	FCheckResult Hit(1.f);
	Actor->XLevel->SingleLineCheck(Hit, Source, End, Start.Or(Actor->Location), Targets | TRACE_Material | ExtraTraceFlags(ExtraFlags), Extent);
	HitLocation = Hit.Location;
	HitNormal = Hit.Normal;
	Material = Hit.Material;
	return Hit.Actor;
}

// Whether nothing of the world is on a line.
static UBOOL FastTrace(AActor* Actor, FVector& HitLocation, FVector& HitNormal, FVector End, Script::Optional<FVector> Start, INT ExtraFlags)
{
	FCheckResult Hit(1.f);
	Actor->XLevel->SingleLineCheck(Hit, Actor, End, Start.Or(Actor->Location), TRACE_World | TRACE_StopAtFirstHit | ExtraTraceFlags(ExtraFlags));
	HitLocation = Hit.Location;
	HitNormal = Hit.Normal;
	return !Hit.Actor;
}

/*-----------------------------------------------------------------------------
	Coming and going, time.
-----------------------------------------------------------------------------*/

static AActor* Spawn(AActor* Actor, UClass* Class, AActor* Owner, FName Tag, Script::Optional<FVector> Location, Script::Optional<FRotator> Rotation)
{
	FUNC_CLOCK(SpawnCyc, GStats.DWORDStats(GEngineStats.STATS_Game_SpawningCycles));
	AActor* const Spawned = Class ? Actor->XLevel->SpawnActor(Class, NAME_None, Location.Or(Actor->Location), Rotation.Or(Actor->Rotation), NULL, 0, 0, Owner, Actor->Instigator) : NULL;
	if (Spawned && Tag != NAME_None)
		Spawned->Tag = Tag;
	return Spawned;
}

static UBOOL Destroy(AActor* Actor, UBOOL bNetForce, UBOOL bForceStatic, UBOOL bForceNoDelete)
{
	return Actor->XLevel->DestroyActor(Actor, bNetForce, bForceStatic, bForceNoDelete);
}

static void SetTimer(AActor* Actor, FLOAT Rate, UBOOL bLoop)
{
	Actor->TimerCounter = 0.f;
	Actor->TimerRate = Rate;
	Actor->bTimerLoop = bLoop;
}

// Around a piece of script: afterwards Time has the milliseconds that it took.
static void Clock(AActor* Actor, FLOAT& Time)
{
	Time -= appCycles();
}

static void UnClock(AActor* Actor, FLOAT& Time)
{
	Time = (Time + appCycles()) * GSecondsPerCycle * 1000.f;
}

/*-----------------------------------------------------------------------------
	Colours. The alpha comes from the first one. What is too large goes round.
-----------------------------------------------------------------------------*/

static FColor Multiply_ColorFloat(AActor* Actor, FColor Color, FLOAT Factor)
{
	return FColor((BYTE)(INT)(Color.R * Factor), (BYTE)(INT)(Color.G * Factor), (BYTE)(INT)(Color.B * Factor), Color.A);
}

static FColor Multiply_FloatColor(AActor* Actor, FLOAT Factor, FColor Color)
{
	return Multiply_ColorFloat(Actor, Color, Factor);
}

static FColor Add_ColorColor(AActor* Actor, FColor A, FColor B)
{
	return FColor(A.R + B.R, A.G + B.G, A.B + B.B, A.A);
}

static FColor Subtract_ColorColor(AActor* Actor, FColor A, FColor B)
{
	return FColor(A.R - B.R, A.G - B.G, A.B - B.B, A.A);
}

/*-----------------------------------------------------------------------------
	Lines in the world, for one frame.
-----------------------------------------------------------------------------*/

static void DrawDebugLine(AActor* Actor, FVector Start, FVector End, BYTE R, BYTE G, BYTE B)
{
	GTempLineBatcher->AddLine(Start, End, FColor(R, G, B));
}

static void DrawDebugSphere(AActor* Actor, FVector Center, FLOAT Radius, INT Divisions, BYTE R, BYTE G, BYTE B)
{
	GTempLineBatcher->AddSphere(Center, Radius, FColor(R, G, B), Divisions);
}

static bool HasScreen(const AHUD* Hud)
{
	return Hud->PlayerOwner && Cast<UViewport>(Hud->PlayerOwner->Player);
}

static void Draw3DLine(AHUD* Hud, FVector Start, FVector End, FColor Color)
{
	if (HasScreen(Hud))
		GTempLineBatcher->AddLine(Start, End, Color);
}

static void Draw3DBox(AHUD* Hud, FVector Center, FVector HalfSize, FColor Color)
{
	if (HasScreen(Hud))
		GTempLineBatcher->AddBox(FBox(Center + HalfSize, Center - HalfSize), Color);
}

} // namespace Natives

SCRIPT_CODE(AActor, ConsoleCommand)
SCRIPT_CODE(AActor, Error)

SCRIPT_CODE(AActor, Move)
SCRIPT_CODE(AActor, SetLocation)
SCRIPT_CODE(AActor, SetRotation)
SCRIPT_CODE(AActor, SetRelativeLocation)
SCRIPT_CODE(AActor, SetRelativeRotation)
SCRIPT_CODE(AActor, SetBase)
SCRIPT_CODE(AActor, ClampRotation)
SCRIPT_BODY(AActor, FindSlopeRotation)
SCRIPT_BODY(AActor, AttachToBone)
SCRIPT_BODY(AActor, DetachFromBone)
SCRIPT_BODY(AActor, SetOwner)
SCRIPT_BODY(AActor, IsOwnedBy)
SCRIPT_BODY(AActor, GetGravity)
SCRIPT_BODY(AActor, GetLandingTime)
SCRIPT_BODY(AActor, MoveVectorTo)

SCRIPT_BODY(AActor, SetDrawScale)
SCRIPT_BODY(AActor, SetDrawScale3D)
SCRIPT_BODY(AActor, SetStaticMesh)
SCRIPT_BODY(AActor, CopyMaterialsToSkins)
SCRIPT_CODE(AActor, SetDrawType)
SCRIPT_CODE(AActor, SetCollision)
SCRIPT_CODE(AActor, SetCollisionSize)
SCRIPT_CODE(AActor, OnlyAffectPawns)
SCRIPT_CODE(AActor, GetRenderBoundingSphere)
SCRIPT_CODE(AVolume, Encompasses)

SCRIPT_CODE(AActor, Trace)
SCRIPT_CODE(AActor, FastTrace)

SCRIPT_CODE(AActor, Spawn)
SCRIPT_CODE(AActor, Destroy)
SCRIPT_CODE(AActor, SetTimer)
SCRIPT_BODY(AActor, SetFuncTimer)
SCRIPT_BODY(AActor, DisableFuncTimer)
SCRIPT_BODY(AActor, FuncTimerIsActive)
SCRIPT_BODY(AActor, GetFuncTimerCount)
SCRIPT_BODY(AActor, GetFuncTimerRate)
SCRIPT_CODE(AActor, Clock)
SCRIPT_CODE(AActor, UnClock)

SCRIPT_CODE(AActor, Multiply_ColorFloat)
SCRIPT_CODE(AActor, Multiply_FloatColor)
SCRIPT_CODE(AActor, Add_ColorColor)
SCRIPT_CODE(AActor, Subtract_ColorColor)

SCRIPT_CODE(AActor, DrawDebugLine)
SCRIPT_CODE(AActor, DrawDebugSphere)
SCRIPT_CODE(AHUD, Draw3DLine)
SCRIPT_CODE(AHUD, Draw3DBox)

// Goes from one place towards another, and in none of the axes beyond it. The speed is one for each axis. Without normalizing
// it gets slower the nearer it comes, which looks good for a camera.
void AActor::MoveVectorTo(FVector& Result, const FVector& Old, const FVector& Desired, const FVector& Speed, FLOAT DeltaTime, UBOOL bSkipNormalize)
{
	const FVector Way = Desired - Old;
	FVector Direction = Way;
	if (!bSkipNormalize)
		Direction.Normalize();
	const FVector Start = Old, Target = Desired;		// Result may be one of them.
	const FVector Step = Start + Direction * DeltaTime * Speed;
	const FVector Done = Step - Start;
	Result.X = Square(Way.X) <= Square(Done.X) ? Target.X : Step.X;
	Result.Y = Square(Way.Y) <= Square(Done.Y) ? Target.Y : Step.Y;
	Result.Z = Square(Way.Z) <= Square(Done.Z) ? Target.Z : Step.Z;
}
