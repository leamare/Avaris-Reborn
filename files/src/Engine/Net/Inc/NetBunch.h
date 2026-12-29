// Started from the network code of OpenUT2k4 (Net/UE2NetConnection.h, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
#pragma once

// A piece of data for one channel. Reliable ones are kept until the other side has them.
class ENGINE_API FOutBunch : public FBitWriter, public FBunchHeader
{
public:
	FOutBunch*	Next = NULL;
	UChannel*	Channel = NULL;
	FLOAT		Time = 0.f;			// When it was sent last.
	bool		bAcknowledged = false;

	FOutBunch();
	// It is in error from the start if the channel has too many bunches that wait. It can be thrown away without sending.
	FOutBunch(UChannel* InChannel, UBOOL bInClose);

	FArchive& operator<<(FName& Name);
	FArchive& operator<<(UObject*& Object);

	void SetbReliable(UBOOL bInReliable)	{ bReliable = bInReliable != 0; }
	UBOOL GetbReliable() const				{ return bReliable; }
};

// A piece of data that was received.
class ENGINE_API FInBunch : public FBitReader, public FBunchHeader
{
public:
	FInBunch*		Next = NULL;
	UNetConnection*	Connection;

	FInBunch(UNetConnection* InConnection);

	FArchive& operator<<(FName& Name);
	FArchive& operator<<(UObject*& Object);

	UBOOL GetbReliable() const				{ return bReliable; }
};
