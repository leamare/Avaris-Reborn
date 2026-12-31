// UScriptGUI.h of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT
// License) was used as closest reference implementation.

// What the scripts of GUI and the native code have in common: classes with their members in the order of the
// scripts, events that the native code calls, and functions that the scripts call.
// tools/script_header.py writes the declarations. Only what follows DECLARE_CLASS in a class is written by hand.
#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

#ifndef GUI_API
	#define GUI_API DLL_IMPORT
#endif

#ifndef NAMES_ONLY
#include "NativeBinding.h"
#define AUTOGENERATE_NAME(name)	extern GUI_API FName GUI_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#endif

AUTOGENERATE_NAME(AlignThumb)
AUTOGENERATE_NAME(AssignControllerMask)
AUTOGENERATE_NAME(CanAcceptFocus)
AUTOGENERATE_NAME(CanAcceptInput)
AUTOGENERATE_NAME(ClearAnimationLoop)
AUTOGENERATE_NAME(ClearDeleteStack)
AUTOGENERATE_NAME(CompareItem)
AUTOGENERATE_NAME(EndAnimation)
AUTOGENERATE_NAME(GetFocusedControl)
AUTOGENERATE_NAME(GetMenuInputMode)
AUTOGENERATE_NAME(GetOwnerPage)
AUTOGENERATE_NAME(GetSortString)
AUTOGENERATE_NAME(GetViewport)
AUTOGENERATE_NAME(GetXBoxCharacter)
AUTOGENERATE_NAME(InitComponent)
AUTOGENERATE_NAME(InitializeColumns)
AUTOGENERATE_NAME(IsFocused)
AUTOGENERATE_NAME(ItemCount)
AUTOGENERATE_NAME(KillAnimation)
AUTOGENERATE_NAME(MenuStateChange)
AUTOGENERATE_NAME(MoveFocused)
AUTOGENERATE_NAME(NextControl)
AUTOGENERATE_NAME(NextPage)
AUTOGENERATE_NAME(NotifyOnlineStateChanged)
AUTOGENERATE_NAME(OnArrival)
AUTOGENERATE_NAME(OnCanClose)
AUTOGENERATE_NAME(OnClick)
AUTOGENERATE_NAME(OnDblClick)
AUTOGENERATE_NAME(OnDraw)
AUTOGENERATE_NAME(OnDrawItem)
AUTOGENERATE_NAME(OnDrawText)
AUTOGENERATE_NAME(OnHitTest)
AUTOGENERATE_NAME(OnInvalidate)
AUTOGENERATE_NAME(OnKeyEvent)
AUTOGENERATE_NAME(OnKeyType)
AUTOGENERATE_NAME(OnMousePressed)
AUTOGENERATE_NAME(OnNeedRawKeyPress)
AUTOGENERATE_NAME(OnPreDraw)
AUTOGENERATE_NAME(OnPreRender)
AUTOGENERATE_NAME(OnRawXController)
AUTOGENERATE_NAME(OnRender)
AUTOGENERATE_NAME(OnSortChanged)
AUTOGENERATE_NAME(OnXControllerEvent)
AUTOGENERATE_NAME(PlayAction)
AUTOGENERATE_NAME(PrevControl)
AUTOGENERATE_NAME(PrevPage)
AUTOGENERATE_NAME(Pulse)
AUTOGENERATE_NAME(PulseB)
AUTOGENERATE_NAME(RemoveMenu)
AUTOGENERATE_NAME(ReplaceSpecificMenu)
AUTOGENERATE_NAME(RestoreTravelMenus)
AUTOGENERATE_NAME(SetFocus)
AUTOGENERATE_NAME(SetIndex)
AUTOGENERATE_NAME(SetTopItem)
AUTOGENERATE_NAME(SetVisibility)
AUTOGENERATE_NAME(ShouldFadeParent)
AUTOGENERATE_NAME(Timer)
AUTOGENERATE_NAME(layoutChanged)

#ifndef NAMES_ONLY

enum eXControllerCodes
{
	XC_Up = 0,
	XC_Down = 1,
	XC_Left = 2,
	XC_Right = 3,
	XC_A = 4,
	XC_B = 5,
	XC_X = 6,
	XC_Y = 7,
	XC_Black = 8,
	XC_White = 9,
	XC_LeftTrigger = 10,
	XC_RightTrigger = 11,
	XC_PadUp = 12,
	XC_PadDown = 13,
	XC_PadLeft = 14,
	XC_PadRight = 15,
	XC_Start = 16,
	XC_Back = 17,
	XC_LeftThumb = 18,
	XC_RightThumb = 19,
	XC_AltUp = 20,
	XC_AltDown = 21,
	XC_AltLeft = 22,
	XC_AltRight = 23,
	XC_MAX = 24,
};
enum ePageAlign
{
	PGA_None = 0,
	PGA_Client = 1,
	PGA_Left = 2,
	PGA_Right = 3,
	PGA_Top = 4,
	PGA_Bottom = 5,
	PGA_MAX = 6,
};
enum EIconAlignment
{
	ICA_UpperLeft = 0,
	ICA_UpperRight = 1,
	ICA_LowerLeft = 2,
	ICA_LowerRight = 3,
	ICA_Center = 4,
	ICA_MAX = 5,
};
enum eIconPosition
{
	ICP_Normal = 0,
	ICP_Scaled = 1,
	ICP_Stretched = 2,
	ICP_Bound = 3,
	ICP_Aligned = 4,
	ICP_MAX = 5,
};
enum EMenuRenderStyle
{
	MSTY_None = 0,
	MSTY_Normal = 1,
	MSTY_Masked = 2,
	MSTY_Translucent = 3,
	MSTY_Modulated = 4,
	MSTY_Alpha = 5,
	MSTY_Additive = 6,
	MSTY_Subtractive = 7,
	MSTY_Particle = 8,
	MSTY_AlphaZ = 9,
	MSTY_MAX = 10,
};
enum eEditMask
{
	EDM_None = 0,
	EDM_Alpha = 1,
	EDM_Numeric = 2,
	EDM_MAX = 3,
};
enum eImgAlign
{
	IMGA_TopLeft = 0,
	IMGA_Center = 1,
	IMGA_BottomRight = 2,
	IMGA_MAX = 3,
};
enum eImgStyle
{
	ISTY_Normal = 0,
	ISTY_Stretched = 1,
	ISTY_Scaled = 2,
	ISTY_Bound = 3,
	ISTY_Justified = 4,
	ISTY_MAX = 5,
};
enum eTextCase
{
	TXTC_None = 0,
	TXTC_Upper = 1,
	TXTC_Lower = 2,
	TXTC_MAX = 3,
};
enum eTextAlign
{
	TXTA_Left = 0,
	TXTA_Center = 1,
	TXTA_Right = 2,
	TXTA_MAX = 3,
};
enum eMenuState
{
	MSAT_Blurry = 0,
	MSAT_Watched = 1,
	MSAT_Focused = 2,
	MSAT_Pressed = 3,
	MSAT_Disabled = 4,
	MSAT_MAX = 5,
};
struct GUI_API FMutatorRecord
{
	FStringNoInit	ClassName, FriendlyName, Description;
	TArrayNoInit<FString>	Groups;
	BITFIELD	bAffectsLoadout:1 GCC_PACK(4), bTeamGamesOnly:1;
	INT	UnlockIndex GCC_PACK(4);
};

struct GUI_API FMultiColumnSortData
{
	FStringNoInit	SortString;
	INT	SortItem;
};

struct GUI_API FMultiColumnHeaderData
{
	FStringNoInit	Text;
	FLOAT	Percentage;
	BYTE	Alignment;
};

class GUI_API UGUI : public UObject
{
public:
	class UGUIController*	Controller;
	DECLARE_FUNCTION(execAllObjectProperties);
	DECLARE_CLASS(UGUI, UObject, 0, GUI)
	NO_DEFAULT_CONSTRUCTOR(UGUI)
};

enum EInviteNotification
{
	INVITE_Clear = 0,
	INVITE_Friend = 1,
	INVITE_Game = 2,
	INVITE_MAX = 3,
};
enum EMenuInputMode
{
	MIM_Bound = 0,
	MIM_NonBlocking = 1,
	MIM_Cooperative = 2,
	MIM_Unbound = 3,
	MIM_Simultaneous = 4,
	MIM_MAX = 5,
};
enum EClickSound
{
	CS_None = 0,
	CS_Click = 1,
	CS_Edit = 2,
	CS_Modify = 3,
	CS_KeyType = 4,
	CS_Accept = 5,
	CS_Cancel = 6,
	CS_Focus = 7,
	CS_Error = 8,
	CS_Save = 9,
	CS_MAX = 10,
};
enum ELoopType
{
	ANIMATIONLOOP_None = 0,
	ANIMATIONLOOP_Continuous = 1,
	ANIMATIONLOOP_Bounce = 2,
	ANIMATIONLOOP_MAX = 3,
};
enum EAnimationType
{
	ANIMATION_Position = 0,
	ANIMATION_Dimension = 1,
	ANIMATION_Color = 2,
	ANIMATION_MAX = 3,
};
enum ERelativeScaleType
{
	SCALE_None = 0,
	SCALE_X = 1,
	SCALE_Y = 2,
	SCALE_All = 3,
	SCALE_MAX = 4,
};
struct GUI_API FColorRecord
{
	FColor	targetColor;
	FLOAT	Time, Multiplier;
};

