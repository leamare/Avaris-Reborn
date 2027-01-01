//==============================================================================
// The keys of a keyboard and mouse for each action. As on the settings pages,
// changes take effect when the page is left and can be cancelled until then.
//==============================================================================
class RevivedSettings_Keys extends RevivedListPage;

struct KeyAction
{
	var localized string	Caption;
	var string	Command;		// What a key gets that is chosen here.
	var string	Alternative;	// Another command that counts as this action.
	var string	Defaults;		// Names of keys.
};

const MAX_KEYS = 3;		// Of an action, as many as fit in the list.

var localized array<KeyAction>	Actions;

var transient array<string>	KeyNames;	// By key code. Empty if it cannot be chosen.
var transient array<string>	KeyLabels;
var transient array<int>	KeyActions;	// The action of each key, -1 for none on this page.
var transient array<int>	OldKeyActions;
var transient array<int>	KeyOrder;	// Codes of the keys, the ones to show first at the front.

var transient bool		bWaitingForKey;

var localized string	ActionText, KeysText, PressKeyText, ChangeText, ClearText, WaitHint;

function InitComponent( GUIController InController, GUIComponent InOwner )
{
	local int i;

	Super.InitComponent(InController, InOwner);

	ReadKeyNames();
	for ( i = 0; i < Actions.Length; i++ )
		li_List.Add(Actions[i].Caption);
	li_List.SetIndex(0);
}

final function ReadKeyNames()
{
	local PlayerController PC;
	local string KeyName;
	local int i;

	PC = PlayerOwner();
	KeyNames.Length = 256;
	KeyLabels.Length = 256;
	for ( i = 1; i < 256; i++ )
	{
		KeyName = class'RevivedKeyNames'.static.GetKeyName(PC, i);
		if ( class'RevivedKeyNames'.static.CanBind(KeyName) )
		{
			KeyNames[i] = KeyName;
			KeyLabels[i] = class'RevivedKeyNames'.static.GetKeyLabel(PC, i);
		}
	}
}

final function int FindKey( string KeyName )
{
	local int i;

	for ( i = 1; i < KeyNames.Length; i++ )
		if ( KeyNames[i] ~= KeyName )
			return i;

	return 0;
}

// An action shows its default keys first, then the others.
function LoadSettings()
{
	local PlayerController PC;
	local array<string> Defaults;
	local int i, j, Key;

	StopWaiting();
	PC = PlayerOwner();
	KeyOrder.Length = 0;
	KeyActions.Length = 0;
	KeyActions.Length = KeyNames.Length;
	for ( i = 0; i < KeyNames.Length; i++ )
	{
		KeyActions[i] = -1;
		if ( KeyNames[i] != "" )
			KeyActions[i] = FindAction(PC.ConsoleCommand("keybinding" @ KeyNames[i]));
	}
	OldKeyActions = KeyActions;

	for ( i = 0; i < Actions.Length; i++ )
	{
		Defaults.Length = 0;
		Split(Actions[i].Defaults, Defaults, " ");
		for ( j = 0; j < Defaults.Length; j++ )
		{
			Key = FindKey(Defaults[j]);
			if ( Key != 0 )
				KeyOrder[KeyOrder.Length] = Key;
		}
	}
	for ( i = 1; i < KeyNames.Length; i++ )
		if ( KeyNames[i] != "" && FindInOrder(i) == -1 )
			KeyOrder[KeyOrder.Length] = i;

	Super.LoadSettings();
}

final function int FindInOrder( int Key )
{
	local int i;

	for ( i = 0; i < KeyOrder.Length; i++ )
		if ( KeyOrder[i] == Key )
			return i;

	return -1;
}

final function int FindAction( string Command )
{
	local int i;

	if ( Command != "" )
		for ( i = 0; i < Actions.Length; i++ )
			if ( Command ~= Actions[i].Command || Command ~= Actions[i].Alternative )
				return i;

	return -1;
}

