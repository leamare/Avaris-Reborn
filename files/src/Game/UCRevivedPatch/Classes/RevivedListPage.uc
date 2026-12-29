//==============================================================================
// Base of the pages that show one long list. It has the look of the original
// network browser.
//==============================================================================
class RevivedListPage extends UC2PageBase
	abstract;

var automated GUILabel	lbl_Caption;
var automated GUIPanel	pnl_Container;

var() GUIImage			img_Header, img_Background;
var() AvarisListBox		lb_List;
var() AvarisVertList	li_List;

var localized string	SubTitle, ListHint;
var() float				CaptionLeft, ContainerTop;	// Where the parts come to rest.

var int					ClickedItem;	// Row that was selected with a click, -1 if the selection moved since.

function InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);

	pnl_Container.WeightedInsertControl(img_Header, true);
	pnl_Container.WeightedInsertControl(img_Background, true);

	// Not in the default properties, which cannot hold an object two levels deep in another package.
	li_List = AvarisVertList(lb_List.List);
	li_List.ItemStyleName = "ServerListItem";
	li_List.interItemGutter = 3;
	pnl_Container.WeightedInsertControl(lb_List, true);

	li_List.OnClick = ListClick;
	li_List.OnXControllerEvent = ListXControllerEvent;
	li_List.OnChange = InternalListChange;
	li_List.OnDraw = DrawHeader;
	li_List.OnDrawItem = DrawItem;

	lbl_Caption.Caption = SubTitle;
	lb_List.Hint = ListHint;
}

event Free()
{
	img_Header = None;
	img_Background = None;
	lb_List = None;
	li_List = None;

	Super.Free();
}

function ListChange( GUIComponent Sender );
function DrawHeaderColumns( Canvas C, float X, float Y, float W, float H );
function DrawColumns( Canvas C, int Item, eMenuState ItemState, float X, float Y, float W, float H );

final function InternalListChange( GUIComponent Sender )
{
	ClickedItem = -1;
	ListChange(Sender);
}

// A click selects a row, another click on it accepts it. The list has already selected the row when
// the button went down. Its own click handler ignores the gaps and would select a row further below.
final function bool ListClick( GUIComponent Sender )
{
	local int Row;

	if ( !li_List.IsInClientBounds() || li_List.ItemsPerPage == 0 )
		return true;

	Row = li_List.Top + int(Controller.MouseY - li_List.ClientBounds[1]) / (li_List.ItemHeight + li_List.interItemGutter);
	if ( Row != li_List.Index )
		return true;

	if ( Row == ClickedItem )
		AClicked();
	else
		ClickedItem = Row;

	return true;
}

// The list would take the accept button of a keyboard or controller for a click at the pointer.
final function bool ListXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	if ( Code == XC_A )
		return AClicked();

	return li_List.InternalOnXControllerEvent(Sender, Id, Code);
}

final function DrawColumn( Canvas C, GUIStyles DrawStyle, eMenuState ItemState, out float X, float Y, float W, float H, string Text )
{
	DrawStyle.DrawText(C, ItemState, X, Y, W, H, TXTA_Left, Text);
	X += W;
}

final function bool DrawHeader( Canvas C )
{
	local float X, W, H;

	C.Font = lb_List.Style.Fonts[0].GetFont(Controller.ResX);
	C.StrLen("X", W, H);

	X = lb_List.ClientBounds[0] + li_List.ItemStyle.BorderOffsets[0];
	DrawHeaderColumns(C, X, lb_List.ActualTop() - (H + 1), lb_List.ClientBounds[2] - X, H);

	return false;
}

final function bool DrawItem( Canvas C, int Item, float X, float Y, float W, float H, bool bSelected )
{
	local GUIStyles DrawStyle;
	local eMenuState ItemState;

	DrawStyle = li_List.ItemStyle;
	ItemState = MSAT_Blurry;
	DrawStyle.Draw(C, ItemState, X, Y, W, H);

	Y += DrawStyle.BorderOffsets[1];
	H -= DrawStyle.BorderOffsets[1] + DrawStyle.BorderOffsets[3];
	if ( bSelected )
	{
		ItemState = MSAT_Focused;
		DrawStyle.Draw(C, ItemState, X + 2, Y, W - 4, H);
	}

	DrawColumns(C, Item, ItemState, X + DrawStyle.BorderOffsets[0], Y,
		W - DrawStyle.BorderOffsets[0] - DrawStyle.BorderOffsets[2], H);
	return true;
}

function bool BClicked()
{
	BeginCancelAnimation();
	return true;
}

function bool BackClicked()
{
	return BClicked();
}

