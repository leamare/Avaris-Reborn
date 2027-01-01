//==============================================================================
// Dodges with the keyboard: by tapping a movement key twice or with a key of
// their own. The game itself only knows them from the stick of a controller.
// Also keeps the menu of the combos open until one is chosen, and leaves the aim of
// the mouse alone.
//==============================================================================
class RevivedPlayerInput extends UCPlayerInput
	config(User);

const REQUEST_TIME = 0.2;	// How long a key waits for a state in which the player can dodge.

var globalconfig bool	bDoubleTapDodge;
var globalconfig float	DoubleTapTime;	// Between the first press and the second one, in seconds.

var float	DodgeRequest;		// Seconds left to act on the key for dodges.
var int		LastForward, LastStrafe;	// The movement keys that were held before, as -1, 0 or 1.
var int		TapForward, TapStrafe;		// The one that was pressed last.
var float	TapTime;					// Seconds left to press it again.
var float	SentForward, SentStrafe;	// The direction of the last dodge.

var byte	LastComboLevel;	// The row of the menu of the combos that was open before, or 0.
var bool	bComboFire, bComboAltFire;	// The buttons that were held to choose a combo.

// What the game has set for the player.
var array<string>	Settings;

// Takes the place of the input the game has created. The configuration cannot name this
// class for that, as it would be loaded before the one of the player that it needs.
static final function Install( UCPlayerController PC )
{
	local RevivedPlayerInput NewInput;
	local PlayerInput OldInput;
	local int i;

	OldInput = PC.PlayerInput;
	NewInput = new(PC) class'RevivedPlayerInput';
	for ( i = 0; i < NewInput.Settings.Length; i++ )
		NewInput.SetPropertyText(NewInput.Settings[i], OldInput.GetPropertyText(NewInput.Settings[i]));
	PC.PlayerInput = NewInput;
	PC.delete(OldInput);
}

event PlayerInput( float DeltaTime )
{
	Super.PlayerInput(DeltaTime);

	// The third press closes the menu instead of starting over with the first row.
	if ( ComboLevel == 1 && LastComboLevel == 2 )
		ResetComboLevel(true);
	LastComboLevel = ComboLevel;

	// The game closes it soon after the key for it was released.
	if ( ComboLevel != 0 )
		ComboPressTime = Level.TimeSeconds;

	// It looks at the buttons 0.1 seconds after one was pressed, which a short click does not reach.
	if ( ComboLevel == 0 || !FuncTimerIsActive('DelayedTryCombo') )
	{
		bComboFire = false;
		bComboAltFire = false;
	}
	else if ( bFire != 0 || bAltFire != 0 )
	{
		bComboFire = bFire != 0;
		bComboAltFire = bAltFire != 0;
	}
	else if ( bComboFire || bComboAltFire )
	{
		DisableFuncTimer('DelayedTryCombo');
		if ( bComboFire && ComboLevel == 2 )
			TryCombo(COMBO_INDEX_ATTACK);
		else if ( bComboFire )
			TryCombo(COMBO_INDEX_RACIAL_OFFENSE);
		else if ( ComboLevel == 2 )
			TryCombo(COMBO_INDEX_ARMOR);
		else
			TryCombo(COMBO_INDEX_RACIAL_DEFENSE);
		bComboFire = false;
		bComboAltFire = false;
	}
}

// The view follows an enemy to help the stick of a gamepad. With a mouse it would only pull the aim away.
// The original functions still have to run, they remember where the target was.
final function bool IsAimHelped()
{
	return bool(ConsoleCommand("usinggamepad"));
}

function int GetTurnAdhesionAdjust()
{
	local int Adjust;

	Adjust = Super.GetTurnAdhesionAdjust();
	if ( Adjust != 0 && !IsAimHelped() )
		return 0;
	return Adjust;
}

function int GetLookUpAdhesionAdjust()
{
	local int Adjust;

	Adjust = Super.GetLookUpAdhesionAdjust();
	if ( Adjust != 0 && !IsAimHelped() )
		return 0;
	return Adjust;
}

final static function int GetSign( float Value )
{
	if ( Value > 0 )
		return 1;
	if ( Value < 0 )
		return -1;
	return 0;
}

// Dodges to where the player is moving.
exec final function DirectionalDodge()
{
	DodgeRequest = REQUEST_TIME;
}

final function bool IsTappedTwice( int Forward, int Strafe, float DeltaTime )
{
	local int NewForward, NewStrafe;
	local bool bTwice;

	TapTime = FMax(TapTime - DeltaTime, 0);
	if ( Forward != LastForward )
		NewForward = Forward;
	if ( Strafe != LastStrafe )
		NewStrafe = Strafe;
	LastForward = Forward;
	LastStrafe = Strafe;

	if ( NewForward == 0 && NewStrafe == 0 )
		return false;

	bTwice = bDoubleTapDodge && TapTime > 0 && NewForward == TapForward && NewStrafe == TapStrafe;
	TapForward = NewForward;
	TapStrafe = NewStrafe;
	TapTime = DoubleTapTime;
	if ( bTwice )
		TapTime = 0;
	return bTwice;
}

