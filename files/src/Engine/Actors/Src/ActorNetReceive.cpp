// What a client does when members of an actor arrive. The packet writes over them, and most of them may only change
// through a function of the engine: a new place needs a move, a new size another place in the octree. So the old values
// are kept while the packet is read, are put back afterwards, and the new ones are set in the proper way.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) and OpenUT2k4 by GloriousEggroll and contributors
// (https://github.com/GloriousEggroll/OpenUT2k4, MIT License) were used as closest reference implementations.

#include "Engine.h"
#include "UnNet.h"

namespace
{

// The values before the packet. Only one actor at a time receives something.
struct FBeforePacket
{
	// All actors.
	FVector		Location, RelativeLocation, DrawScale3D;
	FRotator	Rotation, RelativeRotation;
	FLOAT		Radius, Height, DrawScale;
	AActor*		Base;
	UBOOL		bCollideActors;
	BYTE		DrawType, Physics;

	// Pawns.
	FCompressedPosition		Position;
	FLOAT					EnergyAmmo, ExplosiveAmmo;
	UBOOL					bShieldFailed, bShieldBroken;
	APlayerReplicationInfo*	PlayerInfo;
	AInventory*				Inventory;		// Also for the inventory itself, which is a chain.

	// Others.
	FVector					Interpolation;
	FLOAT					Gravity;
	APlayerReplicationInfo*	Pauser;
	ATeamInfo*				Team;
	UClass*					PawnClass;
	BYTE					FlashCount;
	UBOOL					bPendingDestroy;
};
FBeforePacket Before;

// Puts the old value back and returns the new one.
template<class T> T TakeBack(T& Member, const T& Old)
{
	const T Received = Member;
	Member = Old;
	return Received;
}

UBOOL IsKarma(BYTE Physics)
{
	return Physics == PHYS_Karma || Physics == PHYS_KarmaRagDoll;
}

} // namespace

/*-----------------------------------------------------------------------------
	All actors.
-----------------------------------------------------------------------------*/

void AActor::PreNetReceive()
{
	guard(AActor::PreNetReceive);
	Before.Location			= Location;
	Before.Rotation			= Rotation;
	Before.RelativeLocation	= RelativeLocation;
	Before.RelativeRotation	= RelativeRotation;
	Before.Base				= Base;
	Before.bCollideActors	= bCollideActors;
	Before.Radius			= CollisionRadius;
	Before.Height			= CollisionHeight;
	Before.DrawScale		= DrawScale;
	Before.DrawScale3D		= DrawScale3D;
	Before.DrawType			= DrawType;
	Before.Physics			= Physics;

	// The octree finds an actor by the place and size that it was added with.
	if (bCollideActors)
		GetLevel()->Hash->RemoveActor(this);
	unguard;
}

