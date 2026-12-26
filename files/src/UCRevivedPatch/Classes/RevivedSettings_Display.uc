//==============================================================================
// Window, frame rate and anti-aliasing.
//==============================================================================
class RevivedSettings_Display extends RevivedSettings_PageBase;

var() moTextOption		txt_Resolution, txt_FrameRate, txt_AntiAliasing;
var() moCheckbox		chk_Fullscreen;
var() GUILabelButton	btn_Detail;

var localized string	DisplayRateText;

function InitOptions()
{
	local array<string> Sizes;
	local int i;

	pnl_Options.AddItem( txt_Resolution );
	pnl_Options.AddItem( chk_Fullscreen );
	pnl_Options.AddItem( txt_FrameRate );
	if ( GetEngineSetting(RENDERER, "AntiAliasing") != "" )
		pnl_Options.AddItem( txt_AntiAliasing );
	pnl_Options.AddItem( btn_Detail );

	Split(PlayerOwner().ConsoleCommand("getresolutions"), Sizes, " ");
	for ( i = 0; i < Sizes.Length; i++ )
		if ( Sizes[i] != "" )
			txt_Resolution.AddItem(Sizes[i], Sizes[i]);
	AddSize(PlayerOwner().ConsoleCommand("getcurrentres"));

	AddFrameRates(int(PlayerOwner().ConsoleCommand("getrefreshrate")));

	Super.InitOptions();
}

// A window can have a size that the display does not offer. The list goes from large to small.
final function AddSize( string Size )
{
	local int i;

	if ( txt_Resolution.FindIndex(Size, true) != -1 )
		return;

	for ( i = 0; i < txt_Resolution.ItemCount(); i++ )
		if ( int(txt_Resolution.GetItemAt(i, true)) <= int(Size) )
		{
			txt_Resolution.InsertItem(i, Size, Size);
			return;
		}
	txt_Resolution.AddItem(Size, Size);
}

// The display's own rate is the highest there is. It is 0 if the display does not tell it.
final function AddFrameRates( int RefreshRate )
{
	local array<string> Rates;
	local int i;

	txt_FrameRate.AddItem(DisplayRateText, 0);
	Split("240 165 144 120 100 90 75 60 50 40 30", Rates, " ");
	for ( i = 0; i < Rates.Length; i++ )
		if ( RefreshRate == 0 || int(Rates[i]) < RefreshRate )
			txt_FrameRate.AddItem(Rates[i], Rates[i]);
}

function ShowSettings()
{
	local PlayerController PC;

	PC = PlayerOwner();
	ShowValue(txt_Resolution, PC.ConsoleCommand("getcurrentres"));
	chk_Fullscreen.SetValue(bool(PC.ConsoleCommand("isfullscreen")), true);

	if ( bRestoreDefaults )
	{
		ShowValue(txt_FrameRate, 0);
		ShowValue(txt_AntiAliasing, 1);
		return;
	}

	ShowValue(txt_FrameRate, GetEngineSetting(CLIENT, "FrameRateLimit"));
	ShowValue(txt_AntiAliasing, GetEngineSetting(RENDERER, "AntiAliasing"));
}

function SaveSettings( optional bool bNoWrite )
{
	local PlayerController PC;
	local string Size, Mode;

	PC = PlayerOwner();
	SetEngineSetting(CLIENT, "FrameRateLimit", txt_FrameRate.GetItem(true));
	if ( txt_AntiAliasing.MenuOwner != None )
		SetEngineSetting(RENDERER, "AntiAliasing", txt_AntiAliasing.GetItem(true));

	Size = txt_Resolution.GetItem(true);
	if ( Size != PC.ConsoleCommand("getcurrentres")
		|| chk_Fullscreen.IsChecked() != bool(PC.ConsoleCommand("isfullscreen")) )
	{
		Mode = "w";
		if ( chk_Fullscreen.IsChecked() )
			Mode = "f";
		PC.ConsoleCommand("setres" @ Size $ "x32" $ Mode);
	}
	PC.ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Detail )
		OpenMenu("UCRevivedPatch.RevivedSettings_Detail");
}

event Free()
{
	txt_Resolution = None;
	txt_FrameRate = None;
	txt_AntiAliasing = None;
	chk_Fullscreen = None;
	btn_Detail = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="DISPLAY"
	DisplayRateText="DISPLAY"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.501249
		WinLeft=0.071875
		WinTop=0.207709
		ItemSpacing=12
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moTextOption Name=ResolutionOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=0
		Caption="RESOLUTION"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="CHANGES WHEN YOU LEAVE THIS PAGE"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Resolution=ResolutionOption

	Begin Object Class=moCheckbox Name=FullscreenCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=1
		Caption="FULL SCREEN"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="CHANGES WHEN YOU LEAVE THIS PAGE"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Fullscreen=FullscreenCheckbox

	Begin Object Class=moTextOption Name=FrameRateOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=2
		Caption="FRAME LIMIT"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="HIGHEST NUMBER OF FRAMES PER SECOND"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_FrameRate=FrameRateOption

	Begin Object Class=moTextOption Name=AntiAliasingOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=3
		Caption="ANTI-ALIASING"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SMOOTH EDGES. SSAA IS THE SHARPEST AND SLOWEST"
		Items(0)=(Item="OFF",ExtraStrData="0")
		Items(1)=(Item="FXAA",ExtraStrData="1")
		Items(2)=(Item="SSAA",ExtraStrData="2")
		Index=1
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_AntiAliasing=AntiAliasingOption

	Begin Object Class=GUILabelButton Name=DetailButton
		WinLeft=49
		WinTop=141
		Caption="DETAIL"
		Hint="CONFIGURE TEXTURES, LIGHTS AND EFFECTS"
		OnClick=ButtonClick
		TabOrder=4
	End Object
	btn_Detail=DetailButton
}
