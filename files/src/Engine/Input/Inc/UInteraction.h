// What an interaction can do natively. The master only asks those that have set bNativeEvents. This is part of the class.
virtual void Initialize();
virtual void NativeMessage(const FString Text, FLOAT Seconds)			{}
virtual UBOOL NativeKeyType(BYTE& Key, TCHAR Character)					{ return 0; }		// 1: no one else gets it.
virtual UBOOL NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta)		{ return 0; }
virtual void NativeTick(FLOAT DeltaSeconds)								{}
virtual void NativePreRender(UCanvas* Canvas)							{}					// Before the scene.
virtual void NativePostRender(UCanvas* Canvas)							{}					// On top of it.
