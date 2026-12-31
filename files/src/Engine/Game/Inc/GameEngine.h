// The engine of the game: levels, travel between them, saved games.
#pragma once

class ENGINE_API UGameEngine : public UEngine
{
	DECLARE_CLASS(UGameEngine, UEngine, CLASS_Config|CLASS_Transient, Engine)

	// The order belongs to the scripts (GameEngine.uc).
	ULevel*					GLevel;						// Where the game takes place.
	ULevel*					GEntry;						// A small level that is always there, for a player without another one.
	UPendingLevel*			GPendingLevel;				// The server or demo that is about to be joined.
	FURL					LastURL;
	TArrayNoInit<FString>	ServerActors;
	TArrayNoInit<FString>	ServerPackages;				// What clients need besides the map and the game.
	FStringNoInit			MainMenuClass;
	FStringNoInit			ConnectingMenuClass;
	FStringNoInit			DisconnectMenuClass;
	FStringNoInit			LoadingClass;

	UGameEngine() : LastURL(TEXT("")) {}
	void Serialize(FArchive& Ar);
	void Destroy();

	// UEngine.
	void Init();
	void Tick(FLOAT DeltaSeconds);
	void Draw(UViewport* Viewport, FLOAT DeltaSeconds, UBOOL Blit = 1, BYTE* HitData = NULL, INT* HitSize = NULL);
	FLOAT GetMaxTickRate();
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);
	void MouseDelta(UViewport* Viewport, DWORD Buttons, FLOAT DX, FLOAT DY);
	void MousePosition(UViewport* Viewport, DWORD Buttons, FLOAT X, FLOAT Y);
	void MouseWheel(UViewport* Viewport, DWORD Buttons, INT Delta)						{}
	void Click(UViewport* Viewport, DWORD Buttons, FLOAT X, FLOAT Y)					{}
	void UnClick(UViewport* Viewport, DWORD Buttons, INT MouseX, INT MouseY)			{}
	void SetClientTravel(UPlayer* Player, const TCHAR* NextURL, UBOOL bItems, ETravelType TravelType);
	INT ChallengeResponse(INT Challenge);
	void SetProgress(const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds);

	// Goes to a map, a server or a saved game. Gives 0 with an empty Error while it connects to a server.
	UBOOL Browse(FURL URL, const TMap<FString, FString>* TravelInfo, FString& Error);
	void CancelPending();

	// NULL with a reason in Error if a package differs from the server's. bQuiet: the player does not see the reason.
	ULevel* LoadMap(const FURL& URL, UPendingLevel* Pending, const TMap<FString, FString>* TravelInfo, FString& Error, UBOOL bQuiet = 0);
	void UnloadMap(const TCHAR* SaveAs = NULL);			// Without its players, for the way back.

	void SaveGame(INT Position);
	void BuildServerMasterMap(UNetDriver* NetDriver, ULevel* InLevel);					// Packages that clients need.

private:
	// Frames.
	void UpdateMouseCapture();
	void UpdateDetail(FLOAT DeltaSeconds);
	void TickLevels(FLOAT DeltaSeconds);
	void TickPending(FLOAT DeltaSeconds);
	void PaintProgress();
	void UpdateConnectingMessage();
	void Precache(UViewport* Viewport, BYTE* HitData, INT* HitSize, AActor* CameraActor, const FVector& Location, const FRotator& Rotation);
	UViewport* GetMainViewport() const;

	// Travel.
	UBOOL TravelServer(FLOAT DeltaSeconds);
	UBOOL TravelClient();
	UBOOL BrowseFailed(const FURL& URL, FString& Error);
	UBOOL BrowseSaved(INT Position, FString& Error);
	UBOOL BrowseServer(const FURL& URL);
	void CloseServerConnections();

	// Levels.
	void NotifyLevelChange();
	void DissociateViewports();
	void MatchViewportsToActors(ULevel* Level, const FURL& URL);
	void ActivatePending(UPendingLevel* Pending);
	void CollectOldLevel();
	void CreateGame(const FString& GameClass);
	void StartLevel(const FURL& URL, const FString& Options);
	UBOOL VerifyPackages(const FURL& URL, UPendingLevel* Pending, FString& Error);
	void Listen();

	// Commands.
	UBOOL ExecTravel(const TCHAR* Cmd, FOutputDevice& Ar);
	UBOOL ExecGame(const TCHAR* Cmd, FOutputDevice& Ar);
	void Disconnect(const TCHAR* Cmd, FOutputDevice& Ar);
	void Cancel();
	UBOOL RefusesSet(const TCHAR* Cmd) const;
};
