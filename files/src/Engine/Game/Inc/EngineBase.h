// The engine as the game and the editor share it.
#pragma once

class ENGINE_API UEngine : public USubsystem
{
	DECLARE_ABSTRACT_CLASS(UEngine, USubsystem, CLASS_Config|CLASS_Transient, Engine)

	// The order belongs to the scripts (Engine.uc).
	UClass*					AudioDeviceClass;
	UClass*					ConsoleClass;
	UClass*					DefaultMenuClass;
	UClass*					DefaultPlayerMenuClass;
	UClass*					NetworkDriverClass;
	UClass*					LanguageClass;

	class UPrimitive*		Cylinder;					// For collisions with an actor's cylinder.
	class UClient*			Client;						// NULL on a dedicated server.
	class UAudioSubsystem*	Audio;
	class URenderDevice*	GRenDev;
	class UVoiceSubsystem*	Voice;

	// Pages of counters, command "STAT". Hardware, LIPSinc, Histograph, XboxMem, Matinee and Audio have nothing to show.
	UBOOL					bShowFrameRate;
	UBOOL					bShowRenderStats;
	UBOOL					bShowHardwareStats;
	UBOOL					bShowGameStats;
	UBOOL					bShowCanvasStats;
	UBOOL					bShowNetStats;
	UBOOL					bShowAnimStats;
	UBOOL					bShowSlowestStats;			// All that took longer than MinStatMSec.
	FLOAT					MinStatMSec;
	UBOOL					bShowLIPSincStats;
	UBOOL					bShowHistograph;
	UBOOL					bShowXboxMemStats;
	UBOOL					bShowMatineeStats;
	UBOOL					bShowAudioStats;
	UBOOL					bShowLightStats;
	UBOOL					bShowStatsSummary;

	INT						TickCycles GCC_PACK(4);
	INT						GameCycles, ClientCycles;
	FLOAT					CacheSizeMegs;
	BITFIELD				UseSound:1 GCC_PACK(4);
	BITFIELD				UseStaticMeshBatching:1;	// Only the scripts know it, nothing is joined.
	BITFIELD				bShowSlowCollisionMeshes:1;
	BITFIELD				bServerRefChecking:1;		// Looks for references to destroyed actors on a server too.
	FLOAT					CurrentTickRate GCC_PACK(4);
	INT						ActiveControllerId;

	// Of the wireframe views.
	FColor
		C_WorldBox, C_GroundPlane, C_GroundHighlight, C_BrushWire, C_Pivot, C_Select, C_Current, C_AddWire, C_SubtractWire, C_GreyWire,
		C_BrushVertex, C_BrushSnap, C_Invalid, C_ActorWire, C_ActorHiWire, C_Black, C_White, C_Mask, C_SemiSolidWire, C_NonSolidWire,
		C_WireBackground, C_WireGridAxis, C_ActorArrow, C_ScaleBox, C_ScaleBoxHi, C_ZoneWire, C_Mover, C_OrthoBackground, C_StaticMesh,
		C_Volume, C_ConstraintLine, C_AnimMesh, C_TerrainWire;

	static UEngine*			GEngine;

	UEngine() {}
	void StaticConstructor();
	void Serialize(FArchive& Ar);
	void Destroy();

	virtual void Init();
	void InitAudio();											// Silent if there is no sound, but always something.
	virtual void Tick(FLOAT DeltaSeconds) = 0;
	virtual void Draw(UViewport* Viewport, FLOAT DeltaSeconds, UBOOL Blit = 1, BYTE* HitData = NULL, INT* HitSize = NULL) = 0;
	virtual FLOAT GetMaxTickRate();								// 0 for no limit.
	virtual void Flush(UBOOL AllowPrecache);
	virtual void UpdateGamma();
	virtual void RestoreGamma();
	virtual void SetProgress(const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds)		{}

	// The last one that is asked for a command.
	virtual UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Out = *GLog);

	// Input.
	virtual UBOOL Key(UViewport* Viewport, EInputKey Key, TCHAR Unicode);
	virtual UBOOL InputEvent(UViewport* Viewport, EInputKey iKey, EInputAction State, FLOAT Delta = 0.f);
	virtual void MouseDelta(UViewport* Viewport, DWORD Buttons, FLOAT DX, FLOAT DY) = 0;
	virtual void MousePosition(UViewport* Viewport, DWORD Buttons, FLOAT X, FLOAT Y) = 0;
	virtual void MouseWheel(UViewport* Viewport, DWORD Buttons, INT Delta) = 0;
	virtual void Click(UViewport* Viewport, DWORD Buttons, FLOAT X, FLOAT Y) = 0;
	virtual void UnClick(UViewport* Viewport, DWORD Buttons, INT MouseX, INT MouseY) = 0;

	// Network.
	virtual void SetClientTravel(UPlayer* Viewport, const TCHAR* NextURL, UBOOL bItems, ETravelType TravelType) = 0;
	virtual INT ChallengeResponse(INT Challenge)				{ return 0; }

	// What the editor knows and the drawing needs.
	virtual void edSetClickLocation(FVector& InLocation)		{}
	virtual void edDrawAxisIndicator(class FSceneNode* SceneNode)	{}
	virtual int edcamMode(UViewport* Viewport)					{ return 0; }
	virtual int edcamTerrainBrush()								{ return 0; }
	virtual int edcamMouseControl(UViewport* InViewport)		{ return 0; }
	virtual void EdCallback(DWORD Code, UBOOL Send, DWORD lParam)	{}

private:
	UBOOL ExecStat(const TCHAR* Cmd);
	class UAudioSubsystem* CreateAudio(const TCHAR* ClassName);
};

// A dedicated server without the window of the game.
class UServerCommandlet : public UCommandlet
{
	DECLARE_CLASS(UServerCommandlet, UCommandlet, CLASS_Transient, Engine);
	void StaticConstructor();
	INT Main(const TCHAR* Parms);
};

// Objects that a static variable refers to, see DECLARE_STATIC_UOBJECT. They live until the next level, then the
// variables are NULL again.
class UGlobalTempObjects : public UObject
{
	DECLARE_CLASS(UGlobalTempObjects, UObject, CLASS_Transient, Engine);
	TArray<UObject**> GlobalObjectPtrs;

	UGlobalTempObjects()										{ AddToRoot(); }
	void AddGlobalObject(UObject** InObjectPtr)					{ GlobalObjectPtrs.AddItem(InObjectPtr); }
	void Serialize(FArchive& Ar);
	void Destroy();

private:
	void EmptyAll();
};
