//==============================================================================
// How textures are drawn. The defaults are the original look.
//==============================================================================
class RevivedSettings_Textures extends RevivedSettings_PageBase;

var() moTextOption	txt_Filter, txt_Upscale, txt_Anisotropy, txt_Sharpness, txt_Surface;
var() moCheckbox	chk_OutlineText;

function InitOptions()
{
	// The Direct3D renderer has only some of them.
	AddEngineOption(txt_Filter, "TextureFilter");
	AddEngineOption(txt_Upscale, "UpscaleTextures");
	AddEngineOption(txt_Anisotropy, "LevelOfAnisotropy");
	AddEngineOption(txt_Sharpness, "DefaultTexMipBias");
	AddEngineOption(txt_Surface, "SurfaceDetail");
	pnl_Options.AddItem( chk_OutlineText );

	Super.InitOptions();
}

final function AddEngineOption( moTextOption Option, string Property )
{
	if ( GetEngineSetting(RENDERER, Property) != "" )
		pnl_Options.AddItem( Option );
}

final function ShowEngineOption( moTextOption Option, string Property, string DefaultValue )
{
	if ( bRestoreDefaults )
		ShowValue(Option, DefaultValue);
	else if ( Option.MenuOwner != None )
		ShowValue(Option, GetEngineSetting(RENDERER, Property));
}

final function SaveEngineOption( moTextOption Option, string Property )
{
	if ( Option.MenuOwner != None )
		SetEngineSetting(RENDERER, Property, Option.GetItem(true));
}

function ShowSettings()
{
	ShowEngineOption(txt_Filter, "TextureFilter", "0");
	ShowEngineOption(txt_Upscale, "UpscaleTextures", "0");
	ShowEngineOption(txt_Anisotropy, "LevelOfAnisotropy", "1");
	ShowEngineOption(txt_Sharpness, "DefaultTexMipBias", "-0.500000");
	ShowEngineOption(txt_Surface, "SurfaceDetail", "0");
	ShowEngineCheck(chk_OutlineText, CLIENT, "OutlineText");
}

function SaveSettings( optional bool bNoWrite )
{
	SaveEngineOption(txt_Filter, "TextureFilter");
	SaveEngineOption(txt_Filter, "InterfaceFilter");
	SaveEngineOption(txt_Upscale, "UpscaleTextures");
	SaveEngineOption(txt_Anisotropy, "LevelOfAnisotropy");
	SaveEngineOption(txt_Sharpness, "DefaultTexMipBias");
	SaveEngineOption(txt_Surface, "SurfaceDetail");
	SetEngineSetting(CLIENT, "OutlineText", chk_OutlineText.IsChecked());
	PlayerOwner().ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

event Free()
{
	txt_Filter = None;
	txt_Upscale = None;
	txt_Anisotropy = None;
	txt_Sharpness = None;
	txt_Surface = None;
	chk_OutlineText = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="TEXTURES"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.501249
		WinLeft=0.071875
		WinTop=0.207709
		ItemSpacing=12
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moTextOption Name=FilterOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=0
		Caption="FILTER"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SMOOTHING OF CLOSE TEXTURES, MENUS AND HUD"
		Items(0)=(Item="ORIGINAL",ExtraStrData="0")
		Items(1)=(Item="BICUBIC",ExtraStrData="1")
		Items(2)=(Item="FSR",ExtraStrData="2")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Filter=FilterOption

	Begin Object Class=moTextOption Name=UpscaleOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=1
		Caption="UPSCALE 2X"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHARPER, BUT USES MORE VIDEO MEMORY"
		Items(0)=(Item="OFF",ExtraStrData="0")
		Items(1)=(Item="MENU AND HUD",ExtraStrData="1")
		Items(2)=(Item="ALL",ExtraStrData="2")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Upscale=UpscaleOption

	Begin Object Class=moTextOption Name=AnisotropyOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=2
		Caption="ANISOTROPY"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHARPER FLOORS AND WALLS SEEN AT AN ANGLE"
		Items(0)=(Item="OFF",ExtraStrData="1")
		Items(1)=(Item="2X",ExtraStrData="2")
		Items(2)=(Item="4X",ExtraStrData="4")
		Items(3)=(Item="8X",ExtraStrData="8")
		Items(4)=(Item="16X",ExtraStrData="16")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Anisotropy=AnisotropyOption

	Begin Object Class=moTextOption Name=SharpnessOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=3
		Caption="DISTANCE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHARPNESS IN THE DISTANCE. MORE MAY SHIMMER"
		Items(0)=(Item="SOFT",ExtraStrData="0.000000")
		Items(1)=(Item="ORIGINAL",ExtraStrData="-0.500000")
		Items(2)=(Item="SHARP",ExtraStrData="-1.000000")
		Items(3)=(Item="SHARPEST",ExtraStrData="-1.500000")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Sharpness=SharpnessOption

	Begin Object Class=moTextOption Name=SurfaceOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=4
		Caption="SURFACE DETAIL"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="FINE GRAIN ON SURFACES WITHOUT DETAIL"
		Items(0)=(Item="OFF",ExtraStrData="0")
		Items(1)=(Item="LIGHT",ExtraStrData="1")
		Items(2)=(Item="STRONG",ExtraStrData="2")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Surface=SurfaceOption

	Begin Object Class=moCheckbox Name=OutlineTextCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=5
		Caption="SHARP TEXT AND MENUS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="LETTERS AND MENU SHAPES ARE DRAWN IN THE SIZE OF THE SCREEN"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_OutlineText=OutlineTextCheckbox
}
