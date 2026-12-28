// What the scripts of UCElements and the native code have in common: classes with their members in the order of the
// scripts, events that the native code calls, and functions that the scripts call.
#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

#ifndef UCELEMENTS_API
	#define UCELEMENTS_API DLL_IMPORT
#endif

#ifndef NAMES_ONLY
#include "NativeBinding.h"
#define AUTOGENERATE_NAME(name)	extern UCELEMENTS_API FName UCELEMENTS_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#endif

AUTOGENERATE_NAME(Activate)
AUTOGENERATE_NAME(DeActivate)
AUTOGENERATE_NAME(ScriptFinished)
AUTOGENERATE_NAME(TickAction)

#ifndef NAMES_ONLY

enum EDrawMethod
{
	DrawTile = 0,
	DrawStretched = 1,
	Draw_MAX = 2,
};

// Where the children of an element are drawn.
struct FElementFrame
{
	FLOAT	X, Y, Scale;
	FMatrix	Turn;			// All rotations from the root to here.
	FMatrix	Transform;		// What the canvas does with the corners of a picture.

	FElementFrame(FLOAT InX, FLOAT InY, FLOAT InScale)
	:	X(InX), Y(InY), Scale(InScale), Turn(FMatrix::Identity), Transform(FMatrix::Identity)
	{}
};

class UCELEMENTS_API UCanvasElement : public UObject
{
public:
	BYTE	DrawMethod;
	FName	ElementName GCC_PACK(4), InitialColorName;
	FColor	DrawColor;
	class UMaterial*	Image;
	FLOAT	DrawX, DrawY, DrawW, DrawH, ScaleX, ScaleW, ScaleY, ScaleH, DrawU, DrawUL, DrawV, DrawVL, DrawScale,
		DrawAlpha, AnchorX, AnchorY;
	FRotator	Rotation;
	INT	InitRotation, SafeZoneOffsetX, SafeZoneOffsetY;
	TArrayNoInit<class UCanvasElement*>	ChildElements;
	class UCanvasElement*	ParentElement;
	class AActor*	Owner;
	class AHUD*	ElementHUD;
	BITFIELD	bHidden:1 GCC_PACK(4), bUseParentDrawColor:1, bUseParentDrawSize:1, bUseRotation:1,
		bUseImageDimensions:1, bSpecialDraw:1;
	DECLARE_FUNCTION(execRenderElement);
	DECLARE_CLASS(UCanvasElement, UObject, 0, UCElements)
	void RenderElement(UCanvas* Canvas, Script::Optional<FLOAT> X, Script::Optional<FLOAT> Y, Script::Optional<FLOAT> Scale);
	virtual void Render(UCanvas* Canvas, const FElementFrame& Parent);

protected:
	FLOAT GetLeft(const FElementFrame& Parent, FLOAT Offset = 0.f) const	{ return (DrawX + Offset) * ScaleX + SafeZoneOffsetX + Parent.X; }
	FLOAT GetTop(const FElementFrame& Parent, FLOAT Offset = 0.f) const		{ return (DrawY + Offset) * ScaleY + SafeZoneOffsetY + Parent.Y; }

private:
	FElementFrame Place(const FElementFrame& Parent) const;
	void FitToImage();
	void DrawImage(UCanvas* Canvas, FElementFrame& Frame) const;
};

struct UCELEMENTS_API FActionScript
{
	FName	ScriptName;
	TArrayNoInit<class UElementAction*>	Actions;
};

class UCELEMENTS_API UElement_Root : public UCanvasElement
{
public:
	BITFIELD	bDebugScripts:1 GCC_PACK(4), bPropagateInitialAlpha:1;
	FLOAT	DebugSpeed GCC_PACK(4);
	TArrayNoInit<FActionScript>	Scripts;
	INT	ActiveScriptIdx;
	TArrayNoInit<FName>	QueuedScripts;
	DECLARE_FUNCTION(execTickScript);
	DECLARE_FUNCTION(execStartScript);
	DECLARE_FUNCTION(execScriptIsActive);
	void eventScriptFinished(FName ScriptName)
	{ Script::Event<void, FName>(this, UCELEMENTS_ScriptFinished, ScriptName); }
	DECLARE_CLASS(UElement_Root, UCanvasElement, 0, UCElements)
	UBOOL ScriptIsActive();
	void StartScript(FName ScriptName, Script::Optional<UBOOL> Override, Script::Optional<UBOOL> SkipDeactivate);
	void TickScript(FLOAT DeltaTime, Script::Optional<INT> Script);

private:
	void Run(INT Script);
	void Abort(UBOOL Notify);
	void SlowDown(UElementAction* Action, INT Script, INT Original);
};

class UCELEMENTS_API UElement_Text : public UCanvasElement
{
public:
	FStringNoInit	Text;
	class UFont*	Font;
	FLOAT	TextScale, TextOffsetX, TextOffsetY;
	DECLARE_CLASS(UElement_Text, UCanvasElement, 0, UCElements)
	virtual void Render(UCanvas* Canvas, const FElementFrame& Parent);
};

class UCELEMENTS_API UElement_WeaponIcon_AmmoBar : public UCanvasElement
{
public:
	BITFIELD	bCheckMinAmmo:1 GCC_PACK(4);
	class AWeapon*	Weapon GCC_PACK(4);
	DECLARE_CLASS(UElement_WeaponIcon_AmmoBar, UCanvasElement, 0, UCElements)
	virtual void Render(UCanvas* Canvas, const FElementFrame& Parent);
};

class UCELEMENTS_API UElementAction : public UObject
{
public:
	TArrayNoInit<FName>	ElementNames;
	TArrayNoInit<class UCanvasElement*>	Elements;
	FLOAT	InitDelay, Duration, ActiveTime;
	class UElementAction*	PendingAction;
	BITFIELD	bStarted:1 GCC_PACK(4), bFinished:1, bTransient:1, bActive:1, bDelayActions:1, bDebugActions:1;
	void eventTickAction(FLOAT DeltaTime)
	{ Script::Event<void, FLOAT>(this, UCELEMENTS_TickAction, DeltaTime); }
	void eventDeActivate()
	{ Script::Event<void>(this, UCELEMENTS_DeActivate); }
	void eventActivate()
	{ Script::Event<void>(this, UCELEMENTS_Activate); }
	DECLARE_CLASS(UElementAction, UObject, 0, UCElements)
	NO_DEFAULT_CONSTRUCTOR(UElementAction)
};

#endif

AUTOGENERATE_FUNCTION(UCanvasElement, -1, execRenderElement)
AUTOGENERATE_FUNCTION(UElement_Root, -1, execTickScript)
AUTOGENERATE_FUNCTION(UElement_Root, -1, execStartScript)
AUTOGENERATE_FUNCTION(UElement_Root, -1, execScriptIsActive)

#ifndef NAMES_ONLY
#undef AUTOGENERATE_NAME
#undef AUTOGENERATE_FUNCTION
#endif

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif
