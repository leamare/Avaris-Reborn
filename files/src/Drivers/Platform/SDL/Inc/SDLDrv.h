// The window, keyboard, mouse and controllers of the game through SDL 3.
#pragma once

#include <SDL3/SDL.h>

#include "Engine.h"

#define AVARIS_WINDOW_TITLE "Unreal Championship 2"

class FSDLStartupScreens;

#ifndef SDLDRV_API
#define SDLDRV_API DLL_IMPORT
#endif

class SDLDRV_API USDLClient : public UClient
{
	DECLARE_CLASS(USDLClient, UClient, CLASS_Transient | CLASS_Config, SDLDrv)

	// Configuration.
	BITFIELD	StartupFullscreen;
	BITFIELD	ShowStartupScreens;
	BITFIELD	UseJoystick;		// Read one device as a plain joystick with numbered buttons instead of gamepads.
	BITFIELD	IgnoreHat;
	INT			JoystickNumber;
	INT			JoystickHatNumber;

	SDL_Joystick*		Joystick = nullptr;	// Only with UseJoystick.
	SDL_Gamepad*		Gamepads[FGamepadState::MAX_GAMEPADS] = {};
	DWORD				PressedStart = 0;	// One bit for each gamepad.
	struct
	{
		FLOAT			X, Y;
		Uint64			Time;			// Of the last value, in nanoseconds.
	}					Gyros[FGamepadState::MAX_GAMEPADS] = {};	// How far each gamepad was turned since ReadGamepad.
	FSDLStartupScreens*	StartupScreens = nullptr;

	USDLClient() {}
	void StaticConstructor();

	// UObject interface.
	void Destroy() override;
	void ShutdownAfterError() override;

	// UClient interface.
	void Init(UEngine* InEngine) override;
	void ShowViewportWindows(DWORD, INT) override {}
	void EnableViewportWindows(DWORD, INT) override {}
	void Tick(FLOAT DeltaSeconds) override;
	UBOOL Exec(const TCHAR* Command, FOutputDevice& Ar = *GLog) override { return UClient::Exec(Command, Ar); }
	UViewport* NewViewport(const FName Name) override;
	void MakeCurrent(UViewport* Viewport) override;
	UViewport* GetLastCurrent() override { return LastCurrent; }
	void GetInitScreenSize(INT& SizeX, INT& SizeY) override;
	UBOOL ShowsStartupScreens() override { return StartupScreens != nullptr; }
	UBOOL ReadGamepad(INT Index, FGamepadState& State) override;
	void RumbleGamepad(INT Index, _WORD LeftMotor, _WORD RightMotor) override;

	void OpenJoystick();
	void AddGamepad(SDL_JoystickID Id);
	void RemoveGamepad(SDL_JoystickID Id);
	INT FindGamepad(SDL_JoystickID Id) const;
	void GamepadTurned(const SDL_GamepadSensorEvent& Event);
	void LetPlayersJoin();
	void DrawSharedWindow();
};

class SDLDRV_API USDLViewport : public UViewport
{
	DECLARE_CLASS(USDLViewport, UViewport, CLASS_Transient, SDLDrv)
	DECLARE_WITHIN(USDLClient)

	SDL_Window*	Window = nullptr;	// Created by the renderer, see SDLSetVideoMode.
	USDLViewport* Host = nullptr;	// The first viewport if this one is only a part of its window.
	DWORD		BlitFlags = 0;

	USDLViewport();

	// UObject interface.
	void Destroy() override;
	void ShutdownAfterError() override;

	// Windows and modes: SDLViewport.cpp.
	void OpenWindow(DWORD ParentWindow, UBOOL Temporary, INT NewX, INT NewY, INT OpenX, INT OpenY) override;
	void CloseWindow() override;
	void UpdateWindowFrame() override;
	void* GetWindow() override { return Window; }
	void* GetNativeWindow() override;
	UBOOL EnsurePlatformWindow(INT NewX, INT NewY) override;
	UBOOL IsFullscreen() override { return ((Host ? Host : this)->BlitFlags & BLIT_Fullscreen) != 0; }
	UBOOL ResizeViewport(DWORD NewBlitFlags, INT NewX = INDEX_NONE, INT NewY = INDEX_NONE, UBOOL SaveSize = true) override;
	void TryRenderDevice(const TCHAR* ClassName, INT NewX, INT NewY, UBOOL Fullscreen) override;
	void Repaint(UBOOL Blit, FLOAT DeltaSeconds = 0.f) override;
	UBOOL Exec(const TCHAR* Command, FOutputDevice& Ar) override;
	void ToggleFullscreen();
	void EndFullscreen();

	// Keyboard, mouse and controllers: SDLInput.cpp.
	void UpdateInput(UBOOL Reset, FLOAT DeltaSeconds) override;
	void SetMouseCapture(UBOOL Capture, UBOOL Clip, UBOOL FocusOnly) override;
	void UpdateMousePosition() override;
	UBOOL IsMouseRelative() override;
	UBOOL SkipsMovie() override;
	void SetModeCursor() override {}
	TCHAR* GetLocalizedKeyName(EInputKey Key) override;

private:
	// Mouse motion since the last frame.
	struct FMotion
	{
		bool	Moved = false;
		FLOAT	SteerX = 0.f, SteerY = 0.f;		// While the pointer is hidden.
		FLOAT	PointX = 0.f, PointY = 0.f;		// Of the desktop's pointer over a menu.
	};

	bool	MouseCaptured = false;
	bool	MouseClipped = false;
	bool	MouseStateKnown = false;	// Not before the first SetMouseCapture for a window.
	bool	MouseCentered = false;
	TCHAR	LatinCharacter = 0;			// Of the key pressed last, without shift.

	UBOOL Send(EInputKey Key, EInputAction Action, FLOAT Delta = 0.f);
	bool IsMenuActive() const;
	bool IsTyping() const;
	bool UpdateTextInput();
	void UpdateMouseMode();
	void HandleEvent(const SDL_Event& Event, FMotion& Motion);
	void KeyPressed(const SDL_KeyboardEvent& Event);
	bool UseClipboard(const SDL_KeyboardEvent& Event);
	void TextWritten(const char* Text);
	void MouseMoved(const SDL_MouseMotionEvent& Event, FMotion& Motion);
	void WheelTurned(const SDL_MouseWheelEvent& Event);
	void SendMotion(const FMotion& Motion);
	void ReadJoystick(FLOAT DeltaSeconds);
	bool ExecWindow(const TCHAR* Command, FOutputDevice& Ar);
	bool ExecDisplay(const TCHAR* Command, FOutputDevice& Ar);
	bool ExecRenderer(const TCHAR* Command, FOutputDevice& Ar);
	void SetResolution(const TCHAR* Size);
};
