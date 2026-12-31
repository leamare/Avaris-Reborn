// Where a player goes: "protocol://host:port/map/portal?option?option#portal".
#pragma once

class ENGINE_API FURL
{
public:
	// The order belongs to the scripts (GameEngine.URL).
	FString			Protocol;			// "unreal" is the game itself, others are for the browser.
	FString			Host;				// Empty for this computer.
	INT				Port;
	FString			Map;
	TArray<FString>	Op;					// "Name=Value", or only a word.
	FString			Portal;				// Where in the map to start.
	UBOOL			Valid;

	// Section URL of the settings.
	static FString DefaultProtocol, DefaultName, DefaultMap, DefaultLocalMap, DefaultHost, DefaultPortal, DefaultMapExt, DefaultSaveExt;
	static INT DefaultPort;
	static void StaticInit();
	static void StaticExit();

	FURL(const TCHAR* LocalMap = NULL);
	// Partial takes the options of Base along, relative its place too. Absolute only takes what belongs to the player.
	FURL(const FURL* Base, const TCHAR* Text, ETravelType Type);

	UBOOL IsInternal() const;			// Something that the game opens itself.
	UBOOL IsLocalInternal() const;		// And without a network.

	// Match includes the "=": GetOption(TEXT("Name="), TEXT("")).
	UBOOL HasOption(const TCHAR* Option) const;
	const TCHAR* GetOption(const TCHAR* Match, const TCHAR* Default) const;
	void AddOption(const TCHAR* Option);				// Replaces one with the same name.
	void LoadURLConfig(const TCHAR* Section, const TCHAR* Filename = NULL);
	void SaveURLConfig(const TCHAR* Section, const TCHAR* Item, const TCHAR* Filename = NULL) const;

	FString String(UBOOL bWithProtocol = 0) const;
	UBOOL operator==(const FURL& Other) const;			// The portal does not count.

	ENGINE_API friend FArchive& operator<<(FArchive& Ar, FURL& URL);

private:
	UBOOL Parse(const FURL* Base, const TCHAR* Text, ETravelType Type);
	INT ParsePlace(FString Place, const FURL* Player);
	void AddPlayerOptions(const FURL& Player);
};
