// Started from the network code of OpenUT2k4 (Net/UE2NetBits.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the archives of this engine.
//
// Streams of single bits.
#include "CorePrivate.h"

static const INT NetArchive = 0x80000000;		// The mark in the version of an archive that belongs to the network.

// The bytes that the bits of both sides cover are touched and no others.
static void CopyBits(BYTE* To, INT ToBit, const BYTE* From, INT FromBit, INT Count)
{
	if (((ToBit | FromBit) & 7) == 0)
	{
		const INT Bytes = Count >> 3;
		appMemcpy(To + (ToBit >> 3), From + (FromBit >> 3), Bytes);
		ToBit += Bytes * 8;
		FromBit += Bytes * 8;
		Count &= 7;
	}
	while (Count > 0)
	{
		// As many as the byte that is written to can take.
		const INT Shift = ToBit & 7, FromShift = FromBit & 7;
		const INT Part = Min(8 - Shift, Count);
		const BYTE* Source = From + (FromBit >> 3);
		DWORD Bits = Source[0] >> FromShift;
		if (FromShift + Part > 8)
			Bits |= Source[1] << (8 - FromShift);

		const DWORD Mask = ((1 << Part) - 1) << Shift;
		BYTE& Target = To[ToBit >> 3];
		Target = (BYTE)((Target & ~Mask) | ((Bits << Shift) & Mask));

		ToBit += Part;
		FromBit += Part;
		Count -= Part;
	}
}

/*-----------------------------------------------------------------------------
	Writing.
-----------------------------------------------------------------------------*/

FBitWriter::FBitWriter(INT InByteCount)
:	ByteCount(InByteCount)
,	Num(0)
{
	Buffer.AddZeroed(ByteCount);
	Begin();
}

void FBitWriter::Begin()
{
	ArIsSaving = ArIsPersistent = 1;
	ArNetVer |= NetArchive;
}

void FBitWriter::Reset()
{
	FArchive::Reset();
	Begin();
	Num = 0;
	appMemzero(GetData(), ByteCount);
}

bool FBitWriter::HasRoom(SQWORD Bits)
{
	if (Bits >= 0 && Num + Bits <= GetMaxBits())
		return true;
	SetOverflowed();
	return false;
}

void FBitWriter::WriteBit(BYTE Bit)
{
	if (!HasRoom(1))
		return;
	if (Bit)
		Buffer(Num >> 3) |= 1 << (Num & 7);
	++Num;
}

void FBitWriter::SerializeBits(void* Data, INT LengthBits)
{
	if (!HasRoom(LengthBits))
		return;
	CopyBits(GetData(), Num, (const BYTE*)Data, 0, LengthBits);
	Num += LengthBits;
}

void FBitWriter::Serialize(void* Data, INT LengthBytes)
{
	if (HasRoom((SQWORD)LengthBytes * 8))
		SerializeBits(Data, LengthBytes * 8);
}

void FBitWriter::WriteInt(DWORD Value, DWORD Max)
{
	if (!HasRoom(appCeilLogTwo(Max)))
		return;
	DWORD Written = 0;
	for (DWORD Bit = 1; Bit && Written + Bit < Max; Bit <<= 1)
	{
		WriteBit((Value & Bit) != 0);
		Written |= Value & Bit;
	}
}

void FBitWriterMark::Pop(FBitWriter& Writer)
{
	check(Num <= Writer.Num);
	const INT FirstByte = Num >> 3, EndByte = Writer.GetNumBytes();
	if (FirstByte < EndByte)
	{
		Writer.Buffer(FirstByte) &= (1 << (Num & 7)) - 1;
		appMemzero(Writer.GetData() + FirstByte + 1, EndByte - FirstByte - 1);
	}
	Writer.Num = Num;
	Writer.ArIsError = bWasError;
}

/*-----------------------------------------------------------------------------
	Reading.
-----------------------------------------------------------------------------*/

FBitReader::FBitReader(BYTE* Data, INT CountBits)
:	Num(CountBits)
,	Pos(0)
{
	ArIsLoading = ArIsPersistent = 1;
	ArNetVer |= NetArchive;
	Buffer.AddZeroed(GetNumBytes());
	if (Data)
		appMemcpy(GetData(), Data, GetNumBytes());
}

void FBitReader::SetData(FBitReader& Source, INT CountBits)
{
	Num = CountBits;
	Pos = 0;
	ArIsError = 0;
	Buffer.Empty();
	Buffer.AddZeroed(GetNumBytes());
	Source.SerializeBits(GetData(), CountBits);
}

bool FBitReader::HasLeft(SQWORD Bits)
{
	if (Bits >= 0 && Pos + Bits <= Num)
		return true;
	SetOverflowed();
	return false;
}

BYTE FBitReader::ReadBit()
{
	if (!HasLeft(1))
		return 0;
	const BYTE Bit = (Buffer(Pos >> 3) >> (Pos & 7)) & 1;
	++Pos;
	return Bit;
}

void FBitReader::SerializeBits(void* Data, INT LengthBits)
{
	if (LengthBits > 0)
		appMemzero(Data, (LengthBits + 7) / 8);
	if (!HasLeft(LengthBits))
		return;
	CopyBits((BYTE*)Data, 0, GetData(), Pos, LengthBits);
	Pos += LengthBits;
}

void FBitReader::Serialize(void* Data, INT LengthBytes)
{
	if (HasLeft((SQWORD)LengthBytes * 8))
		SerializeBits(Data, LengthBytes * 8);
	else if (LengthBytes > 0)
		appMemzero(Data, LengthBytes);
}

void FBitReader::SerializeInt(DWORD& Value, DWORD Max)
{
	Value = 0;
	for (DWORD Bit = 1; Bit && Value + Bit < Max; Bit <<= 1)
	{
		if (!HasLeft(1))
			return;
		if (ReadBit())
			Value |= Bit;
	}
}

DWORD FBitReader::ReadInt(DWORD Max)
{
	DWORD Value;
	SerializeInt(Value, Max);
	return Value;
}
