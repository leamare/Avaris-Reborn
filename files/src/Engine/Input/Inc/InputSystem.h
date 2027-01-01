// What the keys of a player do.
// Input of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

// A name for a line of commands.
struct FAlias
{
	FName			Alias;
	FStringNoInit	Command;
};

// How far the mouse and the gamepad itself have moved.
struct FPlayerLook
{
	FLOAT			MouseX, MouseY;
	FLOAT			GamepadX, GamepadY;			// Radians.
};

// Each key is bound to a line of commands with | between them. Button, Pulse, Toggle, Count and Axis change variables of
// the player that scripts have marked with "input". All others go to the viewport, when the key is pressed, or when it is
// let go if they begin with OnRelease.
class ENGINE_API UInput : public USubsystem
{
	DECLARE_CLASS(UInput, USubsystem, CLASS_Transient | CLASS_Config, Engine)
	static const TCHAR* StaticConfigName()			{ return TEXT("User"); }

	FAlias			Aliases[40];
	FStringNoInit	Bindings[IK_MAX];
	UViewport*		Viewport;

	UInput();
	void Serialize(FArchive& Ar);
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);

	static void StaticInitInput();					// Once, after the scripts of Engine are loaded.
	void Init(UViewport* InViewport);

	// The driver of the window tells what happens. PreProcess returns 0 if that is no news, Process if the key does nothing.
	UBOOL PreProcess(EInputKey Key, EInputAction State, FLOAT Delta = 0.f);
	UBOOL Process(FOutputDevice& Ar, EInputKey Key, EInputAction State, FLOAT Delta = 0.f);
	void DirectAxis(EInputKey Key, FLOAT Length, FLOAT Delta);		// How far a stick is tilted, from -1 to 1.
	void ReadInput(FLOAT DeltaSeconds, FOutputDevice& Ar);			// At the end of each frame. -1: nothing moves.
	void ResetInput();												// Lets go of all keys.

	// How far the mouse and the gamepad itself have moved since the last call. They have a way of their own, past the
	// curve for sticks in the scripts.
	static FPlayerLook ConsumeLook(UViewport* Viewport);
	void TurnGamepad(FLOAT X, FLOAT Y)				{ Look.GamepadX += X; Look.GamepadY += Y; }

	const TCHAR* GetKeyName(EInputKey Key) const;					// As in the settings.
	const TCHAR* GetLocalizedKeyName(EInputKey Key) const;			// As the system calls it.
	FString GetKeyLabel(EInputKey Key) const;						// For menus and prompts.
	UBOOL FindKeyName(const TCHAR* KeyName, EInputKey& Key) const;

	BYTE KeyDown(INT Key) const						{ return IsDown[Clamp<INT>(Key, 0, IK_MAX - 1)]; }
	UBOOL IsCommandDown(EInputKey Key) const;						// This key, or another one with the same main command.
	EInputKey FindCommandKey(const TCHAR* Command) const;			// The key or mouse button that has this main command.
	static FString MainCommand(const FString& Binding);				// The first one.
	static UBOOL IsGamepadKey(INT Key)
	{
		return (Key >= IK_Joy1 && Key <= IK_Joy16) || (Key >= IK_JoyU && Key <= IK_JoySlider2) || (Key >= IK_JoyX && Key <= IK_JoyR);
	}
	void SaveBinding(EInputKey Key, const TCHAR* Command);			// For all players, now and the next time.

private:
	UEnum*			KeyNames;
	BYTE			IsDown[IK_MAX];
	FPlayerLook		Look;

	// What is being processed.
	EInputKey		Key;
	EInputAction	Action;
	FLOAT			Delta;
	UBOOL			InAlias;

	void Run(FString Commands, EInputKey InKey, EInputAction InAction, FLOAT InDelta, FOutputDevice& Ar);
	void RunLine(const TCHAR* Commands, FOutputDevice& Ar);
	void MoveAxis(const TCHAR* Text, FOutputDevice& Ar);
	BYTE* FindButton(const TCHAR*& Text, UBOOL AlsoPawn) const;
	void CorrectBindings();
};
