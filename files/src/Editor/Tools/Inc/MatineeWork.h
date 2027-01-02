// Filmed scenes in the editor: how they and their parts are made, how they play, and their ways in the views of the map.
// Which scene, action and step is chosen is known to GMatineeTools.
#pragma once

#include <vector>

#include "EditorTools.h"

// What the views show of the chosen scene.
struct UNREALED_API FSceneMarks
{
	UBOOL			bShown = 0;				// While the window for scenes is open.
	UBOOL			bWays = 1, bDirections = 0;
	// The chosen handle of a curve: the end of the way that leaves the point of this action, or of the one that comes to it.
	UMatAction*		Handle = NULL;
	UBOOL			bLeaves = 0;
	// Where a way was clicked on, from 0 to 1. The window takes the time from there.
	FLOAT			ClickedShare = 0.f;
	UBOOL			bClicked = 0;
	UBOOL			bStale = 0;				// Something has moved, the picture of the scene is old.
	// The camera at the time that the window shows.
	FVector			Place = FVector(0, 0, 0);
	FRotator		Direction = FRotator(0, 0, 0);
	FLOAT			Angle = 90.f;
	struct FView
	{
		FVector		Place;
		FRotator	Direction;
	};
	std::vector<FView>	Directions;			// Along the whole scene.
};
UNREALED_API extern FSceneMarks GSceneMarks;

UNREALED_API std::vector<ASceneManager*> FindScenes();
// The chosen one. Another one takes its place if it is gone.
UNREALED_API ASceneManager* GetCurrentScene();
UNREALED_API void ChooseScene(ASceneManager* Scene);
// The kinds of actions or of steps.
UNREALED_API std::vector<UClass*> FindPartClasses(UClass* Base);

// Steps for Undo. New things come after the chosen one and are chosen then.
UNREALED_API void AddScene();
UNREALED_API void CopyScene();				// With copies of all its actions. They share the points.
UNREALED_API void DeleteScene();
UNREALED_API void AddAction(UClass* Class);
UNREALED_API void AddStep(UClass* Class, FLOAT Delay);
UNREALED_API void CopyPart(UBOOL bStep);
UNREALED_API void DeletePart(UBOOL bStep);
UNREALED_API void MovePart(UBOOL bStep, INT Direction);
// At the camera of the last view.
UNREALED_API AActor* AddScenePoint(UClass* Class);
UNREALED_API void AddMoveToCamera();
UNREALED_API void TakePointToCamera();
// A new point on the way to the chosen action. The way stays as it is, and so does the time that it takes.
UNREALED_API void SplitWay(FLOAT Share);

// Writes a class with the chosen scene that scripts can spawn next to a fighter, as the combos have it. Gives the path of
// the script, or nothing if it went wrong.
UNREALED_API FString ExportComboScene(const TCHAR* Package, const TCHAR* Class, FString& Problem);

// Plays the chosen scene for the camera of a view of its own. The level stays as it was.
class UNREALED_API FScenePlayer
{
public:
	void Seek(UViewport* InView, ASceneManager* InScene, FLOAT Seconds);
	void Advance(FLOAT Seconds);			// Of the clock on the wall.
	void Stop();
	FLOAT GetTime() const	{ return Time; }
	void FindDirections(UViewport* InView, ASceneManager* InScene);

private:
	// A range that begins with the present value would keep that value.
	struct FStart
	{
		FRange*		Range;
		FLOAT		Begin;
	};
	UViewport*			View = NULL;
	ASceneManager*		Scene = NULL;
	FLOAT				Time = 0.f, LastShare = 0.f, Dilation = 1.f;
	std::vector<FStart>	Starts;

	void Begin(UViewport* InView, ASceneManager* InScene);
	void Step(FLOAT SceneSeconds);
	void Update();
};
