// Draws the parts of the head-up display and runs their animations.
#include "UCElements.h"

#define NATIVE_PACKAGE		UCElements
#define NATIVE_CLASSES		"UCElementsClasses.h"
#define NATIVE_NAME(name)	UCELEMENTS_##name
#include "NativePackage.h"

IMPLEMENT_CLASS(UCanvasElement);
IMPLEMENT_CLASS(UElement_Root);
IMPLEMENT_CLASS(UElementAction);
IMPLEMENT_CLASS(UElement_WeaponIcon_AmmoBar);
IMPLEMENT_CLASS(UElement_Text);

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

// The point that the tree which was drawn last turned around. A tree without a turned root goes on with it.
static FLOAT LastPivotX = 0.f, LastPivotY = 0.f;

// The trees of elements that are made for one side of the picture; in a wide window they are drawn at that side of it.
static INT GetSide(const UObject* Element)
{
	static const struct
	{
		const TCHAR*	Name;
		INT				Side;
	}
	Places[] =
	{
		{ TEXT("Element_WeaponSelector"),		HUD_Left },
		{ TEXT("Element_WeaponIcon_SideBar"),	HUD_Left },
		{ TEXT("Element_VoiceMenu"),			HUD_Left },
		{ TEXT("Element_WeaponMaster"),			HUD_Left },
		{ TEXT("Element_KillerList"),			HUD_Right },
	};
	for (const UClass* Class = Element->GetClass(); Class; Class = Class->GetSuperClass())
		for (const auto& Place : Places)
			if (!appStricmp(Class->GetName(), Place.Name))
				return Place.Side;
	return HUD_Middle;
}

void UCanvasElement::RenderElement(UCanvas* Canvas, Script::Optional<FLOAT> X, Script::Optional<FLOAT> Y, Script::Optional<FLOAT> Scale)
{
	if (!Canvas)
		return;
	const FHudSide Move(Canvas, GetSide(this));
	Render(Canvas, FElementFrame(X.Or(0.f), Y.Or(0.f), Scale.Or(1.f)));
}
SCRIPT_BODY(UCanvasElement, RenderElement)

FElementFrame UCanvasElement::Place(const FElementFrame& Parent) const
{
	FElementFrame Frame = Parent;
	Frame.X = GetLeft(Parent);
	Frame.Y = GetTop(Parent);
	Frame.Scale *= DrawScale;
	Frame.Turn = FRotationMatrix(Rotation) * Parent.Turn;

	if (bUseRotation || Frame.Scale != 1.f)
	{
		if (!ParentElement)
		{
			LastPivotX = ScaleX * DrawX;
			LastPivotY = ScaleY * DrawY;
		}
		const FVector Corner = FVector(Frame.X, Frame.Y, 0.f).TransformVectorBy(GMath.UnitCoords / Rotation);
		Frame.X = Corner.X;
		Frame.Y = Corner.Y;

		const FVector Pivot(LastPivotX, LastPivotY, 0.f);
		Frame.Transform = Frame.Turn * FTranslationMatrix(-Pivot) * FScaleMatrix(FVector(Frame.Scale, Frame.Scale, 1.f)) * FTranslationMatrix(Pivot);
	}
	Frame.X -= ScaleW * AnchorX;
	Frame.Y -= ScaleH * AnchorY;
	return Frame;
}

// The scripts leave the part of the picture at -1 for all of it. A negative part mirrors the picture.
void UCanvasElement::FitToImage()
{
	if (DrawUL == -1.f)
		DrawUL = Image->MaterialUSize();
	if (DrawVL == -1.f)
		DrawVL = Image->MaterialVSize();
	if (bUseImageDimensions && !bUseParentDrawSize)
	{
		DrawW = Abs(DrawUL);
		DrawH = Abs(DrawVL);
	}
}

