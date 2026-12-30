// Streams of single bits, the form in which the network sends everything. Bits go into a byte from the lowest one up.
//
// SerializeInt and WriteInt store a number below Max in as few bits as it needs: a bit that would bring the number to
// Max or above cannot be set, so it is not sent.
#pragma once

struct CORE_API FBitWriter : public FArchive
{
	friend struct FBitWriterMark;

	FBitWriter() : ByteCount(0), Num(0) {}
	FBitWriter(INT InByteCount);
	void Reset();		// Empties it, the size stays.

	// What does not fit any more is left out as a whole and sets the error flag.
	void Serialize(void* Data, INT LengthBytes);
	void SerializeBits(void* Data, INT LengthBits);
	void SerializeInt(DWORD& Value, DWORD Max)	{ WriteInt(Value, Max); }
	void WriteInt(DWORD Value, DWORD Max);
	void WriteBit(BYTE Bit);

	BYTE* GetData()				{ return (BYTE*)Buffer.GetData(); }
	INT GetNumBits() const		{ return Num; }
	INT GetNumBytes() const		{ return (Num + 7) / 8; }
	INT GetMaxBits() const		{ return ByteCount * 8; }
	INT GetByteCount() const	{ return ByteCount; }
	void SetOverflowed()		{ ArIsError = 1; }

private:
	TArray<BYTE>	Buffer;		// Everything behind the written bits is zero.
	INT				ByteCount;
	INT				Num;

	void Begin();
	bool HasRoom(SQWORD Bits);
};

// Remembers how far a stream was written, to take back what is written after it.
struct CORE_API FBitWriterMark
{
	FBitWriterMark() : Num(0), bWasError(0) {}
	FBitWriterMark(FBitWriter& Writer) : Num(Writer.Num), bWasError(Writer.ArIsError) {}
	INT GetNumBits() const		{ return Num; }
	void Pop(FBitWriter& Writer);

private:
	INT		Num;
	UBOOL	bWasError;
};

struct CORE_API FBitReader : public FArchive
{
	FBitReader(BYTE* Data = NULL, INT CountBits = 0);
	void SetData(FBitReader& Source, INT CountBits);	// Takes the next bits of another stream.

	// Reading past the end gives zeros and sets the error flag.
	void Serialize(void* Data, INT LengthBytes);
	void SerializeBits(void* Data, INT LengthBits);
	void SerializeInt(DWORD& Value, DWORD Max);
	DWORD ReadInt(DWORD Max);
	BYTE ReadBit();

	BYTE* GetData()				{ return (BYTE*)Buffer.GetData(); }
	INT GetNumBits() const		{ return Num; }
	INT GetNumBytes() const		{ return (Num + 7) / 8; }
	INT GetPosBits() const		{ return Pos; }
	UBOOL AtEnd()				{ return ArIsError || Pos == Num; }
	INT TotalSize()				{ return (Num + 7) / 8; }
	void SetOverflowed()		{ ArIsError = 1; }

private:
	TArray<BYTE>	Buffer;
	INT				Num;
	INT				Pos;

	bool HasLeft(SQWORD Bits);
};
