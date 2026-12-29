// Starting point: ArenaCharacter.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The camera behind the player, and what the player aims at.
#include "UCGameplay.h"

IMPLEMENT_CLASS(AUCPlayerController);

// =====================================================================================================================
//  Aiming
// =====================================================================================================================

// Finds what lies ahead along CurrentAimRotation. Without anything there, the aim is the end of the reach of the weapon.
void AUCPlayerController::AimAlongView(const FVector& From, DWORD TraceFlags)
{
	const FVector End = From + (GMath.UnitCoords / CurrentAimRotation).XAxis * Pawn->Weapon->TraceDist;
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck(Hit, Pawn, End, From, TraceFlags, FVector(0.f, 0.f, 0.f));

	CurrentAimActor = Hit.Actor;
	CurrentAimNormal = Hit.Normal;
	CurrentAimLocation = CurrentAimFocus = Hit.Actor ? Hit.Location : End;
}

void AUCPlayerController::CalculateAimInfo(FLOAT DeltaTime, Script::Optional<UBOOL> UpdateOnly)
{
	if (!Pawn || !Pawn->Weapon)
	{
		CurrentAimActor = NULL;
		CurrentAimNormal = FVector(0.f, 0.f, 0.f);
		CurrentAimLocation = CurrentAimFocus = Location;
		CurrentAimRotation = Rotation;
		return;
	}

	const UBOOL bUpdateOnly = UpdateOnly.Or(0);
	if (bUpdateOnly || !bThirdPerson || Pawn->Weapon->bIsZoomed)
	{
		// The place of the weapon still depends on the last aim.
		const FVector Muzzle = Pawn->GetFireStart();
		if (!bUpdateOnly)
			CurrentAimRotation = Rotation;
		AimAlongView(Muzzle, TRACE_World | TRACE_Camera);
		return;
	}

	// The camera is behind the pawn: what the player sees in the middle of the screen is the aim, but nothing that is
	// between the camera and the weapon. The camera has to be up to date for that.
	AActor* Seen = NULL;
	FVector CameraPlace(0.f, 0.f, 0.f);
	FRotator CameraTurn(0, 0, 0);
	eventPlayerCalcView(DeltaTime, Seen, CameraPlace, CameraTurn, 0);

	const FVector Muzzle = Pawn->GetFireStart();
	const FVector Ahead = (GMath.UnitCoords / Rotation).XAxis;
	const FVector From = CurrentCameraLocation + (Muzzle - CurrentCameraLocation).ProjectOnTo(Ahead);
	CurrentAimRotation = Rotation;
	AimAlongView(From, TRACE_ProjTargets | TRACE_Camera);

	// Not the skin of another pawn is the aim, but its inside.
	if (CurrentAimActor && CurrentAimActor->IsAPawn())
	{
		CurrentAimLocation += Pawn->Rotation.Vector() * CurrentAimActor->CollisionRadius;
		const FLOAT Above = CurrentAimLocation.Z - CurrentAimActor->Location.Z;
		if (Above != 0.f)
			CurrentAimLocation.Z -= (Above > 0.f ? 0.3f : -0.3f) * CurrentAimActor->CollisionHeight;
		CurrentAimFocus = CurrentAimLocation;
	}
	CurrentAimRotation = (CurrentAimLocation - Muzzle).Rotation();

	if (bGetCameraInfo)
	{
		FCameraInfoItem& Info = CameraInfoList(CameraInfoList.AddZeroed());
		Info.DesiredCamLoc = DesiredCameraLocation;
		Info.CurrentCamLoc = CurrentCameraLocation;
		Info.CurrentCamRot = CurrentCameraRotation;
		Info.CamTraceStart = Info.WpnTraceStart = From;
		Info.CamTraceHit = Info.WpnTraceHit = Info.AimLoc = CurrentAimLocation;
		Info.AimRot = CurrentAimRotation;
	}
}
SCRIPT_BODY(AUCPlayerController, CalculateAimInfo)

// =====================================================================================================================
//  Camera
// =====================================================================================================================

