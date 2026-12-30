	// Methods of ALiftCenter, the point on a lift. Its paths lead to the exits and back.

	void AddPaths(class AScout* Scout, UBOOL OnlyChanged);
	void FindBase();

private:
	INT KeyFrameOf(class ALiftExit* Exit);
public:
