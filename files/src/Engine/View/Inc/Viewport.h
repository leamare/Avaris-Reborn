// A window, or the part of one, in which a player sees the level.
#pragma once

// How a render device wants its window.
enum EViewportBlitFlags
{
	BLIT_Fullscreen				= 0x0001,
	BLIT_Temporary				= 0x0002,
	BLIT_Direct3D				= 0x0010,
	BLIT_NoWindowChange			= 0x0020,		// Only for this call: the window keeps its size.
	BLIT_OpenGL					= 0x0080,
	BLIT_HardwarePaint			= 0x0100,		// The render device paints the window when it has to be painted again.
	BLIT_ParameterFlags			= BLIT_NoWindowChange,
};

// What a view shows, and how. The numbers are in the files of the editor.
enum ERenderType
{
	REN_None					= 0,
	REN_Wire					= 1,
	REN_Zones					= 2,
	REN_Polys					= 3,
	REN_PolyCuts				= 4,
	REN_DynLight				= 5,			// Like in the game.
	REN_PlainTex				= 6,
	REN_LightingOnly			= 7,
	REN_DepthComplexity			= 8,			// How often each pixel was drawn.
	REN_OrthXY					= 13,			// From above.
	REN_OrthXZ					= 14,
	REN_OrthYZ					= 15,

	// Without a level. The editor has these.
	REN_TexView					= 16,
	REN_TexBrowser				= 17,
	REN_StaticMeshBrowser		= 18,
	REN_MeshView				= 19,
	REN_Prefab					= 20,
	REN_PrefabCompiled			= 21,
	REN_TerrainHeightmap		= 22,
	REN_TerrainLayers			= 23,
	REN_TerrainDecoLayers		= 24,
	REN_Animation				= 26,
	REN_MatineeScenes			= 27,
	REN_MatineeActions			= 28,
	REN_MatineeSubActions		= 29,
	REN_MatineePreview			= 30,
	REN_MaterialEditor			= 31,
	REN_TexBrowserUsed			= 32,
	REN_TexBrowserMRU			= 33,
	REN_MAX						= 34,
};

// The body on which the editor shows a material (APlayerController::Misc1).
enum EMaterialViewType
{
	MVT_TEXTURE,
	MVT_CUBE,
	MVT_SPHERE,
};

// APlayerController::ShowFlags.
enum EViewportShowFlags
{
	SHOW_Frame					= 0x00000001,	// The bounds of the world.
	SHOW_ActorRadii				= 0x00000002,
	SHOW_Backdrop				= 0x00000004,	// The sky.
	SHOW_Actors					= 0x00000008,
	SHOW_Coords					= 0x00000010,
	SHOW_ActorIcons				= 0x00000020,
	SHOW_Brush					= 0x00000040,
	SHOW_StandardView			= 0x00000080,
	SHOW_EdViewport				= 0x00000100,	// Of a tool of the editor: another level leaves it alone.
	SHOW_ChildWindow			= 0x00000200,
	SHOW_MovingBrushes			= 0x00000400,
	SHOW_PlayerCtrl				= 0x00000800,	// The input moves the player.
	SHOW_Paths					= 0x00001000,
	SHOW_KarmaMassProps			= 0x00002000,
	SHOW_RealTime				= 0x00004000,
	SHOW_StaticMeshes			= 0x00008000,
	SHOW_EventLines				= 0x00010000,
	SHOW_SelectionHighlight		= 0x00020000,
	SHOW_Terrain				= 0x00040000,
	SHOW_DistanceFog			= 0x00080000,
	SHOW_MatRotations			= 0x00100000,	// Of the preview of a Matinee scene.
	SHOW_MatPaths				= 0x00200000,
	SHOW_Coronas				= 0x00400000,
	SHOW_Volumes				= 0x00800000,
	SHOW_Particles				= 0x01000000,
	SHOW_BSP					= 0x02000000,
	SHOW_ActorInfo				= 0x04000000,
	SHOW_KarmaPrimitives		= 0x08000000,
	SHOW_FluidSurfaces			= 0x10000000,
	SHOW_Projectors				= 0x20000000,
	SHOW_NoFallbackMaterials	= 0x40000000,
	SHOW_Collision				= 0x80000000,

	SHOW_GameDefault			= SHOW_Backdrop | SHOW_Actors | SHOW_StaticMeshes | SHOW_Terrain | SHOW_DistanceFog | SHOW_PlayerCtrl
		| SHOW_RealTime | SHOW_Coronas | SHOW_Particles | SHOW_BSP | SHOW_FluidSurfaces | SHOW_Projectors,
};