// Moves a place for the camera until nothing is between it and the eyes. The camera either stops at what is in the way or
// slides along it; then bWholeWay takes back the way from the eyes on, otherwise only what is behind the obstacle.
FVector AUCPlayerController::FreeCameraPlace(APawn* Seen, FVector Place, const FVector& Eyes, const FVector& Extent, UBOOL bStopAtHit, UBOOL bWholeWay)
{
	for (INT Try = 0; Try < 3; ++Try)
	{
		FCheckResult Hit(1.f);
		GetLevel()->SingleLineCheck(Hit, Seen, Place, Eyes, TRACE_World | TRACE_Camera | TRACE_IgnoreExtent, Extent);
		if (!Hit.Actor)
			break;

		// The view must not be held at a locked target while the camera is pushed aside.
		if (bIsLocked && bApplyLock)
		{
			static const FName ReapplyLockClamp(TEXT("ReapplyLockClamp"), FNAME_Find);
			bApplyLockClamp = 0;
			SetFuncTimer(ReapplyLockClamp, 0.2f, 0);
		}

		if (bStopAtHit)
			Place = Hit.Location;
		else if (Abs(Hit.Normal.Z) >= UCONST_MINFLOORZ)
			Place -= Hit.Normal * ((Place - (bWholeWay ? Eyes : Hit.Location)) | Hit.Normal);
		else
			Place = FVector(Hit.Location.X, Hit.Location.Y, Place.Z);
		Place += Hit.Normal * (Extent * 1.1f);
	}
	return Place;
}

// Sets DesiredCameraLocation. Returns whether the camera has to hurry because it takes a way around something.
UBOOL AUCPlayerController::PlaceCamera(APawn* Seen, const FVector& Eyes, UBOOL bAtOnce, UBOOL bStopAtHit)
{
	// Looking up brings the camera down behind the pawn, looking down brings it up.
	const FRotator View = Rotation.Normalize();
	const UBOOL bLooksUp = View.Pitch > 0;
	const FLOAT Part = Abs(View.Pitch / (FLOAT)(bLooksUp ? UCONST_CAMERA_MAXPITCH_NORM : UCONST_CAMERA_MINPITCH_NORM));
	const FVector& Middle = Seen->IdealCameraOffset_Mid;
	const FVector Offset = Middle + ((bLooksUp ? Seen->IdealCameraOffset_Low : Seen->IdealCameraOffset_High) - Middle) * Part;
	DesiredCameraLocation = Eyes + Offset.TransformVectorBy(GMath.UnitCoords * FRotator(0, View.Yaw, 0));

	// The longer the camera is far behind, the faster it moves.
	if (MaxCameraTravelDist > 0.f)
	{
		if ((DesiredCameraLocation - OldCameraLoc).SizeSquared() > Square(MaxCameraTravelDist))
			CameraInterpScale += LastCameraDeltaTime;
		else if (CameraInterpScale > 1.f)
			CameraInterpScale = Max(1.f, CameraInterpScale - LastCameraDeltaTime);
	}

	FVector Extent = GetCylinderExtent();
	Extent.Z = Min<FLOAT>(CollisionHeight, Seen->Location.Z + Seen->CollisionHeight - Eyes.Z);
	DesiredCameraLocation = FreeCameraPlace(Seen, DesiredCameraLocation, Eyes, Extent, bStopAtHit, 0);
	if (bAtOnce)
		return 0;

	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck(Hit, Seen, DesiredCameraLocation, OldCameraLoc, TRACE_World | TRACE_Camera, Extent);
	if (!Hit.Actor || Hit.Location == OldCameraLoc)
		return 0;

	// Something is between the camera and its new place. It goes along the pawn first: from where it is if that is
	// farther away from the eyes than the new place, otherwise from the new place.
	const FVector Ahead = Seen->Rotation.Vector();
	const FLOAT Old = (Eyes - OldCameraLoc) | Ahead, New = (Eyes - DesiredCameraLocation) | Ahead;
	const FVector Way = Abs(Old) >= Abs(New)
		? OldCameraLoc + Ahead * ((DesiredCameraLocation - OldCameraLoc) | Ahead)
		: DesiredCameraLocation + Ahead * New;
	DesiredCameraLocation = FreeCameraPlace(Seen, Way, Eyes, Extent, 0, 1);
	return 1;
}

