//==============================================================================
// The list of mods. A mod is a directory next to System with a UC2Mod.ini, see
// UnMods.cpp. The game starts again to run one.
//==============================================================================
class RevivedMods extends RevivedListPage;

var() GUIImage			img_Logo;
var() GUILabel			lbl_Description;
var() float				DescriptionTop;		// Below a picture.

var transient array<string>	Mods;	// Names of the directories, the original game is an empty one.
var transient string	ActiveMod;

var localized string	ModText, LaunchText, LinkText, GameTitle, GameDescription, ActiveText, NoModsText, FailedText;

function InitComponent( GUIController InController, GUIComponent InOwner )
{
	lb_List.WinWidth = 0.430000;
	Super.InitComponent(InController, InOwner);

	pnl_Container.WeightedInsertControl(img_Logo, true);
	pnl_Container.WeightedInsertControl(lbl_Description, true);
}

event Free()
{
	img_Logo = None;
	lbl_Description = None;
	Super.Free();
}

final function string GetValue( int Row, string Key )
{
	return PlayerOwner().ConsoleCommand("getmodvalue" @ Mods[Row] @ Key);
}

function LoadSettings()
{
	local array<string> Names;
	local string Title;
	local int i;

	ActiveMod = PlayerOwner().ConsoleCommand("getmod");
	Split(PlayerOwner().ConsoleCommand("getmods"), Names, " ");
	Mods = Names;
	// The way back.
	if ( ActiveMod != "" )
	{
		Mods.Insert(0, 1);
		Mods[0] = "";
	}

	li_List.Clear();
	for ( i = 0; i < Mods.Length; i++ )
	{
		if ( Mods[i] == "" )
			Title = GameTitle;
		else
			Title = GetValue(i, "ModTitle");
		if ( Mods[i] != "" && Mods[i] ~= ActiveMod )
			Title @= ActiveText;
		li_List.Add(Title);
	}
	if ( Mods.Length > 0 )
		li_List.SetIndex(0);
	ShowMod();
	Super.LoadSettings();
}

function ListChange( GUIComponent Sender )
{
	ShowMod();
}

// The description takes the place of a missing picture.
final function SetLogo( Material Logo )
{
	img_Logo.Image = Logo;
	if ( Logo != None )
		lbl_Description.WinTop = DescriptionTop;
	else
		lbl_Description.WinTop = img_Logo.WinTop;
}

final function ShowMod()
{
	local string Logo;

	SetLogo(None);
	if ( !li_List.IsValid() || li_List.Index >= Mods.Length )
	{
		lbl_Description.Caption = NoModsText;
		return;
	}
	if ( Mods[li_List.Index] == "" )
	{
		lbl_Description.Caption = GameDescription;
		return;
	}

	lbl_Description.Caption = GetValue(li_List.Index, "ModDesc");
	Logo = PlayerOwner().ConsoleCommand("getmodlogo" @ Mods[li_List.Index]);
	if ( Logo != "" )
		SetLogo(Material(FindObject(Logo, class'Material')));
}

function bool AClicked()
{
	if ( !li_List.IsValid() || Mods[li_List.Index] ~= ActiveMod )
	{
		PlayAction(CS_Error);
		return true;
	}

	PlayAction(CS_Accept);
	if ( PlayerOwner().ConsoleCommand("launchmod" @ Mods[li_List.Index]) == "" )
		ShowMessage(FailedText);
	return true;
}

function bool XClicked()
{
	local string Link;

	if ( li_List.IsValid() && Mods[li_List.Index] != "" )
		Link = GetValue(li_List.Index, "ModURL");
	if ( Link != "" && InStr(Link, "://") == -1 )
		Link = "http://" $ Link;

	if ( Link != "" && PlayerOwner().ConsoleCommand("openlink" @ Link) != "" )
		PlayAction(CS_Accept);
	else
		PlayAction(CS_Error);
	return true;
}

function InitButtonIcons()
{
	ftr_ControlPanel.AddStandardButton(XC_A, LaunchText);
	ftr_ControlPanel.AddButton(XC_X, LinkText, 0.350000, 0);
	ftr_ControlPanel.AddStandardButton(XC_B, Caps(class'Localizer'.default.sBack));
}

function DrawHeaderColumns( Canvas C, float X, float Y, float W, float H )
{
	DrawColumn(C, lb_List.Style, MSAT_Blurry, X, Y, W, H, ModText);
}

function DrawColumns( Canvas C, int Item, eMenuState ItemState, float X, float Y, float W, float H )
{
	DrawColumn(C, li_List.ItemStyle, ItemState, X, Y, W, H, li_List.GetItemAtIndex(Item));
}

defaultproperties
{
	TitleText="UNREAL CHAMPIONSHIP 2"
	SubTitle="USER MODS"
	DescriptionTop=142
	ListHint="THE GAME STARTS AGAIN WITH THE MOD"
	ModText="MOD"
	LaunchText="START"
	LinkText="WEB PAGE"
	GameTitle="Unreal Championship 2"
	GameDescription="Return to the original game."
	ActiveText="(running)"
	NoModsText="There are no mods. A mod is a directory next to the System directory of the game with a UC2Mod.ini that describes it."
	FailedText="The mod could not be started."

	Begin Object Class=GUIImage Name=LogoImage
		WinWidth=0.400000
		WinHeight=0.200000
		WinLeft=288.000000
		WinTop=38.000000
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		ImageRenderStyle=MSTY_Alpha
		ImageStyle=ISTY_Scaled
		RenderWeight=0.2
	End Object
	img_Logo=LogoImage

	Begin Object Class=GUILabel Name=DescriptionLabel
		WinWidth=0.400000
		WinHeight=0.260000
		WinLeft=288.000000
		WinTop=142.000000
		StyleName="Sui18pt_C8C8C8FF"
		RenderWeight=0.2
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		bMultiLine=true
		bAutoSizeHorz=false
		bAutoSizeVert=false
	End Object
	lbl_Description=DescriptionLabel
}
