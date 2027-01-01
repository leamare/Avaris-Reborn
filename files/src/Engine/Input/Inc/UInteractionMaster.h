// The master gives keys, time and the canvas to the menu, the console and all others. This is part of the class.
UBOOL Exec(const TCHAR* Command, FOutputDevice& Ar);
UBaseGUIController* GetGUIController(UViewport* Viewport);

INT MasterProcessKeyType(EInputKey Key, TCHAR Character);				// 1: the game does not get it.
UBOOL TypeForeignLetter(const FString& Letter);							// One with a mark. Returns whether a text took it.
INT MasterProcessKeyEvent(EInputKey Key, EInputAction State, FLOAT Delta);
INT MasterProcessJoyInput(INT Controller, EInputKey Key, FLOAT Axis)	{ return MasterProcessKeyEvent(Key, IST_Axis, Axis); }
void MasterProcessTick(FLOAT DeltaSeconds);
void MasterProcessPreRender(UViewport* Viewport);
void MasterProcessPostRender(UViewport* Viewport);
void MasterProcessMessage(const FString& Text, FLOAT Seconds);
