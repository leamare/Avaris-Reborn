// Started from the network code of OpenUT2k4 (Net/UE2NetConnection.h, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
//
// A packet:  number, then acknowledgements and bunches in any order, a last bit 1 and zeros up to the next byte.
//   acknowledgement:  1, number of the packet
//   bunch:            0, control [open, close], reliable, channel, [sequence if reliable], [type if reliable or open], bits of data, data
// Numbers of packets and sequences are sent without their upper bits. Both sides count on and restore them.
#pragma once

enum { MAX_PACKETID = 16384 };			// Packets are told apart as long as less than half of these are on the way.
enum { MAX_CHSEQUENCE = 1024 };			// The same for the reliable bunches of a channel.
enum { RELIABLE_BUFFER = 128 };			// Reliable bunches of a channel that can wait for an acknowledgement.
enum { MAX_BUNCH_HEADER_BITS = 64 };
enum { MAX_PACKET_HEADER_BITS = 16 };
enum { MAX_PACKET_TRAILER_BITS = 1 };
enum { MAX_STRING_SERIALIZE_SIZE = 2048 };	// With the zero at the end.

enum EChannelType
{
	CHTYPE_None = 0,
	CHTYPE_Control = 1,		// Texts.
	CHTYPE_Actor = 2,
	CHTYPE_File = 3,
	CHTYPE_MAX = 8,
};

// The full number that is next to Reference, for the lower part of it that was received.
inline INT RestoreNumber(INT Received, INT Reference, INT Range)
{
	return Reference + ((Received - Reference + Range / 2) & (Range - 1)) - Range / 2;
}

// What a packet says about a bunch.
struct ENGINE_API FBunchHeader
{
	INT		PacketId = INDEX_NONE;	// The packet it came in or was sent in last.
	INT		ChSequence = 0;
	INT		DataBits = 0;
	BYTE	ChIndex = 0;
	BYTE	ChType = CHTYPE_None;
	bool	bOpen = false;
	bool	bClose = false;
	bool	bReliable = false;

	// Reading leaves the lower part of the sequence, see RestoreNumber.
	void Read(FBitReader& Reader, INT MaxPacket);
	void Write(FBitWriter& Writer, INT MaxPacket) const;
};
