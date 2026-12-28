// Draws the parts of the head-up display and runs their animations.
#include "UCElements.h"

IMPLEMENT_PACKAGE(UCElements);

#define NAMES_ONLY
#define AUTOGENERATE_NAME(name) UCELEMENTS_API FName UCELEMENTS_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name) IMPLEMENT_FUNCTION(cls, idx, name)
#include "UCElementsClasses.h"
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NAMES_ONLY

#define NATIVES_ONLY
#define NAMES_ONLY
#define AUTOGENERATE_NAME(name)
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#include "UCElementsClasses.h"
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NATIVES_ONLY
#undef NAMES_ONLY

void RegisterNamesUCElements()
{
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name) UCELEMENTS_##name = FName(TEXT(#name), FNAME_Intrinsic);
	#define AUTOGENERATE_FUNCTION(cls, idx, name)
	#include "UCElementsClasses.h"
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY
}

#if !__STATIC_LINK
static struct FRegisterNames
{
	FRegisterNames()	{ RegisterNamesUCElements(); }
} RegisterNames;
#endif

IMPLEMENT_CLASS(UCanvasElement);
IMPLEMENT_CLASS(UElement_Root);
IMPLEMENT_CLASS(UElementAction);
IMPLEMENT_CLASS(UElement_WeaponIcon_AmmoBar);
IMPLEMENT_CLASS(UElement_Text);

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

// The place of the last root that was turned or scaled. Its children turn and grow around the same point.
static FLOAT PivotX = 0.f, PivotY = 0.f;

void UCanvasElement::RenderElement(UCanvas* C, FLOAT ParentX, FLOAT ParentY, FLOAT Scale, FMatrix& ParentRotation, FMatrix& ParentTransform)
{
	guard(UCanvasElement::RenderElement);
	if (bHidden || !C)
		return;

	Scale *= DrawScale;
	FLOAT X = DrawX * ScaleX + SafeZoneOffsetX + ParentX;
	FLOAT Y = DrawY * ScaleY + SafeZoneOffsetY + ParentY;
	FLOAT Width = DrawW * ScaleW;
	FLOAT Height = DrawH * ScaleH;

	if (Image)
	{
		// -1 stands for the size of the picture.
		if (DrawUL == -1.f)
			DrawUL = Image->MaterialUSize();
		if (DrawVL == -1.f)
			DrawVL = Image->MaterialVSize();

		if (bUseParentDrawSize)
		{
			if (ParentElement)
			{
				Width = ParentElement->DrawW * ScaleW;
				Height = ParentElement->DrawH * ScaleH;
			}
		}
		else if (bUseImageDimensions)
		{
			// Negative sizes mirror the picture.
			DrawW = Abs(DrawUL);
			DrawH = Abs(DrawVL);
			Width = DrawW * ScaleW;
			Height = DrawH * ScaleH;
		}
		C->Color = bUseParentDrawColor && ParentElement ? ParentElement->DrawColor : DrawColor;
	}

	FMatrix Turn = FRotationMatrix(Rotation) * ParentRotation;
	FMatrix Transform = ParentTransform;
	if (bUseRotation || Scale != 1.f)
	{
		const FVector Turned = FVector(X, Y, 0.f).TransformVectorBy(GMath.UnitCoords / Rotation);
		X = Turned.X;
		Y = Turned.Y;
		if (!ParentElement)
		{
			PivotX = DrawX * ScaleX;
			PivotY = DrawY * ScaleY;
		}
		Transform = Turn * FTranslationMatrix(FVector(-PivotX, -PivotY, 0.f)) * FScaleMatrix(FVector(Scale, Scale, 1.f))
			* FTranslationMatrix(FVector(PivotX, PivotY, 0.f));
	}
	X -= AnchorX * ScaleW;
	Y -= AnchorY * ScaleH;

	if (Image)
	{
		FPlane Color = C->Color.Plane();
		Color.W *= DrawAlpha;
		if (DrawMethod == DrawTile)
			C->DrawTile(Image, X, Y, Width, Height, DrawU, DrawV, DrawUL, DrawVL, 0.f, Color, 0, 0, &Transform);
		else if (DrawMethod == DrawStretched)
			C->DrawTileStretchedUV(Image, X, Y, Width, Height, DrawU, DrawV, DrawUL, DrawVL, &Transform);
	}

	for (INT Index = 0; Index < ChildElements.Num(); ++Index)
		if (ChildElements(Index))
			ChildElements(Index)->RenderElement(C, X, Y, Scale, Turn, Transform);
	unguardobj;
}

void UCanvasElement::execRenderElement(FFrame& Stack, RESULT_DECL)
{
	guardSlow(UCanvasElement::execRenderElement);
	P_GET_OBJECT(UCanvas, C);
	P_GET_FLOAT_OPTX(X, 0.f);
	P_GET_FLOAT_OPTX(Y, 0.f);
	P_GET_FLOAT_OPTX(Scale, 1.f);
	P_FINISH;
	FMatrix Transform = FMatrix::Identity;
	RenderElement(C, X, Y, Scale, FMatrix::Identity, Transform);
	unguardexecSlow;
}

// A picture cut off in proportion to the ammunition that is left.
void UElement_WeaponIcon_AmmoBar::RenderElement(UCanvas* C, FLOAT ParentX, FLOAT ParentY, FLOAT Scale, FMatrix& ParentRotation, FMatrix& ParentTransform)
{
	guard(UElement_WeaponIcon_AmmoBar::RenderElement);
	if (Weapon && Weapon->bDeleteMe)
		Weapon = NULL;
	if (bHidden || !C || !Weapon || !Image)
		return;

	const FLOAT Left = Clamp<FLOAT>(Weapon->eventAmmoStatus(), 0.f, 1.f);
	if (Left <= 0.f)
		return;
	// Red: not enough for a shot.
	C->Color = bCheckMinAmmo && Weapon->eventGetMinAmmoToFire() > Left ? FColor(255, 0, 0, DrawColor.A) : DrawColor;
	C->DrawTile(Image, DrawX * ScaleX + SafeZoneOffsetX + ParentX, DrawY * ScaleY + SafeZoneOffsetY + ParentY,
		Max(DrawW * Left, 2.f) * ScaleW, DrawH * ScaleH, DrawU, DrawV, DrawUL * Left, DrawVL, 0.f, C->Color);
	unguardobj;
}

void UElement_Text::RenderElement(UCanvas* C, FLOAT ParentX, FLOAT ParentY, FLOAT Scale, FMatrix& ParentRotation, FMatrix& ParentTransform)
{
	guard(UElement_Text::RenderElement);
	Super::RenderElement(C, ParentX, ParentY);
	if (bHidden || !C || !Font)
		return;
	C->CurX = (DrawX + TextOffsetX) * ScaleX + SafeZoneOffsetX + ParentX;
	C->CurY = (DrawY + TextOffsetY) * ScaleY + SafeZoneOffsetY + ParentY;
	C->Color = DrawColor;
	C->ClippedPrint(Font, TextScale * ScaleW, TextScale * ScaleH, 0, *Text);
	unguardobj;
}

// =====================================================================================================================
//  Animations. A script is a list of actions that run at the same time, except for those that wait for others.
// =====================================================================================================================

UBOOL UElement_Root::ScriptIsActive()
{
	guardSlow(UElement_Root::ScriptIsActive);
	if (Scripts.IsValidIndex(ActiveScriptIdx))
	{
		const TArray<UElementAction*>& Actions = Scripts(ActiveScriptIdx).Actions;
		for (INT Index = 0; Index < Actions.Num(); ++Index)
			if (Actions(Index)->bActive)
				return 1;
	}
	ActiveScriptIdx = INDEX_NONE;
	return 0;
	unguardSlow;
}

void UElement_Root::execScriptIsActive(FFrame& Stack, RESULT_DECL)
{
	guardSlow(UElement_Root::execScriptIsActive);
	P_FINISH;
	*(UBOOL*)Result = ScriptIsActive();
	unguardexecSlow;
}

// While another script runs, the new one waits for its end, or takes its place if bOverride is set.
// The actions have to be sorted by their delay, because each one waits for the last one before it with bDelayActions.
void UElement_Root::StartScript(FName ScriptName, UBOOL bOverride, UBOOL bSkipDeactivate)
{
	guard(UElement_Root::StartScript);
	const UBOOL Active = ScriptIsActive();
	if (bDebugScripts)
		debugf(TEXT("Starting script '%s' in %s bOverride: %s Active: %s"), *ScriptName, GetName(),
			bOverride ? TEXT("True") : TEXT("False"), Active ? TEXT("True") : TEXT("False"));

	if (Active && !bOverride)
	{
		QueuedScripts.AddItem(ScriptName);
		return;
	}
	if (Active)
	{
		if (!bSkipDeactivate)
			for (INT Index = 0; Scripts.IsValidIndex(ActiveScriptIdx) && Index < Scripts(ActiveScriptIdx).Actions.Num(); ++Index)
				if (Scripts(ActiveScriptIdx).Actions(Index)->bActive)
					Scripts(ActiveScriptIdx).Actions(Index)->eventDeActivate();
		ActiveScriptIdx = INDEX_NONE;
		QueuedScripts.Empty();
	}

	INT Script = 0;
	while (Script < Scripts.Num() && Scripts(Script).ScriptName != ScriptName)
		++Script;
	if (Script == Scripts.Num())
		return;

	ActiveScriptIdx = Script;
	UElementAction* Awaited = NULL;
	for (INT Index = 0, Original = 0; Index < Scripts(Script).Actions.Num(); ++Index)
	{
		UElementAction* Action = Scripts(Script).Actions(Index);
		if (bDebugScripts)
		{
			// Slowed down. The times to start from are those of the class for actions that were added during the game.
			const UElementAction* Default = Action->bTransient ? Action->GetClass()->GetDefaultObject<UElementAction>()
				: GetClass()->GetDefaultObject<UElement_Root>()->Scripts(Script).Actions(Original);
			Action->InitDelay = Default->InitDelay * DebugSpeed;
			Action->Duration = Default->Duration * DebugSpeed;
			Action->bDebugActions = 1;
		}
		if (!Action->bTransient)
			++Original;
		Action->PendingAction = Awaited;
		if (Action->bDelayActions)
			Awaited = Action;
		Action->eventActivate();
	}
	unguard;
}

void UElement_Root::execStartScript(FFrame& Stack, RESULT_DECL)
{
	guardSlow(UElement_Root::execStartScript);
	P_GET_NAME(ScriptName);
	P_GET_UBOOL_OPTX(bOverride, 0);
	P_GET_UBOOL_OPTX(bSkipDeactivate, 0);
	P_FINISH;
	StartScript(ScriptName, bOverride, bSkipDeactivate);
	unguardexecSlow;
}

void UElement_Root::execTickScript(FFrame& Stack, RESULT_DECL)
{
	guard(UElement_Root::execTickScript);
	P_GET_FLOAT(DeltaTime);
	P_GET_INT_OPTX(Script, ActiveScriptIdx);
	P_FINISH;

	if (Scripts.IsValidIndex(Script))
	{
		UBOOL Finished = 1;
		for (INT Index = 0; Index < Scripts(Script).Actions.Num(); ++Index)
		{
			UElementAction* Action = Scripts(Script).Actions(Index);
			if (!Action->bActive)
				continue;
			Action->eventTickAction(DeltaTime);
			if (!Action->bFinished)
				Finished = 0;
		}
		if (Finished)
			eventScriptFinished(Scripts(Script).ScriptName);
	}

	if (Script == ActiveScriptIdx && !ScriptIsActive() && QueuedScripts.Num())
	{
		const FName Next = QueuedScripts(0);
		QueuedScripts.Remove(0);
		StartScript(Next, 0, 0);
	}
	unguardexec;
}