void AActor::PostNetReceive()
{
	guard(AActor::PostNetReceive);
	const FVector	NewLocation			= TakeBack(Location, Before.Location);
	const FRotator	NewRotation			= TakeBack(Rotation, Before.Rotation);
	const FVector	NewRelativeLocation	= TakeBack(RelativeLocation, Before.RelativeLocation);
	const FRotator	NewRelativeRotation	= TakeBack(RelativeRotation, Before.RelativeRotation);
	const FLOAT		NewRadius			= TakeBack(CollisionRadius, Before.Radius);
	const FLOAT		NewHeight			= TakeBack(CollisionHeight, Before.Height);
	const FLOAT		NewDrawScale		= TakeBack(DrawScale, Before.DrawScale);
	const FVector	NewDrawScale3D		= TakeBack(DrawScale3D, Before.DrawScale3D);
	const BYTE		NewDrawType			= TakeBack(DrawType, Before.DrawType);
	AActor* const	OldBase				= Before.Base;
	AActor* const	NewBase				= Base;
	const BYTE		OldPhysics			= Before.Physics;
	const UBOOL		bNewCollideActors	= bCollideActors;
	Base = OldBase;
	bCollideActors = Before.bCollideActors;

	if (bCollideActors)
		GetLevel()->Hash->AddActor(this);

	if (CollisionRadius != NewRadius || CollisionHeight != NewHeight)
		SetCollisionSize(NewRadius, NewHeight);
	if (bCollideActors != bNewCollideActors)
		SetCollision(bNewCollideActors, bBlockActors, bBlockPlayers);
	if (Location != NewLocation)
		PostNetReceiveLocation(NewLocation);
	if (Rotation != NewRotation)
		PostNetReceiveRotation(NewRotation);
	if (DrawScale != NewDrawScale)
		SetDrawScale(NewDrawScale);
	if (DrawScale3D != NewDrawScale3D)
		SetDrawScale3D(NewDrawScale3D);
	if (DrawType != NewDrawType)
		SetDrawType((EDrawType)NewDrawType);
	if (Physics != OldPhysics && (IsKarma(Physics) || IsKarma(OldPhysics)))
	{
		// These start or end a body of the rigid physics.
		const BYTE NewPhysics = TakeBack(Physics, OldPhysics);
		setPhysics(NewPhysics);
	}

	const UBOOL bNewBase = Base != NewBase;
	if (bNewBase)
	{
		if (NewBase)
		{
			eventBump(NewBase);
			NewBase->eventBump(this);
		}
		SetBase(NewBase);
	}
	ReceiveRelation(NewRelativeLocation, NewRelativeRotation, bNewBase);

	bJustTeleported = 0;
	if (bNetNotify)
		eventPostNetReceive();
	unguard;
}

// The place in relation to the base.
void AActor::ReceiveRelation(FVector Offset, const FRotator& Turn, UBOOL bNewBase)
{
	const UBOOL bCarried = Base && !Base->bWorldGeometry;
	if (bCarried && bAlwaysZeroBoneOffset && Base->Mesh && Base->Mesh->IsA(USkeletalMesh::StaticClass()))
		Offset = FVector(0, 0, 0);

	if (!bCarried || AttachmentBone != NAME_None)
	{
		// Without a base the values are kept as well: the base may still be on its way.
		RelativeLocation = Offset;
		RelativeRotation = Turn;
	}
	else if (!bHardAttach)
	{
		if (bNewBase || RelativeLocation != Offset)
		{
			GetLevel()->FarMoveActor(this, Base->Location + Offset, 0, 1, 1);
			RelativeLocation = Offset;
		}
		if (bNewBase || RelativeRotation != Turn)
		{
			const FCoords BaseCoords = GMath.UnitCoords / Base->Rotation;
			const FCoords Turned = (GMath.UnitCoords / Turn) * BaseCoords.Transpose();
			FCheckResult Hit;
			GetLevel()->MoveActor(this, FVector(0, 0, 0), Turned.OrthoRotation(), Hit, 0, 0, 0, 1);
		}
	}
}

void AActor::PostNetReceiveLocation(const FVector& Received)
{
	GetLevel()->FarMoveActor(this, Received, 0, 1, 1);
}

void AActor::PostNetReceiveRotation(const FRotator& Received)
{
	FCheckResult Hit;
	GetLevel()->MoveActor(this, FVector(0, 0, 0), Received, Hit, 0, 0, 0, 1);
}

/*-----------------------------------------------------------------------------
	Pawns.
-----------------------------------------------------------------------------*/

void APawn::PreNetReceive()
{
	guard(APawn::PreNetReceive);
	Before.Inventory		= Inventory;
	Before.Position			= PawnPosition;
	Before.EnergyAmmo		= EnergyAmmoAmount;
	Before.ExplosiveAmmo	= ExplosiveAmmoAmount;
	Before.bShieldFailed	= bShieldFailed;
	Before.bShieldBroken	= bShieldBroken;
	Before.PlayerInfo		= PlayerReplicationInfo;
	AActor::PreNetReceive();
	unguard;
}

