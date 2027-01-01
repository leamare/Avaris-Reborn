// A frame in the life of an actor: scripts, timers, movement, animation.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"

/*-----------------------------------------------------------------------------
	Order. Owners come before what they own, and controllers before their pawns.
	Who has to wait is put into a list that the level goes through afterwards.
-----------------------------------------------------------------------------*/

static UBOOL HasToWaitFor(AActor* Actor, const AActor* Other)
{
	ULevel* const Level = Actor->GetLevel();
	if (!Other || (INT)Other->bTicked == Level->Ticked || Other->bDeleteMe)
		return 0;
	Level->NewlySpawned = new(GEngineMem) FActorLink(Actor, Level->NewlySpawned);
	return 1;
}

UBOOL AActor::CheckOwnerUpdated()
{
	return !HasToWaitFor(this, Owner && !Owner->bStatic ? Owner : NULL);
}

UBOOL APawn::CheckOwnerUpdated()
{
	return AActor::CheckOwnerUpdated() && !HasToWaitFor(this, Controller);
}

UBOOL AActor::PlayerControlled()
{
	return bPlayerControlled;
}

UBOOL APawn::PlayerControlled()
{
	return IsLocallyControlled();
}

/*-----------------------------------------------------------------------------
	Timers.
-----------------------------------------------------------------------------*/

static INT FindTimer(const TArray<FFuncTimerInfo>& Timers, FName Function)
{
	for (INT Index = 0; Index < Timers.Num(); ++Index)
		if (Timers(Index).FuncName == Function)
			return Index;
	return INDEX_NONE;
}

// Remembers the function, unless the state of the actor decides which one it is.
static UFunction* FunctionOf(AActor* Actor, FFuncTimerInfo& Timer)
{
	if (Timer.FuncCache)
		return Timer.FuncCache;
	UFunction* const Function = Actor->FindFunction(Timer.FuncName);
	if (Function && (Function->FunctionFlags & FUNC_Final))
		Timer.FuncCache = Function;
	return Function;
}

static void CallTimer(AActor* Actor, UFunction* Function, FName Name)
{
	if (Function)
		Actor->ProcessEvent(Function, NULL);
	else
		debugf(TEXT("Failed to find function %s for timer"), *Name);
}

void AActor::UpdateTimers(FLOAT DeltaSeconds)
{
	guardSlow(AActor::UpdateTimers);
	if (TimerRate > 0.f && (TimerCounter += DeltaSeconds) >= TimerRate)
	{
		// One event, no matter how often the time has passed.
		const INT Times = (INT)(TimerCounter / TimerRate);
		TimerCounter -= TimerRate * Times;
		if (Times && !bTimerLoop)
			TimerRate = 0.f;
		eventTimer();
	}

	// The functions may set and end timers. Those with a delay are called at the end of it, too.
	for (INT Index = 0; Index < FuncTimers.Num(); ++Index)
	{
		FFuncTimerInfo& Timer = FuncTimers(Index);
		if (Timer.Delay <= 0.f)
		{
			Timer.Count += DeltaSeconds;
			continue;
		}
		Timer.Delay -= DeltaSeconds;
		if (Timer.Delay <= 0.f)
		{
			const FName Name = Timer.FuncName;
			CallTimer(this, FunctionOf(this, Timer), Name);
		}
	}
	// Apart from the first loop: a new timer with a short time would otherwise be called again and again.
	for (INT Index = 0; Index < FuncTimers.Num(); ++Index)
	{
		FFuncTimerInfo& Timer = FuncTimers(Index);
		if (Timer.Rate > Timer.Count)
			continue;
		const FName Name = Timer.FuncName;
		UFunction* const Function = FunctionOf(this, Timer);
		if (Function && Timer.bLoop)
			Timer.Count -= Timer.Rate;
		else
			FuncTimers.Remove(Index--);
		CallTimer(this, Function, Name);
	}
	unguardSlow;
}

