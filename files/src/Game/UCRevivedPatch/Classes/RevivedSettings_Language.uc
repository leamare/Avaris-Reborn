//==============================================================================
// The language of the texts, and that of the voices and movies. Offers what the
// files of the game have.
//==============================================================================
class RevivedSettings_Language extends RevivedSettings_PageBase;

const AUDIO = "ini:Engine.Engine.AudioDevice";

struct NativeName
{
	var string Code, Title;
};

var() moTextOption		txt_Texts;
var() moTextOption		txt_Voices;
var() moCheckbox		chk_Subtitles;
var() moCheckbox		chk_MapNames;
var() array<NativeName>	Names;
var() localized string	RussianName;	// in letters that the current language has

function InitOptions()
{
	pnl_Options.AddItem( txt_Texts );
	pnl_Options.AddItem( txt_Voices );
	pnl_Options.AddItem( chk_Subtitles );
	pnl_Options.AddItem( chk_MapNames );

	AddLanguages(txt_Texts, "LANGUAGES");
	AddLanguages(txt_Voices, "VOICES");

	Super.InitOptions();
}

final function AddLanguages( moTextOption Option, string Question )
{
	local array<string> Codes;
	local int i;

	Split(PlayerOwner().ConsoleCommand(Question), Codes, " ");
	for ( i = 0; i < Codes.Length; i++ )
		Option.AddItem(GetTitle(Codes[i]), Codes[i]);
}

final function string GetTitle( string Code )
{
	local int i;

	if ( Code ~= "rus" )
		return RussianName;
	for ( i = 0; i < Names.Length; i++ )
		if ( Names[i].Code ~= Code )
			return Names[i].Title;
	return Caps(Code);
}

// Who reads a language that is not spoken will need the subtitles.
function TextsChanged( GUIComponent Sender )
{
	ValueChange(Sender);
	if ( txt_Voices.FindIndex(txt_Texts.GetItem(true), true) < 0 )
		chk_Subtitles.SetValue(true, true);
}

function ShowSettings()
{
	if ( bRestoreDefaults )
	{
		txt_Texts.SetItem("int", true, true, true);
		txt_Voices.SetItem("auto", true, true, true);
		chk_Subtitles.SetValue(true, true);
		chk_MapNames.SetValue(true, true);
		return;
	}
	ShowValue(txt_Texts, PlayerOwner().ConsoleCommand("LANGUAGE"));
	if ( GetEngineSetting(AUDIO, "VoiceLanguage") == "" )
		txt_Voices.SetItem("auto", true, true, true);
	else
		ShowValue(txt_Voices, GetEngineSetting(AUDIO, "VoiceLanguage"));
	chk_Subtitles.SetValue(CurrentProfile.GetCinematicCaptions(), true);
	chk_MapNames.SetValue(bool(PlayerOwner().ConsoleCommand("MAPNAMES")), true);
}

function SaveSettings( optional bool bNoWrite )
{
	local string Voices;

	Voices = txt_Voices.GetItem(true);
	if ( Voices ~= "auto" )
		Voices = "";
	SetEngineSetting(AUDIO, "VoiceLanguage", Voices);
	PlayerOwner().ConsoleCommand("savedisplay");
	PlayerOwner().ConsoleCommand("MAPNAMES" @ chk_MapNames.IsChecked());
	CurrentProfile.SetCinematicCaptions(chk_Subtitles.IsChecked());
	Super.SaveSettings(bNoWrite);

	if ( !(PlayerOwner().ConsoleCommand("LANGUAGE") ~= txt_Texts.GetItem(true)) )
	{
		// The pages that are open keep their texts, so the menu starts again.
		PlayerOwner().ConsoleCommand("LANGUAGE" @ txt_Texts.GetItem(true));
		PlayerOwner().ConsoleCommand("disconnect");
	}
}

event Free()
{
	txt_Texts = None;
	txt_Voices = None;
	chk_Subtitles = None;
	chk_MapNames = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="LANGUAGE"
	RussianName="RUSSIAN"
	Names(0)=(Code="int",Title="ENGLISH")
	Names(1)=(Code="deu",Title="DEUTSCH")
	Names(2)=(Code="fra",Title="FRANCAIS")
	Names(3)=(Code="ita",Title="ITALIANO")
	Names(4)=(Code="spa",Title="ESPANOL")

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.33
		WinLeft=0.071875
		WinTop=0.257708
		ItemSpacing=14
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moTextOption Name=TextsOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=0
		Caption="TEXTS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="LANGUAGE OF THE MENUS AND SUBTITLES"
		OnChange=TextsChanged
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Texts=TextsOption

	Begin Object Class=moTextOption Name=VoicesOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=1
		Caption="VOICES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="LANGUAGE OF THE ANNOUNCER, THE CHARACTERS AND THE MOVIES"
		Items(0)=(Item="AS THE TEXTS",ExtraStrData="auto")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Voices=VoicesOption

	Begin Object Class=moCheckbox Name=SubtitlesCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=2
		Caption="SUBTITLES IN MOVIES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHOW WHAT IS SAID IN THE MOVIES OF THE STORY"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Subtitles=SubtitlesCheckbox

	Begin Object Class=moCheckbox Name=MapNamesCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=3
		Caption="TRANSLATE MAP NAMES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="OFF: THE MAPS KEEP THEIR ENGLISH NAMES"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_MapNames=MapNamesCheckbox
}