// =====================================================================================================================
//  Animation
// =====================================================================================================================

function BeginOpenAnimation()
{
	pnl_Container.ComponentColor.A = 0;
	pnl_Container.bOverrideStyle = true;
	pnl_Container.WinTop = pnl_Container.RelativeTop(480);
	lbl_Caption.WinLeft = lbl_Caption.RelativeLeft(640);

	frm_Header.ResetOpenAnimation();
	ftr_ControlPanel.BeginOpenAnimation();
	SlideIn();
	pnl_Container.OnEndAnimation = OpenSlideComplete;
}

function BeginReopenAnimation()
{
	SlideIn();
	pnl_Container.OnEndAnimation = ReopenSlideComplete;
}

function BeginCloseAnimation()
{
	SlideOut();
	Super.BeginCloseAnimation();
}

function BeginCancelAnimation()
{
	PlayCancelSound();
	BeginCloseAnimation();
	frm_Header.OnEndAnimation = CancelComplete;
}

final function SlideIn()
{
	local color Shade;

	Shade = pnl_Container.ComponentColor;
	Shade.A = 255;
	pnl_Container.Pulse(Shade, SecondsPerFrame * 4);
	pnl_Container.Animate(pnl_Container.WinLeft, ContainerTop + 3, SecondsPerFrame * 9);
	pnl_Container.Animate(pnl_Container.WinLeft, ContainerTop, SecondsPerFrame * 4);
	lbl_Caption.Animate(CaptionLeft - 4, lbl_Caption.WinTop, SecondsPerFrame * 9);
	lbl_Caption.Animate(CaptionLeft, lbl_Caption.WinTop, SecondsPerFrame * 7);

	if ( bAnimating )
		bBlockingAnimation = true;
}

final function SlideOut()
{
	pnl_Container.Animate(pnl_Container.WinLeft, pnl_Container.RelativeTop(640), SecondsPerFrame * 4);
	lbl_Caption.Animate(lbl_Caption.RelativeLeft(640), lbl_Caption.WinTop, SecondsPerFrame * 4);
}

final function OpenSlideComplete( GUIComponent Sender, EAnimationType Type )
{
	if ( Type != ANIMATION_Position )
		return;
	Sender.OnEndAnimation = None;
	pnl_Container.bOverrideStyle = false;
	BeginTitleFadeIn();
}

final function ReopenSlideComplete( GUIComponent Sender, EAnimationType Type )
{
	if ( Type != ANIMATION_Position )
		return;
	Sender.OnEndAnimation = None;
	pnl_Container.bOverrideStyle = false;
	frm_Header.BeginReopenAnimation();
}

defaultproperties
{
	CaptionLeft=45
	ContainerTop=98
	ClickedItem=-1
	OnActivate=InternalOnActivate
	OnDeactivate=InternalOnDeactivate

	Begin Object Class=GUIPanel Name=ContainerPanel
		WinWidth=0.868750
		WinHeight=0.569271
		WinLeft=43
		WinTop=98
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		bPopFocusedControl=false
	End Object
	pnl_Container=ContainerPanel

	Begin Object Class=GUILabel Name=PageCaption
		WinWidth=0.400000
		WinHeight=0.054167
		WinLeft=45
		WinTop=73
		StyleName="Sui28pt_C8C8C8FF"
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
	End Object
	lbl_Caption=PageCaption

	Begin Object Class=GUIImage Name=ListHeaderImage
		WinWidth=0.868750
		WinHeight=0.077604
		WinLeft=0.000000
		WinTop=0.000000
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		Image=Material'T_UI_2.UI_Main_InfoTop'
		ImageRenderStyle=MSTY_Alpha
		ComponentColor=(R=0,G=0,B=0,A=255)
		ImageStyle=ISTY_Stretched
	End Object
	img_Header=ListHeaderImage

	Begin Object Class=GUIImage Name=ListBackgroundImage
		WinWidth=0.868750
		WinHeight=0.510417
		WinLeft=0.000000
		WinTop=28
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		Image=Material'T_UI_2.UI_Main_Box08'
		ImageRenderStyle=MSTY_Alpha
		ComponentColor=(R=0,G=0,B=0,A=255)
		ImageStyle=ISTY_Stretched
		RenderWeight=0.10001
	End Object
	img_Background=ListBackgroundImage

	Begin Object Class=AvarisListBox Name=PageListBox
		WinWidth=0.860937
		WinHeight=0.457813
		WinLeft=2.000000
		WinTop=29
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		StyleName="ServerList"
		bVisibleWhenEmpty=true
	End Object
	lb_List=PageListBox
}