// Rate 0 ends the timer. bAddToTimer: makes the time of a running one longer. bAllowMultiple: adds another one with the same function.
void AActor::SetFuncTimer(FName FuncName, FLOAT Rate, UBOOL bLoop, UBOOL bAddToTimer, UBOOL bAllowMultiple, FLOAT Delay)
{
	guard(AActor::SetFuncTimer);
	if (FuncName == NAME_None)
		return;
	const UFunction* const Function = FindFunction(FuncName);
	if (!Function || Function->NumParms != 0)
	{
		debugf(NAME_Error, Function ? TEXT("SetFuncTimer(): Function %s in Actor %s has parameters or a return value!") : TEXT("SetFuncTimer(): Failed to find function %s in Actor %s!"), *FuncName, GetName());
		return;
	}

	if (!bAllowMultiple || bAddToTimer)
		for (INT Index = 0; Index < FuncTimers.Num(); ++Index)
		{
			FFuncTimerInfo& Timer = FuncTimers(Index);
			if (Timer.FuncName != FuncName)
				continue;
			if (Rate == 0.f)
				FuncTimers.Remove(Index--);
			else
			{
				Timer.Count = bAddToTimer ? Timer.Count : 0.f;
				Timer.Rate = bAddToTimer ? Timer.Rate + Rate : Rate;
				Timer.bLoop = bLoop;
			}
			if (!bAllowMultiple)
				return;
		}
	if (Rate > 0.f || bAllowMultiple)
	{
		FFuncTimerInfo& Timer = FuncTimers(FuncTimers.AddZeroed());
		Timer.FuncName = FuncName;
		Timer.Rate = Rate;
		Timer.Delay = Delay;
		Timer.bLoop = bLoop;
	}
	unguard;
}

// bAll: all timers with this function instead of the oldest one.
void AActor::DisableFuncTimer(FName FuncName, UBOOL bAll)
{
	guard(AActor::DisableFuncTimer);
	INT Index = FuncName != NAME_None ? FindTimer(FuncTimers, FuncName) : INDEX_NONE;
	while (Index != INDEX_NONE)
	{
		FuncTimers.Remove(Index);
		Index = bAll ? FindTimer(FuncTimers, FuncName) : INDEX_NONE;
	}
	unguard;
}

UBOOL AActor::FuncTimerIsActive(FName FuncName)
{
	return FuncName != NAME_None && FindTimer(FuncTimers, FuncName) != INDEX_NONE;
}

FLOAT AActor::GetFuncTimerCount(FName FuncName)
{
	const INT Index = FuncName != NAME_None ? FindTimer(FuncTimers, FuncName) : INDEX_NONE;
	return Index != INDEX_NONE ? FuncTimers(Index).Count : -1.f;
}

FLOAT AActor::GetFuncTimerRate(FName FuncName)
{
	const INT Index = FuncName != NAME_None ? FindTimer(FuncTimers, FuncName) : INDEX_NONE;
	return Index != INDEX_NONE ? FuncTimers(Index).Rate : 0.f;
}

/*-----------------------------------------------------------------------------
	Actors.
-----------------------------------------------------------------------------*/

void AActor::TickAuthoritative(FLOAT DeltaSeconds)
{
	guard(AActor::TickAuthoritative);
	eventTick(DeltaSeconds);
	ProcessState(DeltaSeconds);
	UpdateTimers(DeltaSeconds);
	if (LifeSpan != 0.f)
	{
		LifeSpan -= DeltaSeconds;
		if (LifeSpan <= 0.0001f)
		{
			GetLevel()->DestroyActor(this);
			return;
		}
	}
	if (!bDeleteMe && Physics != PHYS_None && Role != ROLE_AutonomousProxy)
		performPhysics(DeltaSeconds);
	unguard;
}

void AActor::TickSimulated(FLOAT DeltaSeconds)
{
	TickAuthoritative(DeltaSeconds);
}

void AActor::TickSpecial(FLOAT DeltaSeconds)
{
	UpdateAttachments();
}

// Nobody has seen it for a while, and it does nothing on its own.
static UBOOL IsInStasis(const AActor* Actor, ALevelInfo* Info)
{
	return Actor->bStasis && (Actor->Physics == PHYS_None || Actor->Physics == PHYS_Rotating)
		&& Info->GetLevel()->TimeSeconds - Actor->LastRenderTime > 5 && Info->NetMode == NM_Standalone;
}