void UCanvasElement::DrawImage(UCanvas* Canvas, FElementFrame& Frame) const
{
	guard(UCanvasElement::DrawImage);
	const UCanvasElement* Size = bUseParentDrawSize && ParentElement ? ParentElement : this;
	const UCanvasElement* Paint = bUseParentDrawColor && ParentElement ? ParentElement : this;
	const FLOAT Width = ScaleW * Size->DrawW, Height = ScaleH * Size->DrawH;

	Canvas->Color = Paint->DrawColor;
	FPlane Color = Paint->DrawColor.Plane();
	Color.W *= DrawAlpha;
	switch (DrawMethod)
	{
	case DrawTile:
		Canvas->DrawTile(Image, Frame.X, Frame.Y, Width, Height, DrawU, DrawV, DrawUL, DrawVL, 0.f, Color, 0, 0, &Frame.Transform);
		break;
	case DrawStretched:
		Canvas->DrawTileStretchedUV(Image, Frame.X, Frame.Y, Width, Height, DrawU, DrawV, DrawUL, DrawVL, &Frame.Transform);
		break;
	}
	unguard;
}

void UCanvasElement::Render(UCanvas* Canvas, const FElementFrame& Parent)
{
	guard(UCanvasElement::Render);
	if (bHidden)
		return;
	FElementFrame Frame = Place(Parent);
	if (Image)
	{
		FitToImage();
		DrawImage(Canvas, Frame);
	}
	for (TArray<UCanvasElement*>::TIterator Child(ChildElements); Child; ++Child)
		if (*Child)
			(*Child)->Render(Canvas, Frame);
	unguardobj;
}

// A picture cut off in proportion to the ammunition that is left.
void UElement_WeaponIcon_AmmoBar::Render(UCanvas* Canvas, const FElementFrame& Parent)
{
	guard(UElement_WeaponIcon_AmmoBar::Render);
	if (Weapon && Weapon->bDeleteMe)
		Weapon = NULL;
	if (bHidden || !Weapon || !Image)
		return;
	const FLOAT Part = Clamp<FLOAT>(Weapon->eventAmmoStatus(), 0.f, 1.f);
	if (Part <= 0.f)
		return;

	const UBOOL TooLittle = bCheckMinAmmo && Weapon->eventGetMinAmmoToFire() > Part;
	Canvas->Color = TooLittle ? FColor(255, 0, 0, DrawColor.A) : DrawColor;
	Canvas->DrawTile(Image, GetLeft(Parent), GetTop(Parent), ScaleW * Max(Part * DrawW, 2.f), ScaleH * DrawH,
		DrawU, DrawV, Part * DrawUL, DrawVL, 0.f, Canvas->Color);
	unguardobj;
}

void UElement_Text::Render(UCanvas* Canvas, const FElementFrame& Parent)
{
	guard(UElement_Text::Render);
	Super::Render(Canvas, FElementFrame(Parent.X, Parent.Y, 1.f));
	if (bHidden || !Font)
		return;
	Canvas->Color = DrawColor;
	Canvas->CurX = GetLeft(Parent, TextOffsetX);
	Canvas->CurY = GetTop(Parent, TextOffsetY);
	Canvas->ClippedPrint(Font, ScaleW * TextScale, ScaleH * TextScale, 0, *Text);
	unguardobj;
}

// =====================================================================================================================
//  Animations. A script is a list of actions that run at the same time, except for those that wait for others.
// =====================================================================================================================

template<class F> static UBOOL AnyAction(const FActionScript& Script, F Condition)
{
	for (INT Index = 0; Index < Script.Actions.Num(); ++Index)
		if (Condition(Script.Actions(Index)))
			return 1;
	return 0;
}

UBOOL UElement_Root::ScriptIsActive()
{
	const UBOOL Active = Scripts.IsValidIndex(ActiveScriptIdx)
		&& AnyAction(Scripts(ActiveScriptIdx), [](const UElementAction* Action) -> UBOOL { return Action->bActive; });
	if (!Active)
		ActiveScriptIdx = INDEX_NONE;
	return Active;
}
SCRIPT_BODY(UElement_Root, ScriptIsActive)

void UElement_Root::Abort(UBOOL Notify)
{
	guard(UElement_Root::Abort);
	// The event may start something else.
	for (INT Index = 0; Notify && Scripts.IsValidIndex(ActiveScriptIdx) && Index < Scripts(ActiveScriptIdx).Actions.Num(); ++Index)
	{
		UElementAction* Action = Scripts(ActiveScriptIdx).Actions(Index);
		if (Action->bActive)
			Action->eventDeActivate();
	}
	QueuedScripts.Empty();
	ActiveScriptIdx = INDEX_NONE;
	unguard;
}

// To look at a script closely. The times to start from are those of the class, for actions that were added during the
// game those of their own class.
void UElement_Root::SlowDown(UElementAction* Action, INT Script, INT Original)
{
	const UElementAction* Default = Action->bTransient ? Action->GetClass()->GetDefaultObject<UElementAction>()
		: GetClass()->GetDefaultObject<UElement_Root>()->Scripts(Script).Actions(Original);
	Action->Duration = DebugSpeed * Default->Duration;
	Action->InitDelay = DebugSpeed * Default->InitDelay;
	Action->bDebugActions = 1;
}

void UElement_Root::Run(INT Script)
{
	guard(UElement_Root::Run);
	ActiveScriptIdx = Script;
	INT Original = 0;
	UElementAction* Awaited = NULL;
	for (INT Index = 0; Index < Scripts(Script).Actions.Num(); ++Index)
	{
		UElementAction* Action = Scripts(Script).Actions(Index);
		if (bDebugScripts)
			SlowDown(Action, Script, Original);
		Original += !Action->bTransient;

		// Each action waits for the last one before it that delays others, so they have to be sorted by their delay.
		Action->PendingAction = Awaited;
		if (Action->bDelayActions)
			Awaited = Action;
		Action->eventActivate();
	}
	unguard;
}

// While another script runs, the new one waits for its end or takes its place.
void UElement_Root::StartScript(FName ScriptName, Script::Optional<UBOOL> Override, Script::Optional<UBOOL> SkipDeactivate)
{
	guard(UElement_Root::StartScript);
	const UBOOL Busy = ScriptIsActive();
	if (bDebugScripts)
		debugf(TEXT("%s: script %s%s"), GetName(), *ScriptName, !Busy ? TEXT("") : Override.Or(0) ? TEXT(" replaces another") : TEXT(" has to wait"));
	if (Busy)
	{
		if (!Override.Or(0))
		{
			QueuedScripts.AddItem(ScriptName);
			return;
		}
		Abort(!SkipDeactivate.Or(0));
	}

	for (INT Script = 0; Script < Scripts.Num(); ++Script)
		if (Scripts(Script).ScriptName == ScriptName)
		{
			Run(Script);
			break;
		}
	unguard;
}
SCRIPT_BODY(UElement_Root, StartScript)

void UElement_Root::TickScript(FLOAT DeltaTime, Script::Optional<INT> Script)
{
	guard(UElement_Root::TickScript);
	const INT Ticked = Script.Or(ActiveScriptIdx);
	if (Scripts.IsValidIndex(Ticked))
	{
		UBOOL Finished = 1;
		for (INT Index = 0; Index < Scripts(Ticked).Actions.Num(); ++Index)
			if (UElementAction* Action = Scripts(Ticked).Actions(Index); Action->bActive)
			{
				Action->eventTickAction(DeltaTime);
				Finished = Finished && Action->bFinished;
			}
		if (Finished)
			eventScriptFinished(Scripts(Ticked).ScriptName);
	}

	if (Ticked == ActiveScriptIdx && !ScriptIsActive() && QueuedScripts.Num())
	{
		const FName Next = QueuedScripts(0);
		QueuedScripts.Remove(0);
		StartScript(Next, Script::Optional<UBOOL>(), Script::Optional<UBOOL>());
	}
	unguard;
}
SCRIPT_BODY(UElement_Root, TickScript)
