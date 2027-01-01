//==============================================================================
// The choice of weapons for three or four players at once. The pages of the
// original are for one and for two: these see two players, not more.
//==============================================================================
class RevivedArena_Armory extends UC2Arena_PageBase;

const PLAYER_COUNT = 4;
const WEAPON_COUNT = 4;

const LIST_EXPLOSIVE = 0;
const LIST_ENERGY = 1;
const LIST_READY = 2;					// Both are chosen.

const PANEL_WIDTH = 275.0;
const PANEL_HEIGHT = 158.0;
const LISTS_WIDTH = 264.0;
const LIST_TOP = 42.0;
const ROW_HEIGHT = 18.0;
const ICON_TOP = 120.0;

struct WeaponChoice
{
	var int List;
	var int Row[2];						// The marked ones.
	var int Chosen[2];					// -1 if none was chosen yet.
	var int Character;
	var bool bVariant;
};

var() float				PanelX[PLAYER_COUNT], PanelY[PLAYER_COUNT];
var() color				PlayerColors[PLAYER_COUNT];
var() color				BoxColor, FullColor, RowColor, ChosenColor, DimColor;
var() localized string	ListTitles[2];

var automated RevivedClickArea	img_Area;

var WeaponChoice		Choices[PLAYER_COUNT];
var GUIStyles			RowStyle, TextStyle;
var GUIFont				RowFont;
var float				ListWidth[2], TextScale;
var float				Clock, CloseClock;
var bool				bClosing;

final function int PlayerCount()
{
	return Min(Controller.GetViewportCount(true), PLAYER_COUNT);
}

final function string GetWeaponName( int List, int Row )
{
	return List == LIST_EXPLOSIVE ? CharInfo.ExplosiveWeaponName[Row] : CharInfo.EnergyWeaponName[Row];
}

final function string GetWeaponClass( int List, int Row )
{
	return List == LIST_EXPLOSIVE ? CharInfo.ExplosiveWeaponClassName[Row] : CharInfo.EnergyWeaponClassName[Row];
}

final function ReadProfile( int Player )
{
	local PlayerProfile Profile;
	local int i;

	Profile = GetProfile(Player);
	if ( Profile == None )
		return;
	Choices[Player].Character = CharInfo.GetCharacterIndex(Profile.GetCharacterClass());
	Choices[Player].bVariant = Profile.UsingVariant();
	Choices[Player].List = LIST_EXPLOSIVE;
	Choices[Player].Chosen[LIST_EXPLOSIVE] = -1;
	Choices[Player].Chosen[LIST_ENERGY] = -1;
	for ( i = 0; i < WEAPON_COUNT; i++ )
	{
		if ( GetWeaponClass(LIST_EXPLOSIVE, i) ~= Profile.GetExplosiveWeapon() )
			Choices[Player].Row[LIST_EXPLOSIVE] = i;
		if ( GetWeaponClass(LIST_ENERGY, i) ~= Profile.GetEnergyWeapon() )
			Choices[Player].Row[LIST_ENERGY] = i;
	}
}

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

final function DrawIcon( Canvas C, Material Icon, CharacterInformation.MaterialCoord Coord, float X, float Y, color Color )
{
	local float XL, YL;

	if ( Icon == None || Coord.UL <= 0 || Coord.VL <= 0 )
		return;
	YL = 30;
	XL = YL * Coord.UL / Coord.VL;
	if ( XL > 60 )
	{
		XL = 60;
		YL = XL * Coord.VL / Coord.UL;
	}
	C.DrawColor = Color;
	C.SetPos(X + (60 - XL) * 0.5, Y + (30 - YL) * 0.5);
	C.DrawTile(Icon, XL, YL, Coord.U, Coord.V, Coord.UL, Coord.VL);
}

// The list with the longer names gets more room, and all names are as large as the longest one allows.
final function MeasureLists( Canvas C )
{
	local int List, Row;
	local float XL, YL, Widest[2];

	C.Font = RowFont.GetFont(C.SizeX);
	for ( List = LIST_EXPLOSIVE; List <= LIST_ENERGY; List++ )
	{
		for ( Row = 0; Row < WEAPON_COUNT; Row++ )
		{
			C.TextSize(GetWeaponName(List, Row), XL, YL);
			Widest[List] = FMax(Widest[List], XL);
		}
		Widest[List] += 11;
	}
	ListWidth[0] = FClamp(LISTS_WIDTH * Widest[0] / (Widest[0] + Widest[1]), 100, LISTS_WIDTH - 100);
	ListWidth[1] = LISTS_WIDTH - ListWidth[0];
	TextScale = FMin(1.0, FMin((ListWidth[0] - 11) / (Widest[0] - 11), (ListWidth[1] - 11) / (Widest[1] - 11)));
}

// The weapons of the fighter and then the two that are chosen here.
final function DrawIcons( Canvas C, int Player, float X, float Y )
{
	local CharacterInformation.MaterialCoord Fill, Line;
	local Material Icon;
	local int List, Row;

	Icon = CharInfo.GetMeleeWeaponIcon(CharInfo.GetCharacterMeleeIndex(Choices[Player].Character, Choices[Player].bVariant), Fill, Line);
	DrawIcon(C, Icon, Fill, X + 4, Y, FullColor);
	Icon = CharInfo.GetRaceWeaponIcon(CharInfo.GetCharacterRaceIndex(Choices[Player].Character, Choices[Player].bVariant), Fill, Line);
	DrawIcon(C, Icon, Line, X + 70, Y, FullColor);

	for ( List = LIST_EXPLOSIVE; List <= LIST_ENERGY; List++ )
	{
		Row = Choices[Player].Chosen[List] >= 0 ? Choices[Player].Chosen[List] : Choices[Player].Row[List];
		if ( List == LIST_EXPLOSIVE )
			Icon = CharInfo.GetExplosiveWeaponIcon(Row, Fill, Line);
		else
			Icon = CharInfo.GetEnergyWeaponIcon(Row, Fill, Line);
		DrawIcon(C, Icon, Line, X + 140 + 66 * List, Y, Choices[Player].Chosen[List] >= 0 ? ChosenColor : DimColor);
	}
}

final function DrawPlayer( Canvas C, int Player )
{
	local float X, Y, RowX, RowY, Out, XL, YL;
	local int List, Row;
	local EMenuState State;
	local PlayerProfile Profile;
	local string Text;

	if ( bClosing )
		Out = FClamp(CloseClock / 0.12, 0, 1);
	else
		Out = 1.0 - FClamp((Clock - 0.15) / 0.15, 0, 1);
	if ( Out >= 1 )
		return;
	X = PanelX[Player] + (Player % 2 == 1 ? 340.0 : -340.0) * Out;
	Y = PanelY[Player];

	C.DrawColor = BoxColor;
	C.SetPos(X, Y);
	C.DrawTile(Material'T_UI_2.UI_Main_WhiteBlock', PANEL_WIDTH, PANEL_HEIGHT, 0, 0, 1, 1);
	C.DrawColor = PlayerColors[Player];
	C.SetPos(X, Y);
	C.DrawTile(Material'T_UI_2.UI_Main_WhiteBlock', 4, PANEL_HEIGHT, 0, 0, 1, 1);

	Profile = GetProfile(Player);
	Text = CharInfo.GetCharacterName(Choices[Player].Character, Choices[Player].bVariant);
	TextStyle.DrawText(C, MSAT_Focused, X + 10, Y + 4, 150, 18, TXTA_Left, Text);
	if ( Choices[Player].List == LIST_READY )
		Text = "[" $ Caps(class'Localizer'.default.sReady) $ "]";
	else if ( Profile != None && !Profile.IsTransient() )
		Text = Profile.GetDisplayName();
	else
		Text = Caps(class'Localizer'.default.sPlayerTitle) @ (Player + 1);
	TextStyle.DrawText(C, MSAT_Blurry, X + 160, Y + 4, PANEL_WIDTH - 168, 18, TXTA_Right, Text);

	for ( List = LIST_EXPLOSIVE; List <= LIST_ENERGY; List++ )
	{
		RowX = X + 7 + (ListWidth[0] + 1) * List;
		TextStyle.DrawText(C, MSAT_Blurry, RowX + 4, Y + 24, ListWidth[List] - 8, 16, TXTA_Left, ListTitles[List]);
		for ( Row = 0; Row < WEAPON_COUNT; Row++ )
		{
			RowY = Y + LIST_TOP + ROW_HEIGHT * Row;
			State = MSAT_Blurry;
			if ( Choices[Player].List == List && Choices[Player].Row[List] == Row )
				State = MSAT_Focused;
			RowStyle.Draw(C, State, RowX, RowY, ListWidth[List], ROW_HEIGHT - 1);
			if ( Choices[Player].Chosen[List] == Row )
			{
				C.DrawColor = ChosenColor;
				C.SetPos(RowX, RowY);
				C.DrawTile(Material'T_UI_2.UI_Main_WhiteBlock', 3, ROW_HEIGHT - 1, 0, 0, 1, 1);
			}
			C.DrawColor = RowColor;
			if ( State == MSAT_Focused )
				C.DrawColor = FullColor;
			else if ( Choices[Player].Chosen[List] == Row )
				C.DrawColor = ChosenColor;
			C.Font = RowFont.GetFont(C.SizeX);
			C.TextSize(GetWeaponName(List, Row), XL, YL, TextScale, TextScale);
			C.SetPos(RowX + 7, RowY + (ROW_HEIGHT - 1 - YL) * 0.5);
			C.DrawTextClipped(GetWeaponName(List, Row), false, TextScale, TextScale);
		}
	}
	DrawIcons(C, Player, X + 4, Y + ICON_TOP);
}

final function bool DrawPage( Canvas C )
{
	local int i;
	local byte OldStyle;

	Clock += Controller.RenderDelta;
	if ( bClosing )
		CloseClock += Controller.RenderDelta;
	OldStyle = C.Style;
	C.Style = 5;
	MeasureLists(C);
	for ( i = 0; i < PlayerCount(); i++ )
		DrawPlayer(C, i);
	C.DrawColor = FullColor;
	C.Style = OldStyle;
	return true;
}

// =====================================================================================================================
//  Input
// =====================================================================================================================

final function MoveMark( int Player, int List, int Row )
{
	if ( List == Choices[Player].List && Row == Choices[Player].Row[List] )
		return;
	Choices[Player].List = List;
	Choices[Player].Row[List] = Row;
	PlayAction(CS_Modify);
}

final function bool PageXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	local int Player, List, Row;

	if ( Controller.ActivePage != Self || bBlockingAnimation )
		return InternalOnXControllerEvent(Sender, Id, Code);
	Player = GetPlayerIndex();
	if ( Player >= 0 && Player < PlayerCount() && Choices[Player].List != LIST_READY )
	{
		List = Choices[Player].List;
		Row = Choices[Player].Row[List];
		switch ( Code )
		{
			case XC_Up:		case XC_PadUp:		MoveMark(Player, List, Max(Row - 1, 0));					return true;
			case XC_Down:	case XC_PadDown:	MoveMark(Player, List, Min(Row + 1, WEAPON_COUNT - 1));		return true;
			case XC_Left:	case XC_PadLeft:	MoveMark(Player, LIST_EXPLOSIVE, Choices[Player].Row[LIST_EXPLOSIVE]);	return true;
			case XC_Right:	case XC_PadRight:	MoveMark(Player, LIST_ENERGY, Choices[Player].Row[LIST_ENERGY]);		return true;
		}
	}
	return InternalOnXControllerEvent(Sender, Id, Code);
}

final function Choose( int Player, int List )
{
	Choices[Player].Chosen[List] = Choices[Player].Row[List];
	PlaySound(List == LIST_EXPLOSIVE ? CharInfo.ExplosiveWeaponSelectCue[Choices[Player].Row[List]] : CharInfo.EnergyWeaponSelectCue[Choices[Player].Row[List]]);
}

final function Accept( int Player )
{
	local int List;

	List = Choices[Player].List;
	if ( List == LIST_READY )
		return;
	bDirty = true;
	Choose(Player, List);
	if ( List == LIST_EXPLOSIVE )
	{
		Choices[Player].List = LIST_ENERGY;
		return;
	}
	// Whoever goes straight to the other list keeps the weapon that was marked in the first one.
	if ( Choices[Player].Chosen[LIST_EXPLOSIVE] < 0 )
		Choices[Player].Chosen[LIST_EXPLOSIVE] = Choices[Player].Row[LIST_EXPLOSIVE];
	Choices[Player].List = LIST_READY;
	ShowNextMenu();
}

function bool AClicked()
{
	local int Player;

	Player = GetPlayerIndex();
	if ( Player >= 0 && Player < PlayerCount() )
		Accept(Player);
	return true;
}

function bool StartClicked()
{
	return AClicked();
}

// One step back for this player, or for nobody.
final function bool StepBack( int Player )
{
	if ( Player < 0 || Player >= PLAYER_COUNT )
		return false;
	if ( Choices[Player].Chosen[LIST_ENERGY] >= 0 )
	{
		Choices[Player].Chosen[LIST_ENERGY] = -1;
		Choices[Player].List = LIST_ENERGY;
		return true;
	}
	if ( Choices[Player].Chosen[LIST_EXPLOSIVE] >= 0 )
	{
		Choices[Player].Chosen[LIST_EXPLOSIVE] = -1;
		Choices[Player].List = LIST_EXPLOSIVE;
		return true;
	}
	return false;
}

function bool BClicked()
{
	local int i;

	if ( StepBack(GetPlayerIndex()) )
		return true;
	for ( i = 0; i < PlayerCount(); i++ )
		if ( Choices[i].Chosen[LIST_EXPLOSIVE] >= 0 )
			return true;
	Tag = GetPlayerIndex();
	return Super.BClicked();
}

// The pointer belongs to the first player.
final function bool AreaClick( GUIComponent Sender )
{
	local float X, Y;
	local int List;

	if ( bBlockingAnimation || Choices[0].List == LIST_READY )
		return true;
	X = Controller.MouseX - PanelX[0] - 7;
	Y = Controller.MouseY - PanelY[0] - LIST_TOP;
	List = X > ListWidth[0] ? LIST_ENERGY : LIST_EXPLOSIVE;
	if ( X < 0 || Y < 0 || X > LISTS_WIDTH || Y >= ROW_HEIGHT * WEAPON_COUNT )
		return true;
	MoveMark(0, List, Y / ROW_HEIGHT);
	Accept(0);
	return true;
}

function GetInfoText( out string InfoTitle, out string InfoText )
{
	local int Player, List, Row;
	local string Details;

	InfoTitle = class'Armory_PanelBase'.default.sWeaponInfoTitle;
	Player = Clamp(GetPlayerIndex(), 0, PLAYER_COUNT - 1);
	List = Min(Choices[Player].List, LIST_ENERGY);
	Row = Choices[Player].Row[List];
	if ( List == LIST_EXPLOSIVE )
		Details = CharInfo.ExplosiveWeaponInfo[Row] != "" ? CharInfo.ExplosiveWeaponInfo[Row] : CharInfo.ExplosiveWeaponHintString[Row];
	else
		Details = CharInfo.EnergyWeaponInfo[Row] != "" ? CharInfo.EnergyWeaponInfo[Row] : CharInfo.EnergyWeaponHintString[Row];
	InfoText = ReplaceSubstr(ReplaceSubstr(class'Armory_PanelBase'.default.sWeaponInfoText, "%name%", GetWeaponName(List, Row)), "%description%", Details);
}

function bool ValidXControl( byte Code )
{
	return EXControllerCodes(Code) == XC_White || Super.ValidXControl(Code);
}

// =====================================================================================================================
//  The state of the page
// =====================================================================================================================

function ShowNextMenu()
{
	local int i;

	for ( i = 0; i < PlayerCount(); i++ )
		if ( Choices[i].List != LIST_READY )
			return;
	LaunchGame();
}

function ConfirmLaunchGame( GUIPage ClosingMenu, bool bCancelled )
{
	if ( bCancelled )
		StepBack(GetPlayerIndex());
	Super.ConfirmLaunchGame(ClosingMenu, bCancelled);
}

function LoadSettings()
{
	local int i;

	Super.LoadSettings();
	for ( i = 0; i < PlayerCount(); i++ )
		ReadProfile(i);
}

function SaveSettings( optional bool bNoWrite )
{
	local int i;
	local PlayerProfile Profile;

	for ( i = 0; i < PlayerCount(); i++ )
	{
		Profile = GetProfile(i);
		if ( Profile == None )
			continue;
		if ( Choices[i].Chosen[LIST_EXPLOSIVE] >= 0 )
			Profile.SetExplosiveWeaponClassName(GetWeaponClass(LIST_EXPLOSIVE, Choices[i].Chosen[LIST_EXPLOSIVE]));
		if ( Choices[i].Chosen[LIST_ENERGY] >= 0 )
			Profile.SetEnergyWeaponClassName(GetWeaponClass(LIST_ENERGY, Choices[i].Chosen[LIST_ENERGY]));
	}
	Super.SaveSettings(bNoWrite);
}

// Another profile was loaded.
function Refresh( bool bCharacterOnly )
{
	Super.Refresh(bCharacterOnly);
	if ( GetPlayerIndex() >= 0 && GetPlayerIndex() < PLAYER_COUNT )
		ReadProfile(GetPlayerIndex());
}

function SetProfileCaption()
{
}

event EMenuInputMode GetMenuInputMode()
{
	return MIM_Simultaneous;
}

event NotifyRemoveViewport( Viewport InViewport )
{
	local int Player, i;

	if ( InViewport == None )
		return;
	Super.NotifyRemoveViewport(InViewport);
	Player = Controller.FindViewportIndex(InViewport, true);
	if ( Player < 0 )
		return;
	// Those behind move up.
	for ( i = Player; i < PLAYER_COUNT - 1; i++ )
		Choices[i] = Choices[i + 1];
}

event InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);
	RowStyle = Controller.GetStyle("ListBoxItem");
	RowFont = Controller.GetMenuFont("Sui12pt");
	TextStyle = Controller.GetStyle("Sui18pt_C8C8C8FF");
}

event Free()
{
	RowStyle = None;
	RowFont = None;
	TextStyle = None;
	Super.Free();
}

// =====================================================================================================================
//  Animation
// =====================================================================================================================

final function Appear()
{
	Clock = 0;
	CloseClock = 0;
	bClosing = false;
}

function BeginOpenAnimation()
{
	Appear();
	Super.BeginOpenAnimation();
}

function BeginReopenAnimation()
{
	Super.BeginReopenAnimation();
	Appear();
}

function BeginTitleCancelFade()
{
	Super.BeginTitleCancelFade();
	bClosing = true;
	CloseClock = 0;
}

defaultproperties
{
	bPopFocusedControl=false
	bRestorable=false
	bRequiresProfile=true
	OnXControllerEvent=PageXControllerEvent

	TitleText="ARMORY"
	ExtendedHint="This menu is used to select your weapons in the arena.||By choosing a character, you have already selected their preferred melee weapon and pistols.||Before you join the match every player must choose two weapons: one that uses explosive ammunition, and one that uses energy ammunition. Both types of ammunition can be found in the arena.||First, select an explosive weapon and press A. Then do the same with an energy weapon. Press B to change your mind.||The match begins when all players have chosen.||At any time, you can load or change a profile by pressing Y."
	ListTitles(0)="EXPLOSIVE"
	ListTitles(1)="ENERGY"

	PanelX(0)=42
	PanelX(1)=323
	PanelX(2)=42
	PanelX(3)=323
	PanelY(0)=70
	PanelY(1)=70
	PanelY(2)=234
	PanelY(3)=234
	PlayerColors(0)=(R=255,G=230,B=0,A=220)
	PlayerColors(1)=(R=0,G=230,B=255,A=220)
	PlayerColors(2)=(R=87,G=224,B=74,A=220)
	PlayerColors(3)=(R=255,G=90,B=74,A=220)
	BoxColor=(R=0,G=0,B=0,A=150)
	FullColor=(R=255,G=255,B=255,A=255)
	RowColor=(R=200,G=200,B=200,A=170)
	ChosenColor=(R=50,G=240,B=220,A=255)
	DimColor=(R=255,G=255,B=255,A=110)

	Begin Object Class=RevivedClickArea Name=PageArea
		WinLeft=0
		WinTop=60
		WinWidth=640
		WinHeight=340
		BoundingType=SCALE_All
		ScalingType=SCALE_All
		RenderWeight=0.5
		OnDraw=DrawPage
		OnClick=AreaClick
		bNeverFocus=false
	End Object
	img_Area=PageArea
}
