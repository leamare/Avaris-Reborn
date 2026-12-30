// Plays a vibration. This is part of the class.
void GetRumbleState(FLOAT DeltaSeconds, _WORD& Left, _WORD& Right);		// How strong the motors are now, up to 65535.

private:
void Advance(FLOAT DeltaSeconds);
_WORD GetStrength(BYTE Shape, BYTE Percent, FLOAT DeltaSeconds, FLOAT Duration) const;
public:
