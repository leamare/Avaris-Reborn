// Emitters of particles: a picture of one of them as it runs, its layers and the curves over the life of a particle.
#pragma once

#include <functional>

#include "FileDialog.h"
#include "ParticleWork.h"
#include "PropertyPanel.h"
#include "SideView.h"
#include "imgui.h"

class FParticleWindow
{
public:
	// Set by the window of the editor. Later waits until the frame is drawn.
	std::function<void(std::function<void()>)>	Later;
	std::function<void(const FString& Path)>	OpenScript;

	void Open()				{ bOpen = bFocus = 1; }
	void Show();
	void Draw();			// Before the other views.
	UBOOL IsPlaying() const	{ return bOpen && bPlay && Side.View; }

private:
	enum EFileTask { FILE_None, FILE_Load, FILE_Save };
	enum EQuestion { ASK_None, ASK_Layer, ASK_Script };

	UBOOL			bOpen = 0, bFocus = 0, bPlay = 1, bAgain = 1, bInMap = 0, bGround = 1;
	UBOOL			bShowLayer = 0;			// Its page comes to the front.
	AEmitter*		Emitter = NULL;
	UParticleEmitter*	Layer = NULL;
	AActor*			LastSelected = NULL;
	FSideView		Side;
	FLOAT			Speed = 1.f, DeadTime = 0.f;

	// The camera goes around the emitter.
	FRotator		Turn = FRotator(-2000, 8000, 0);
	FLOAT			Distance = 0.f;			// 0 finds the one that shows all.
	FVector			Aside = FVector(0, 0, 0);
	FLOAT			Background[3] = { 0.05f, 0.07f, 0.08f };

	FPropertyPanel	LayerPanel, EmitterPanel;
	FEditedObjects	EditedLayer, EditedEmitter;
	FString			Problem;

	// The point of a curve that is chosen.
	FString			Curve;
	INT				Point = INDEX_NONE, Part = 0;
	UBOOL			bStep = 0;				// The mouse or the keyboard is changing it. That is one step for Undo.

	FFileDialog		Dialog;
	FString			Folder = TEXT("../");	// Of the last file.
	EFileTask		FileTask = FILE_None;
	EQuestion		Question = ASK_None;
	FNewLayer		New;
	char			Name[64] = "", ClassName[64] = "", PackageName[64] = "MyPackage";
	bool			bDestroy = true;
	FString			ScriptPath;

	void Choose(AEmitter* NewEmitter, UParticleEmitter* NewLayer);
	void FindChosen();
	void Run();
	void Restart();
	void Place(FVector& Location);

	void ShowEmitters();
	void ShowLayers();
	void ShowPicture(const ImVec2& Size);
	void ShowProperties();
	void ShowQuestion();
	void ShowNewLayer();
	void ShowFiles();

	// ParticleCurves.cpp.
	struct FCurve;
	void ShowCurves();
	void ShowColors();
	void ShowCurve(FCurve& Shown);
	void ShowPoint(FCurve& Shown);
	void BeginChange(const TCHAR* StepName);
	void EndChange();
	void NoteChange();
};