void APawn::PostNetReceive()
{
	guard(APawn::PostNetReceive);
	if (Inventory != Before.Inventory && Inventory && Controller)
		Controller->eventNotifyAddInventory(Inventory);

	// Place, rotation and speed of another player come together.
	if (Before.Position.Location != PawnPosition.Location || Before.Position.Rotation != PawnPosition.Rotation
	||	Before.Position.Velocity != PawnPosition.Velocity)
	{
		Location = PawnPosition.Location;
		Velocity = PawnPosition.Velocity;
		if (IsSpectatorTarget())
			DesiredRotation = PawnPosition.Rotation.Normalize();		// The view turns there step by step.
		else
			Rotation = PawnPosition.Rotation;
	}
	AActor::PostNetReceive();

	// The scripts count whole shots.
	if (Before.EnergyAmmo != EnergyAmmoAmount)
		eventAmmoCountChanged((INT)Before.EnergyAmmo, EnergyAmmoAmount, AC_Energy);
	if (Before.ExplosiveAmmo != ExplosiveAmmoAmount)
		eventAmmoCountChanged((INT)Before.ExplosiveAmmo, ExplosiveAmmoAmount, AC_Explosive);
	if (Before.PlayerInfo != PlayerReplicationInfo && PlayerReplicationInfo && PlayerReplicationInfo->Team)
		bUpdateAlphaActors = 1;
	if (Before.bShieldFailed != (UBOOL)bShieldFailed || Before.bShieldBroken != (UBOOL)bShieldBroken)
		eventShieldBrokenOrFailed(bShieldBroken, bShieldFailed);
	unguard;
}

void APawn::PostNetReceiveLocation(const FVector& Received)
{
	guard(APawn::PostNetReceiveLocation);
	if (Role != ROLE_SimulatedProxy)
	{
		AActor::PostNetReceiveLocation(Received);
		return;
	}

	// Another player, whose fall the client works out itself. In a tight place or at rest it does not.
	FVector Place = Received;
	FCheckResult Hit(1.f);
	bSimGravityDisabled = 1;
	if (GetLevel()->EncroachingWorldGeometry(Hit, Place, GetCylinderExtent(), 0, Level))
	{
		if (CollisionRadius == GetClass()->GetDefaultActor()->CollisionRadius)
			SetCollisionSize(CollisionRadius - 1.f, CollisionHeight - 1.f);
	}
	else if (!Velocity.IsZero())
	{
		Place.Z += 2.f;
		bSimGravityDisabled = 0;
	}

	const FVector OldLocation = Location;
	GetLevel()->FarMoveActor(this, Place, 0, 1, 1);

	// The packets do not come evenly. One that moves is corrected only by half, so it does not jerk.
	const FVector Error = OldLocation - Location;
	const FLOAT Distance = Error.Size();
	if (!bSimGravityDisabled && Distance > 4.f)
		moveSmooth(::Min(0.5f * Distance, CollisionRadius) * Error.SafeNormal());
	unguard;
}

void APawn::PostNetReceiveRotation(const FRotator& Received)
{
	if (!IsSpectatorTarget())
		AActor::PostNetReceiveRotation(Received);
}

/*-----------------------------------------------------------------------------
	Things.
-----------------------------------------------------------------------------*/

void AInventory::PreNetReceive()
{
	guard(AInventory::PreNetReceive);
	Super::PreNetReceive();
	Before.Inventory = Inventory;
	unguard;
}

// Without the function of AActor: what a player carries has no place of its own.
void AInventory::PostNetReceive()
{
	guard(AInventory::PostNetReceive);
	if (Inventory != Before.Inventory && Inventory && Instigator && Instigator->Controller)
		Instigator->Controller->eventNotifyAddInventory(Inventory);
	unguard;
}

void AWeaponAttachment::PreNetReceive()
{
	guard(AWeaponAttachment::PreNetReceive);
	AActor::PreNetReceive();
	Before.FlashCount = FlashCount;
	Before.bPendingDestroy = bPendingDestroy;
	unguard;
}

