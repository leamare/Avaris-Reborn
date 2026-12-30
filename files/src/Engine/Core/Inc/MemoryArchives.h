// Archives that write to an array of bytes and read from it.
#pragma once

class FBufferWriter : public FArchive
{
public:
	FBufferWriter(TArray<BYTE>& InBytes) : Bytes(InBytes), Pos(0)	{ ArIsSaving = 1; }

	void Serialize(void* Data, INT Length)
	{
		if (Length > Bytes.Num() - Pos)
			Bytes.Add(Pos + Length - Bytes.Num());
		if (Length)
			appMemcpy(&Bytes(Pos), Data, Length);
		Pos += Length;
	}
	INT Tell()				{ return Pos; }
	void Seek(INT NewPos)	{ Pos = NewPos; }
	INT TotalSize()			{ return Bytes.Num(); }

private:
	TArray<BYTE>&	Bytes;
	INT				Pos;
};

// Has the array itself.
class FBufferArchive : public FBufferWriter, public TArray<BYTE>
{
public:
	FBufferArchive() : FBufferWriter((TArray<BYTE>&)*this) {}
};

class FBufferReader : public FArchive
{
public:
	FBufferReader(const TArray<BYTE>& InBytes) : Bytes(InBytes), Pos(0)		{ ArIsLoading = ArIsTrans = 1; }

	void Serialize(void* Data, INT Length)
	{
		check(Length >= 0 && Length <= Bytes.Num() - Pos);
		if (Length)
			appMemcpy(Data, &Bytes(Pos), Length);
		Pos += Length;
	}
	INT Tell()				{ return Pos; }
	void Seek(INT NewPos)	{ check(NewPos >= 0 && NewPos <= Bytes.Num()); Pos = NewPos; }
	INT TotalSize()			{ return Bytes.Num(); }
	UBOOL AtEnd()			{ return Pos >= Bytes.Num(); }

private:
	const TArray<BYTE>&	Bytes;
	INT					Pos;
};
