// What the windows of the editor for filmed scenes have in common: the chosen scene, action and step, and their pictures.
#pragma once

class ENGINE_API FMatineeTools
{
public:
	enum { NUM_SAMPLE_POINTS = 100 };		// Places along the way of an action.
	enum { SHOW_ROT_INTERVAL = 10 };
	enum { MAT_SCENE_HEIGHT = 38, MAT_ACTION_HEIGHT = 44, MAT_SUBACTION_HEIGHT = 48 };

	UTexture	*IntPoint, *IntPointSel, *TimeMarker, *ActionCamMove, *ActionCamPause, *PathLinear, *PathBezier, *BezierHandle,
				*SubActionIndicator;
	INT			SceneScrollPos, SceneScrollMax, ActionScrollPos, ActionScrollMax, SubActionScrollPos, SubActionScrollMax;

	FMatineeTools();
	void Init();

	ASceneManager* GetCurrent()				{ return Scene; }
	UMatAction* GetCurrentAction()			{ return Action; }
	UMatSubAction* GetCurrentSubAction()	{ return Step; }

	ASceneManager* SetCurrent(UEngine* Engine, ULevel* Level, FString Tag);
	ASceneManager* SetCurrent(UEngine* Engine, ULevel* Level, ASceneManager* NewScene);
	UMatAction* SetCurrentAction(UMatAction* NewAction);
	UMatSubAction* SetCurrentSubAction(UMatSubAction* NewStep);

	// -1 if it is not there.
	INT GetActionIdx(ASceneManager* InScene, UMatAction* InAction);
	INT GetSubActionIdx(UMatSubAction* InStep);

	// The one before the first is the last.
	UMatAction* GetPrevAction(ASceneManager* InScene, UMatAction* InAction);
	INT GetPathStyle(UMatAction* InAction);
	FString GetOrientationDesc(INT Orientation);

	// The ways of the chosen scene are to follow a change.
	void RefreshPaths();
	INT			Revision;						// Goes up when the ways of a scene are worked out again.

private:
	ASceneManager*	Scene;
	UMatAction*		Action;
	UMatSubAction*	Step;
};
