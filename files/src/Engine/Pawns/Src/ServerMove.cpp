// The server repeats what a client has done with its pawn. If it comes to another place, the client is corrected.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

static void TurnTo(AActor* Actor, const FRotator& Rotation)
{
	Movement::TurnTo(Actor, Rotation);
}

// Actors on a mover or in the air are not where they were in the last move.
static UBOOL IsFixed(const AActor* Base)
{
	return !Base || Base->bStatic;
}

void APlayerController::ServerMove(FLOAT TimeStamp, FVector InAccel, FVector ClientLoc, UBOOL NewbJumpStatus, UBOOL NewbDoubleJump,
	BYTE DoubleClickMove, BYTE ClientRoll, INT View, INT CompressedAim, Script::Optional<BYTE> OldTimeDelta,
	Script::Optional<INT> OldAccel, Script::Optional<BYTE> XAxis, Script::Optional<BYTE> YAxis)
{
	guard(APlayerController::ServerMove);
	if (CurrentTimeStamp >= TimeStamp)
		return;

	// Takes back what the pawn did since the last move without knowing better.
	if (Pawn && !LastServerMoveLocation.IsZero() && IsFixed(LastServerMoveBase))
	{
		FCheckResult Hit(1.f);
		Movement::Push(Pawn, LastServerMoveLocation - Pawn->Location, Hit);
	}
	if (AcknowledgedPawn != Pawn)
	{
		InAccel = FVector(0,0,0);
		eventGivePawn(Pawn);
	}
	else if (OldTimeDelta.Or(0))
		RecoverLostMove(TimeStamp, OldTimeDelta.Value, OldAccel.Or(0), NewbJumpStatus);

	// Of the sticks, for the scripts: from -1 to 1.
	Ctrl_Move_Fwd_Pct = XAxis.Or(0) / 128.f - 1.f;
	Ctrl_Move_Stf_Pct = YAxis.Or(0) / 128.f - 1.f;

	const INT ViewPitch = View & 65535, ViewYaw = View >> 16;
	const FRotator Aim(CompressedAim & 65535, CompressedAim >> 16, 0);
	const UBOOL bJumped = bJumpStatus != NewbJumpStatus;
	const FLOAT DeltaTime = Min<FLOAT>(MaxResponseTime, TimeStamp - CurrentTimeStamp);
	bJumpStatus = NewbJumpStatus;
	CurrentTimeStamp = TimeStamp;
	ServerTimeStamp = Level->TimeSeconds;
	if (!Pawn || Pawn->bServerMoveSetPawnRot)
		TurnTo(this, FRotator(ViewPitch, ViewYaw, 0));
	if (AcknowledgedPawn != Pawn)
		return;

	FRotator Turned(0,0,0);
	if (Pawn && Pawn->bServerMoveSetPawnRot)
		Turned = TurnPawnToView(ViewPitch, ViewYaw, 256 * ClientRoll);
	if (!Level->Pauser && DeltaTime > 0.f)
		eventMoveAutonomous(DeltaTime, bJumped, NewbDoubleJump, DoubleClickMove, InAccel * 0.1f, Turned, Aim);
	if (Pawn)
	{
		LastServerMoveLocation = Pawn->Location;
		LastServerMoveBase = Pawn->Base;
		PredictedVelocity = Pawn->Velocity;
	}
	if (!ClientLoc.IsZero())		// Else the second part of the move comes in another packet.
		CompareWithClient(TimeStamp, ClientLoc);
	unguard;
}
SCRIPT_BODY(APlayerController, ServerMove)

// A packet repeats the most important move of the last ones, in case that one was lost. The acceleration, from the
// highest bit down: X, Y and Z with a sign and 7 bits each, then double jump, jump and the direction of a dodge.
void APlayerController::RecoverLostMove(FLOAT TimeStamp, INT TimeDelta, DWORD Move, UBOOL NewbJumpStatus)
{
	guard(APlayerController::RecoverLostMove);
	FLOAT OldTimeStamp = TimeStamp - FLOAT(TimeDelta) / 500.f - 0.001f;
	if (CurrentTimeStamp >= OldTimeStamp - 0.001f)
		return;

	auto Part = [Move](INT Shift) { const INT Value = (Move >> Shift) & 255; return FLOAT(Value > 127 ? 128 - Value : Value); };
	const FVector Accel = FVector((Move >> 23) > 127 ? 128 - FLOAT(Move >> 23) : FLOAT(Move >> 23), Part(15), Part(7)) * 20;
	static const EDoubleClickDir Dodges[8] = { DCLICK_None, DCLICK_Left, DCLICK_Right, DCLICK_Forward, DCLICK_Back, DCLICK_None, DCLICK_None, DCLICK_None };
	const UBOOL bJumped = (Move & 16) != 0;
	if (bJumped)
		bJumpStatus = NewbJumpStatus;
	OldTimeStamp = Min<FLOAT>(OldTimeStamp, CurrentTimeStamp + MaxResponseTime);
	eventMoveAutonomous(OldTimeStamp - CurrentTimeStamp, bJumped, (Move & 32) != 0, Dodges[Move & 7], Accel, FRotator(0,0,0), CurrentAimRotation);
	CurrentTimeStamp = OldTimeStamp;
	unguard;
}

// A body can bend up and down only in the air. Returns how far it has turned.
FRotator APlayerController::TurnPawnToView(INT Pitch, INT Yaw, INT Roll)
{
	const INT MaxPitch = Pawn->Physics == PHYS_Flying ? 2 * RotationRate.Pitch : 0;
	if (Pitch > MaxPitch && Pitch < 65536 - MaxPitch)
		Pitch = Pitch < 32768 ? MaxPitch : 65536 - MaxPitch;
	const FRotator New(Pitch, Yaw, Roll), Turned = Rotation - New;
	TurnTo(Pawn, New);
	return Turned;
}

// Notes what to send to the client if it is too far off, or if it has heard nothing for a while.
void APlayerController::CompareWithClient(FLOAT TimeStamp, const FVector& ClientLoc)
{
	guard(APlayerController::CompareWithClient);
	const AActor* const Body = Pawn ? (AActor*)Pawn : this;
	const FLOAT Silence = Level->TimeSeconds - LastUpdateTime;
	if (Silence <= 0.5f && (Silence <= 180.f / Max<INT>(1800, Player->CurrentNetSpeed) || (Body->Location - ClientLoc).SizeSquared() <= 5))
		return;

	PendingAdjustment.newPhysics = Body->Physics;
	PendingAdjustment.NewLoc = Body->Location;
	PendingAdjustment.NewVel = Body->Velocity;
	if (Pawn)
	{
		PendingAdjustment.NewBase = Pawn->Base;
		PendingAdjustment.NewFloor = Pawn->Floor;
		if (Pawn->Base && Pawn->Base->IsAMover())
			PendingAdjustment.NewLoc -= Pawn->Base->Location;		// The client has the mover at another place.
	}
	LastUpdateTime = Level->TimeSeconds;
	PendingAdjustment.TimeStamp = TimeStamp;
	const FStateFrame* const Frame = GetStateFrame();
	PendingAdjustment.newState = Frame && Frame->StateNode ? Frame->StateNode->GetFName() : FName(NAME_None);
	unguard;
}