// Between two messages with the real place of a pawn: lets the velocity act and the pawn fall. Returns true while it falls.
static UBOOL GuessGravity(AActor* Pawn, FVector& Velocity, FLOAT DeltaSeconds)
{
	FCheckResult Hit(1.f);
	if (Velocity.Z == 0.f)
		Pawn->GetLevel()->SingleLineCheck(Hit, Pawn, Pawn->Location - FVector(0, 0, 1.5f * Pawn->CollisionHeight), Pawn->Location, TRACE_AllBlocking, FVector(Pawn->CollisionRadius, Pawn->CollisionRadius, 4.f));
	else if (Velocity.Z < 0.f)
		Pawn->GetLevel()->SingleLineCheck(Hit, Pawn, Pawn->Location - FVector(0, 0, 8.f), Pawn->Location, TRACE_AllBlocking, Pawn->GetCylinderExtent());
	if (Hit.Time != 1.f && Hit.Normal.Z >= UCONST_MINFLOORZ)
	{
		Velocity.Z = 0.f;
		return 0;
	}
	if (Velocity.Z == 0.f)
		Velocity.Z = 0.15f * Pawn->GetGravity().Z;
	Velocity += 0.5f * Pawn->GetGravity() * DeltaSeconds;
	return 1;
}

// On a server, the pawn of a player on another machine moves with the messages of that player.
static void MoveForPlayer(AActor* Pawn, APlayerController* Player, FLOAT DeltaSeconds)
{
	const FLOAT Now = Pawn->Level->TimeSeconds;
	const FLOAT Silence = Now - Player->ServerTimeStamp;
	const UBOOL bBaseStays = !Player->LastServerMoveBase || Player->LastServerMoveBase->bStatic;
	if (Silence > 0.5f * Player->MaxResponseTime)
	{
		// Nothing has come for too long: goes on from the last known place without the player.
		if (!Player->LastServerMoveLocation.IsZero() && bBaseStays)
		{
			FCheckResult Hit(1.f);
			Pawn->GetLevel()->MoveActor(Pawn, Player->LastServerMoveLocation - Pawn->Location, Pawn->Rotation, Hit);
		}
		if (!Pawn->Velocity.IsZero())
			Pawn->performPhysics(Silence);
		Player->ServerTimeStamp = Now;
		Player->LastServerMoveLocation = Pawn->Location;
		Player->PredictedVelocity = Pawn->Velocity;
	}
	else if (Silence > 0.f && Pawn->LastRenderTime > Now - 1.f && bBaseStays && !Player->PredictedVelocity.IsZero())
	{
		// Only for the eyes of the player at the server. The next message puts the pawn back first.
		Pawn->moveSmooth(Player->PredictedVelocity * DeltaSeconds);
		GuessGravity(Pawn, Player->PredictedVelocity, DeltaSeconds);
	}
}

// Returns 0 if the actor has to wait for another one.
UBOOL AActor::Tick(FLOAT DeltaSeconds, ELevelTick TickType)
{
	guard(AActor::Tick);
	if (IsInStasis(this, Level))
	{
		bTicked = GetLevel()->Ticked;
		return 1;
	}
	if (!CheckOwnerUpdated())
		return 0;
	bTicked = GetLevel()->Ticked;
	if (TickType == LEVELTICK_ViewportsOnly && !PlayerControlled())
		return 1;

	if (RemoteRole == ROLE_AutonomousProxy)
	{
		APlayerController* const Player = GetTopPlayerController();
		if ((Player && Player->LocalPlayerController()) || Physics == PHYS_Karma)
			TickAuthoritative(DeltaSeconds);
		else
		{
			eventTick(DeltaSeconds);
			ProcessState(DeltaSeconds);
			UpdateTimers(DeltaSeconds);
			if (!bDeleteMe && Physics != PHYS_None && Player && Player->ServerTimeStamp != 0.f)
				MoveForPlayer(this, Player, DeltaSeconds);
		}
	}
	else if (Role > ROLE_SimulatedProxy)
		TickAuthoritative(DeltaSeconds);
	else if (Role == ROLE_SimulatedProxy)
		TickSimulated(DeltaSeconds);
	else if (!bDeleteMe && (Physics == PHYS_Falling || Physics == PHYS_Rotating))
		performPhysics(DeltaSeconds);
	if (bDeleteMe)
		return 1;

	UpdateAnimation(DeltaSeconds);
	TickSpecial(DeltaSeconds);
	return 1;
	unguard;
}

