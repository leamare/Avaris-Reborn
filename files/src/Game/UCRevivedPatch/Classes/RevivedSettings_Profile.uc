//==============================================================================
// The player: name, character and the weapons to start with. All of it is kept
// in a profile on this computer, without an account anywhere.
//==============================================================================
class RevivedSettings_Profile extends RevivedSettings_PageBase
	dependson(CharacterInformation);

var() GUILabelButton		btn_Name;
var() moTextOption			txt_Character, txt_Explosive, txt_Energy, txt_Handicap;
var automated GUIImage		img_Loadout;

var localized string		NameCaption, NoNameCaption, RenameHint;

function InitOptions()
{
	local int i;

	pnl_Options.AddItem( btn_Name );
	pnl_Options.AddItem( txt_Character );
	pnl_Options.AddItem( txt_Explosive );
	pnl_Options.AddItem( txt_Energy );
	pnl_Options.AddItem( txt_Handicap );

	for ( i = 0; i < ArrayCount(CharInfo.ExplosiveWeaponClassName); i++ )
		txt_Explosive.AddItem(Caps(CharInfo.ExplosiveWeaponName[i]), CharInfo.ExplosiveWeaponClassName[i]);
	for ( i = 0; i < ArrayCount(CharInfo.EnergyWeaponClassName); i++ )
		txt_Energy.AddItem(Caps(CharInfo.EnergyWeaponName[i]), CharInfo.EnergyWeaponClassName[i]);

	Super.InitOptions();
}

// Those the profile has unlocked, and the one it uses.
final function ListCharacters()
{
	local int i;

	txt_Character.Clear();
	for ( i = 0; i < CHARACTER_COUNT; i++ )
	{
		if ( i == RANDOM_IDX )
			continue;
		if ( ValidCharacterIndex(i) || i == CharInfo.GetCharacterIndex(CurrentProfile.GetCharacterClass()) )
			AddCharacter(i, false);
		if ( CharInfo.HasVariant(i) && ValidCharacterIndex(i, true)
			&& Controller.HasContent(Controller.const.CONTENT_Skin, CharInfo.GetCharacterName(i, true)) )
			AddCharacter(i, true);
	}
	for ( i = class'RevivedCharacters'.const.FIRST_CHARACTER; class'RevivedCharacters'.static.IsAdded(i); i++ )
		AddCharacter(i, false);
}

final function AddCharacter( int Index, bool bVariant )
{
	txt_Character.AddItem(Caps(CharInfo.GetCharacterName(Index, bVariant)), CharInfo.GetCharacterClass(Index, bVariant));
}

function ShowSettings()
{
	local int Index;

	if ( CurrentProfile.IsTransient() )
		btn_Name.Caption = NoNameCaption;
	else
	{
		btn_Name.Caption = NameCaption $ CurrentProfile.GetDisplayName();
		btn_Name.Hint = RenameHint;
	}

	ListCharacters();
	Index = CharInfo.GetCharacterIndex(CurrentProfile.GetCharacterClass(bRestoreDefaults));
	ShowValue(txt_Character, CharInfo.GetCharacterClass(Index, CurrentProfile.UsingVariant(bRestoreDefaults)));
	ShowValue(txt_Explosive, CurrentProfile.GetExplosiveWeapon(bRestoreDefaults));
	ShowValue(txt_Energy, CurrentProfile.GetEnergyWeapon(bRestoreDefaults));
	ShowValue(txt_Handicap, FloatToString(CurrentProfile.GetHandicap(bRestoreDefaults), 2));
}

// Shows the character and the weapons as the HUD does.
final function bool DrawLoadout( Canvas C )
{
	local float X, Y, W, H, Icon;
	local string Character;
	local Material Mat;
	local CharacterInformation.MaterialCoord Fill, Line;

	X = img_Loadout.ActualLeft();
	Y = img_Loadout.ActualTop();
	W = img_Loadout.ActualWidth();
	H = img_Loadout.ActualHeight();
	C.Style = 5;
	C.SetDrawColor(255, 255, 255, 255);
	C.SetPos(X, Y);
	C.DrawTileStretched(img_Loadout.Image, W, H);

	Icon = H - 8;
	Character = txt_Character.GetItem(true);
	Mat = CharInfo.GetCharacterIconAtIndex(CharInfo.GetCharacterIndex(Character), true, CharInfo.IsVariant(Character));
	if ( Mat != None )
	{
		C.SetPos(X + 12, Y + 4);
		C.DrawTile(Mat, Icon, Icon, 0, 0, Mat.MaterialUSize(), Mat.MaterialVSize());
	}

	Mat = CharInfo.GetExplosiveWeaponIconByName(txt_Explosive.GetItem(true), Fill, Line);
	DrawWeapon(C, Mat, Fill, Line, X + Icon + 32, Y + 4, Icon);
	Mat = CharInfo.GetEnergyWeaponIconByName(txt_Energy.GetItem(true), Fill, Line);
	DrawWeapon(C, Mat, Fill, Line, X + Icon * 4 + 52, Y + 4, Icon);
	return true;
}

