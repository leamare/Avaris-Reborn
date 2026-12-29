//==============================================================================
// What is drawn and how finely.
//==============================================================================
class RevivedSettings_Detail extends RevivedSettings_PageBase;

var() moTextOption	txt_Textures, txt_World;
var() moCheckbox	chk_DetailTextures, chk_Coronas, chk_DynamicLights, chk_Decals, chk_Projectors, chk_Foliage;

function InitOptions()
{
	pnl_Options.AddItem( txt_Textures );
	pnl_Options.AddItem( txt_World );
	pnl_Options.AddItem( chk_DetailTextures );
	pnl_Options.AddItem( chk_Coronas );
	pnl_Options.AddItem( chk_DynamicLights );
	pnl_Options.AddItem( chk_Decals );
	pnl_Options.AddItem( chk_Projectors );
	pnl_Options.AddItem( chk_Foliage );

	Super.InitOptions();
}

function ShowSettings()
{
	local string World;

	World = "2";
	if ( !bRestoreDefaults && !bool(GetEngineSetting(RENDERER, "SuperHighDetailActors")) )
		World = string(int(bool(GetEngineSetting(RENDERER, "HighDetailActors"))));
	ShowValue(txt_World, World);

	if ( bRestoreDefaults )
		ShowValue(txt_Textures, "Normal");
	else
		ShowValue(txt_Textures, GetEngineSetting(CLIENT, "TextureDetailWorld"));

	ShowEngineCheck(chk_DetailTextures, RENDERER, "DetailTextures");
	ShowEngineCheck(chk_Coronas, CLIENT, "Coronas");
	chk_DynamicLights.SetValue(bRestoreDefaults || !bool(GetEngineSetting(CLIENT, "NoDynamicLights")), true);
	ShowEngineCheck(chk_Decals, CLIENT, "Decals");
	ShowEngineCheck(chk_Projectors, CLIENT, "Projectors");
	ShowEngineCheck(chk_Foliage, CLIENT, "DecoLayers");
}

function SaveSettings( optional bool bNoWrite )
{
	local string Textures;

	Textures = txt_Textures.GetItem(true);
	SetEngineSetting(CLIENT, "TextureDetailWorld", Textures);
	SetEngineSetting(CLIENT, "TextureDetailTerrain", Textures);
	SetEngineSetting(CLIENT, "TextureDetailPlayerSkin", Textures);
	SetEngineSetting(CLIENT, "TextureDetailWeaponSkin", Textures);

	SetEngineSetting(RENDERER, "HighDetailActors", int(txt_World.GetItem(true)) >= 1);
	SetEngineSetting(RENDERER, "SuperHighDetailActors", int(txt_World.GetItem(true)) == 2);

	SetEngineSetting(RENDERER, "DetailTextures", chk_DetailTextures.IsChecked());
	SetEngineSetting(CLIENT, "Coronas", chk_Coronas.IsChecked());
	SetEngineSetting(CLIENT, "NoDynamicLights", !chk_DynamicLights.IsChecked());
	SetEngineSetting(CLIENT, "Decals", chk_Decals.IsChecked());
	SetEngineSetting(CLIENT, "Projectors", chk_Projectors.IsChecked());
	SetEngineSetting(CLIENT, "DecoLayers", chk_Foliage.IsChecked());
	PlayerOwner().ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

event Free()
{
	txt_Textures = None;
	txt_World = None;
	chk_DetailTextures = None;
	chk_Coronas = None;
	chk_DynamicLights = None;
	chk_Decals = None;
	chk_Projectors = None;
	chk_Foliage = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="DETAIL"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.601250
		WinLeft=0.071875
		WinTop=0.157708
		ItemSpacing=10
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moTextOption Name=TexturesOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=0
		Caption="TEXTURES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHARPNESS OF THE TEXTURES"
		Items(0)=(Item="LOW",ExtraStrData="Low")
		Items(1)=(Item="MEDIUM",ExtraStrData="Lower")
		Items(2)=(Item="HIGH",ExtraStrData="Normal")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Textures=TexturesOption

	Begin Object Class=moTextOption Name=WorldOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=1
		Caption="WORLD"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="AMOUNT OF DECORATION AND EFFECTS. MORE APPEARS WITH THE NEXT MATCH"
		Items(0)=(Item="LOW",ExtraStrData="0")
		Items(1)=(Item="MEDIUM",ExtraStrData="1")
		Items(2)=(Item="HIGH",ExtraStrData="2")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_World=WorldOption

	Begin Object Class=moCheckbox Name=DetailTexturesCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=2
		Caption="DETAIL TEXTURES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="FINE STRUCTURE ON NEARBY SURFACES"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_DetailTextures=DetailTexturesCheckbox

	Begin Object Class=moCheckbox Name=CoronasCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=3
		Caption="CORONAS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="GLOW AROUND LIGHTS"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Coronas=CoronasCheckbox

	Begin Object Class=moCheckbox Name=DynamicLightsCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=4
		Caption="DYNAMIC LIGHTS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="LIGHT FROM SHOTS AND EXPLOSIONS"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_DynamicLights=DynamicLightsCheckbox

	Begin Object Class=moCheckbox Name=DecalsCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=5
		Caption="DECALS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="MARKS LEFT BY SHOTS"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Decals=DecalsCheckbox

	Begin Object Class=moCheckbox Name=ProjectorsCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=6
		Caption="PROJECTORS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHADOWS AND OTHER PROJECTED TEXTURES"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Projectors=ProjectorsCheckbox

	Begin Object Class=moCheckbox Name=FoliageCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=7
		Caption="FOLIAGE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="GRASS AND OTHER SMALL OBJECTS ON THE GROUND"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Foliage=FoliageCheckbox
}