// The camera on its way to the desired place, with a speed of its own for each axis of the view.
FVector AUCPlayerController::EasedCamera(APawn* Seen, FLOAT Hurry, FLOAT DeltaTime)
{
	const FCoords View = GMath.UnitCoords / Rotation;
	const FVector Way = DesiredCameraLocation - OldCameraLoc;
	const FVector Direction = Way.SafeNormal();
	FRangeVector& Range = Seen->Weapon && Seen->Weapon->bMeleeWeapon ? CameraMeleeInterpSpeed : CameraInterpSpeed;

	FVector Speed(
		Range.X.GetRangeValue(((View.XAxis | Direction) + 1.f) * 0.5f),
		Range.Y.GetRangeValue(((View.YAxis | Direction) + 1.f) * 0.5f),
		Range.Z.GetRangeValue(((View.ZAxis | Direction) + 1.f) * 0.5f));
	Speed *= Seen->CameraInterpScale * CameraInterpScale * Hurry;

	if (DeltaTime > 0.f)
		LastCameraDirSize = Way.Size();
	FVector Result = OldCameraLoc;
	MoveVectorTo(Result, OldCameraLoc, DesiredCameraLocation, Speed * LastCameraDirSize, DeltaTime, 0);
	return Result;
}

// CameraLocation is the place of the pawn before and that of the camera after the call.
void AUCPlayerController::CalcThirdPersonView(FVector& CameraLocation, FRotator& CameraRotation, FLOAT Distance, FLOAT DeltaTime)
{
	if (CameraActor)
	{
		CameraLocation = CameraActor->Location;
		CameraRotation = CameraActor->Rotation;
		return;
	}
	APawn* const Seen = ViewTarget && ViewTarget->IsAPawn() ? (APawn*)ViewTarget : Pawn;
	if (!Seen)
		return;

	// How the camera gets to its place.
	enum { Jumps, Follows, Glides, Eases } Move = Eases;
	const UBOOL bMoverCarries = Seen->Base && Seen->Base->IsAMover() && !Seen->Base->Velocity.IsZero();
	if (Seen->bJustZoomed)
	{
		Seen->bJustZoomed = 0;
		Move = Jumps;
	}
	else if (bSetCameraLocation || bViewBot || (GameReplicationInfo && GameReplicationInfo->bGameEnded))
	{
		static const FName ClearSetCameraFlag(TEXT("ClearSetCameraFlag"), FNAME_Find);
		if (!FuncTimerIsActive(ClearSetCameraFlag))
			SetFuncTimer(ClearSetCameraFlag, 0.25f, 0);
		Move = Jumps;
	}
	else if (Pawn && Pawn != ViewTarget)
		Move = Glides;
	else
	{
		if (bMoverCarries)
			Move = bCameraOnMover ? Follows : Glides;
		bCameraOnMover = bMoverCarries;
	}

	// While the pawn stands still and the player does not look around, the place stays as it is.
	const UBOOL bNothingMoved = !bAlwaysUpdateCamera && Seen->Location == OldPawnLocation && Rotation == OldCameraRot;
	OldPawnLocation = Seen->Location;
	LastCameraDeltaTime = DeltaTime;
	FLOAT Hurry = 1.f;
	if (!bNothingMoved)
	{
		const FVector Eyes = CameraLocation + FVector(0.f, 0.f, Seen->BaseEyeHeight) + Seen->WalkBob + ShakeOffset;
		if (PlaceCamera(Seen, Eyes, Move == Jumps, Move != Eases))
			Hurry = 2.f;
	}

	const FVector Left = OldCameraLoc - DesiredCameraLocation;
	CameraLocation = DesiredCameraLocation;
	if (Left.SizeSquared() >= KINDA_SMALL_NUMBER)
	{
		if (Move == Glides)
			CameraLocation += Left.SafeNormal() * Max(0.f, Left.Size() - DeltaTime * CameraTransitionInterpSpeed);
		else if (Move == Eases)
			CameraLocation = EasedCamera(Seen, Hurry, DeltaTime);
	}
	OldCameraLoc = CameraLocation;
	OldCameraRot = CameraRotation = Rotation;

	// The player does not see the own pawn from the inside.
	if (Seen == Pawn && Seen->IsLocallyControlled())
	{
		const FVector Away = CameraLocation - Seen->Location;
		Seen->bNoRender = Abs(Away.Z) < Abs(Seen->CollisionHeight * Seen->CameraNoRenderScale)
			&& Away.SizeSquared2D() < Square(Seen->CollisionRadius * Seen->CameraNoRenderScale);
	}
}
SCRIPT_BODY(AUCPlayerController, CalcThirdPersonView)