// The count tells the others that the weapon has fired.
void AWeaponAttachment::PostNetReceive()
{
	guard(AWeaponAttachment::PostNetReceive);
	AActor::PostNetReceive();

	if (!Instigator || Instigator != Base || Instigator->bDeleteMe)
		return;
	const UBOOL bShows = !Instigator->IsLocallyControlled() || bReplicateToAll
		|| (Instigator->Controller && Instigator->Controller->bDemoOwner);
	if (!bShows)
		return;
	if (Before.FlashCount != FlashCount && !bPendingDestroy && !bDeleteMe)
		eventThirdPersonEffects();
	if (Before.bPendingDestroy != (UBOOL)bPendingDestroy)
		eventPendingDestroy();
	unguard;
}

/*-----------------------------------------------------------------------------
	The level and the players.
-----------------------------------------------------------------------------*/

void AMover::PreNetReceive()
{
	guard(AMover::PreNetReceive);
	Before.Interpolation = SimInterpolate;
	AActor::PreNetReceive();
	unguard;
}

void AMover::PostNetReceive()
{
	guard(AMover::PostNetReceive);
	AActor::PostNetReceive();
	if (Before.Interpolation == SimInterpolate)
		return;

	// A move has begun: from where, how far it is, how fast, and between which two keys.
	OldPos			= SimOldPos;
	OldRot			= FRotator(SimOldRotPitch, SimOldRotYaw, SimOldRotRoll);
	PhysAlpha		= SimInterpolate.X * 0.01f;
	PhysRate		= SimInterpolate.Y * 0.01f;
	const INT Keys	= (INT)SimInterpolate.Z;
	KeyNum			= Keys & 255;
	PrevKeyNum		= Keys >> 8;
	setPhysics(PHYS_MovingBrush);
	bInterpolating = 1;
	unguard;
}

void ALevelInfo::PreNetReceive()
{
	guard(ALevelInfo::PreNetReceive);
	Before.Gravity = DefaultGravity;
	Before.Pauser = Pauser;
	AActor::PreNetReceive();
	unguard;
}

void ALevelInfo::PostNetReceive()
{
	guard(ALevelInfo::PostNetReceive);
	if (DefaultGravity != Before.Gravity)
		GetDefaultPhysicsVolume()->Gravity.Z = DefaultGravity;
	if (Pauser != Before.Pauser)
		NotifyPauseChange(Pauser != NULL);
	if (NetMode == NM_Client)
	{
		// The server decides which details exist. Those that remain must not be hidden by the settings of the client.
		eventClientLevelDetailChange();
		XLevel->CleanupDestroyed(1);
		XLevel->ForceDetailLevel(DM_Low);
	}
	AActor::PostNetReceive();
	unguard;
}

void APlayerReplicationInfo::PreNetReceive()
{
	guard(APlayerReplicationInfo::PreNetReceive);
	Super::PreNetReceive();
	Before.Team = Team;
	Before.PawnClass = PawnClass;
	unguard;
}

void APlayerReplicationInfo::PostNetReceive()
{
	guard(APlayerReplicationInfo::PostNetReceive);
	if (Team != Before.Team && Team && Owner)
		((AController*)Owner)->eventReceivedTeam();
	if (PawnClass != Before.PawnClass)
		eventPawnClassChanged();
	AActor::PostNetReceive();

	if (Level->NetMode != NM_Client)
		return;

	// The time that the client itself takes for a frame is not the fault of the connection.
	UNetDriver* const Driver = GetLevel()->NetDriver;
	if (Driver && GetLevel()->Engine->Client->Viewports(0)->Actor->PlayerReplicationInfo == this)
		Ping -= (INT)(Driver->ServerConnection->AverageFrameTime * 1000 / 2);
	Ping = ::Max(Ping, 0);

	if (PreviousName != PlayerName)
	{
		OldName = PreviousName;
		PreviousName = PlayerName;
		eventClientNameChange();
	}
	unguard;
}