// What the engine is told about the mouse.
enum EMouseButtons
{
	MOUSE_Left					= 0x0001,
	MOUSE_Right					= 0x0002,
	MOUSE_Middle				= 0x0004,
	MOUSE_FirstHit				= 0x0008,		// The first button goes down...
	MOUSE_LastRelease			= 0x0010,		// ...and the last one goes up.
	MOUSE_SetMode				= 0x0020,		// A tool of the editor starts...
	MOUSE_ExitMode				= 0x0040,		// ...and ends.
	MOUSE_Ctrl					= 0x0080,
	MOUSE_Shift					= 0x0100,
	MOUSE_Alt					= 0x0200,
	MOUSE_LeftDouble			= 0x0400,
	MOUSE_MiddleDouble			= 0x0800,
	MOUSE_RightDouble			= 0x1000,
};

// What the pointer does in the editor while a button is down.
enum EMouseControl
{
	MOUSEC_Locked				= 0,			// Stays where it is.
	MOUSEC_Free					= 1,
};

// Lets the size of a viewport be asked for like that of any other target.
class ENGINE_API FViewportRenderTarget : public FRenderTarget
{
public:
	UViewport* Viewport;

	FViewportRenderTarget(UViewport* InViewport) : Viewport(InViewport) {}
	virtual INT GetWidth();
	virtual INT GetHeight();
	virtual INT GetFirstMip()								{ return 0; }
	virtual INT GetNumMips()								{ return 1; }
	virtual ETextureFormat GetFormat()						{ return TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp()						{ return TC_Clamp; }
	virtual ETexClampMode GetVClamp()						{ return TC_Clamp; }
	virtual INT GetRevision()								{ return 1; }
};

// A gamepad as the game knows it: the controller of the original Xbox, whose buttons are IK_Joy1..IK_Joy16.
struct FGamepadState
{
	enum { MAX_GAMEPADS = 4, NUM_BUTTONS = 16, NUM_ANALOG_BUTTONS = 8, PRESSED_AMOUNT = 30 };
	FLOAT LeftX, LeftY, RightX, RightY;						// -1..1, right and up are positive.
	BYTE Buttons[NUM_BUTTONS];								// How far each button is pressed.
	FLOAT TurnedX, TurnedY;									// How far it was turned since the last time, in radians to the right and up.
	UBOOL IsPlayStation;
};

class ENGINE_API UViewport : public UPlayer
{
	DECLARE_ABSTRACT_CLASS(UViewport, UPlayer, CLASS_Transient, Engine)
	DECLARE_WITHIN(UClient)

	enum { INVALID_GAMEPAD_ID = 255 };

	class UCanvas*				Canvas;
	class UInput*				Input;
	class URenderDevice*		RenDev;						// Usually that of the engine, for all windows.
	class UPlayerProfile*		Profile;					// NULL in the editor.

	// The window. In split screen the views have a part of it each.
	INT							SizeX, SizeY;
	INT							OffsetX, OffsetY;
	INT							OffsetZ;					// Views with a smaller one lie over the others.
	FLOAT						ScaleX, ScaleY;				// The part of the whole window.
	// A view with the shape of the whole window, as three or four players have it. It shows the HUD of one player, only
	// smaller. The HUD for half a window would be too wide.
	UBOOL IsSmallScreen() const								{ return ScaleX < 0.75f && Abs(ScaleX - ScaleY) < 0.02f; }
	FLOAT						ScaleFOVX, ScaleFOVY;
	INT							ColorBytes;					// Always 4.
	UBOOL						FullscreenOnly;
	UBOOL						Current;					// Has the keyboard.
	FViewportRenderTarget		RenderTarget;

	// Which parts of the picture this view has.
	UBOOL						bShowMenu;
	UBOOL						bShowScene;
	UBOOL						bDisableDraw;
	UBOOL						bShowWeather;
	UBOOL						bShowCameraEffects;
	UBOOL						bForceBlobShadows;
	UBOOL						bRenderCinematics;			// With black bars, for a picture as wide as CinematicsRatio.
	FLOAT						CinematicsRatio;

	// For looking into the drawing, command "REND".
	UBOOL						bShowLargeVertices;
	UBOOL						bShowBounds;
	UBOOL						bShowBones;
	UBOOL						bHideSkin;
	UBOOL						bShowNormals;
	UBOOL						bShowProjectorHulls;

	// The way to the next level.
	FURL						PlayerURL;
	ETravelType					TravelType;
	FStringNoInit				TravelURL;
	UBOOL						bTravelItems;

	// Between Lock and Unlock.
	class FRenderInterface*		RI;
	class FSceneNode*			LodSceneNode;
	DOUBLE						CurrentTime;
	BYTE*						ScreenPointer;
	INT							Stride;
	BYTE						NextStencilMask;			// The lowest bit of the stencil that nobody uses yet.
	UBOOL						Precaching;

	DOUBLE						LastUpdateTime;
	INT							FrameCount;
	INT							DirtyViewport;				// Has to be painted again.
	UBOOL						PendingFrame;				// Drawn, but not shown yet.
	FLOAT						MovieTime;					// Of the movie that fills the window, or -1. The level stands still then.