class GUI_API UGUIComponent : public UGUI
{
public:
	class UGUIPage*	PageOwner;
	class UGUIComponent*	MenuOwner;
	class UGUIComponent*	FocusInstead;
	TArrayNoInit<class UGUIComponent*>	FriendlyComponentList, layoutChangeListeners;
	BYTE	MenuState;
	class UGUIComponent*	LastFocusedControl[2] GCC_PACK(4);
	class UGUIStyles*	Style;
	class UGUIComponent*	LinkOverrides[4];
	class UGUIComponent*	Links[4];
	BITFIELD	bDebugFocus:1 GCC_PACK(4), bDebugHint:1, bDebugState:1, bDebugSound:1, bDebugAnimation:1,
		bAnimating:1, bChangingState:1, bAllowStandalone:1, bAcceptsInput:1, bCaptureMouse:1, bCaptureTabs:1,
		bFocusOnWatch:1, bHasFocus:1, bMouseOverSound:1, bNeverFocus:1, bRepeatClick:1, bRequireReleaseClick:1,
		bTabStop:1, bVisible:1, bPositioned:1, bRendered:1, bOverrideStyle:1, bPendingFocus:1, bTimerRepeat:1,
		bConvertBoundX:1, bConvertBoundY:1, bConvertScaleX:1, bConvertScaleY:1;
	INT	MouseCursorIndex GCC_PACK(4), TabOrder;
	FLOAT	RenderWeight;
	INT	Tag, FocusMutex;
	BYTE	OnClickSound, BoundingType, ScalingType, LoopAnimation[3];
	FStringNoInit	StyleName GCC_PACK(4), Hint, ExtendedHint;
	FColor	ComponentColor;
	TArrayNoInit<FVector>	MotionFrame, echoMotionFrame, SizeFrame, echoSizeFrame;
	TArrayNoInit<FColorRecord>	ColorFrame, echoColorFrame;
	FLOAT	AnimationDebugMultiplier, WinTop, WinLeft, WinWidth, WinHeight, Bounds[4], ClientBounds[4];
	INT	TimerIndex;
	FLOAT	TimerCountdown, TimerInterval, SaveX, SaveY;
	FColor	SaveColor;
	class UFont*	SaveFont;
	INT	SavedCanvasStateDepth;
	BYTE	SaveStyle, ControllerMask;
	FScriptDelegate	__OnPreRender__Delegate GCC_PACK(4), __OnPreDraw__Delegate, __OnDraw__Delegate,
		__OnRender__Delegate, __OnActivate__Delegate, __OnDeActivate__Delegate, __OnWatch__Delegate,
		__OnPress__Delegate, __OnDisable__Delegate, __OnHitTest__Delegate, __OnMessage__Delegate,
		__OnHide__Delegate, __OnShow__Delegate, __OnInvalidate__Delegate, __OnClick__Delegate,
		__OnDblClick__Delegate, __OnRightClick__Delegate, __OnMousePressed__Delegate, __OnMouseRelease__Delegate,
		__OnChange__Delegate, __OnKeyType__Delegate, __OnKeyEvent__Delegate, __OnCapturedMouseMove__Delegate,
		__OnRawXController__Delegate, __OnXControllerEvent__Delegate, __notifyLayoutChange__Delegate,
		__OnArrival__Delegate, __OnEndAnimation__Delegate, __GetHoverControl__Delegate;
	DECLARE_FUNCTION(execSpecialHit);
	DECLARE_FUNCTION(execGetMenuPath);
	DECLARE_FUNCTION(execKillTimer);
	DECLARE_FUNCTION(execSetTimer);
	DECLARE_FUNCTION(execClientXControllerEvent);
	DECLARE_FUNCTION(execNeedsRender);
	DECLARE_FUNCTION(execAllInnerObjects);
	DECLARE_FUNCTION(execGetReferencedObjects);
	DECLARE_FUNCTION(execSafeDelete);
	DECLARE_FUNCTION(execRelativeHeight);
	DECLARE_FUNCTION(execRelativeWidth);
	DECLARE_FUNCTION(execRelativeTop);
	DECLARE_FUNCTION(execRelativeLeft);
	DECLARE_FUNCTION(execActualTop);
	DECLARE_FUNCTION(execActualLeft);
	DECLARE_FUNCTION(execActualHeight);
	DECLARE_FUNCTION(execActualWidth);
	void eventClearAnimationLoop(INT TypeMask)
	{ Script::Event<void, INT>(this, GUI_ClearAnimationLoop, TypeMask); }
	void eventKillAnimation(INT TypeMask, BITFIELD bForceArrival)
	{ Script::Event<void, INT, BITFIELD>(this, GUI_KillAnimation, TypeMask, bForceArrival); }
	void eventPulseB(BYTE R, BYTE G, BYTE B, BYTE A, FLOAT Time, BITFIELD bDontFlag, FLOAT Delay)
	{ Script::Event<void, BYTE, BYTE, BYTE, BYTE, FLOAT, BITFIELD, FLOAT>(this, GUI_PulseB, R, G, B, A, Time, bDontFlag, Delay); }
	void eventPulse(FColor newColor, FLOAT Time, BITFIELD bDontFlag, FLOAT Delay)
	{ Script::Event<void, FColor, FLOAT, BITFIELD, FLOAT>(this, GUI_Pulse, newColor, Time, bDontFlag, Delay); }
	void eventEndAnimation(class UGUIComponent* Animating, BYTE Type)
	{ Script::Event<void, class UGUIComponent*, BYTE>(this, GUI_EndAnimation, Animating, Type); }
	BITFIELD eventPrevPage()
	{ return Script::Event<BITFIELD>(this, GUI_PrevPage); }
	BITFIELD eventNextPage()
	{ return Script::Event<BITFIELD>(this, GUI_NextPage); }
	BITFIELD eventPrevControl(class UGUIComponent* Sender)
	{ return Script::Event<BITFIELD, class UGUIComponent*>(this, GUI_PrevControl, Sender); }
	BITFIELD eventNextControl(class UGUIComponent* Sender)
	{ return Script::Event<BITFIELD, class UGUIComponent*>(this, GUI_NextControl, Sender); }
	void eventPlayAction(BYTE SoundType)
	{ Script::Event<void, BYTE>(this, GUI_PlayAction, SoundType); }
	BITFIELD eventCanAcceptInput()
	{ return Script::Event<BITFIELD>(this, GUI_CanAcceptInput); }
	BITFIELD eventCanAcceptFocus(BITFIELD bNoRecurse)
	{ return Script::Event<BITFIELD, BITFIELD>(this, GUI_CanAcceptFocus, bNoRecurse); }
	class UGUIComponent* eventGetFocusedControl()
	{ return Script::Event<class UGUIComponent*>(this, GUI_GetFocusedControl); }
	void eventSetFocus(class UGUIComponent* Sender)
	{ Script::Event<void, class UGUIComponent*>(this, GUI_SetFocus, Sender); }
	void eventMenuStateChange(BYTE Newstate)
	{ Script::Event<void, BYTE>(this, GUI_MenuStateChange, Newstate); }
	class UGUIPage* eventGetOwnerPage()
	{ return Script::Event<class UGUIPage*>(this, GUI_GetOwnerPage); }
	void eventlayoutChanged(class UCanvas* C)
	{ Script::Event<void, class UCanvas*>(this, GUI_layoutChanged, C); }
	void eventSetVisibility(BITFIELD bIsVisible)
	{ Script::Event<void, BITFIELD>(this, GUI_SetVisibility, bIsVisible); }
	void eventTimer()
	{ Script::Event<void>(this, GUI_Timer); }
	void eventInitComponent(class UGUIController* MyController, class UGUIComponent* MyOwner)
	{ Script::Event<void, class UGUIController*, class UGUIComponent*>(this, GUI_InitComponent, MyController, MyOwner); }
	void delegateOnArrival(class UGUIComponent* Sender, BYTE Type)
	{ Script::Delegate<void, class UGUIComponent*, BYTE>(this, GUI_OnArrival, __OnArrival__Delegate, Sender, Type); }
	BITFIELD delegateOnXControllerEvent(class UGUIComponent* Sender, BYTE Id, BYTE iCode)
	{ return Script::Delegate<BITFIELD, class UGUIComponent*, BYTE, BYTE>(this, GUI_OnXControllerEvent, __OnXControllerEvent__Delegate, Sender, Id, iCode); }
	BITFIELD delegateOnRawXController(class UGUIComponent* Sender, BYTE Id, BYTE& Key, BYTE& State, FLOAT& Axis)
	{ return Script::Delegate<BITFIELD, class UGUIComponent*, BYTE, BYTE&, BYTE&, FLOAT&>(this, GUI_OnRawXController, __OnRawXController__Delegate, Sender, Id, Key, State, Axis); }
	BITFIELD delegateOnKeyEvent(BYTE& Key, BYTE& State, FLOAT delta)
	{ return Script::Delegate<BITFIELD, BYTE&, BYTE&, FLOAT>(this, GUI_OnKeyEvent, __OnKeyEvent__Delegate, Key, State, delta); }
	BITFIELD delegateOnKeyType(BYTE& Key, const FString& Unicode)
	{ return Script::Delegate<BITFIELD, BYTE&, FString>(this, GUI_OnKeyType, __OnKeyType__Delegate, Key, Unicode); }
	void delegateOnMousePressed(class UGUIComponent* Sender, BITFIELD bRepeat)
	{ Script::Delegate<void, class UGUIComponent*, BITFIELD>(this, GUI_OnMousePressed, __OnMousePressed__Delegate, Sender, bRepeat); }
	BITFIELD delegateOnDblClick(class UGUIComponent* Sender)
	{ return Script::Delegate<BITFIELD, class UGUIComponent*>(this, GUI_OnDblClick, __OnDblClick__Delegate, Sender); }
	BITFIELD delegateOnClick(class UGUIComponent* Sender)
	{ return Script::Delegate<BITFIELD, class UGUIComponent*>(this, GUI_OnClick, __OnClick__Delegate, Sender); }
	void delegateOnInvalidate(class UGUIComponent* Sender)
	{ Script::Delegate<void, class UGUIComponent*>(this, GUI_OnInvalidate, __OnInvalidate__Delegate, Sender); }
	void delegateOnHitTest(FLOAT MouseX, FLOAT MouseY)
	{ Script::Delegate<void, FLOAT, FLOAT>(this, GUI_OnHitTest, __OnHitTest__Delegate, MouseX, MouseY); }
	void delegateOnRender(class UCanvas* C)
	{ Script::Delegate<void, class UCanvas*>(this, GUI_OnRender, __OnRender__Delegate, C); }
	BITFIELD delegateOnDraw(class UCanvas* Canvas)
	{ return Script::Delegate<BITFIELD, class UCanvas*>(this, GUI_OnDraw, __OnDraw__Delegate, Canvas); }
	BITFIELD delegateOnPreDraw(class UCanvas* Canvas)
	{ return Script::Delegate<BITFIELD, class UCanvas*>(this, GUI_OnPreDraw, __OnPreDraw__Delegate, Canvas); }
	BITFIELD delegateOnPreRender(class UCanvas* C, class UGUIComponent* Sender)
	{ return Script::Delegate<BITFIELD, class UCanvas*, class UGUIComponent*>(this, GUI_OnPreRender, __OnPreRender__Delegate, C, Sender); }
	DECLARE_CLASS(UGUIComponent, UGUI, CLASS_Config, GUI)

