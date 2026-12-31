// The body of a player or bot: small things that the rest of the engine asks a pawn.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Controllers.h"

IMPLEMENT_CLASS(APawn);

APawn* APawn::GetPlayerPawn() const
{
	const UBOOL bHasPlayer = Controller && Controller->IsAPlayerController() && ((APlayerController*)Controller)->Player;
	return bHasPlayer ? const_cast<APawn*>(this) : NULL;
}

UBOOL APawn::ShouldTrace(AActor* SourceActor, DWORD TraceFlags)
{
	if ((TraceFlags & TRACE_ShadowCast && !bShadowCast) || (bOnlyAffectPawns && SourceActor && !SourceActor->IsAPawn()))
		return 0;
	if (TraceFlags & TRACE_Camera)
		return bBlockCamera;
	if (TraceFlags & TRACE_AcceptProjectors)
		return bAcceptsProjectors;
	if (TraceFlags & TRACE_Corona && StaticMesh && DrawType == DT_StaticMesh)
		return 1;
	return TraceFlags & TRACE_Pawns;
}

UBOOL APawn::DelayScriptReplication(FLOAT LastFullUpdateTime)
{
	return LastFullUpdateTime != Level->TimeSeconds;
}

void APawn::NotifyAnimEnd(INT Channel)
{
	if (Controller && Controller->IsProbing(NAME_AnimEnd))
		Controller->eventAnimEnd(Channel);
	else
		eventAnimEnd(Channel);
}

// A player who walks is sent the more often the further away the client supposes them to be.
FLOAT APawn::GetNetPriority(FVector& ViewPos, FVector& ViewDir, AActor* Recent, FLOAT Time, FLOAT Lag)
{
	guard(APawn::GetNetPriority);
	if (Controller && Controller->bIsPlayer && Recent && Physics == PHYS_Walking && !Recent->bNetOwner && Recent->bHidden == bHidden)
	{
		const FVector Supposed = Recent->Location + (Time + 0.5f * Lag) * Recent->Velocity;
		FLOAT ErrorSq = (Supposed - (Location + 0.5f * Lag * Velocity)).SizeSquared();
		if ((ViewDir | (Location - ViewPos)) < 0.f)
			ErrorSq *= 0.2f;
		Time = Time * 0.5f + 2.f * ErrorSq / GroundSpeed;
	}
	return NetPriority * Time;
	unguard;
}

// Hides the pawn only from the player who looks out of its eyes.
UBOOL APawn::IsNoRender(const UPlayer* Viewport) const
{
	return Viewport && Viewport->Actor == Controller && bNoRender;
}

// On a client: is one of the players here only watching this pawn, because they have no lives left?
UBOOL APawn::IsSpectatorTarget()
{
	guardSlow(APawn::IsSpectatorTarget);
	if (Role == ROLE_Authority || Controller)
		return 0;
	const TArray<UViewport*>& Viewports = GetLevel()->Engine->Client->Viewports;
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
	{
		const APlayerController* const Player = Viewports(Index) ? Viewports(Index)->Actor : NULL;
		if (Player && Player->PlayerReplicationInfo && Player->PlayerReplicationInfo->bOutOfLives)
			return 1;
	}
	return 0;
	unguardSlow;
}

/*-----------------------------------------------------------------------------
	Weapons.
-----------------------------------------------------------------------------*/

FVector APawn::GetMeleeCylinder()
{
	return FVector(MeleeCollisionRadius, MeleeCollisionRadius, MeleeCollisionHeight);
}

// Where shots come from, on average.
FVector APawn::GetFireStart()
{
	if (!Weapon)
		return Location;
	const FRotator Aim = !Controller ? Rotation
		: Controller->IsAPlayerController() ? ((APlayerController*)Controller)->CurrentAimRotation : Controller->Rotation;
	const FCoords Axes = GMath.UnitCoords / Aim;
	const FVector& Offset = Weapon->FireOffsetAvg;
	return Location + FVector(0, 0, EyeHeight) + WalkBob + Offset.X * Axes.XAxis + Offset.Y * Axes.YAxis + Offset.Z * Axes.ZAxis;
}

// The size of the body for shots. The height follows the animation: from the head to the lower foot.
FVector APawn::GetWeaponExtent(FVector* out_AdjustLocation)
{
	guard(APawn::GetWeaponExtent);
	static const FName Bones[] = { FName(TEXT("head")), FName(TEXT("particlefoot_r")), FName(TEXT("particlefoot_l")), FName(TEXT("originbone")) };
	const FLOAT Margin = 15.f;

	FVector Extent = GetCylinderExtent();
	if (!IsDTMesh() || !Mesh || !Mesh->IsA(USkeletalMesh::StaticClass()))
		return Extent;
	Mesh->MeshGetInstance(this);
	USkeletalMeshInstance* const Instance = (USkeletalMeshInstance*)MeshInstance;
	if (!Instance)
		return Extent;

	FLOAT High = -1000000.f, Low = 1000000.f;
	for (const FName& Name : Bones)
	{
		const INT Bone = Instance->MatchRefBone(Name);
		if (Bone < 0)
			continue;
		const FLOAT Height = Instance->GetBoneCoords(Bone).Origin.Z;
		High = Max(High, Height);
		Low = Min(Low, Height);
	}
	if (High >= Low)
	{
		High += Margin;
		Low -= Margin;
		Extent.Z = (High - Low) / 2.f;
		out_AdjustLocation->Z = High - Extent.Z;
	}
	return Extent;
	unguard;
}
