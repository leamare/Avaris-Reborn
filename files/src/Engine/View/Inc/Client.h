// Everything that a computer with a player has: windows, gamepads and the settings of the picture.
#pragma once

// Whose buttons prompts show while a gamepad is in use.
enum EGamepadGlyphs
{
	GAMEPADGLYPHS_Auto,										// Of the connected gamepad.
	GAMEPADGLYPHS_Xbox,
	GAMEPADGLYPHS_PlayStation,
};

// When turning the gamepad itself turns the view.
enum EGyroAim
{
	GYROAIM_Off,
	GYROAIM_Always,
	GYROAIM_Zoomed,											// While a scope makes the view narrower.
};

class ENGINE_API UClient : public UObject
{
	DECLARE_ABSTRACT_CLASS(UClient, UObject, CLASS_Config, Engine)

	UEngine*					Engine;
	TArray<UViewport*>			Viewports;					// The first one is the window of the game.
	UViewport*					LastCurrent;
	class UInteractionMaster*	InteractionMaster;
	class UViewportMgr*			ViewportMgr;
	class USplitScreenMgr*		SplitScreenMgr;
	class ULoadSaveManager*		LoadSaveManager;
	UEnum*						PTextureDetail;
	UEnum*						PGamepadGlyphs;
	UEnum*						PGyroAim;

	// Settings.
	INT							WindowedViewportX, WindowedViewportY;
	INT							FullscreenViewportX, FullscreenViewportY;
	INT							FrameRateLimit;				// Frames per second to stay below, 0 for the display's rate.
	FLOAT						MinDesiredFrameRate;
	FLOAT						Brightness, Contrast, Gamma;
	INT							TextureLODSet[LODSET_MAX];
	FLOAT						MaxDistortion;				// How far heat and shields move the picture, in pixels.
	FLOAT						MouseSensitivityX;			// The player's profile has those of the gamepad.
	FLOAT						MouseSensitivityY;
	FLOAT						GyroSensitivity;			// 1: the view turns as far as the gamepad.
	BITFIELD					InvertMouse;
	BITFIELD					CaptureMouse;
	BITFIELD					NoLighting;
	BITFIELD					Decals;
	BITFIELD					NoDynamicLights;
	BITFIELD					Coronas;
	BITFIELD					DecoLayers;
	BITFIELD					Projectors;
	BITFIELD					ReportDynamicUploads;
	BYTE						GamepadGlyphs;				// EGamepadGlyphs
	BYTE						GyroAim;					// EGyroAim
	BITFIELD					WideView GCC_PACK(4);		// A window wider than 4:3 shows more at the sides.
	BITFIELD					WideHud;					// And has the HUD at its edges.
	BITFIELD					KeyPictures;				// Prompts show pictures of keys, not only their names.
	BITFIELD					OutlineText;				// Letters and shapes of the menus are drawn in the size of the window, see FOutlineText and FOutlineShapes.

	// Stretches the brightness of the scene, see FSceneLevels. The scripts turn it off for menus and split screen.
	UBOOL						DynamicGamma;

	UClient();
	void StaticConstructor();
	void Serialize(FArchive& Ar);
	void Destroy();
	void PostEditChange();
	void SaveConfig();										// Leaves out what split screen turned off.

	virtual void Init(UEngine* InEngine) = 0;
	virtual void Tick(FLOAT DeltaSeconds) = 0;
	virtual void Flush(UBOOL AllowPrecache);
	virtual UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog) = 0;

	// Windows.
	virtual UViewport* NewViewport(const FName Name) = 0;
	virtual void MakeCurrent(UViewport* NewViewport) = 0;
	virtual UViewport* GetLastCurrent() = 0;
	virtual void ShowViewportWindows(DWORD ShowFlags, INT DoShow) = 0;
	virtual void EnableViewportWindows(DWORD ShowFlags, INT DoEnable) = 0;
	virtual void GetInitScreenSize(INT& SizeX, INT& SizeY) = 0;	// Of the whole window.
	virtual void ZSortViewports();							// Those that lie over others are drawn later.

	virtual void UpdateGamma();
	virtual void RestoreGamma();
	INT GetTextureLODBias(ELODSet LODSet);					// How many sizes a texture may be larger, or smaller if negative.

	// Gamepads.
	virtual UBOOL ShowsStartupScreens()	{ return 0; }	// Pictures are on the screen while the game starts.
	virtual UBOOL ReadGamepad(INT Index, FGamepadState& State) { return 0; }
	virtual void RumbleGamepad(INT Index, _WORD LeftMotor, _WORD RightMotor) {}
	UBOOL AllowControllerJoin() const;						// Whether the menu lets another player in.
	UBOOL BeginSplitScreen(INT GamepadID);					// For one who pressed Start.
	USplitScreenMgr* GetSplitScreenMgr()					{ return SplitScreenMgr; }
};
