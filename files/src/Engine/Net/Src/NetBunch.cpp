// Started from the network code of OpenUT2k4 (Net/UE2ServerConnection.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
//
// Bunches and what a packet says about them.
#include "Engine.h"
#include "UnNet.h"

void FBunchHeader::Read(FBitReader& Reader, INT MaxPacket)
{
	const bool bControl = Reader.ReadBit() != 0;
	bOpen = bControl && Reader.ReadBit();
	bClose = bControl && Reader.ReadBit();
	bReliable = Reader.ReadBit() != 0;
	ChIndex = Reader.ReadInt(UNetConnection::MAX_CHANNELS);
	ChSequence = bReliable ? Reader.ReadInt(MAX_CHSEQUENCE) : 0;
	ChType = (bReliable || bOpen) ? Reader.ReadInt(CHTYPE_MAX) : CHTYPE_None;
	DataBits = Reader.ReadInt(MaxPacket * 8);
}

void FBunchHeader::Write(FBitWriter& Writer, INT MaxPacket) const
{
	const bool bControl = bOpen || bClose;
	Writer.WriteBit(bControl);
	if (bControl)
	{
		Writer.WriteBit(bOpen);
		Writer.WriteBit(bClose);
	}
	Writer.WriteBit(bReliable);
	Writer.WriteInt(ChIndex, UNetConnection::MAX_CHANNELS);
	if (bReliable)
		Writer.WriteInt(ChSequence & (MAX_CHSEQUENCE - 1), MAX_CHSEQUENCE);
	if (bReliable || bOpen)
		Writer.WriteInt(ChType, CHTYPE_MAX);
	Writer.WriteInt(DataBits, MaxPacket * 8);
}

FInBunch::FInBunch(UNetConnection* InConnection)
:	Connection(InConnection)
{
	ArMaxSerializeSize = MAX_STRING_SERIALIZE_SIZE;
}

FArchive& FInBunch::operator<<(FName& Name)
{
	Connection->PackageMap->SerializeName(*this, Name);
	return *this;
}

FArchive& FInBunch::operator<<(UObject*& Object)
{
	Connection->PackageMap->SerializeObject(*this, UObject::StaticClass(), Object);
	return *this;
}

FOutBunch::FOutBunch()
:	FBitWriter(0)
{}

// The size is what fits into an empty packet. Whoever writes more sees the error and can split or leave out something.
FOutBunch::FOutBunch(UChannel* InChannel, UBOOL bInClose)
:	FBitWriter((InChannel->Connection->MaxPacket * 8 - MAX_PACKET_HEADER_BITS - MAX_BUNCH_HEADER_BITS - MAX_PACKET_TRAILER_BITS) / 8)
,	Channel(InChannel)
{
	ChIndex = InChannel->ChIndex;
	ChType = InChannel->ChType;
	bClose = bInClose != 0;

	// The last place is kept for closing.
	if (Channel->NumOutRec >= RELIABLE_BUFFER - (bClose ? 0 : 1))
		SetOverflowed();
}

FArchive& FOutBunch::operator<<(FName& Name)
{
	Channel->Connection->PackageMap->SerializeName(*this, Name);
	return *this;
}

FArchive& FOutBunch::operator<<(UObject*& Object)
{
	Channel->Connection->PackageMap->SerializeObject(*this, UObject::StaticClass(), Object);
	return *this;
}