	// Where the component is and how large, worked out from what the scripts set (Area) or as it was when it was laid
	// out (Frame). Interior is the frame without the border of the style.
	FArea Area() const;
	FArea Frame() const						{ return FArea(Bounds); }
	FArea Interior() const					{ return FArea(ClientBounds); }
	UBOOL WithinBounds(FLOAT X, FLOAT Y) const;

	// A number that stands for a place or a size, by default that of the component itself: in the scripts numbers
	// below 2 are shares of the owner or the screen. The other direction makes such a share of a number of units.
	FLOAT ActualLeft(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	FLOAT ActualTop(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	FLOAT ActualWidth(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	FLOAT ActualHeight(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	FLOAT RelativeLeft(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	FLOAT RelativeTop(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	FLOAT RelativeWidth(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	FLOAT RelativeHeight(Script::Optional<FLOAT> Value = Script::Optional<FLOAT>()) const;
	void SetDims(FLOAT Width, FLOAT Height, FLOAT Left, FLOAT Top);

	// One frame: every component is prepared, then every component is rendered. Both call the delegates of the scripts
	// around Layout and Paint, which are what the kinds of components differ in.
	void Prepare(UCanvas* Canvas, UBOOL bIsPage = 0);
	void Render(UCanvas* Canvas);
	virtual void Layout(UCanvas* Canvas);
	virtual void Paint(UCanvas* Canvas);
	virtual void UpdateBounds(UBOOL bPropagate = 0);
	virtual UBOOL NeedsRender(UBOOL bPropagate = 0) const;

	// Input. The functions return whether the component has dealt with it.
	virtual UBOOL HitTest(INT X, INT Y);
	virtual UGUIComponent* UnderCursor(FLOAT X, FLOAT Y);
	virtual UBOOL MousePressed(UBOOL IsRepeat);
	virtual UBOOL MouseReleased();
	virtual UBOOL NativeKeyType(BYTE& Key, TCHAR Character);
	virtual UBOOL NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta);
	virtual UBOOL ClientXControllerEvent(BYTE Id, BYTE Code);
	UBOOL RawXController(BYTE Id, BYTE& Key, BYTE& State, FLOAT Axis);
	virtual void Invalidate(UGUIComponent* Sender);
	virtual UBOOL SpecialHit(UBOOL bForce);

	void SetTimer(FLOAT Interval, UBOOL bRepeat);
	void KillTimer();
	FString GetMenuPath() const;
	void GetReferencedObjects(TArray<UObject*>& Objects);
	void SafeDelete(UObject* Object);

	// Without a controller, or outside of a page, a component can neither be seen nor used.
	UBOOL IsUsable() const;
	// Whether the script of a component is of a class or extends it. For classes without native code.
	UBOOL IsKindOf(const TCHAR* ClassName) const;

protected:
	// The color that replaces those of the style, if any.
	FColor* OwnColor()						{ return bOverrideStyle || ColorFrame.Num() > 0 ? &ComponentColor : NULL; }
	UFont* StyleFont() const;

private:
	struct FAxis
	{
		FLOAT Origin, Extent;
		UBOOL bShares;
		FLOAT Actual(FLOAT Value) const		{ return Origin + (bShares && Abs(Value) < 2.f ? Value * Extent : Value); }
		FLOAT Relative(FLOAT Value) const	{ Value -= Origin; return bShares && Extent ? Value / Extent : Value; }
	};
	FAxis PlaceAxis(UBOOL bVertical) const;
	FAxis SizeAxis(UBOOL bVertical) const;
	void Animate(FLOAT DeltaSeconds);
	template<class T, class TMove, class TArrive> void AdvanceQueue(EAnimationType Type, TArray<T>& Queue, TArray<T>& Echo, FLOAT T::*Rest, FLOAT DeltaSeconds, TMove Move, TArrive Arrive);
};

class GUI_API UGUIButton : public UGUIComponent
{
public:
	FStringNoInit	Caption;
	class UMaterial*	Graphic;
	BYTE	Position, Alignment;
	BITFIELD	bClientBound:1 GCC_PACK(4), bAllowStart:1;
	FScriptDelegate	__OnPressStart__Delegate GCC_PACK(4);
	DECLARE_CLASS(UGUIButton, UGUIComponent, CLASS_Config, GUI)

	void Paint(UCanvas* Canvas);

protected:
	void PaintGraphic(UCanvas* Canvas, const FArea& Place);
};

class GUI_API UGUICheckBoxButton : public UGUIButton
{
public:
	BITFIELD	bChecked:1 GCC_PACK(4);
	DECLARE_CLASS(UGUICheckBoxButton, UGUIButton, CLASS_Config, GUI)

	void Paint(UCanvas* Canvas);
};

class GUI_API UGUIEditBox : public UGUIButton
{
public:
	FStringNoInit	TextStr, AllowedCharSet;
	BITFIELD	bMaskText:1 GCC_PACK(4), bIntOnly:1, bFloatOnly:1, bIncludeSign:1, bConvertSpaces:1;
	INT	MaxWidth GCC_PACK(4);
	BYTE	TextCase;
	INT	BorderOffsets[4] GCC_PACK(4);
	BITFIELD	bReadOnly:1 GCC_PACK(4);
	INT	CaretPos GCC_PACK(4), FirstVis, LastSizeX, LastCaret, LastLength;
	BITFIELD	bAllSelected:1 GCC_PACK(4);
	BYTE	LastKey GCC_PACK(4);
	FLOAT	DelayTime GCC_PACK(4);
	FName	InsertedCharacterSound, DeletedCharacterSound;
	DECLARE_CLASS(UGUIEditBox, UGUIButton, CLASS_Config, GUI)

	void Paint(UCanvas* Canvas);
};

class GUI_API UGUIVertGripButton : public UGUIButton
{
public:
	DECLARE_CLASS(UGUIVertGripButton, UGUIButton, CLASS_Config, GUI)
	NO_DEFAULT_CONSTRUCTOR(UGUIVertGripButton)
};

class GUI_API UGUIVertScrollButton : public UGUIButton
{
public:
	BITFIELD	UpButton:1 GCC_PACK(4);
	class UMaterial*	upDown[2] GCC_PACK(4);
	DECLARE_CLASS(UGUIVertScrollButton, UGUIButton, CLASS_Config, GUI)
	NO_DEFAULT_CONSTRUCTOR(UGUIVertScrollButton)
};

class GUI_API UGUIImage : public UGUIComponent
{
public:
	class UMaterial*	Image;
	BYTE	ImageStyle, ImageRenderStyle, ImageAlign;
	INT	U GCC_PACK(4), V, UL, VL;
	BITFIELD	bSkippedDraw:1 GCC_PACK(4), bReset:1;
	DECLARE_CLASS(UGUIImage, UGUIComponent, CLASS_Config, GUI)

	void Layout(UCanvas* Canvas);
	void Paint(UCanvas* Canvas);
};

class GUI_API UGUILabel : public UGUIComponent
{
public:
	FStringNoInit	Caption;
	BYTE	TextAlign, TextStyle;
	FStringNoInit	TextFont GCC_PACK(4);
	BITFIELD	bTransparent:1 GCC_PACK(4), bMultiLine:1, bAutoSizeHorz:1, bAutoSizeVert:1;
	FRange	AutoVertRange GCC_PACK(4), AutoHorzRange;
	FLOAT	AutoSizePadding[4], ScaleX, ScaleY;
	FColor	BackColor;
	class UGUIFont*	ActualTextFont;
	TArrayNoInit<FString>	CaptionLines;
	DECLARE_CLASS(UGUILabel, UGUIComponent, CLASS_Config, GUI)

	void Layout(UCanvas* Canvas);
	void Paint(UCanvas* Canvas);

private:
	UFont* LabelFont();
	void Break(UCanvas* Canvas, UFont* Font, FLOAT Width, TCHAR LineEnd);
};

class GUI_API UGUIListBase : public UGUIComponent
{
public:
	FStringNoInit	ItemStyleName;
	class UGUIStyles*	ItemStyle;
	INT	Top, Index, ItemsPerPage, ItemHeight, ItemWidth, interItemGutter, ItemPadding;
	BITFIELD	bHotTrack:1 GCC_PACK(4), bVisibleWhenEmpty:1, bLocked:1, bUseStart:1, bSorted:1, bShowAllItems:1;
	class UGUIScrollBarBase*	MyScrollBar GCC_PACK(4);
	TArrayNoInit<FGUIListElem>	Elements;
	BYTE	TextAlign;
	FScriptDelegate	__CompareItem__Delegate GCC_PACK(4), __OnDrawItem__Delegate, __OnAdjustTop__Delegate;
	DECLARE_FUNCTION(execSortList);
	void eventSetTopItem(INT item, BITFIELD bForce)
	{ Script::Event<void, INT, BITFIELD>(this, GUI_SetTopItem, item, bForce); }
	INT eventSetIndex(INT NewIndex, BITFIELD bForce)
	{ return Script::Event<INT, INT, BITFIELD>(this, GUI_SetIndex, NewIndex, bForce); }
	INT eventItemCount()
	{ return Script::Event<INT>(this, GUI_ItemCount); }
	BITFIELD delegateOnDrawItem(class UCanvas* Canvas, INT item, FLOAT X, FLOAT Y, FLOAT W, FLOAT H, BITFIELD bSelected)
	{ return Script::Delegate<BITFIELD, class UCanvas*, INT, FLOAT, FLOAT, FLOAT, FLOAT, BITFIELD>(this, GUI_OnDrawItem, __OnDrawItem__Delegate, Canvas, item, X, Y, W, H, bSelected); }
	INT delegateCompareItem(FGUIListElem ElemA, FGUIListElem ElemB)
	{ return Script::Delegate<INT, FGUIListElem, FGUIListElem>(this, GUI_CompareItem, __CompareItem__Delegate, ElemA, ElemB); }
	DECLARE_CLASS(UGUIListBase, UGUIComponent, CLASS_Config, GUI)

	void SortList();

	void Layout(UCanvas* Canvas);
	void Paint(UCanvas* Canvas);
	virtual void PaintItem(UCanvas* Canvas, INT Item, const FArea& Place);

protected:
	// What differs between a list from the top to the bottom and one from the left to the right.
	virtual UBOOL IsVertical() const		{ return 1; }
	virtual INT MeasureItem(UCanvas* Canvas)	{ return 0; }

private:
	INT ItemAt(FLOAT Pointer, FLOAT Start) const;
	void PaintHover(UCanvas* Canvas, INT Item, const FArea& Place, UBOOL bSelected);
};

class GUI_API UGUIHorzList : public UGUIListBase
{
public:
	BITFIELD	bCenterVisibleElements:1 GCC_PACK(4), bExpandToFill:1;
	DECLARE_CLASS(UGUIHorzList, UGUIListBase, CLASS_Config, GUI)

protected:
	UBOOL IsVertical() const				{ return 0; }
	INT MeasureItem(UCanvas* Canvas);
};

class GUI_API UGUIVertList : public UGUIListBase
{
public:
	DECLARE_CLASS(UGUIVertList, UGUIListBase, CLASS_Config, GUI)

	UBOOL MousePressed(UBOOL IsRepeat);

protected:
	INT MeasureItem(UCanvas* Canvas);
};

class GUI_API UGUIMultiColumnList : public UGUIVertList
{
public:
	TArrayNoInit<FMultiColumnSortData>	SortData;
	TArrayNoInit<INT>	InvSortData;
	TArrayNoInit<FMultiColumnHeaderData>	Columns;
	TArrayNoInit<FLOAT>	ColumnWidths;
	FLOAT	CellSpacing;
	INT	SortColumn;
	BITFIELD	bNeedsSorting:1 GCC_PACK(4), bSortDescending:1, bExpandLastColumn:1, bInitialised:1;
	FScriptDelegate	__OnColumnSized__Delegate GCC_PACK(4), __GetSortString__Delegate;
	DECLARE_FUNCTION(execSortList);
	DECLARE_FUNCTION(execRemovedItem);
	DECLARE_FUNCTION(execUpdatedItem);
	DECLARE_FUNCTION(execAddedItem);
	DECLARE_FUNCTION(execChangeSortOrder);
	DECLARE_FUNCTION(execGetListIndex);
	void eventInitializeColumns(class UCanvas* C)
	{ Script::Event<void, class UCanvas*>(this, GUI_InitializeColumns, C); }
	void eventOnSortChanged()
	{ Script::Event<void>(this, GUI_OnSortChanged); }
	FString delegateGetSortString(INT YourArrayIndex)
	{ return Script::Delegate<FString, INT>(this, GUI_GetSortString, __GetSortString__Delegate, YourArrayIndex); }
	DECLARE_CLASS(UGUIMultiColumnList, UGUIVertList, CLASS_Config, GUI)

	INT GetListIndex(INT YourArrayIndex) const;
	void ChangeSortOrder();
	void AddedItem(Script::Optional<INT> YourArrayIndex);
	void UpdatedItem(INT YourArrayIndex);
	void RemovedItem(INT YourArrayIndex);
	void SortList();

private:
	FString SortKey(INT Item);
};

enum eScrollState
{
	STS_None = 0,
	STS_Initial = 1,
	STS_Char = 2,
	STS_EOL = 3,
	STS_Repeat = 4,
	STS_MAX = 5,
};

class GUI_API UGUIScrollText : public UGUIVertList
{
public:
	BYTE	ScrollState GCC_PACK(4);
	FStringNoInit	Content GCC_PACK(4), Separator;
	INT	VisibleLines, VisibleChars, oldWidth, MaxHistory;
	FStringNoInit	NewText, ClickedString;
	BITFIELD	bAlwaysFocused:1 GCC_PACK(4), bNewContent:1, bStopped:1, bRepeat:1, bNoTeletype:1, bClickText:1;
	FLOAT	InitialDelay GCC_PACK(4), CharDelay, EOLDelay, RepeatDelay;
	FScriptDelegate	__OnEndOfLine__Delegate;
	DECLARE_FUNCTION(execGetWordUnderCursor);
	DECLARE_CLASS(UGUIScrollText, UGUIVertList, CLASS_Config, GUI)

	FString GetWordUnderCursor();

	void Layout(UCanvas* Canvas);
	void Paint(UCanvas* Canvas);
	void PaintItem(UCanvas* Canvas, INT Item, const FArea& Place);

private:
	void Append(const TArray<FString>& Lines);
	void ForgetOldLines();
};

class GUI_API UGUIMultiColumnListHeader : public UGUIComponent
{
public:
	class UGUIMultiColumnList*	MyList;
	INT	SizingCol, ClickingCol;
	DECLARE_CLASS(UGUIMultiColumnListHeader, UGUIComponent, CLASS_Config, GUI)

	void Layout(UCanvas* Canvas);
	void Paint(UCanvas* Canvas);
	UBOOL MousePressed(UBOOL IsRepeat);
	UBOOL MouseReleased();
};

class GUI_API UGUIMultiComponent : public UGUIComponent
{
public:
	TArrayNoInit<class UGUIComponent*>	Controls, Components;
	class UGUIComponent*	FocusedControl[2];
	INT	AnimationCount;
	BITFIELD	PropagateVisibility:1 GCC_PACK(4), bPropagateState:1, bPopFocusedControl:1;
	FScriptDelegate	__OnCreateControl__Delegate GCC_PACK(4);
	DECLARE_FUNCTION(execInitializeControls);
	BITFIELD eventIsFocused(class UGUIComponent* TestComponent)
	{ return Script::Event<BITFIELD, class UGUIComponent*>(this, GUI_IsFocused, TestComponent); }
	DECLARE_CLASS(UGUIMultiComponent, UGUIComponent, CLASS_Config, GUI)

	void InitializeControls();

	void Layout(UCanvas* Canvas);
	void Paint(UCanvas* Canvas);
	void UpdateBounds(UBOOL bPropagate = 0);
	UBOOL NeedsRender(UBOOL bPropagate = 0) const;

	UBOOL HitTest(INT X, INT Y);
	UGUIComponent* UnderCursor(FLOAT X, FLOAT Y);
	UBOOL MousePressed(UBOOL IsRepeat);
	UBOOL MouseReleased();
	UBOOL NativeKeyType(BYTE& Key, TCHAR Character);
	UBOOL NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta);
	UBOOL ClientXControllerEvent(BYTE Id, BYTE Code);
	void Invalidate(UGUIComponent* Sender);
	UBOOL SpecialHit(UBOOL bForce);

protected:
	virtual void LayoutControls(UCanvas* Canvas);
	void PaintControls(UCanvas* Canvas);
	void PrepareControl(UCanvas* Canvas, UGUIComponent* Control);
	// Negative for a control that need not be drawn, positive if this is so for all that follow as well.
	virtual INT OutOfView(const UGUIComponent* Control) const	{ return 0; }

private:
	template<class F> UGUIComponent* Ask(F Question);
};

class GUI_API UGUIListBoxBase : public UGUIMultiComponent
{
public:
	class UGUIScrollBarBase*	MyScrollBar;
	class UGUIListBase*	MyList;
	BITFIELD	bVisibleWhenEmpty:1 GCC_PACK(4), bUseStart:1, bHideScrollBar:1;
	FStringNoInit	ItemStyleName GCC_PACK(4);
	DECLARE_CLASS(UGUIListBoxBase, UGUIMultiComponent, CLASS_Config, GUI)

protected:
	void LayoutControls(UCanvas* Canvas);
	void ShowParts(INT Count);
	FLOAT HeightOfAll(INT Count) const;
};

class GUI_API UGUIListBox : public UGUIListBoxBase
{
public:
	class UGUIListBase*	List;
	DECLARE_CLASS(UGUIListBox, UGUIListBoxBase, CLASS_Config, GUI)
	NO_DEFAULT_CONSTRUCTOR(UGUIListBox)
};

class GUI_API UGUIMultiColumnListBox : public UGUIListBoxBase
{
public:
	class UGUIMultiColumnListHeader*	Header;
	BITFIELD	bDisplayHeader:1 GCC_PACK(4);
	class UGUIMultiColumnList*	List GCC_PACK(4);
	FStringNoInit	DefaultListClass;
	TArrayNoInit<FMultiColumnHeaderData>	Columns;
	INT	SortColumn;
	BITFIELD	bExpandLastColumn:1 GCC_PACK(4);
	DECLARE_CLASS(UGUIMultiColumnListBox, UGUIListBoxBase, CLASS_Config, GUI)

protected:
	void LayoutControls(UCanvas* Canvas);
};

class GUI_API UGUIScrollTextBox : public UGUIListBoxBase
{
public:
	class UGUIScrollText*	MyScrollText;
	BITFIELD	bRepeat:1 GCC_PACK(4), bNoTeletype:1, bStripColors:1;
	FLOAT	InitialDelay GCC_PACK(4), CharDelay, EOLDelay, RepeatDelay;
	BYTE	TextAlign;
	BITFIELD	bAlwaysFocused:1 GCC_PACK(4);
	DECLARE_CLASS(UGUIScrollTextBox, UGUIListBoxBase, CLASS_Config, GUI)
	NO_DEFAULT_CONSTRUCTOR(UGUIScrollTextBox)
};

class GUI_API UGUIMenuOption : public UGUIMultiComponent
{
public:
	class UGUILabel*	MyLabel;
	class UGUIComponent*	MyComponent;
	FStringNoInit	Caption, ComponentClassName, LabelStyleName, LabelFont;
	FColor	LabelColor;
	FLOAT	CaptionWidth, ComponentWidth;
	BITFIELD	bFlipped:1 GCC_PACK(4), bSquare:1, bVerticalLayout:1, bIgnoreChange:1, bValueReadOnly:1;
	BYTE	LabelJustification GCC_PACK(4), ComponentJustification, VertLabelJustification;
	DECLARE_FUNCTION(execDraw);
	DECLARE_FUNCTION(execPreDraw);
	DECLARE_CLASS(UGUIMenuOption, UGUIMultiComponent, CLASS_Config, GUI)

	void PreDraw(UCanvas* Canvas);
	void Draw(UCanvas* Canvas);
	void Paint(UCanvas* Canvas);

protected:
	void LayoutControls(UCanvas* Canvas);

private:
	void PlaceBelow(const FArea& Place);
	void PlaceBeside(const FArea& Place);
};

class GUI_API UGUIPanel : public UGUIMultiComponent
{
public:
	BITFIELD	bBindSubcomponentsToPanel:1 GCC_PACK(4);
	class UMaterial*	Background GCC_PACK(4);
	FColor	BackgroundColor;
	BYTE	BackgroundStyle, BackgroundRStyle;
	DECLARE_FUNCTION(execRender);
	DECLARE_CLASS(UGUIPanel, UGUIMultiComponent, CLASS_Config, GUI)

	void Paint(UCanvas* Canvas);
};

class GUI_API UGUIPage : public UGUIPanel
{
public:
	BITFIELD	bAlwaysRender:1 GCC_PACK(4), bRenderWorld:1, bKillLevelRender:1, bPauseIfPossible:1,
		bPersistent:1, bAllowedAsLast:1, bKillsAttract:1, bAllowTravel:1, bRestorable:1, bRequiresLive:1,
		bRequiresNetwork:1, bPendingGameInvite:1, bPendingFriendInvite:1;
	class UGUIPage*	ParentPage GCC_PACK(4);
	FName	OpenSound, CloseSound;
	TArrayNoInit<class UGUIComponent*>	Timers;
	INT	InviteIconX, InviteIconY, InviteIconW, InviteIconH, ActiveViewportIndex;
	BYTE	PriorityIndex, IgnoredRepeatKey;
	class UGUIImage*	Backdrop GCC_PACK(4);
	class UGUIImage*	SafeZone;
	FScriptDelegate	__OnOpen__Delegate, __OnReopen__Delegate, __OnCanClose__Delegate, __OnClose__Delegate,
		__GetMenuInputMode__Delegate, __OnRestore__Delegate, __NotifyAddViewport__Delegate,
		__NotifyRemoveViewport__Delegate;
	void eventAssignControllerMask()
	{ Script::Event<void>(this, GUI_AssignControllerMask); }
	BITFIELD eventShouldFadeParent(FLOAT& FadePercentage)
	{ return Script::Event<BITFIELD, FLOAT&>(this, GUI_ShouldFadeParent, FadePercentage); }
	BYTE delegateGetMenuInputMode()
	{ return Script::Delegate<BYTE>(this, GUI_GetMenuInputMode, __GetMenuInputMode__Delegate); }
	BITFIELD delegateOnCanClose(class UGUIPage* Menu, BITFIELD bCancelled)
	{ return Script::Delegate<BITFIELD, class UGUIPage*, BITFIELD>(this, GUI_OnCanClose, __OnCanClose__Delegate, Menu, bCancelled); }
	DECLARE_CLASS(UGUIPage, UGUIPanel, CLASS_Config, GUI)

	void UpdateTimers(FLOAT DeltaSeconds);

	UBOOL MousePressed(UBOOL IsRepeat);
	UBOOL MouseReleased();
	UBOOL NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta);
	UBOOL ClientXControllerEvent(BYTE Id, BYTE Code);
};

class GUI_API UGUIScrollFrame : public UGUIPanel
{
public:
	DECLARE_CLASS(UGUIScrollFrame, UGUIPanel, CLASS_Config, GUI)

protected:
	INT OutOfView(const UGUIComponent* Control) const;
};

class GUI_API UGUIScrollingPanel : public UGUIPanel
{
public:
	class UGUIScrollFrame*	pnl_Frame;
	class UGUIVertScrollZone*	zone_Scroll;
	class UGUIVertScrollButton*	btn_Up;
	class UGUIVertScrollButton*	btn_Down;
	class UGUIVertGripButton*	btn_Grip;
	TArrayNoInit<class UGUIPanel*>	Panels;
	FLOAT	PanelSpacing, AnimationSeconds, ScrollWidth, ButtonHeight, StepPixels, StepCount, ButtonOffsetX,
		ButtonOffsetY;
	BITFIELD	bStepByPanelCount:1 GCC_PACK(4), bUpdateLayout:1, bScrollbarVisible:1;
	DECLARE_CLASS(UGUIScrollingPanel, UGUIPanel, CLASS_Config, GUI)

	void Paint(UCanvas* Canvas);
};

class GUI_API UGUIScrollBarBase : public UGUIMultiComponent
{
public:
	class UGUIListBase*	MyList;
	void eventAlignThumb()
	{ Script::Event<void>(this, GUI_AlignThumb); }
	DECLARE_CLASS(UGUIScrollBarBase, UGUIMultiComponent, CLASS_Config, GUI)
	NO_DEFAULT_CONSTRUCTOR(UGUIScrollBarBase)
};

class GUI_API UGUIVertScrollBar : public UGUIScrollBarBase
{
public:
	class UGUIVertScrollZone*	MyScrollZone;
	class UGUIVertScrollButton*	MyUpButton;
	class UGUIVertScrollButton*	MyDownButton;
	class UGUIVertGripButton*	MyGripButton;
	FLOAT	GripTop, GripHeight, GrabOffset;
	DECLARE_CLASS(UGUIVertScrollBar, UGUIScrollBarBase, CLASS_Config, GUI)

protected:
	void LayoutControls(UCanvas* Canvas);
};

class GUI_API UGUIVertScrollZone : public UGUIComponent
{
public:
	FScriptDelegate	__OnScrollZoneClick__Delegate;
	DECLARE_CLASS(UGUIVertScrollZone, UGUIComponent, CLASS_Config, GUI)

	void Paint(UCanvas* Canvas);
};

class GUI_API UGUIFont : public UGUI
{
public:
	FStringNoInit	KeyName;
	BITFIELD	bFixedSize:1 GCC_PACK(4);
	TArrayNoInit<FString>	FontArrayNames GCC_PACK(4);
	TArrayNoInit<class UFont*>	FontArrayFonts;
	DECLARE_FUNCTION(execGetFont);
	DECLARE_CLASS(UGUIFont, UGUI, 0, GUI)
	NO_DEFAULT_CONSTRUCTOR(UGUIFont)

	UFont* GetFont(INT XRes);
};

class GUI_API UGUIStyles : public UGUI
{
public:
	FStringNoInit	KeyName;
	BYTE	RStyles[5];
	class UMaterial*	Images[5] GCC_PACK(4);
	BYTE	ImgStyle[5];
	FColor	FontColors[5] GCC_PACK(4), ImgColors[5];
	class UGUIFont*	Fonts[5];
	INT	BorderOffsets[4];
	FStringNoInit	FontNames[5];
	BITFIELD	bRegistered:1 GCC_PACK(4);
	FScriptDelegate	__OnDraw__Delegate GCC_PACK(4), __OnDrawText__Delegate;
	DECLARE_FUNCTION(execTextSize);
	DECLARE_FUNCTION(execDrawText);
	DECLARE_FUNCTION(execDraw);
	BITFIELD delegateOnDrawText(class UCanvas* Canvas, BYTE MenuState, FLOAT left, FLOAT top, FLOAT width, FLOAT height, BYTE Align, const FString& Text)
	{ return Script::Delegate<BITFIELD, class UCanvas*, BYTE, FLOAT, FLOAT, FLOAT, FLOAT, BYTE, FString>(this, GUI_OnDrawText, __OnDrawText__Delegate, Canvas, MenuState, left, top, width, height, Align, Text); }
	BITFIELD delegateOnDraw(class UCanvas* Canvas, BYTE MenuState, FLOAT left, FLOAT top, FLOAT width, FLOAT height)
	{ return Script::Delegate<BITFIELD, class UCanvas*, BYTE, FLOAT, FLOAT, FLOAT, FLOAT>(this, GUI_OnDraw, __OnDraw__Delegate, Canvas, MenuState, left, top, width, height); }
	DECLARE_CLASS(UGUIStyles, UGUI, 0, GUI)

	void Draw(UCanvas* Canvas, BYTE MenuState, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	void DrawText(UCanvas* Canvas, BYTE MenuState, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height, BYTE Align, FString Text, Script::Optional<FColor> OverrideColor);
	void TextSize(UCanvas* Canvas, BYTE MenuState, FString Text, FLOAT& Width, FLOAT& Height, Script::Optional<FLOAT> ScaleX, Script::Optional<FLOAT> ScaleY);

	void PaintBox(UCanvas* Canvas, BYTE MenuState, const FArea& Place, const FColor* OwnColor = NULL);
	void PaintBoxFading(UCanvas* Canvas, BYTE MenuState, const FArea& Place, const UObject* Owner, INT Part, const FColor* OwnColor = NULL);
	void PaintImage(UCanvas* Canvas, BYTE MenuState, const FArea& Place, UMaterial* Image, const FColor* OwnColor = NULL);
	void PaintText(UCanvas* Canvas, BYTE MenuState, const FArea& Place, BYTE Align, const TCHAR* Text, const FColor* OwnColor = NULL);
	void Measure(UCanvas* Canvas, BYTE MenuState, const TCHAR* Text, FLOAT& Width, FLOAT& Height, FLOAT ScaleX = 1.f, FLOAT ScaleY = 1.f);
	// NULL if the style has no font for this state.
	UFont* FontOf(BYTE MenuState, INT ScreenWidth) const;
	FArea WithoutBorder(const FArea& Place) const;
};

struct GUI_API FDesignModeHint
{
	FStringNoInit	Key, Description;
};

struct GUI_API FOpenMenuParameters
{
	FString	MenuClassName, Param1, Param2;
};

struct GUI_API FRestoreMenuItem
{
	FOpenMenuParameters	Params;
	BYTE	GamepadID;
};

struct GUI_API FCloseMenuItem
{
	class UGUIPage*	Menu;
	FOpenMenuParameters	ReplaceParams;
	BITFIELD	bCancelled:1 GCC_PACK(4);
};

struct GUI_API FbeaconInformation
{
	FString	GameTypeName, ServerName, MapName, MaplistName, CurrentPlayers, MaxPlayers, UniqueAddress,
		Mutators, Purity, PlayerNames;
	BITFIELD	bAllowsHandicap:1 GCC_PACK(4);
	BYTE	AveragePlayerSkill GCC_PACK(4);
};

class GUI_API UGUIController : public UBaseGUIController
{
public:
	BYTE	RepeatKey[4] GCC_PACK(4), ControllerMask, ControllerId;
	BITFIELD	bIgnoreNextRelease:1 GCC_PACK(4), bModAuthor:1, bDesignMode:1, bDrawFullPaths:1,
		bDrawActualValues:1, bInteractiveMode:1, bHighlightCurrent:1, ShiftPressed:1, AltPressed:1, CtrlPressed:1,
		bPendingLevelChange:1, bCurMenuInitialized:1, bEmulatedJoypad:1, bJoyMouse:1, bHideMouseCursor:1,
		bForceMouseCheck:1, bIgnoreUntilPress:1, bDebugController:1, bLaddersLocked:1, bUnlockCharacters:1,
		bUnlockRaiden:1, bIgnoreTeaser:1, bShowAllMuts:1, bPendingServerTravel:1, bAttractEnabled:1,
		bDebugViewports:1, bOverlayDisabled:1, bStartMenuShown:1, bWarnedPlayerOne:1, bWarnedPlayerTwo:1,
		bGameWasPaused:1;
	TArrayNoInit<FMutatorRecord>	Mutators GCC_PACK(4);
	TArrayNoInit<FRestoreMenuItem>	RestoreMenus, TravelMenus;
	TArrayNoInit<FCloseMenuItem>	CloseQueue;
	TArrayNoInit<FDesignModeHint>	DesignModeHints;
	TArrayNoInit<class UGUIPage*>	MenuStack;
	class UGUIPage*	ActivePage;
	TArrayNoInit<class UGUIFont*>	FontStack;
	TArrayNoInit<class UGUIStyles*>	StyleStack;
	TArrayNoInit<FString>	StyleNames;
	TArrayNoInit<class UMaterial*>	MouseCursors;
	TArrayNoInit<FVector>	MouseCursorOffset;
	TArrayNoInit<class UGUIPage*>	PersistentStack, DeleteStack;
	TArrayNoInit<FString>	XBoxButtonChars;
	FLOAT	MouseX, MouseY, LastMouseX, LastMouseY, DblClickWindow, LastClickTime;
	INT	ResX, ResY, LastClickX, LastClickY;
	FLOAT	IdleSeconds, MaxIdleSeconds, RestartSeconds, ButtonRepeatDelay, RepeatTime[4], CursorFade,
		OverlayFadePercent;
	INT	CursorStep, LastSelectedGameIdx;
	FStringNoInit	LastSelectedMaplistName;
	FLOAT	FastCursorFade;
	INT	FastCursorStep, Designer;
	class UGUIComponent*	FocusedControl[2];
	class UGUIComponent*	ActiveControl;
	class UGUIComponent*	TopControl;
	class UGUIComponent*	MoveControl;
	FStringNoInit	GameResolution;
	FLOAT	MenuMouseSens;
	FName	AcceptSound, CancelSound, ErrorSound, FocusSound, ModifySound, KeyTypeSound, ClickSound, EditSound,
		SaveSound;
	TArrayNoInit<FString>	AutoLoad;
	FLOAT	RenderDelta, LastRenderTime, JoyDeadZone;
	FCachedLadderData	LiveLadderData[17];
	FCachedRungData	LiveRungData[17];
	class UGameStartInfo*	gameStart;
	class UCharacterInformation*	CharacterInfo;
	class UXboxLiveInterface*	LiveInterface;
	class UMaterial*	WhiteBorder;
	class UMaterial*	GameInviteIcon;
	class UMaterial*	FriendInviteIcon;
	TArrayNoInit<class UViewport*>	ChildViewports;
	class UViewport*	ActiveChildViewport;
	FStringNoInit	Indent;
	FScriptDelegate	__OnNeedRawKeyPress__Delegate, __OnQuerySummaryComplete__Delegate,
		__OnQueryDetailComplete__Delegate;
	DECLARE_FUNCTION(execDeleteCorruptedContent);
	DECLARE_FUNCTION(execHasCorruptedContent);
	DECLARE_FUNCTION(execSortMutatorList);
	DECLARE_FUNCTION(execKeyDown);
	DECLARE_FUNCTION(execClearCloseQueue);
	DECLARE_FUNCTION(execMouseEmulation);
	DECLARE_FUNCTION(execGetMapList);
	DECLARE_FUNCTION(execResetInput);
	DECLARE_FUNCTION(execSetMoveControl);
	DECLARE_FUNCTION(execResetDesigner);
	DECLARE_FUNCTION(execGetMainMenuClass);
	DECLARE_FUNCTION(execGetCurrentRes);
	DECLARE_FUNCTION(execGetStyle);
	DECLARE_FUNCTION(execGetMenuFont);
	DECLARE_FUNCTION(execPassAlongKeystroke);
	DECLARE_FUNCTION(execResetSplitScreen);
	DECLARE_FUNCTION(execFindViewportIndex);
	DECLARE_FUNCTION(execFindControllerPortIndex);
	void eventRestoreTravelMenus()
	{ Script::Event<void>(this, GUI_RestoreTravelMenus); }
	class UGUIComponent* eventGetFocusedControl()
	{ return Script::Event<class UGUIComponent*>(this, GUI_GetFocusedControl); }
	void eventNotifyOnlineStateChanged(BYTE OnlineState)
	{ Script::Event<void, BYTE>(this, GUI_NotifyOnlineStateChanged, OnlineState); }
	void eventMoveFocused(class UGUIComponent* C, INT bmLeft, INT bmTop, INT bmWidth, INT bmHeight, FLOAT ClipX, FLOAT ClipY, FLOAT Val)
	{ Script::Event<void, class UGUIComponent*, INT, INT, INT, INT, FLOAT, FLOAT, FLOAT>(this, GUI_MoveFocused, C, bmLeft, bmTop, bmWidth, bmHeight, ClipX, ClipY, Val); }
	void eventClearDeleteStack()
	{ Script::Event<void>(this, GUI_ClearDeleteStack); }
	class UGUIPage* eventReplaceSpecificMenu(class UGUIPage* OldMenu, const FString& NewMenuClassName, BITFIELD bCancelled, const FString& Param1, const FString& Param2)
	{ return Script::Event<class UGUIPage*, class UGUIPage*, FString, BITFIELD, FString, FString>(this, GUI_ReplaceSpecificMenu, OldMenu, NewMenuClassName, bCancelled, Param1, Param2); }
	BITFIELD eventRemoveMenu(class UGUIPage* Menu, BITFIELD bCancelled, BITFIELD bForce)
	{ return Script::Event<BITFIELD, class UGUIPage*, BITFIELD, BITFIELD>(this, GUI_RemoveMenu, Menu, bCancelled, bForce); }
	FString eventGetXBoxCharacter(BYTE Code)
	{ return Script::Event<FString, BYTE>(this, GUI_GetXBoxCharacter, Code); }
	BITFIELD delegateOnNeedRawKeyPress(BYTE NewKey)
	{ return Script::Delegate<BITFIELD, BYTE>(this, GUI_OnNeedRawKeyPress, __OnNeedRawKeyPress__Delegate, NewKey); }
	class UPlayer* eventGetViewport(INT Index)
	{ return Script::Event<class UPlayer*, INT>(this, GUI_GetViewport, Index); }
	DECLARE_CLASS(UGUIController, UBaseGUIController, CLASS_Config, GUI)

	// Functions of the scripts.
	INT FindControllerPortIndex(BYTE ControllerPortId);
	INT FindViewportIndex(UPlayer* Viewport, UBOOL bRequireValid);
	UBOOL ResetSplitScreen();
	void PassAlongKeystroke(BYTE Key, BYTE State, FLOAT Delta);
	UGUIFont* GetMenuFont(FString FontName);
	UGUIStyles* GetStyle(FString StyleName);
	FString GetCurrentRes();
	FString GetMainMenuClass();
	void ResetDesigner();
	void SetMoveControl(UGUIComponent* Control);
	void ResetInput();
	void GetMapList(FString Prefix, UGUIListBase* List);
	void MouseEmulation(UBOOL bOn);
	void ClearCloseQueue(UBOOL bForce = 0);
	UBOOL KeyDown(UViewport* Viewport, BYTE Key);
	void SortMutatorList();
	UBOOL HasCorruptedContent();
	void DeleteCorruptedContent();

	// UInteraction interface.
	UBOOL NativeKeyType(BYTE& Key, TCHAR Character);
	UBOOL NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta);
	void NativeTick(FLOAT DeltaSeconds);
	void NativePreRender(UCanvas* Canvas);
	void NativePostRender(UCanvas* Canvas);

	UBOOL PointerHasMoved() const			{ return MouseX != LastMouseX || MouseY != LastMouseY; }
	// Whether the player points at things with the mouse at present, instead of choosing them with keys.
	UBOOL IsPointing() const;
	// Gives a button of the controller to the pages. Returns whether one of them had a use for it.
	UBOOL Distribute(BYTE Code);

private:
	UViewport* Window() const				{ return Cast<UViewport>(ViewportOwner); }
	void DeleteClosedMenus();
	template<class F> UBOOL AskPages(F Question);

	// Keys.
	UBOOL Dispatch(UViewport* Viewport, BYTE& Key, BYTE& State, FLOAT Delta);
	void NoteModifiers(UViewport* Viewport);
	UBOOL MayControl(BYTE Id);
	UBOOL TurnIntoPress(BYTE Key, BYTE& State, UBOOL bMoved);
	UBOOL ControllerButton(BYTE Key, BYTE State, UBOOL bIsEnter);

	// The pointer.
	UBOOL IsPointerInside();
	void MovePointer(UViewport* Viewport, BYTE Key, FLOAT Delta);
	void TakePointerOfWindow(UViewport* Viewport);
	void FollowPointer(UCanvas* Canvas);
	void DrawPointer(UCanvas* Canvas);
	UBOOL MousePressed(UBOOL IsRepeat);
	UBOOL MouseReleased();
	UBOOL PressPrompt();
	UBOOL ReleaseValue(UGUIComponent* Control);
	void DrawPromptUnderPointer(UCanvas* Canvas);
	void FocusUnderPointer();

	// The tool of the developers for arranging menus.
	UBOOL DesignKey(BYTE Key, BYTE State, FLOAT Delta);
	UBOOL DesignKeyPressed(BYTE Key);
	UBOOL DesignKeyReleased(BYTE Key);
	UBOOL DesignPointer(BYTE Key, FLOAT Delta);
	void DrawDesigner(UCanvas* Canvas);
};

class GUI_API UProfilePreview : public UPlayerProfile
{
public:
	DECLARE_FUNCTION(execLoadProfileValues);
	DECLARE_CLASS(UProfilePreview, UPlayerProfile, CLASS_Config, GUI)
	NO_DEFAULT_CONSTRUCTOR(UProfilePreview)

	UBOOL LoadProfileValues(FString ProfileName);
};

class GUI_API UPropertyManagerBase : public UObject
{
public:
	class UGUIController*	Parent;
	DECLARE_CLASS(UPropertyManagerBase, UObject, 0, GUI)
};

class GUI_API UStatsManager : public UObject
{
public:
	DECLARE_FUNCTION(execBeginRungQuery);
	DECLARE_FUNCTION(execBeginLadderQuery);
	DECLARE_FUNCTION(execGetInstance);
	DECLARE_CLASS(UStatsManager, UObject, 0, GUI)

	static UStatsManager* GetInstance();
	void BeginLadderQuery(TArray<FName> RungNames, INT LadderIndex);
	void BeginRungQuery(FName RungName, INT LadderIndex);
};

class GUI_API UXboxLiveInterface : public UObject
{
public:
	TArrayNoInit<FbeaconInformation>	allBeacons;
	BITFIELD	bUseOptimatch:1 GCC_PACK(4);
	INT	GameTypeNdx GCC_PACK(4), MinPlayers, MaxPlayers, Dedicated, Purity, DesiredSkill;
	FScriptDelegate	__OnQueryCompletion__Delegate, __OnExtraInfoCompletion__Delegate;
	DECLARE_FUNCTION(execStartExtraInfoQuery);
	DECLARE_FUNCTION(execClearQueryResults);
	DECLARE_FUNCTION(execUpdateServerListInfo);
	DECLARE_FUNCTION(execGetHostAddr);
	DECLARE_FUNCTION(execGetExchangeKey);
	DECLARE_FUNCTION(execGetSessionID);
	DECLARE_FUNCTION(execGetNdx);
	DECLARE_CLASS(UXboxLiveInterface, UObject, CLASS_Transient, GUI)

	INT GetNdx(FString IP);
	FString GetSessionID(INT Index);
	FString GetExchangeKey(INT Index);
	FString GetHostAddr(INT Index);
	void UpdateServerListInfo(UBOOL bStartQuery);
	void ClearQueryResults();
	void StartExtraInfoQuery(FString SessionID);
};

#endif

AUTOGENERATE_FUNCTION(UGUI, 900, execAllObjectProperties)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execSpecialHit)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execGetMenuPath)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execKillTimer)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execSetTimer)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execClientXControllerEvent)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execNeedsRender)
AUTOGENERATE_FUNCTION(UGUIComponent, 901, execAllInnerObjects)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execGetReferencedObjects)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execSafeDelete)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execRelativeHeight)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execRelativeWidth)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execRelativeTop)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execRelativeLeft)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execActualTop)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execActualLeft)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execActualHeight)
AUTOGENERATE_FUNCTION(UGUIComponent, -1, execActualWidth)
AUTOGENERATE_FUNCTION(UGUIController, -1, execDeleteCorruptedContent)
AUTOGENERATE_FUNCTION(UGUIController, -1, execHasCorruptedContent)
AUTOGENERATE_FUNCTION(UGUIController, -1, execSortMutatorList)
AUTOGENERATE_FUNCTION(UGUIController, -1, execKeyDown)
AUTOGENERATE_FUNCTION(UGUIController, -1, execClearCloseQueue)
AUTOGENERATE_FUNCTION(UGUIController, -1, execMouseEmulation)
AUTOGENERATE_FUNCTION(UGUIController, -1, execGetMapList)
AUTOGENERATE_FUNCTION(UGUIController, -1, execResetInput)
AUTOGENERATE_FUNCTION(UGUIController, -1, execSetMoveControl)
AUTOGENERATE_FUNCTION(UGUIController, -1, execResetDesigner)
AUTOGENERATE_FUNCTION(UGUIController, -1, execGetMainMenuClass)
AUTOGENERATE_FUNCTION(UGUIController, -1, execGetCurrentRes)
AUTOGENERATE_FUNCTION(UGUIController, -1, execGetStyle)
AUTOGENERATE_FUNCTION(UGUIController, -1, execGetMenuFont)
AUTOGENERATE_FUNCTION(UGUIController, -1, execPassAlongKeystroke)
AUTOGENERATE_FUNCTION(UGUIController, -1, execResetSplitScreen)
AUTOGENERATE_FUNCTION(UGUIController, -1, execFindViewportIndex)
AUTOGENERATE_FUNCTION(UGUIController, -1, execFindControllerPortIndex)
AUTOGENERATE_FUNCTION(UGUIFont, -1, execGetFont)
AUTOGENERATE_FUNCTION(UGUIListBase, -1, execSortList)
AUTOGENERATE_FUNCTION(UGUIMenuOption, -1, execDraw)
AUTOGENERATE_FUNCTION(UGUIMenuOption, -1, execPreDraw)
AUTOGENERATE_FUNCTION(UGUIMultiColumnList, -1, execSortList)
AUTOGENERATE_FUNCTION(UGUIMultiColumnList, -1, execRemovedItem)
AUTOGENERATE_FUNCTION(UGUIMultiColumnList, -1, execUpdatedItem)
AUTOGENERATE_FUNCTION(UGUIMultiColumnList, -1, execAddedItem)
AUTOGENERATE_FUNCTION(UGUIMultiColumnList, -1, execChangeSortOrder)
AUTOGENERATE_FUNCTION(UGUIMultiColumnList, -1, execGetListIndex)
AUTOGENERATE_FUNCTION(UGUIMultiComponent, -1, execInitializeControls)
AUTOGENERATE_FUNCTION(UGUIPanel, -1, execRender)
AUTOGENERATE_FUNCTION(UGUIScrollText, -1, execGetWordUnderCursor)
AUTOGENERATE_FUNCTION(UGUIStyles, -1, execTextSize)
AUTOGENERATE_FUNCTION(UGUIStyles, -1, execDrawText)
AUTOGENERATE_FUNCTION(UGUIStyles, -1, execDraw)
AUTOGENERATE_FUNCTION(UProfilePreview, -1, execLoadProfileValues)
AUTOGENERATE_FUNCTION(UStatsManager, -1, execBeginRungQuery)
AUTOGENERATE_FUNCTION(UStatsManager, -1, execBeginLadderQuery)
AUTOGENERATE_FUNCTION(UStatsManager, -1, execGetInstance)
AUTOGENERATE_FUNCTION(UXboxLiveInterface, -1, execStartExtraInfoQuery)
AUTOGENERATE_FUNCTION(UXboxLiveInterface, -1, execClearQueryResults)
AUTOGENERATE_FUNCTION(UXboxLiveInterface, -1, execUpdateServerListInfo)
AUTOGENERATE_FUNCTION(UXboxLiveInterface, -1, execGetHostAddr)
AUTOGENERATE_FUNCTION(UXboxLiveInterface, -1, execGetExchangeKey)
AUTOGENERATE_FUNCTION(UXboxLiveInterface, -1, execGetSessionID)
AUTOGENERATE_FUNCTION(UXboxLiveInterface, -1, execGetNdx)

#ifndef NAMES_ONLY
#undef AUTOGENERATE_NAME
#undef AUTOGENERATE_FUNCTION
#endif

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif
