// What the windows of the editor for filmed scenes have in common.
#include "Engine.h"

ENGINE_API FMatineeTools GMatineeTools;

FMatineeTools::FMatineeTools()
{
	appMemzero(this, sizeof(*this));
}

void FMatineeTools::Init()
{
	guard(FMatineeTools::Init);

	const struct { UTexture** Texture; const TCHAR* Name; } Pictures[] =
	{
		{ &IntPoint,			TEXT("Engine.S_MatineeIP") },
		{ &IntPointSel,			TEXT("Engine.S_MatineeIPSel") },
		{ &TimeMarker,			TEXT("Engine.S_MatineeTimeMarker") },
		{ &ActionCamMove,		TEXT("Engine.S_ActionCamMove") },
		{ &ActionCamPause,		TEXT("Engine.S_ActionCamPause") },
		{ &PathLinear,			TEXT("Engine.S_PathLinear") },
		{ &PathBezier,			TEXT("Engine.S_PathBezier") },
		{ &BezierHandle,		TEXT("Engine.S_BezierHandle") },
		{ &SubActionIndicator,	TEXT("Engine.SubActionIndicator") },
	};
	for (const auto& Picture : Pictures)
	{
		*Picture.Texture = FindObject<UTexture>(ANY_PACKAGE, Picture.Name);
		if (!*Picture.Texture)
			appErrorf(TEXT("The picture %s for the Matinee windows is missing"), Picture.Name);
	}

	unguard;
}

ASceneManager* FMatineeTools::SetCurrent(UEngine* Engine, ULevel* Level, FString Tag)
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		ASceneManager* const Found = Cast<ASceneManager>(Level->Actors(Index));
		if (Found && Tag == *Found->Tag)
			return SetCurrent(Engine, Level, Found);
	}
	Scene = NULL;
	return NULL;
}

ASceneManager* FMatineeTools::SetCurrent(UEngine* Engine, ULevel* Level, ASceneManager* NewScene)
{
	guard(FMatineeTools::SetCurrent);
	Scene = NewScene;
	SetCurrentAction(Scene ? Scene->GetAction(0) : NULL);
	Engine->EdCallback(EDC_RefreshEditor, 1, ERefreshEditor_Matinee);
	return Scene;
	unguard;
}

UMatAction* FMatineeTools::SetCurrentAction(UMatAction* NewAction)
{
	Action = NewAction;
	SetCurrentSubAction(Action && Action->SubActions.Num() ? Action->SubActions(0) : NULL);
	return Action;
}

UMatSubAction* FMatineeTools::SetCurrentSubAction(UMatSubAction* NewStep)
{
	return Step = NewStep;
}

INT FMatineeTools::GetActionIdx(ASceneManager* InScene, UMatAction* InAction)
{
	return InScene ? InScene->Actions.FindItemIndex(InAction) : INDEX_NONE;
}

INT FMatineeTools::GetSubActionIdx(UMatSubAction* InStep)
{
	return Action ? Action->SubActions.FindItemIndex(InStep) : INDEX_NONE;
}

UMatAction* FMatineeTools::GetPrevAction(ASceneManager* InScene, UMatAction* InAction)
{
	const INT Index = GetActionIdx(InScene, InAction);
	return InScene ? InScene->GetAction((Index > 0 ? Index : InScene->Actions.Num()) - 1) : NULL;
}

INT FMatineeTools::GetPathStyle(UMatAction* InAction)
{
	const UActionMoveCamera* const Move = Cast<UActionMoveCamera>(InAction);
	return Move ? Move->PathStyle : PATHSTYLE_Linear;
}

FString FMatineeTools::GetOrientationDesc(INT Orientation)
{
	static const TCHAR* const Names[CAMORIENT_MAX] =
		{ TEXT("None"), TEXT("Look at Actor"), TEXT("Face Path"), TEXT("Interpolation"), TEXT("Dolly") };
	return Names[Orientation > 0 && Orientation < CAMORIENT_MAX ? Orientation : CAMORIENT_None];
}

void FMatineeTools::RefreshPaths()
{
	if (Scene)
		Scene->PreparePath();
}
