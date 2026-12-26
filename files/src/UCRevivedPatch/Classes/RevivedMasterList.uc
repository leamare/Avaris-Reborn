//==============================================================================
// The master servers to ask for servers and to announce own matches to.
//==============================================================================
class RevivedMasterList extends RevivedListPage;

var transient array<string>	Masters;
var transient bool			bEditing;	// The keyboard comes next.
var transient int			Edited;		// The row to change, or one more than there are.

var localized string		ServerText, EditText, AddText, RemoveText, KeyboardTitle;

final function RevivedConsole GetConsole()
{
	return RevivedConsole(PlayerOwner().Player.Console);
}

final function ShowMasters( int NewIndex )
{
	local int i;

	li_List.Clear();
	for ( i = 0; i < Masters.Length; i++ )
		li_List.Add(Masters[i]);
	li_List.SetIndex(Min(NewIndex, Masters.Length - 1));
}

function LoadSettings()
{
	Masters = GetConsole().MasterServers;
	ShowMasters(0);
	Super.LoadSettings();
}

final function StoreMasters( int NewIndex )
{
	GetConsole().SetOnlineOptions(GetConsole().bAdvertiseServers, Masters);
	ShowMasters(NewIndex);
}

final function OpenKeyboard( int Row )
{
	PlayAction(CS_Accept);
	Edited = Row;
	bEditing = true;
	BeginCloseAnimation();
}

function bool AClicked()
{
	if ( li_List.IsValid() )
		OpenKeyboard(li_List.Index);
	return true;
}

function bool XClicked()
{
	OpenKeyboard(Masters.Length);
	return true;
}

function bool YClicked()
{
	if ( li_List.IsValid() )
	{
		PlayAction(CS_Accept);
		Masters.Remove(li_List.Index, 1);
		StoreMasters(li_List.Index);
	}
	return true;
}

function bool WhiteClicked()
{
	PlayAction(CS_Accept);
	Masters.Length = 0;
	Masters[0] = "master.333networks.com";
	Masters[1] = "master.errorist.eu";
	Masters[2] = "master.frag-net.com";
	StoreMasters(0);
	return true;
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	local GUIPage Page;
	local string Address;

	Super.CloseComplete(Sender, Type);

	if ( !bEditing )
		return;
	bEditing = false;
	if ( Edited < Masters.Length )
		Address = Masters[Edited];
	Page = OpenMenu("UCRevivedPatch.RevivedAddressKeyboard", Address, KeyboardTitle);
	if ( Page != None )
		Page.OnClose = AddressClosed;
}

final function AddressClosed( GUIPage Page, bool bCancelled )
{
	if ( bCancelled || Page.GetDataString() == "" )
		return;

	Masters[Edited] = Page.GetDataString();
	StoreMasters(Edited);
}

function InitButtonIcons()
{
	ftr_ControlPanel.AddStandardButton(XC_A, EditText);
	ftr_ControlPanel.AddButton(XC_X, AddText, 0.200000, 0);
	ftr_ControlPanel.AddButton(XC_Y, RemoveText, 0.350000, 0);
	ftr_ControlPanel.AddButton(XC_White, Caps(class'Localizer'.default.sDefaults), 0.550000, 0);
	ftr_ControlPanel.AddStandardButton(XC_B, Caps(class'Localizer'.default.sBack));
}

function DrawHeaderColumns( Canvas C, float X, float Y, float W, float H )
{
	DrawColumn(C, lb_List.Style, MSAT_Blurry, X, Y, W, H, ServerText);
}

function DrawColumns( Canvas C, int Item, eMenuState ItemState, float X, float Y, float W, float H )
{
	if ( Item < Masters.Length )
		DrawColumn(C, li_List.ItemStyle, ItemState, X, Y, W, H, Masters[Item]);
}

defaultproperties
{
	TitleText="OPTIONS"
	SubTitle="MASTER SERVERS"
	ListHint="THESE SERVERS KNOW WHERE GAMES ARE"
	ServerText="ADDRESS"
	EditText="CHANGE"
	AddText="ADD"
	RemoveText="REMOVE"
	KeyboardTitle="MASTER SERVER"
}
