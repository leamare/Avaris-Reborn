//==============================================================================
// The open list of a RevivedDropdown, over the page of the option.
//==============================================================================
class RevivedDropdownList extends UC2OverlayBasePage;

var automated RevivedClickArea	area_Outside;
var automated GUIImage			img_Border;
var automated GUIImage			img_Box;
var automated AvarisListBox		lb_List;
var() AvarisVertList			li_List;

var RevivedDropdown				Option;

const BORDER = 3;
const PAGE_BOTTOM = 390;		// Above the hint and the buttons of the page.

function InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);

	li_List = AvarisVertList(lb_List.List);
	li_List.ItemStyleName = "Sui24pt_C8C8C8FF";
	li_List.OnClick = ListClick;
	li_List.OnXControllerEvent = ListXControllerEvent;
	li_List.OnDrawItem = DrawItem;
	area_Outside.FocusInstead = li_List;
}

event Free()
{
	li_List = None;
	Option = None;
	Super.Free();
}

final function ShowOption( RevivedDropdown NewOption )
{
	local int i;

	Option = NewOption;
	li_List.Clear();
	for ( i = 0; i < Option.ItemCount(); i++ )
		li_List.Add(Option.GetItemAt(i));
	li_List.SetIndex(Max(Option.GetIndex(), 0));
	li_List.SetFocus(None);
}

// As wide as the value of the option, below it or, without the room for that, above it.
final function bool PlaceList( Canvas C )
{
	local float L, T, W, H;

	if ( Option == None )
		return false;

	L = Option.lbl_Options.ActualLeft();
	W = Option.ActualLeft() + Option.ActualWidth() - L;
	H = li_List.ItemCount() * Max(li_List.ItemHeight + li_List.interItemGutter, 1) + BORDER * 2;
	T = Option.ActualTop() + Option.ActualHeight() + 2;
	if ( T + H > PAGE_BOTTOM )
		T = Option.ActualTop() - H - 2;

	Place(img_Border, L, T, W, H);
	Place(img_Box, L + 1, T + 1, W - 2, H - 2);
	Place(lb_List, L + BORDER, T + BORDER, W - BORDER * 2, H - BORDER * 2);
	return false;
}

final function Place( GUIComponent Comp, float L, float T, float W, float H )
{
	Comp.WinLeft = Comp.RelativeLeft(L);
	Comp.WinTop = Comp.RelativeTop(T);
	Comp.WinWidth = Comp.RelativeWidth(W);
	Comp.WinHeight = Comp.RelativeHeight(H);
}

final function bool DrawItem( Canvas C, int Item, float X, float Y, float W, float H, bool bSelected )
{
	local eMenuState ItemState;

	ItemState = MSAT_Blurry;
	if ( bSelected )
	{
		ItemState = MSAT_Focused;
		C.Style = 5;	// STY_Alpha
		C.SetDrawColor(40, 150, 130, 255);
		C.SetPos(X, Y);
		C.DrawTileStretched(Material'T_UI_2.UI_Main_WhiteBlock', W, H);
	}
	li_List.ItemStyle.DrawText(C, ItemState, X, Y, W, H, TXTA_Center, li_List.GetItemAtIndex(Item));
	return true;
}

final function bool ListClick( GUIComponent Sender )
{
	if ( li_List.IsInClientBounds() )
		AClicked();
	return true;
}

// The list would take the accept button of a keyboard or controller for a click at the pointer.
final function bool ListXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	if ( Code == XC_A )
		return AClicked();

	return li_List.InternalOnXControllerEvent(Sender, Id, Code);
}

final function bool OutsideClick( GUIComponent Sender )
{
	return BClicked();
}

function bool AClicked()
{
	local RevivedDropdown Changed;
	local int NewIndex;

	Changed = Option;
	NewIndex = li_List.Index;
	Controller.CloseMenu(false);
	Changed.PlayAction(CS_Accept);
	if ( NewIndex != Changed.GetIndex() )
		Changed.SetIndex(NewIndex);
	return true;
}

function bool BClicked()
{
	PlayCancelSound();
	Controller.CloseMenu(true);
	return true;
}

function bool BackClicked()
{
	return BClicked();
}

function bool ValidXControl( byte Code )
{
	return Code == eXControllerCodes.XC_A || Code == eXControllerCodes.XC_B;
}

// Opens at once.
function BeginOpenAnimation();
function ResetCloseAnimation();

event bool ShouldFadeParent( out float FadePercentage )
{
	return false;
}

defaultproperties
{
	WinWidth=1.000000
	WinHeight=1.000000
	WinLeft=0.000000
	WinTop=0.000000
	OnPreDraw=PlaceList

	Begin Object Class=RevivedClickArea Name=OutsideArea
		WinWidth=1.000000
		WinHeight=1.000000
		WinLeft=0.000000
		WinTop=0.000000
		RenderWeight=0.1
		OnClick=OutsideClick
	End Object
	area_Outside=OutsideArea

	Begin Object Class=GUIImage Name=BorderImage
		Image=Material'T_UI_2.UI_Main_WhiteBlock'
		ImageRenderStyle=MSTY_Alpha
		ComponentColor=(R=40,G=150,B=130,A=255)
		ImageStyle=ISTY_Stretched
		BoundingType=SCALE_All
		ScalingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		RenderWeight=0.15
	End Object
	img_Border=BorderImage

	Begin Object Class=GUIImage Name=BoxImage
		Image=Material'T_UI_2.UI_Main_WhiteBlock'
		ImageRenderStyle=MSTY_Alpha
		ComponentColor=(R=0,G=20,B=18,A=245)
		ImageStyle=ISTY_Stretched
		BoundingType=SCALE_All
		ScalingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		RenderWeight=0.2
	End Object
	img_Box=BoxImage

	Begin Object Class=AvarisListBox Name=ValueListBox
		StyleName="NoBackground"
		BoundingType=SCALE_All
		ScalingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		RenderWeight=0.5
		TabOrder=0
	End Object
	lb_List=ValueListBox
}
