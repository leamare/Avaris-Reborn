//==============================================================================
// How the renderer draws the game: scale, upscaling, anti-aliasing, and the pages
// for textures and details.
//==============================================================================
class RevivedSettings_Graphics extends RevivedSettings_PageBase;

var() moTextOption		txt_RenderScale, txt_Upscaling, txt_AntiAliasing;
var() moCheckbox		chk_Glow, chk_Contrast, chk_Focus;
var() GUILabelButton	btn_Textures, btn_Detail;

var localized string	TemporalUpscalingText, TemporalUpscalingHint;

function InitOptions()
{
	if ( GetEngineSetting(RENDERER, "RenderScale") != "" )
		pnl_Options.AddItem( txt_RenderScale );
	if ( GetEngineSetting(RENDERER, "Upscaling") != "" )
	{
		pnl_Options.AddItem( txt_Upscaling );
		// The renderer knows if it runs on this system.
		if ( int(GetEngineSetting(RENDERER, "MaxUpscaling")) >= 2 )
		{
			txt_Upscaling.AddItem(TemporalUpscalingText, "2");
			txt_Upscaling.SetHint(TemporalUpscalingHint);
		}
	}
	if ( GetEngineSetting(RENDERER, "AntiAliasing") != "" )
		pnl_Options.AddItem( txt_AntiAliasing );
	// Not every renderer has to have such effects.
	if ( GetEngineSetting(RENDERER, "Glow") != "" )
	{
		pnl_Options.AddItem( chk_Glow );
		pnl_Options.AddItem( chk_Contrast );
		pnl_Options.AddItem( chk_Focus );
	}
	pnl_Options.AddItem( btn_Textures );
	pnl_Options.AddItem( btn_Detail );

	Super.InitOptions();
}

// The configuration can have a scale that is not on the list.
final function ShowScale( string Scale )
{
	if ( txt_RenderScale.FindIndex(Scale, true) == -1 )
		txt_RenderScale.AddItem(Scale $ "%", Scale);
	ShowValue(txt_RenderScale, Scale);
}

function ShowSettings()
{
	if ( bRestoreDefaults )
	{
		ShowScale("100");
		ShowValue(txt_Upscaling, 1);
		ShowValue(txt_AntiAliasing, 1);
		chk_Glow.SetValue(true, true);
		chk_Contrast.SetValue(true, true);
		chk_Focus.SetValue(true, true);
		return;
	}

	if ( txt_RenderScale.MenuOwner != None )
		ShowScale(GetEngineSetting(RENDERER, "RenderScale"));
	if ( txt_Upscaling.MenuOwner != None )
		ShowValue(txt_Upscaling, Min(int(GetEngineSetting(RENDERER, "Upscaling")), Max(int(GetEngineSetting(RENDERER, "MaxUpscaling")), 1)));
	if ( txt_AntiAliasing.MenuOwner != None )
		ShowValue(txt_AntiAliasing, GetEngineSetting(RENDERER, "AntiAliasing"));
	chk_Glow.SetValue(int(GetEngineSetting(RENDERER, "Glow")) != 0, true);
	chk_Contrast.SetValue(int(GetEngineSetting(RENDERER, "SceneContrast")) != 0, true);
	chk_Focus.SetValue(int(GetEngineSetting(RENDERER, "DepthOfField")) != 0, true);
}

function SaveSettings( optional bool bNoWrite )
{
	if ( txt_RenderScale.MenuOwner != None )
		SetEngineSetting(RENDERER, "RenderScale", txt_RenderScale.GetItem(true));
	if ( txt_Upscaling.MenuOwner != None )
		SetEngineSetting(RENDERER, "Upscaling", txt_Upscaling.GetItem(true));
	if ( txt_AntiAliasing.MenuOwner != None )
		SetEngineSetting(RENDERER, "AntiAliasing", txt_AntiAliasing.GetItem(true));
	if ( chk_Glow.MenuOwner != None )
	{
		SetEngineSetting(RENDERER, "Glow", int(chk_Glow.IsChecked()));
		SetEngineSetting(RENDERER, "SceneContrast", int(chk_Contrast.IsChecked()));
		SetEngineSetting(RENDERER, "DepthOfField", int(chk_Focus.IsChecked()));
	}
	PlayerOwner().ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Textures )
		OpenMenu("UCRevivedPatch.RevivedSettings_Textures");
	else if ( Selected == btn_Detail )
		OpenMenu("UCRevivedPatch.RevivedSettings_Detail");
}

event Free()
{
	txt_RenderScale = None;
	txt_Upscaling = None;
	txt_AntiAliasing = None;
	chk_Glow = None;
	chk_Contrast = None;
	chk_Focus = None;
	btn_Textures = None;
	btn_Detail = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="GRAPHICS"
	TemporalUpscalingText="FSR 3"
	TemporalUpscalingHint="FSR 3 ALSO REPLACES ANTI-ALIASING"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.501249
		WinLeft=0.071875
		WinTop=0.207709
		ItemSpacing=12
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moTextOption Name=RenderScaleOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=0
		Caption="RENDER SCALE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SIZE OF THE GAME PICTURE, MENUS AND HUD STAY SHARP"
		Items(0)=(Item="100%",ExtraStrData="100")
		Items(1)=(Item="85%",ExtraStrData="85")
		Items(2)=(Item="77%",ExtraStrData="77")
		Items(3)=(Item="67%",ExtraStrData="67")
		Items(4)=(Item="59%",ExtraStrData="59")
		Items(5)=(Item="50%",ExtraStrData="50")
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_RenderScale=RenderScaleOption

	Begin Object Class=moTextOption Name=UpscalingOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=1
		Caption="UPSCALING"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="FILLS THE SCREEN AT A SCALE BELOW 100%"
		Items(0)=(Item="BILINEAR",ExtraStrData="0")
		Items(1)=(Item="FSR 1",ExtraStrData="1")
		Index=1
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Upscaling=UpscalingOption

	Begin Object Class=moTextOption Name=AntiAliasingOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=2
		Caption="ANTI-ALIASING"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SMOOTH EDGES. SSAA IS THE SHARPEST AND SLOWEST"
		Items(0)=(Item="OFF",ExtraStrData="0")
		Items(1)=(Item="FXAA",ExtraStrData="1")
		Items(2)=(Item="MSAA 2X",ExtraStrData="3")
		Items(3)=(Item="MSAA 4X",ExtraStrData="4")
		Items(4)=(Item="MSAA 8X",ExtraStrData="5")
		Items(5)=(Item="SSAA",ExtraStrData="2")
		Index=1
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_AntiAliasing=AntiAliasingOption

	Begin Object Class=moCheckbox Name=GlowCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=3
		Caption="GLOW"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="LIGHT AROUND BRIGHT PLACES"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Glow=GlowCheckbox

	Begin Object Class=moCheckbox Name=ContrastCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=4
		Caption="AUTO CONTRAST"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="FITS THE BRIGHTNESS OF THE SCENE TO THE SCREEN"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Contrast=ContrastCheckbox

	Begin Object Class=moCheckbox Name=FocusCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=5
		Caption="DEPTH OF FIELD"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SOFTENS WHAT IS FAR AWAY"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Focus=FocusCheckbox

	Begin Object Class=GUILabelButton Name=TexturesButton
		WinLeft=49
		WinTop=141
		Caption="TEXTURES"
		Hint="SHARPNESS OF TEXTURES, MENUS AND HUD"
		OnClick=ButtonClick
		TabOrder=6
	End Object
	btn_Textures=TexturesButton

	Begin Object Class=GUILabelButton Name=DetailButton
		WinLeft=49
		WinTop=141
		Caption="DETAIL"
		Hint="CONFIGURE WORLD, LIGHTS AND EFFECTS"
		OnClick=ButtonClick
		TabOrder=7
	End Object
	btn_Detail=DetailButton
}
