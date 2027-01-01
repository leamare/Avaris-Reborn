// Part of the class USplitScreenMgr, EngineClasses.h includes it there.
//
// Up to four players at one computer. Each has a view with a part of the window; over them lies the overlay, a view as
// large as the window with the menus of all. In the menu level only the overlay is drawn.
	void Init(UClient* InClient)							{ check(InClient); Client = InClient; }

	// Another player: here a new one in the level, in a network game a request to the server. Without a viewport they
	// get a new one.
	APlayerController* CreateSplitPlayer(UViewport* Viewport, INT GamepadID);
	UViewport* CreateSplitViewport();
	UBOOL RemoveSplitViewport(UViewport* Viewport);
	void ResetState();										// Removes all of them.

	void MatchSplitViewportsToActors();						// After a level was loaded.
	void NotifyLevelChange();
	void NotifyReceivedClientPlayer();						// The server has let the first player in.

	UBOOL IsSplitScreenViewport(UViewport* Viewport);
	UBOOL IsOverlayViewport(UViewport* Viewport)			{ return Viewport && Viewport == OverlayView; }
	INT NumActiveSplitViews()								{ return ActiveSplitViews.Num(); }
	UViewport* GetSplitView(INT Index)						{ return ActiveSplitViews.IsValidIndex(Index) ? ActiveSplitViews(Index) : NULL; }

	void ShareMenus(UViewport* Viewport);					// Tells the menus of the first view of a new one.

	void UpdateSplitViewports();
	void UpdateSizes();
	void UpdateHuds();
	void UpdateDetailLevels();
	void UpdateDisplayFlags();

private:
	UBOOL IsMenuLevel();
	UViewport* OpenView();									// With the console of the first one.
	void SetupFirstView();
	void SetupOverlay();
	void RemoveOverlay();
	void ReleaseView(UViewport* Viewport);
	void SetDetail(UViewport* Viewport, const FSplitScreenDetailLevel& Detail);
public:
