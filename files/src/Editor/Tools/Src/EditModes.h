// What the mouse does in the modes of the editor besides moving the camera and the actors.
#pragma once

#include "EditorTools.h"
#include "SceneNodes.h"

// A movement of the mouse with Ctrl. 0 if the mode has no use for it. The first one of a drag starts a step for Undo.
UBOOL DragInMode(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, FLOAT DX, FLOAT DY);
UBOOL EndModeDrag(UUnrealEdEngine* Editor);			// 0 if there was none.

// A click on something, or on nothing with Hit as NULL. 0 if it is an ordinary one.
UBOOL ClickInMode(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, const HHitProxy* Hit);

// Selects the corners of the selected brushes inside of the box of a flat view.
void SelectCornersInBox(UUnrealEdEngine* Editor, UViewport* View, const FBox& Box, UBOOL bAdd);
void ForgetCorners();
// Moves the selected corners. 0 if there are none.
UBOOL MoveCorners(UUnrealEdEngine* Editor, const FVector& Delta);

void DrawMode(UUnrealEdEngine* Editor, UViewport* View, FCameraSceneNode& Scene, FRenderInterface* RI);

// Makes the builder brush out of the markers of the polygon.
void MakePolygonBrush(UUnrealEdEngine* Editor, FLOAT Depth);

// After the polygons of a brush have changed.

// The mode for terrains, in TerrainWork.cpp. Most of its brushes paint under the pointer, the others go by its motion.
UBOOL BeginTerrainPaint(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, FLOAT X, FLOAT Y);	// 0 if it is no painting.
void PaintTerrain(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons);
void EndTerrainPaint(UUnrealEdEngine* Editor);
void DragOnTerrain(UUnrealEdEngine* Editor, DWORD Buttons, FLOAT DX, FLOAT DY);
UBOOL EndTerrainStroke();			// 0 if there was none.
UBOOL ClickOnTerrain(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, AActor* Actor);
void CheckTerrain();				// After a change of the map.
void ForgetTerrain(INT Mode);		// After a change of the mode.

// Filmed scenes, in MatineeWork.cpp. They are there in every mode, while their window is open.
void DrawSceneMarks(UViewport* View, FCameraSceneNode& Scene, FRenderInterface* RI);
UBOOL ClickOnHandle(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, INT X, INT Y);
UBOOL ClickOnWay(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, INT X, INT Y);
UBOOL DragHandle(UUnrealEdEngine* Editor, const FVector& Delta);	// 0 if none is chosen.
UBOOL EndHandleDrag(UUnrealEdEngine* Editor);
void ForgetHandle();
void CheckScene();					// After a change of the map.
void NoteSceneChange();