	// What lies under a point.
	UBOOL						HitTesting;
	INT							HitX, HitY, HitXL, HitYL;
	TArray<INT>					HitSizes;

	// The gamepad.
	BYTE						GamepadID;
	FGamepadState				Gamepad;					// On platforms that use UpdateGamepad.
	BYTE						GamepadRepeatKey;
	DOUBLE						GamepadRepeatTime;
	UBOOL						UsingGamepad;				// The last input came from one.
	UBOOL						HadGamepad;					// At the last look.
	UBOOL						TypingInMenu;				// The page of the menu wants text.

	// Of the editor.
	UObject*					MiscRes;					// What a view without a level shows.
	FName						Group;
	DWORD						Buttons;
	UBOOL						Dragging;
	FVector						OrigCursor;
	FVector						MouseScreenPos, MouseClientPos;
	FVector						TerrainPointAtLocation;
	UBOOL						bLockOnSelectedActors;
	AActor*						LockedActor;
	FLOAT						SavedOrthoZoom, SavedFovAngle;
	INT							SavedShowFlags, SavedRendMap, SavedMisc1, SavedMisc2;

	UViewport();
	void Destroy();
	void Serialize(FArchive& Ar);
	void Serialize(const TCHAR* Data, EName MsgType);		// A line for the console.

	// UPlayer interface.
	void ReadInput(FLOAT DeltaSeconds);
	BYTE GetGamepadID()										{ return GamepadID; }
	BYTE GetAnalogButtonAmount(INT ButtonIndex);
	virtual UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);

	// Drawing.
	virtual UBOOL Lock(BYTE* HitData = NULL, INT* HitSize = NULL);
	virtual void Unlock();
	virtual void Present();
	FLOAT GetMaterialTime() const;							// The time that animated materials are drawn with.

	// The window of the system.
	virtual void OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY) = 0;
	virtual void CloseWindow() = 0;
	virtual UBOOL IsFullscreen() = 0;
	virtual UBOOL ResizeViewport(DWORD BlitType, INT X = INDEX_NONE, INT Y = INDEX_NONE, UBOOL bSaveSize = 1) = 0;
	virtual void UpdateWindowFrame() = 0;
	virtual void Repaint(UBOOL Blit, FLOAT DeltaSeconds = 0.f) = 0;
	virtual void* GetWindow() = 0;
	virtual void* GetNativeWindow()							{ return GetWindow(); }
	virtual UBOOL EnsurePlatformWindow(INT NewX, INT NewY)	{ return 1; }
	virtual void TryRenderDevice(const TCHAR* ClassName, INT NewX, INT NewY, UBOOL Fullscreen) {}

	// Input.
	virtual void UpdateInput(UBOOL Reset, FLOAT DeltaSeconds) = 0;
	virtual void SetModeCursor() = 0;
	virtual void SetMouseCapture(UBOOL Capture, UBOOL Clip, UBOOL FocusOnly = 0) = 0;
	virtual UBOOL SetDrag(UBOOL NewDrag);					// Returns whether the mouse was dragging something before.
	virtual void UpdateMousePosition()						{}
	virtual UBOOL IsMouseRelative()							{ return 0; }
	virtual UBOOL SkipsMovie()								{ return 0; }	// Reads the input during a movie: was something pressed?
	virtual TCHAR* GetLocalizedKeyName(EInputKey Key) = 0;
	void UpdateGamepad(FLOAT DeltaSeconds);
	void SetGamepadID(INT NewGamepadID);

	// Hits.
	void PushHit(const struct HHitProxy& Hit, INT Size);
	void PopHit(UBOOL bForce);
	void ExecuteHits(const FHitCause& Cause, BYTE* HitData, INT HitSize, TCHAR* HitOverrideClass = NULL, FColor* HitColor = NULL, AActor** HitActor = NULL);

	// The way it shows the level.
	UBOOL IsWire() const;
	UBOOL IsOrtho() const									{ return Actor && Actor->RendMap >= REN_OrthXY && Actor->RendMap <= REN_OrthYZ; }
	UBOOL IsPerspective() const;
	UBOOL IsLit() const;
	UBOOL IsDepthComplexity() const							{ return Actor && Actor->RendMap == REN_DepthComplexity; }
	UBOOL IsRealtime() const								{ return Actor && (Actor->ShowFlags & (SHOW_RealTime | SHOW_PlayerCtrl)); }
	void LockOnActor(AActor* InActor);

	void ExecMacro(const TCHAR* Filename, FOutputDevice& Ar = *GLog);	// Commands from a file.
	INT GetViewportIndex();									// In the list of the client, or INDEX_NONE.
	UBOOL InitializeURL(FURL& Url);							// Adds the options of this player.
	virtual void SetClientTravel(const TCHAR* NextURL, UBOOL bItems, ETravelType NextTravelType);

	static void RefreshAll()
	{
		for (TObjectIterator<UViewport> It; It; ++It)
			It->DirtyViewport = 1;
	}
};