final function DrawWeapon( Canvas C, Material Mat, CharacterInformation.MaterialCoord Fill, CharacterInformation.MaterialCoord Line, float X, float Y, float H )
{
	if ( Mat == None )
		return;

	C.SetDrawColor(255, 255, 255, 60);
	C.SetPos(X, Y);
	C.DrawTile(Mat, H * Fill.UL / Fill.VL, H, Fill.U, Fill.V, Fill.UL, Fill.VL);
	C.SetDrawColor(255, 255, 255, 255);
	C.SetPos(X, Y);
	C.DrawTile(Mat, H * Line.UL / Line.VL, H, Line.U, Line.V, Line.UL, Line.VL);
}

function SaveSettings( optional bool bNoWrite )
{
	local string Character;

	Character = txt_Character.GetItem(true);
	if ( Character != CurrentProfile.GetCharacterClass() )
		SetCharacterIndex(GetPlayerIndex(), CharInfo.GetCharacterIndex(Character), CharInfo.IsVariant(Character));
	CurrentProfile.SetExplosiveWeaponClassName(txt_Explosive.GetItem(true));
	CurrentProfile.SetEnergyWeaponClassName(txt_Energy.GetItem(true));
	CurrentProfile.SetHandicap(txt_Handicap.GetItem(true));
	PlayerOwner().UpdateURL("PlayerHandicap", CurrentProfile.GetHandicap());

	Super.SaveSettings(bNoWrite);
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	local GUIPage Page;
	local string OldName;

	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Name )
	{
		if ( bDirty )
			SaveSettings();

		if ( CurrentProfile.IsTransient() )
			Page = OpenMenu("UCMenu.UC2ProfileKeyboard");
		else
		{
			OldName = CurrentProfile.GetDisplayName();
			Page = OpenMenu("UCMenu.UC2ProfileKeyboard", OldName, "rename");
		}
		if ( Page != None )
			Page.OnClose = NameClosed;
	}
}

final function NameClosed( GUIPage Page, bool bCancelled )
{
	local string NewName;
	local bool bRename;

	NewName = Page.GetDataString();
	if ( bCancelled || NewName == "" )
		return;

	bRename = !CurrentProfile.IsTransient();
	if ( bRename && NewName == CurrentProfile.GetDisplayName() )
		return;

	// Without a profile there are only the current settings, which become the new one.
	if ( CurrentProfile.NewProfile(NewName, !bRename, bRename) )
		PropagateProfileChange(CurrentProfile);
	else
		OnReopen = NameFailedReopen;
}

final function NameFailedReopen( GUIPage Closing, bool bCancelled )
{
	OnReopen = InternalOnReopened;
	ShowMessage(ReplaceSubstr(class'Localizer'.default.sUnableToRenameProfileText, "%name%", CurrentProfile.GetDisplayName()),,true);
}

function Refresh( bool bCharacterOnly )
{
	Super.Refresh(bCharacterOnly);
	if ( !bCharacterOnly )
		LoadSettings();
}

event Free()
{
	btn_Name = None;
	txt_Character = None;
	txt_Explosive = None;
	txt_Energy = None;
	txt_Handicap = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="PROFILE"

	NameCaption="NAME: "
	NoNameCaption="ENTER A NAME"
	RenameHint="CHANGE THE NAME OTHERS SEE"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.364583
		WinLeft=0.071875
		WinTop=0.285417
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=GUILabelButton Name=NameButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Hint="SETTINGS ARE ONLY KEPT UNDER A NAME"
		TabOrder=0
		OnClick=ButtonClick
	End Object
	btn_Name=NameButton

	Begin Object Class=moTextOption Name=CharacterOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=1
		Caption="CHARACTER"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="THE CHARACTER YOU PLAY"
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Character=CharacterOption

	Begin Object Class=moTextOption Name=ExplosiveOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=2
		Caption="EXPLOSIVE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="THE EXPLOSIVE WEAPON YOU START WITH"
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Explosive=ExplosiveOption

	Begin Object Class=moTextOption Name=EnergyOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=3
		Caption="ENERGY"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="THE ENERGY WEAPON YOU START WITH"
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Energy=EnergyOption

	Begin Object Class=moTextOption Name=HandicapOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=4
		Caption="HANDICAP"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="ONLY USED IN MATCHES THAT ALLOW IT"
		Items(0)=(Item="NOVICE",ExtraStrData="2.00")
		Items(1)=(Item="AVERAGE",ExtraStrData="1.50")
		Items(2)=(Item="EXPERIENCED",ExtraStrData="1.25")
		Items(3)=(Item="NONE",ExtraStrData="1.00")
		Items(4)=(Item="ADEPT",ExtraStrData="0.75")
		Items(5)=(Item="MASTERFUL",ExtraStrData="0.50")
		Items(6)=(Item="GODLIKE",ExtraStrData="0.25")
		Index=3
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Handicap=HandicapOption

	Begin Object Class=GUIImage Name=LoadoutImage
		WinLeft=0.071875
		WinTop=0.695
		WinWidth=0.700
		WinHeight=0.115
		Image=Material'T_UI_2.UI_Main_Box06'
		ImageStyle=ISTY_Stretched
		OnDraw=DrawLoadout
	End Object
	img_Loadout=LoadoutImage
}