// Tells a player that they look at an actor, if it was drawn since the last frame.
void ALineOfSightTrigger::TickAuthoritative(FLOAT DeltaSeconds)
{
	guardSlow(ALineOfSightTrigger::TickAuthoritative);
	AActor::TickAuthoritative(DeltaSeconds);
	if (bEnabled && !bTriggered && SeenActor && SeenActor->LastRenderTime >= OldTickTime)
		for (AController* Controller = Level->ControllerList; Controller; Controller = Controller->nextController)
		{
			APlayerController* const Player = Controller->LocalPlayerController() ? Cast<APlayerController>(Controller) : NULL;
			if (!Player || (Player->GetViewTarget()->Location - Location).SizeSquared() >= MaxViewDist * MaxViewDist)
				continue;
			const FVector Eye = Player->ViewTarget->Location;
			if ((Player->Rotation.Vector() | (SeenActor->Location - Eye).SafeNormal()) > RequiredViewDir)
			{
				FCheckResult Hit(1.f);
				GetLevel()->SingleLineCheck(Hit, this, SeenActor->Location, Eye, TRACE_World | TRACE_StopAtFirstHit);
				if (!Hit.Actor)
					eventPlayerSeesMe(Player);
			}
			break;
		}
	OldTickTime = Level->TimeSeconds;
	unguardSlow;
}

/*-----------------------------------------------------------------------------
	Pawns.
-----------------------------------------------------------------------------*/

// A pawn that another machine moves.
void APawn::TickSimulated(FLOAT DeltaSeconds)
{
	guardSlow(APawn::TickSimulated);
	if (Physics != PHYS_None)
	{
		// The animation goes by these.
		Acceleration = Velocity.SafeNormal();
		Physics = bSimulateGravity ? PHYS_Walking : PHYS_Flying;
		moveSmooth(Velocity * DeltaSeconds);
		if (bSimulateGravity && !bSimGravityDisabled && GuessGravity(this, Velocity, DeltaSeconds))
			Physics = PHYS_Falling;
	}
	UpdateTimers(DeltaSeconds);
	eventTick(DeltaSeconds);
	unguardSlow;
}

void APawn::TickSpecial(FLOAT DeltaSeconds)
{
	guardSlow(APawn::TickSpecial);
	if (!bInterpolating && bPhysicsAnimUpdate && Mesh)
		UpdateMovementAnimation(DeltaSeconds);
	if (bUpdateEyeheight || IsHumanControlled())
		eventUpdateEyeHeight(DeltaSeconds);
	Super::TickSpecial(DeltaSeconds);
	unguardSlow;
}

/*-----------------------------------------------------------------------------
	Bots. Controllers have no picture and never wait for an owner.
-----------------------------------------------------------------------------*/

// The one it watches has gone, is dead, comes nearer quickly or has moved far away.
static UBOOL IsWatchedPawnAlarming(const AController* Bot)
{
	const APawn* const Pawn = Bot->Pawn;
	const APawn* const Other = Bot->MonitoredPawn;
	if (!Pawn || Other->bDeleteMe || !Other->Controller)
		return 1;
	const FLOAT DistanceSq = (Other->Location - Pawn->Location).SizeSquared();
	if (DistanceSq > Bot->MonitorMaxDistSq || (Other->Location - Bot->MonitorStartLoc).SizeSquared() > 0.25f * Bot->MonitorMaxDistSq)
		return 1;
	return Other->Velocity.SizeSquared() > 0.6f * Other->GroundSpeed
		&& (Other->Velocity | (Bot->MonitorStartLoc - Pawn->Location)) > 0.f
		&& DistanceSq > 0.25f * Bot->MonitorMaxDistSq;
}

