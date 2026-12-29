//==============================================================================
// How the HUD shows messages, with an example of the result.
//==============================================================================
class RevivedSettings_HUD extends RevivedSettings_PageBase;

var() moCheckbox	chk_WideHud;
var() moTextOption	txt_ChatSize, txt_ChatMessages;
var automated GUIImage	img_Sample;

var localized array<string>	SampleTexts;

function InitOptions()
{
	pnl_Options.AddItem( txt_ChatSize );
	pnl_Options.AddItem( txt_ChatMessages );
	pnl_Options.AddItem( chk_WideHud );

	Super.InitOptions();
}

final function RevivedConsole GetConsole()
{
	return RevivedConsole(PlayerOwner().Player.Console);
}

function ShowSettings()
{
	ShowEngineCheck(chk_WideHud, CLIENT, "WideHud");
	if ( bRestoreDefaults || GetConsole() == None )
	{
		ShowValue(txt_ChatSize, 1);
		ShowValue(txt_ChatMessages, 4);
	}
	else
	{
		ShowValue(txt_ChatSize, GetConsole().GetChatSize());
		ShowValue(txt_ChatMessages, GetConsole().GetChatMessages());
	}
}

function SaveSettings( optional bool bNoWrite )
{
	if ( GetConsole() != None )
		GetConsole().SetChatOptions(int(txt_ChatSize.GetItem(true)), int(txt_ChatMessages.GetItem(true)));

	SetEngineSetting(CLIENT, "WideHud", chk_WideHud.IsChecked());
	PlayerOwner().ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

final function bool DrawSample( Canvas C )
{
	local float X, Y, W, H;

	if ( GetConsole() != None )
	{
		X = img_Sample.ActualLeft();
		Y = img_Sample.ActualTop();
		W = img_Sample.ActualWidth();
		H = img_Sample.ActualHeight();
		C.Style = 5;
		C.SetDrawColor(255, 255, 255, 255);
		C.SetPos(X, Y);
		C.DrawTileStretched(img_Sample.Image, W, H);
		GetConsole().DrawSample(C, int(txt_ChatSize.GetItem(true)), int(txt_ChatMessages.GetItem(true)), SampleTexts, X + 10, Y + 6, W - 20, H - 12);
	}
	return true;
}

event Free()
{
	txt_ChatSize = None;
	txt_ChatMessages = None;
	chk_WideHud = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="HUD"

	SampleTexts(0)="Anubis: hello"
	SampleTexts(1)="Selket: good luck and have fun"
	SampleTexts(2)="Raiden: this is how a longer message looks that does not fit on a single line of the screen"
	SampleTexts(3)="Szalor: good game"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.250000
		WinLeft=0.071875
		WinTop=0.157708
		ItemSpacing=14
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moTextOption Name=ChatSizeOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=0
		Caption="CHAT SIZE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SIZE OF THE MESSAGES DURING A MATCH"
		Items(0)=(Item="SMALL",ExtraStrData="0")
		Items(1)=(Item="NORMAL",ExtraStrData="1")
		Items(2)=(Item="LARGE",ExtraStrData="2")
		Items(3)=(Item="HUGE",ExtraStrData="3")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_ChatSize=ChatSizeOption

	Begin Object Class=moTextOption Name=ChatMessagesOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=1
		Caption="MESSAGES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="HOW MANY MESSAGES STAY ON THE SCREEN"
		Items(0)=(Item="1",ExtraStrData="1")
		Items(1)=(Item="2",ExtraStrData="2")
		Items(2)=(Item="3",ExtraStrData="3")
		Items(3)=(Item="4",ExtraStrData="4")
		Items(4)=(Item="5",ExtraStrData="5")
		Items(5)=(Item="6",ExtraStrData="6")
		Items(6)=(Item="7",ExtraStrData="7")
		Items(7)=(Item="8",ExtraStrData="8")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_ChatMessages=ChatMessagesOption

	Begin Object Class=moCheckbox Name=WideHudCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=2
		Caption="HUD AT THE SIDES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="USES THE WHOLE WIDTH OF A WIDE SCREEN"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_WideHud=WideHudCheckbox

	Begin Object Class=GUIImage Name=SampleImage
		WinLeft=0.071875
		WinTop=0.565
		WinWidth=0.8
		WinHeight=0.205
		Image=Material'T_UI_2.UI_Main_Box06'
		ImageStyle=ISTY_Stretched
		OnDraw=DrawSample
	End Object
	img_Sample=SampleImage
}