function SaveSettings( optional bool bNoWrite )
{
	local PlayerController PC;
	local int i;

	PC = PlayerOwner();
	for ( i = 1; i < KeyNames.Length; i++ )
		if ( KeyActions[i] != OldKeyActions[i] )
		{
			if ( KeyActions[i] == -1 )
				PC.ConsoleCommand("bindkey" @ KeyNames[i]);
			else
				PC.ConsoleCommand("bindkey" @ KeyNames[i] @ Actions[KeyActions[i]].Command);
		}
	OldKeyActions = KeyActions;

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

final function ClearAction( int Action )
{
	local int i;

	for ( i = 0; i < KeyActions.Length; i++ )
		if ( KeyActions[i] == Action )
			KeyActions[i] = -1;
	bDirty = true;
}

// Puts a key in front of the action's other ones and drops those that do not fit.
final function AddKey( int Action, int Key )
{
	local int i, Count;

	KeyActions[Key] = Action;
	KeyOrder.Remove(FindInOrder(Key), 1);
	KeyOrder.Insert(0, 1);
	KeyOrder[0] = Key;

	for ( i = 0; i < KeyOrder.Length; i++ )
		if ( KeyActions[KeyOrder[i]] == Action )
		{
			Count++;
			if ( Count > MAX_KEYS )
				KeyActions[KeyOrder[i]] = -1;
		}
	bDirty = true;
}

final function string GetKeysText( int Action )
{
	local string Text;
	local int i, Count;

	for ( i = 0; i < KeyOrder.Length && Count < MAX_KEYS; i++ )
		if ( KeyActions[KeyOrder[i]] == Action )
		{
			if ( Count > 0 )
				Text $= "   ";
			Text $= KeyLabels[KeyOrder[i]];
			Count++;
		}

	return Text;
}

// =====================================================================================================================
//  Choosing a key
// =====================================================================================================================

final function StartWaiting()
{
	bWaitingForKey = true;
	Controller.OnNeedRawKeyPress = KeyPressed;
	ChangeHint(WaitHint);
}

final function StopWaiting()
{
	if ( !bWaitingForKey )
		return;
	bWaitingForKey = false;
	Controller.OnNeedRawKeyPress = None;
	ChangeHint(ListHint);
}

// Escape, and any button of a controller, leaves the keys as they are.
final function bool KeyPressed( byte Key )
{
	if ( KeyNames[Key] != "" )
	{
		AddKey(li_List.Index, Key);
		PlayAction(CS_Accept);
	}
	StopWaiting();
	return true;
}

function bool AClicked()
{
	if ( !bWaitingForKey && li_List.IsValid() )
		StartWaiting();
	return true;
}

function bool XClicked()
{
	if ( li_List.IsValid() )
	{
		ClearAction(li_List.Index);
		PlayAction(CS_Accept);
	}
	return true;
}

function bool WhiteClicked()
{
	local array<string> Defaults;
	local int i, j, Key;

	for ( i = 0; i < Actions.Length; i++ )
		ClearAction(i);
	for ( i = 0; i < Actions.Length; i++ )
	{
		Defaults.Length = 0;
		Split(Actions[i].Defaults, Defaults, " ");
		for ( j = Defaults.Length - 1; j >= 0; j-- )
		{
			Key = FindKey(Defaults[j]);
			if ( Key != 0 )
				AddKey(i, Key);
		}
	}
	PlayAction(CS_Accept);
	return true;
}

function bool BlackClicked()
{
	LoadSettings();
	PlayAction(CS_Accept);
	return true;
}

function PlayCancelSound()
{
	if ( bDirty )
		PlayAction(CS_Save);
	else
		Super.PlayCancelSound();
}

event Closed( GUIComponent Sender, bool bCancelled )
{
	StopWaiting();
	Super.Closed(Sender, bCancelled);
}

function InitButtonIcons()
{
	ftr_ControlPanel.AddStandardButton(XC_A, ChangeText);
	ftr_ControlPanel.AddButton(XC_X, ClearText, 0.230000, 0);
	ftr_ControlPanel.AddButton(XC_White, Caps(class'Localizer'.default.sDefaults), 0.400000, 0);
	ftr_ControlPanel.AddButton(XC_Black, Caps(class'Localizer'.default.sCancel), 0.610000, 0);
	ftr_ControlPanel.AddStandardButton(XC_B, Caps(class'Localizer'.default.sBack));
}

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

function DrawHeaderColumns( Canvas C, float X, float Y, float W, float H )
{
	DrawColumn(C, lb_List.Style, MSAT_Blurry, X, Y, W * 0.5, H, ActionText);
	DrawColumn(C, lb_List.Style, MSAT_Blurry, X, Y, W * 0.5, H, KeysText);
}

function DrawColumns( Canvas C, int Item, eMenuState ItemState, float X, float Y, float W, float H )
{
	local string Text;

	if ( bWaitingForKey && Item == li_List.Index )
		Text = PressKeyText;
	else
		Text = GetKeysText(Item);

	DrawColumn(C, li_List.ItemStyle, ItemState, X, Y, W * 0.5, H, Actions[Item].Caption);
	DrawColumn(C, li_List.ItemStyle, ItemState, X, Y, W * 0.5, H, Text);
}

defaultproperties
{
	TitleText="OPTIONS"
	SubTitle="KEYS"
	ListHint="CHOOSE KEYS FOR AN ACTION"
	ActionText="ACTION"
	KeysText="KEYS"
	PressKeyText="PRESS A KEY"
	ChangeText="ADD KEY"
	ClearText="CLEAR"
	WaitHint="PRESS THE NEW KEY, OR ESCAPE TO KEEP THE KEYS"

	Actions(0)=(Caption="MOVE FORWARD",Command="MoveForward",Defaults="W Up")
	Actions(1)=(Caption="MOVE BACKWARD",Command="MoveBackward",Defaults="S Down")
	Actions(2)=(Caption="MOVE LEFT",Command="StrafeLeft",Defaults="A Left")
	Actions(3)=(Caption="MOVE RIGHT",Command="StrafeRight",Defaults="D Right")
	Actions(4)=(Caption="JUMP",Command="SmartJump 0",Alternative="SmartJump",Defaults="Space")
	Actions(5)=(Caption="DODGE",Command="DirectionalDodge",Defaults="LShift")
	Actions(6)=(Caption="FIRE",Command="Fire",Defaults="LeftMouse")
	Actions(7)=(Caption="ALT-FIRE, REFLECT",Command="AltFire",Defaults="RightMouse")
	Actions(8)=(Caption="MELEE, HEAVY ATTACK",Command="MeleeWeapon | MeleeHeavyAttack | MeleePounceAttack",Defaults="E B")
	Actions(9)=(Caption="ADRENALINE COMBOS",Command="button bCombo | ComboPressed",Defaults="X")
	Actions(10)=(Caption="CHANGE WEAPON, FINISH",Command="MeleeFinishAttack | NextWeapon",Defaults="Q Y")
	Actions(11)=(Caption="NEXT WEAPON",Command="NextWeapon",Defaults="MouseWheelDown N")
	Actions(12)=(Caption="PREVIOUS WEAPON",Command="CycleWeaponBack",Defaults="MouseWheelUp")
	Actions(13)=(Caption="PISTOLS",Command="RaceWeapon",Alternative="SwitchWeapon 1",Defaults="1")
	Actions(14)=(Caption="ENERGY WEAPON",Command="EnergyWeapon",Alternative="SwitchWeapon 2",Defaults="2")
	Actions(15)=(Caption="EXPLOSIVE WEAPON",Command="ExplosiveWeapon",Alternative="SwitchWeapon 3",Defaults="3")
	Actions(16)=(Caption="LOCK ON",Command="Lock 1 | onrelease Lock 0",Defaults="MiddleMouse")
	Actions(17)=(Caption="CHANGE VIEW",Command="BlackButton | ToggleThirdCam",Alternative="ToggleThirdCam",Defaults="K")
	Actions(18)=(Caption="USE",Command="Use",Defaults="F Enter")
	Actions(19)=(Caption="TAUNT MENU",Command="WhiteButton | VoiceMenuNext",Alternative="VoiceMenuNext",Defaults="V")
	Actions(20)=(Caption="TAUNT MENU UP",Command="VoiceMenuUp",Defaults="PageUp")
	Actions(21)=(Caption="TAUNT MENU DOWN",Command="VoiceMenuDown",Defaults="PageDown")
	Actions(22)=(Caption="SCOREBOARD",Command="ShowScores",Defaults="F1")
	Actions(23)=(Caption="CHAT",Command="Talk",Defaults="T")
	Actions(24)=(Caption="TEAM CHAT",Command="TeamTalk",Defaults="U")
}