UBOOL AController::Tick(FLOAT DeltaSeconds, ELevelTick TickType)
{
	guard(AController::Tick);
	bTicked = GetLevel()->Ticked;
	if (bStasis || TickType == LEVELTICK_ViewportsOnly || (Pawn && IsInStasis(Pawn, Level)))
		return 1;
	if (Role >= ROLE_SimulatedProxy)
		TickAuthoritative(DeltaSeconds);

	// Everybody shows themselves to the others, instead of looking for them. Only lost enemies are looked for.
	if (Role == ROLE_Authority && TickType == LEVELTICK_All)
	{
		if (SightCounter < 0.f)
		{
			if (IsProbing(NAME_EnemyNotVisible))
			{
				CheckEnemyVisible();
				SightCounter = 0.05f + 0.1f * appFrand();
			}
			else
				SightCounter += 0.15f + 0.1f * appFrand();
		}
		SightCounter = SightCounter - DeltaSeconds;
		if (Pawn && !Pawn->bHidden && !Pawn->bAmbientCreature)
			ShowSelf();
	}
	if (Pawn)
	{
		if (Pawn->bRotateToDesired)
			Pawn->rotateToward(Focus, FocalPoint);
		Rotation = Pawn->Rotation;
	}
	if (MonitoredPawn && IsWatchedPawnAlarming(this))
		eventMonitoredPawnAlert();
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Players.
-----------------------------------------------------------------------------*/

// The mouse and the gyroscope of a gamepad turn the view directly, without the axes of the input system.
void APlayerController::ApplyLook(UClient* Client, const FPlayerLook& Look)
{
	if (bInterpolating || (Pawn && Pawn->bInterpolating))
		return;
	const FLOAT Zoom = DesiredFOV / 90.f;
	const FLOAT MouseScale = 640.f * Zoom;					// 20 (scale of the axes of a PC) * 32 (UpdateRotation of the scripts).
	FLOAT Yaw = Look.MouseX * Client->MouseSensitivityX * MouseScale;
	FLOAT Pitch = Look.MouseY * Client->MouseSensitivityY * (Client->InvertMouse ? -MouseScale : MouseScale);
	if (Client->GyroAim == GYROAIM_Always || (Client->GyroAim == GYROAIM_Zoomed && DesiredFOV < DefaultFOV))
	{
		const FLOAT GyroScale = 32768.f / PI * Client->GyroSensitivity * Zoom;
		Yaw += Look.GamepadX * GyroScale;
		Pitch += Look.GamepadY * GyroScale;
	}
	Rotation.Yaw += appRound(Yaw);
	Rotation.Pitch += appRound(Pitch);
	if (Pitch != 0.f)
	{
		// As the scripts do for the axis, so that the view does not go back to the middle.
		bCenterView = 0;
		bKeyboardLook = 1;
	}
}

static void ReadPlayerInput(APlayerController* Player, FLOAT DeltaSeconds)
{
	if (!Player->PlayerInput)
		Player->eventInitInputSystem();
	if (!Player->PlayerInput)
		return;
	UViewport* const Viewport = Cast<UViewport>(Player->Player);
	if (Viewport)
		Player->ApplyLook(Viewport->GetOuterUClient(), UInput::ConsumeLook(Viewport));
	Player->Player->ReadInput(DeltaSeconds);
	Player->eventPlayerTick(DeltaSeconds);
	Player->Player->ReadInput(-1.f);
}

UBOOL APlayerController::Tick(FLOAT DeltaSeconds, ELevelTick TickType)
{
	guard(APlayerController::Tick);
	bTicked = GetLevel()->Ticked;
	TimeSinceLastFogChange += DeltaSeconds;
	GetViewTarget();

	if (RemoteRole == ROLE_AutonomousProxy && !LocalPlayerController())
	{
		// Plays on another machine.
		ProcessState(DeltaSeconds);
		UpdateTimers(DeltaSeconds);
		if (PendingAdjustment.TimeStamp > 0.f)
			eventSendClientAdjustment();
	}
	else if (Role >= ROLE_SimulatedProxy)
	{
		if (IsA(ACamera::StaticClass()) && !(ShowFlags & SHOW_PlayerCtrl))
			return 1;
		if (Player)
			ReadPlayerInput(this, DeltaSeconds);
		ProcessState(DeltaSeconds);
		UpdateTimers(DeltaSeconds);
		if (bDeleteMe)
			return 1;
		if (Physics != PHYS_None && Role != ROLE_AutonomousProxy)
			performPhysics(DeltaSeconds);
	}
	if (Role != ROLE_Authority)
		return 1;

	if (TickType == LEVELTICK_All)
	{
		if (SightCounter < 0.f)
			SightCounter += 0.2f;
		SightCounter = SightCounter - DeltaSeconds;
		if (Pawn && !Pawn->bHidden)
			ShowSelf();
	}
	if (Pawn && Pawn->Weapon && Pawn->Health > 0 && Stats)
	{
		const AWeapon* const Weapon = Pawn->Weapon;
		Stats->AddWeaponTime(Weapon->StatsName != NAME_None ? Weapon->StatsName : Weapon->GetClass()->GetFName(), DeltaSeconds / Level->TimeDilation);
	}
	return 1;
	unguard;
}
