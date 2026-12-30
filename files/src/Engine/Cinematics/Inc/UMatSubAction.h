	// Methods of UMatSubAction, something that happens during an action.

	void PostEditChange();
	// Is it still to go on? After its end it is updated once more.
	virtual UBOOL Update(FLOAT ScenePct, class ASceneManager* Scene);
	virtual UBOOL IsRunning();
	virtual FString GetStatString();

protected:
	FString GetStatusDesc();
	// How much of its time has passed.
	FLOAT GetShare(FLOAT ScenePct) const;
	// The value at this time. A range without a beginning begins with the present value.
	FLOAT GetValue(FRange& Range, FLOAT Present, FLOAT ScenePct) const;
	FString DescribeRange(const FRange& Range);
public:
