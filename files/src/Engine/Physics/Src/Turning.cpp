// Turning of actors: at a constant rate, towards a wanted rotation, and the way pawns turn and lean.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Movement.h"

using namespace Movement;

namespace
{

const INT FullTurn = 65536;
const INT HalfTurn = 32768;

INT Wrap(INT Angle)
{
	return Angle & (FullTurn - 1);
}

}

// One angle after a turn. With bFixedRotationDir the sign of the rate gives the direction, else the shorter way is taken.
INT AActor::TurnAngle(INT Angle, INT Wanted, INT Rate) const
{
	Angle = Wrap(Angle);
	Wanted = Wrap(Wanted);
	if (Rate == 0)
		return Angle;

	INT Turn = 0;
	if (bFixedRotationDir)
	{
		Turn = Rate;
		if (bRotateToDesired)
			Turn = Rate > 0 ? Min(Rate, Wrap(Wanted - Angle)) : ::Max(Rate, -Wrap(Angle - Wanted));
	}
	else if (bRotateToDesired)
	{
		const INT Speed = Abs(Rate);
		INT Way = Wanted - Angle;
		if (Way <= -HalfTurn)
			Way += FullTurn;
		else if (Way >= HalfTurn)
			Way -= FullTurn;
		Turn = Clamp(Way, -Speed, Speed);
	}
	return Wrap(Angle + Turn);
}

void AActor::TurnByRate(FLOAT DeltaSeconds)
{
	guard(AActor::TurnByRate);
#ifdef WITH_BULLET
	// Bullet turns it.
	if (Physics == PHYS_Karma)
		return;
#endif
	if (bRotateToDesired ? Rotation == DesiredRotation : !bFixedRotationDir)
		return;

	const FRotator Rate = RotationRate * DeltaSeconds;
	FRotator Turned = Rotation;
	const auto Turn = [&](INT FRotator::* Axis)
	{
		if (Rate.*Axis != 0 && (!bRotateToDesired || DesiredRotation.*Axis != Turned.*Axis))
			Turned.*Axis = TurnAngle(Turned.*Axis, DesiredRotation.*Axis, Rate.*Axis);
	};
	Turn(&FRotator::Yaw);
	Turn(&FRotator::Pitch);
	Turn(&FRotator::Roll);

	if (Turned != Rotation)
		TurnTo(this, Turned);
	if (bRotateToDesired && Rotation == DesiredRotation)
		eventEndedRotation();
	unguard;
}

// The rotation of an actor that lies flat on a slope and looks in the same direction as before.
FRotator AActor::FindSlopeRotation(const FVector& FloorNormal, FRotator NewRotation)
{
	if (FloorNormal.Z >= 0.95 || FloorNormal.IsNearlyZero())
		return FRotator(0, NewRotation.Yaw, 0);
	const FVector Forward = Along(FRotator(0, NewRotation.Yaw, NewRotation.Roll).Vector(), FloorNormal);
	NewRotation.Pitch = Forward.Rotation().Pitch;
	NewRotation.Roll = (Forward ^ FloorNormal).Rotation().Pitch;
	return NewRotation;
}

/*-----------------------------------------------------------------------------
	Pawns.
-----------------------------------------------------------------------------*/

// How far a bot may turn in this frame. It is slower as long as it has not found its enemy.
INT APawn::BotTurnRate(FLOAT DeltaSeconds)
{
	const INT Difference = Abs(Wrap(Rotation.Yaw) - DesiredRotation.Yaw);
	if (Controller && Controller->Enemy && Controller->Focus == Controller->Enemy)
	{
		const UBOOL Sees = Controller->bEnemyAcquired && Controller->Enemy->Visibility > 1;
		const INT Rate = appRound((Sees ? ::Max(RotationRate.Yaw, Controller->RotationRate.Yaw) : Controller->AcquisitionYawRate) * DeltaSeconds);
		if (Difference < 2048 || Difference > 63287)
			Controller->bEnemyAcquired = 1;
		return Rate;
	}
	const INT Way = Difference > HalfTurn ? Difference - HalfTurn : Difference;
	return appRound(Clamp(2 * Way, RotationRate.Yaw, 2 * RotationRate.Yaw) * DeltaSeconds);
}

