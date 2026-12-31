// Whoever plays: a viewport on this computer or the connection of somebody else.
#pragma once

class ENGINE_API UPlayer : public UObject, public FOutputDevice, public FExec
{
	DECLARE_ABSTRACT_CLASS(UPlayer, UObject, CLASS_Transient|CLASS_Config, Engine)

	// The order belongs to the scripts (Player.uc).
	APlayerController*					Actor;
	UInteraction*						Console;
	BITFIELD							bWindowsMouseAvailable:1;	// The menus have the mouse.
	BITFIELD							bShowWindowsMouse:1;
	BITFIELD							bSuspendPrecaching:1;
	BITFIELD							bFullScreen:1;
	FLOAT								WindowsMouseX;
	FLOAT								WindowsMouseY;
	INT									CurrentNetSpeed, ConfiguredInternetSpeed, ConfiguredLanSpeed;	// Bytes per second.
	BYTE								SelectedCursor;
	class UInteractionMaster*			InteractionMaster;
	TArrayNoInit<class UInteraction*>	LocalInteractions;
	class UBaseGUIController*			GUIController;

	UPlayer() {}
	void Serialize(FArchive& Ar)							{ Super::Serialize(Ar); }	// The log has a function with this name too.
	virtual void Destroy();

	// Asks the level, everything in it that belongs to the player, and then the engine.
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);

	virtual void ReadInput(FLOAT DeltaSeconds) = 0;
	virtual BYTE GetAnalogButtonAmount(INT ButtonIndex)		{ return 255; }		// How far it is pressed.
	virtual BYTE GetGamepadID()								{ return 254; }
	DECLARE_FUNCTION(execGetAnalogButtonAmount);
	DECLARE_FUNCTION(execGetGamepadID);
};
