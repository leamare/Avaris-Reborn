//==============================================================================
// Window, frame rate, renderer and the videos at start.
//==============================================================================
class RevivedSettings_Display extends RevivedSettings_PageBase;

var() moTextOption		txt_Resolution, txt_FrameRate;
var() RevivedDropdown	txt_Renderer;
var() moCheckbox		chk_Fullscreen, chk_WideView, chk_StartupVideos;
var() GUILabelButton	btn_Graphics;

var localized string	DisplayRateText;
var array<string>		RendererClasses;
var localized array<string>	RendererTitles;		// Of the class at the same place.

function InitOptions()
{
	local array<string> Sizes, Renderers;
	local int i;

	pnl_Options.AddItem( txt_Resolution );
	pnl_Options.AddItem( chk_Fullscreen );
	pnl_Options.AddItem( chk_WideView );
	pnl_Options.AddItem( txt_FrameRate );
	Split(PlayerOwner().ConsoleCommand("getrenderers"), Renderers, " ");
	pnl_Options.AddItem( txt_Renderer );
	pnl_Options.AddItem( chk_StartupVideos );
	pnl_Options.AddItem( btn_Graphics );

	Split(PlayerOwner().ConsoleCommand("getresolutions"), Sizes, " ");
	for ( i = 0; i < Sizes.Length; i++ )
		if ( Sizes[i] != "" )
			txt_Resolution.AddItem(Sizes[i], Sizes[i]);
	AddSize(PlayerOwner().ConsoleCommand("getcurrentres"));

	AddFrameRates(int(PlayerOwner().ConsoleCommand("getrefreshrate")));

	for ( i = 0; i < Renderers.Length; i++ )
		txt_Renderer.AddItem(GetRendererTitle(Renderers[i]), Renderers[i]);

	Super.InitOptions();
}

final function string GetRendererTitle( string RendererClass )
{
	local int i;

	for ( i = 0; i < RendererClasses.Length; i++ )
		if ( RendererClasses[i] ~= RendererClass )
			return RendererTitles[i];

	return RendererClass;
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
		// Another renderer may not work here, the running one does.
		ShowValue(txt_Renderer, PC.ConsoleCommand("getrenderer"));
		chk_StartupVideos.SetValue(true, true);
		chk_WideView.SetValue(true, true);
		return;
	}

	ShowValue(txt_FrameRate, GetEngineSetting(CLIENT, "FrameRateLimit"));
	ShowValue(txt_Renderer, PC.ConsoleCommand("getrenderer next"));
	ShowEngineCheck(chk_StartupVideos, CLIENT, "ShowStartupScreens");
	ShowEngineCheck(chk_WideView, CLIENT, "WideView");
}

function SaveSettings( optional bool bNoWrite )
{
	local PlayerController PC;
	local string Size, Mode;

	PC = PlayerOwner();
	SetEngineSetting(CLIENT, "FrameRateLimit", txt_FrameRate.GetItem(true));
	if ( txt_Renderer.GetItem(true) != PC.ConsoleCommand("getrenderer next") )
		PC.ConsoleCommand("setrenderer" @ txt_Renderer.GetItem(true));
	SetEngineSetting(CLIENT, "ShowStartupScreens", chk_StartupVideos.IsChecked());
	SetEngineSetting(CLIENT, "WideView", chk_WideView.IsChecked());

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

	if ( Selected == btn_Graphics )
		OpenMenu("UCRevivedPatch.RevivedSettings_Graphics");
}

event Free()
{
	txt_Resolution = None;
	txt_Renderer = None;
	chk_StartupVideos = None;
	txt_FrameRate = None;
	chk_Fullscreen = None;
	chk_WideView = None;
	btn_Graphics = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="DISPLAY"
	DisplayRateText="DISPLAY"
	RendererClasses(0)="VulkanDrv.VulkanRenderDevice"
	RendererClasses(1)="OpenGLDrv.OpenGLRenderDevice"
	RendererClasses(2)="D3D11Drv.D3D11RenderDevice"
	RendererClasses(3)="D3DDrv.D3DRenderDevice"
	RendererTitles(0)="VULKAN"
	RendererTitles(1)="OPENGL"
	RendererTitles(2)="DIRECT3D 11"
	RendererTitles(3)="DIRECT3D 8"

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

	Begin Object Class=moCheckbox Name=WideViewCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=2
		Caption="WIDE VIEW"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHOWS MORE AT THE SIDES OF A WIDE SCREEN"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_WideView=WideViewCheckbox

	Begin Object Class=moTextOption Name=FrameRateOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=3
		Caption="FRAME LIMIT"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="HIGHEST NUMBER OF FRAMES PER SECOND"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_FrameRate=FrameRateOption

	Begin Object Class=RevivedDropdown Name=RendererOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=4
		Caption="RENDERER"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="CHANGES WHEN YOU START THE GAME AGAIN"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Renderer=RendererOption

	Begin Object Class=moCheckbox Name=StartupVideosCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=5
		Caption="STARTUP VIDEOS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="LOGOS AND NOTICES WHEN THE GAME STARTS"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_StartupVideos=StartupVideosCheckbox

	Begin Object Class=GUILabelButton Name=GraphicsButton
		WinLeft=49
		WinTop=141
		Caption="GRAPHICS"
		Hint="CONFIGURE SHARPNESS, TEXTURES AND DETAIL"
		OnClick=ButtonClick
		TabOrder=6
	End Object
	btn_Graphics=GraphicsButton
}