// Pawns lean into curves. The steeper, the harder they are pushed sideways.
INT APawn::LeanAngle(const FRotator& Turned, FLOAT DeltaSeconds, const FVector& OldVelocity)
{
	const INT Limit = RotationRate.Roll;
	INT Roll = Wrap(Turned.Roll);
	if (Roll < HalfTurn)
		Roll = Min(Roll, Limit);
	else
		Roll = ::Max(Roll, FullTurn - Limit);

	const UBOOL Walks = Physics == PHYS_Walking;
	const FVector Push = (Velocity - OldVelocity) / DeltaSeconds;
	if ((Walks && Velocity.SizeSquared() < 40000.f) || Push.SizeSquared() <= 10000.f)
	{
		// Back to upright.
		const FLOAT Part = Min(1.f, 8.f * DeltaSeconds);
		return Roll < HalfTurn ? (INT)(Roll * (1 - Part)) : (INT)(Roll + (FullTurn - Roll) * Part);
	}

	const FRotator Upright(Turned.Pitch, Turned.Yaw, 0);
	const FLOAT Sideways = Push.TransformVectorBy(GMath.UnitCoords / Upright).Y;
	const FLOAT Steepest = Walks ? 4096.f : 28000.f;
	const INT Wanted = Sideways > 0
		? Min(Limit, (INT)(Sideways * Steepest / AccelRate))
		: ::Max(FullTurn - Limit, (INT)(65536.f + Sideways * Steepest / AccelRate));

	// The shorter way from the old angle.
	Rotation.Roll = Wrap(Rotation.Roll);
	if (Wanted > HalfTurn && Rotation.Roll < HalfTurn)
		Rotation.Roll += FullTurn;
	else if (Wanted <= HalfTurn && Rotation.Roll > HalfTurn)
		Rotation.Roll -= FullTurn;
	const FLOAT Part = Min(1.f, 5.f * DeltaSeconds);
	return (INT)(Wanted * Part + Rotation.Roll * (1 - Part));
}

void APawn::TurnPawn(FLOAT DeltaSeconds, const FVector& OldVelocity)
{
	guard(APawn::TurnPawn);
	bFixedRotationDir = 0;
	INT Rate = 0;
	INT ViewPitchRate = 0;
	if (IsHumanControlled())
	{
		// Only the help with aiming turns a player.
		bRotateToDesired = Controller->bRotateToDesired;
		if (bRotateToDesired)
		{
			const FRotator& Speed = ((APlayerController*)Controller)->EnemyTurnSpeed;
			Rate = appRound(2 * Speed.Yaw * DeltaSeconds);
			ViewPitchRate = appRound(2 * Speed.Pitch * DeltaSeconds);
			DesiredRotation.Pitch = Controller->DesiredRotation.Pitch;
			DesiredRotation.Yaw = Controller->DesiredRotation.Yaw;
		}
	}
	else
	{
		bRotateToDesired = Controller != NULL;
		Rate = BotTurnRate(DeltaSeconds);
	}

	FRotator Turned = Rotation;
	if (bRotateToDesired)
	{
		if (DesiredRotation.Yaw != Turned.Yaw)
			Turned.Yaw = TurnAngle(Turned.Yaw, DesiredRotation.Yaw, Rate);

		const UBOOL StaysUpright = Physics == PHYS_Walking || Physics == PHYS_RootMotion || Physics == PHYS_Falling;
		if (StaysUpright && !bRollToDesired)
			DesiredRotation.Pitch = 0;
		if (DesiredRotation.Pitch != Turned.Pitch)
			Turned.Pitch = TurnAngle(Turned.Pitch, DesiredRotation.Pitch, Rate);

		if (Controller->bRotateToDesired)
		{
			Controller->Rotation.Yaw = Turned.Yaw;
			Controller->Rotation.Pitch = TurnAngle(Controller->Rotation.Pitch, Controller->DesiredRotation.Pitch, ViewPitchRate);
		}
	}

	if (bRollToDesired)
	{
		if (DesiredRotation.Roll != Turned.Roll)
			Turned.Roll = TurnAngle(Turned.Roll, DesiredRotation.Roll, Rate);
	}
	else
		Turned.Roll = RotationRate.Roll > 0 ? LeanAngle(Turned, DeltaSeconds, OldVelocity) : 0;

	if (Turned != Rotation)
		TurnTo(this, Turned);
	unguard;
}
