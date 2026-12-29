//==============================================================================
// An option that offers its values in a list below it. Left and right work as on
// the other options.
//==============================================================================
class RevivedDropdown extends moTextOption;

var automated GUIImage	img_Down;

event InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);

	// The arrow down stands for the list, whatever is selected.
	img_Prev.OnPreRender = HideArrow;
	img_Next.OnPreRender = HideArrow;
}

event Free()
{
	Super.Free();

	if ( img_Down != None )
	{
		img_Down.Free();
		SafeDelete(img_Down);
		img_Down = None;
	}
}

final function bool HideArrow( Canvas C, GUIComponent Sender )
{
	Sender.bVisible = false;
	return true;
}

final function bool PlaceArrow( Canvas C, GUIComponent Sender )
{
	Sender.bVisible = bVisible && (MenuState == MSAT_Focused || bNeverFocus);
	Sender.WinLeft = Sender.RelativeLeft(ActualLeft() + ActualWidth() - Sender.ActualWidth() - InnerPadding * 2);
	Sender.WinTop = Sender.RelativeTop(ActualTop() + (ActualHeight() - Sender.ActualHeight()) * 0.5);
	return false;
}

final function bool DropdownXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	if ( Code == XC_A )
	{
		OpenList();
		return true;
	}

	return InternalOnXControllerEvent(Sender, Id, Code);
}

final function OpenList()
{
	if ( Items.Length == 0 || !Controller.OpenMenu("UCRevivedPatch.RevivedDropdownList") )
		return;

	PlayAction(CS_Accept);
	RevivedDropdownList(Controller.ActivePage).ShowOption(Self);
}

defaultproperties
{
	OnXControllerEvent=DropdownXControllerEvent

	Begin Object Class=GUIImage Name=DownArrowImage
		Image=Material'T_UI_2.UI_Main_DownArrow'
		ImageStyle=ISTY_Scaled
		ImageRenderStyle=MSTY_Alpha
		OnPreRender=PlaceArrow
		OnDraw=SwallowDraw
		WinWidth=12
		WinHeight=12
		WinLeft=150
		WinTop=3
		BoundingType=SCALE_All
		ScalingType=SCALE_None
		RenderWeight=5.2
		bConvertBoundX=false
		bConvertBoundY=false
		bConvertScaleY=false
		bConvertScaleX=false
	End Object
	img_Down=DownArrowImage
}