// Called once for each move of a walking or falling player, after the input is complete
// and right before the controller decides about a dodge.
function Actor.eDoubleClickDir CheckForDoubleClickMove( float DeltaTime )
{
	local float Forward, Strafe, Size;
	local bool bStick;

	bStick = Ctrl_Move_Fwd_Pct != 0 || Ctrl_Move_Stf_Pct != 0;
	if ( !bStick )
	{
		// Other uses of the keys, such as for combos, have already taken them out here.
		Forward = GetSign(aForward);
		Strafe = GetSign(aStrafe);
	}

	if ( IsTappedTwice(Forward, Strafe, DeltaTime) )
		DodgeRequest = REQUEST_TIME;

	if ( UCPawn(Pawn) != None )
	{
		// The pawn takes the direction from the stick, which a server is told as well.
		if ( (Forward != 0 || Strafe != 0) && (DodgeRequest > 0 || DodgeDelayTimer > 0) )
		{
			Size = Sqrt(Forward * Forward + Strafe * Strafe);
			Ctrl_Move_Fwd_Pct = ByteToFloat(FloatToByte(Forward / Size, true), true);
			Ctrl_Move_Stf_Pct = ByteToFloat(FloatToByte(Strafe / Size, true), true);
			SentForward = Ctrl_Move_Fwd_Pct;
			SentStrafe = Ctrl_Move_Stf_Pct;
		}

		// The move with the dodge has yet to be sent, together with the next one and its direction.
		else if ( !bStick && PendingMove != None && PendingMove.DoubleClickMove != DCLICK_None )
		{
			Ctrl_Move_Fwd_Pct = SentForward;
			Ctrl_Move_Stf_Pct = SentStrafe;
		}

		if ( DodgeRequest > 0 && (bStick || Forward != 0 || Strafe != 0) )
		{
			DodgeRequest = 0;
			RequestDodge(UCPawn(Pawn));
		}
	}

	DodgeRequest = FMax(DodgeRequest - DeltaTime, 0);
	return Super.CheckForDoubleClickMove(DeltaTime);
}

// As a jump with the stick of a controller does it, but never jumps instead.
final function RequestDodge( UCPawn P )
{
	local Actor.EDoubleClickDir Direction;

	if ( Abs(Ctrl_Move_Fwd_Pct) >= Abs(Ctrl_Move_Stf_Pct) )
	{
		Direction = DCLICK_Back;
		if ( Ctrl_Move_Fwd_Pct > 0 )
			Direction = DCLICK_Forward;
	}
	else
	{
		Direction = DCLICK_Left;
		if ( Ctrl_Move_Stf_Pct > 0 )
			Direction = DCLICK_Right;
	}

	// A little early for a wall.
	if ( P.Physics == PHYS_Falling && !P.Dodge(Direction, false, true) )
	{
		DodgeDelayTimer = Outer.default.DodgeDelayTimer;
		if ( P.WallDodgeCount == 0 )
			DodgeDelayTimer *= 0.5;
		DodgeDelayMove = Direction;
	}
	else
		Dodge();
}

defaultproperties
{
	bDoubleTapDodge=True
	DoubleTapTime=0.25
	Settings(0)="bInvertMouse"
	Settings(1)="MouseSensitivity_X"
	Settings(2)="MouseSensitivity_Y"
	Settings(3)="bNonlinearAccel"
	Settings(4)="aMouseX_Limit"
	Settings(5)="aTurn_Limit"
	Settings(6)="aTurn_FallOff"
	Settings(7)="aMouseY_Limit"
	Settings(8)="aLookUp_Limit"
	Settings(9)="aLookUp_FallOff"
	Settings(10)="bAccelMultipliers"
	Settings(11)="aMouseX_AccelLimit"
	Settings(12)="aMouseX_AccelRange"
	Settings(13)="aMouseX_AccelMaxTime"
	Settings(14)="aMouseY_AccelLimit"
	Settings(15)="aMouseY_AccelRange"
	Settings(16)="aMouseY_AccelMaxTime"
	Settings(17)="bTargetFriction"
	Settings(18)="TargetFrictionDist"
	Settings(19)="aTurn_FrictionLimit"
	Settings(20)="aTurn_FrictionRange"
	Settings(21)="aLookUp_FrictionLimit"
	Settings(22)="aLookUp_FrictionRange"
	Settings(23)="bTargetAdhesion"
	Settings(24)="bIgnoreAdhesionOnNoMove"
	Settings(25)="TargetAdhesionDist"
	Settings(26)="aTurn_AdhesionLimit"
	Settings(27)="aTurn_AdhesionRange"
	Settings(28)="aLookUp_AdhesionLimit"
	Settings(29)="aLookUp_AdhesionRange"
}
