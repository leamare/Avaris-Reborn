// What a viewport gets from the mouse and the gamepad, and what lies under the pointer.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

void UViewport::ReadInput(FLOAT DeltaSeconds)
{
	guard(UViewport::ReadInput);
	check(Input);
	if (DeltaSeconds != -1.f)
		UpdateInput(0, DeltaSeconds);
	if (!GUIController || !GUIController->bActive)		// An open menu has the keys for itself.
		Input->ReadInput(DeltaSeconds, *GLog);
	unguard;
}

// The mouse drags something as long as a button is down.
UBOOL UViewport::SetDrag(UBOOL NewDrag)
{
	guard(UViewport::SetDrag);
	const UBOOL OldDrag = Dragging;
	Dragging = NewDrag;
	if (GIsRunning && !NewDrag != !OldDrag)
		GetOuterUClient()->Engine->MouseDelta(this, NewDrag ? MOUSE_FirstHit : MOUSE_LastRelease, 0, 0);
	return OldDrag;
	unguard;
}

// =====================================================================================================================
//  Gamepad
// =====================================================================================================================

// Turns what changed on this viewport's gamepad into input events.
void UViewport::UpdateGamepad(FLOAT DeltaSeconds)
{
	guard(UViewport::UpdateGamepad);
	const FLOAT FirstRepeat = 0.2f, NextRepeat = 0.1f, DeadZone = 0.3f;
	UClient* const Client = GetOuterUClient();
	UEngine* const Engine = Client->Engine;

	FGamepadState State;
	appMemzero(&State, sizeof(State));
	const UBOOL bConnected = GamepadID < FGamepadState::MAX_GAMEPADS && Client->ReadGamepad(GamepadID, State);
	if (bConnected)
		Engine->ActiveControllerId = GamepadID;
	// The first player may go on with the keyboard, all others have nothing else.
	USplitScreenMgr* const Split = Client->GetSplitScreenMgr();
	if (HadGamepad && !bConnected && Actor && (UsingGamepad || (Split && Split->IsSplitScreenViewport(this) && Split->GetSplitView(0) != this)))
		Actor->ScriptConsoleExec(TEXT("ControllerRemoved"), *GLog, Actor->Pawn);
	HadGamepad = bConnected;

	// The buttons of a gamepad that was unplugged are released too.
	for (INT Index = 0; Index < FGamepadState::NUM_BUTTONS; ++Index)
	{
		const EInputKey Key = (EInputKey)(IK_Joy1 + Index);
		const UBOOL bWasDown = Gamepad.Buttons[Index] > FGamepadState::PRESSED_AMOUNT;
		const UBOOL bIsDown = State.Buttons[Index] > FGamepadState::PRESSED_AMOUNT;
		Gamepad.Buttons[Index] = State.Buttons[Index];		// The event may ask for it.
		if (bIsDown == bWasDown)
			continue;
		GamepadRepeatKey = bIsDown ? Key : IK_None;
		GamepadRepeatTime = appSeconds() + FirstRepeat;
		Engine->InputEvent(this, Key, bIsDown ? IST_Press : IST_Release);
	}

	const struct { EInputKey Key; FLOAT Old, New; } Axes[] =
	{
		{ IK_JoyX, Gamepad.LeftX, State.LeftX },
		{ IK_JoyY, Gamepad.LeftY, State.LeftY },
		{ IK_JoyU, Gamepad.RightX, State.RightX },
		{ IK_JoyV, Gamepad.RightY, State.RightY },
	};
	Gamepad = State;
	if (!bConnected)
		UsingGamepad = 0;
	for (const auto& Axis : Axes)
		if (Abs(Axis.New) > DeadZone)
			UsingGamepad = 1;
	for (const auto& Axis : Axes)
		if ((Axis.New != 0.f || Axis.Old != 0.f) && !InteractionMaster->MasterProcessJoyInput(GamepadID, Axis.Key, Axis.New))
			Input->DirectAxis(Axis.Key, Axis.New, DeltaSeconds);
	if (!bConnected)
		return;
	if (Client->GyroAim != GYROAIM_Off && (!GUIController || !GUIController->bActive))
		Input->TurnGamepad(State.TurnedX, State.TurnedY);

	if (GamepadRepeatKey != IK_None && appSeconds() >= GamepadRepeatTime)
	{
		GamepadRepeatTime = appSeconds() + NextRepeat;
		Engine->InputEvent(this, (EInputKey)GamepadRepeatKey, IST_Hold);
	}
	_WORD LeftMotor = 0, RightMotor = 0;
	if (Actor && Actor->WaveformManager)
		Actor->WaveformManager->GetRumbleState(DeltaSeconds, LeftMotor, RightMotor);
	Client->RumbleGamepad(GamepadID, LeftMotor, RightMotor);
	unguard;
}

// The melee moves ask for buttons of the gamepad, so a key that does the same as the button counts as that button.
BYTE UViewport::GetAnalogButtonAmount(INT ButtonIndex)
{
	guard(UViewport::GetAnalogButtonAmount);
	if (ButtonIndex < 0 || ButtonIndex >= FGamepadState::NUM_ANALOG_BUTTONS)
		return 0;
	if (Gamepad.Buttons[ButtonIndex])
		return Gamepad.Buttons[ButtonIndex];
	return Input && Input->IsCommandDown((EInputKey)(IK_Joy1 + ButtonIndex)) ? 255 : 0;
	unguard;
}

void UViewport::SetGamepadID(INT NewGamepadID)
{
	guard(UViewport::SetGamepadID);
	Actor->GamepadID = GamepadID = NewGamepadID;
	debugf(NAME_DevSplitScreen, TEXT("%s has gamepad %i"), GetName(), GamepadID);
	if (Profile && Profile->eventSetPlayerOwner(Actor))
		Actor->delegateReceivedProfile(Profile);
	unguard;
}

// =====================================================================================================================
//  Hits
// =====================================================================================================================

void UViewport::PushHit(const HHitProxy& Hit, INT Size)
{
	guard(UViewport::PushHit);
	Hit.Size = Size;
	HitSizes.AddItem(Size);
	RI->PushHit((BYTE*)&Hit, Size);
	unguard;
}

void UViewport::PopHit(UBOOL bForce)
{
	guard(UViewport::PopHit);
	check(HitSizes.Num());
	RI->PopHit(HitSizes.Pop(), bForce);
	unguard;
}

// HitData is the stack as it was when the pixel was drawn. The topmost proxy (of a class, if one is given) gets the
// click, or only tells its color or its actor.
void UViewport::ExecuteHits(const FHitCause& Cause, BYTE* HitData, INT HitSize, TCHAR* HitOverrideClass, FColor* HitColor, AActor** HitActor)
{
	guard(UViewport::ExecuteHits);
	HHitProxy* Top = NULL;
	HHitProxy* Best = NULL;
	while (HitSize > 0)
	{
		HHitProxy* const Hit = (HHitProxy*)HitData;
		const INT Size = Hit->Size;
		if (Size < (INT)sizeof(HHitProxy) || Size > HitSize)
			return;								// Not a whole stack.
		HitData += Size;
		HitSize -= Size;
		Hit->Parent = Top;
		Top = Hit;
		if (!HitOverrideClass || Hit->IsA(HitOverrideClass))
			Best = Hit;
	}
	if (!Best)
		return;
	if (HitColor)
		*HitColor = Best->HitColor;
	else if (HitActor)
		*HitActor = Best->GetActor();
	else
		Best->Click(Cause);
	unguard;
}
