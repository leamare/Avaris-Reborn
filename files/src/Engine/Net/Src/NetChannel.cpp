// Started from the network code of OpenUT2k4 (Net/UE2ServerConnection.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
//
// What all channels have in common, and the channel for texts.
#include "Engine.h"
#include "UnNet.h"
#include "ULoadSaveManager.h"

IMPLEMENT_CLASS(UChannel);
IMPLEMENT_CLASS(UControlChannel);

UClass* UChannel::ChannelClasses[CHTYPE_MAX] = {};

UBOOL UChannel::IsKnownChannelType(INT Type)
{
	return Type >= 0 && Type < CHTYPE_MAX && ChannelClasses[Type];
}

void UChannel::Init(UNetConnection* InConnection, INT InChIndex, UBOOL InOpenedLocally)
{
	UChildConnection* Child = Cast<UChildConnection>(InConnection);
	Connection = Child ? Child->Parent : InConnection;
	ChIndex = InChIndex;
	bOpenedLocally = InOpenedLocally != 0;
	OpenPacketId = INDEX_NONE;
}

// When the garbage collector takes a connection and its channels, the connection has to go first.
UBOOL UChannel::RouteDestroy()
{
	if (!Connection || !(Connection->GetFlags() & RF_Unreachable))
		return 0;
	ClearFlags(RF_Destroyed);
	if (Connection->ConditionalDestroy())
		return 1;
	SetFlags(RF_Destroyed);
	return 0;
}

void UChannel::Destroy()
{
	check(Connection && Connection->Channels[ChIndex] == this);

	// The next channel with this index has to go on from here, see SendMissingSequences.
	if (OutRec)
		Connection->PendingOutRec[ChIndex] = OutRec->ChSequence;

	while (FOutBunch* Bunch = OutRec)
	{
		OutRec = Bunch->Next;
		delete Bunch;
	}
	while (FInBunch* Bunch = InRec)
	{
		InRec = Bunch->Next;
		delete Bunch;
	}
	verify(Connection->OpenChannels.RemoveItem(this) == 1);
	Connection->Channels[ChIndex] = NULL;
	Connection = NULL;
	Super::Destroy();
}

void UChannel::SetClosingFlag()
{
	bClosing = 1;
}

// The channel lives on until the other side has confirmed it.
void UChannel::Close()
{
	if (bClosing || (Connection->State != USOCK_Open && Connection->State != USOCK_Pending))
		return;
	FOutBunch Bunch(this, 1);
	check(!Bunch.IsError());
	Bunch.bReliable = !bOpenTemporary;
	SendBunch(&Bunch, 0);
}

FString UChannel::Describe()
{
	return FString(TEXT("State=")) + (bClosing ? TEXT("closing") : TEXT("open"));
}

void UChannel::Tick()
{
	// Until the other side answers there is nothing that tells about lost packets.
	if (ChIndex != 0 || bOpenAcked)
		return;
	for (FOutBunch* Bunch = OutRec; Bunch; Bunch = Bunch->Next)
		if (!Bunch->bAcknowledged && Connection->Driver->Time - Bunch->Time > 1.f)
			Connection->SendRawBunch(*Bunch, 0);
}

/*-----------------------------------------------------------------------------
	Sending.
-----------------------------------------------------------------------------*/

INT UChannel::IsNetReady(UBOOL Saturate)
{
	return NumOutRec < RELIABLE_BUFFER - 1 && Connection->IsNetReady(Saturate);
}

// What still fits into the packet that is being filled.
INT UChannel::MaxSendBytes()
{
	const INT Used = Connection->Out.GetNumBits() ? Connection->Out.GetNumBits() : (INT)MAX_PACKET_HEADER_BITS;
	return ::Max(0, (Connection->MaxPacket * 8 - Used - MAX_BUNCH_HEADER_BITS - MAX_PACKET_TRAILER_BITS) / 8);
}

// Returns the number of the packet that the bunch is in.
INT UChannel::SendBunch(FOutBunch* Bunch, UBOOL Merge)
{
	check(Bunch && !Bunch->IsError());
	check(!bClosing && Connection->Channels[ChIndex] == this);

	const bool bOpens = bOpenedLocally && OpenPacketId == INDEX_NONE;
	if (bOpens)
	{
		Bunch->bOpen = true;
		bOpenTemporary = !Bunch->bReliable;
	}
	if (bOpenTemporary)
		Bunch->bReliable = false;	// Nothing on such a channel is kept.

	FOutBunch* Kept = NULL;
	if (Merge && Connection->CanMerge(*Bunch))
	{
		Kept = Connection->MergeWithLast(*Bunch);
		Bunch = Connection->GetLastBunch();
	}

	if (Bunch->bReliable)
	{
		if (Kept)
		{
			Bunch->Next = Kept->Next;
			*Kept = *Bunch;
		}
		else
		{
			check(NumOutRec < RELIABLE_BUFFER - (Bunch->bClose ? 0 : 1));
			Bunch->Next = NULL;
			Bunch->ChSequence = ++Connection->OutReliable[ChIndex];
			Kept = new FOutBunch(*Bunch);
			FOutBunch** End = &OutRec;
			while (*End)
				End = &(*End)->Next;
			*End = Kept;
			++NumOutRec;
		}
		Kept->bAcknowledged = false;
		Bunch = Kept;
	}

	const INT PacketId = Connection->SendRawBunch(*Bunch, 1);
	if (bOpens)
		OpenPacketId = PacketId;
	if (Bunch->bClose)
		SetClosingFlag();
	Connection->SetLastBunch(*Bunch, Kept);
	return PacketId;
}

// The other side waits for every sequence. Those that an earlier channel could not deliver any more are sent empty.
void UChannel::SendMissingSequences()
{
	INT& First = Connection->PendingOutRec[ChIndex];
	if (First <= 0)
		return;
	const INT Last = Connection->OutReliable[ChIndex];
	Connection->OutReliable[ChIndex] = First - 1;
	for (; First <= Last; ++First)
	{
		FOutBunch Bunch(this, 0);
		if (Bunch.IsError())
			break;
		Bunch.bReliable = true;
		SendBunch(&Bunch, 0);
	}
	Connection->OutReliable[ChIndex] = Last;
	First = 0;
}

// Deletes the channel if the other side has confirmed the end of it.
void UChannel::ReceivedAcks()
{
	bool bClosed = bOpenTemporary && bOpenAcked;
	while (OutRec && OutRec->bAcknowledged)
	{
		FOutBunch* Bunch = OutRec;
		OutRec = Bunch->Next;
		--NumOutRec;
		bClosed |= Bunch->bClose;
		delete Bunch;
	}
	if (bClosed)
		delete this;
}

void UChannel::ReceivedNak(INT NakPacketId)
{
	for (FOutBunch* Bunch = OutRec; Bunch; Bunch = Bunch->Next)
	{
		if (Bunch->PacketId == NakPacketId && !Bunch->bAcknowledged)
		{
			debugf(NAME_DevNetTraffic, TEXT("Channel %i sends %i again"), ChIndex, Bunch->ChSequence);
			Connection->SendRawBunch(*Bunch, 0);
		}
	}
}

/*-----------------------------------------------------------------------------
	Receiving.
-----------------------------------------------------------------------------*/

void UChannel::ReceivedRawBunch(FInBunch& Bunch)
{
	FUNC_CLOCK(ReceivedBunch, GStats.DWORDStats(GEngineStats.STATS_Net_ReceivedRawBunchCyles));
	check(Connection->Channels[ChIndex] == this);

	if (Bunch.bReliable && Bunch.ChSequence != Connection->InReliable[ChIndex] + 1)
	{
		KeepForLater(Bunch);
		return;
	}
	if (ReceivedNextBunch(Bunch))
		return;

	// Maybe others have waited for this one.
	while (InRec && InRec->ChSequence == Connection->InReliable[ChIndex] + 1)
	{
		FInBunch* Next = InRec;
		InRec = Next->Next;
		--NumInRec;
		const bool bDeleted = ReceivedNextBunch(*Next);
		delete Next;
		if (bDeleted)
			return;
	}
}

// In the order of their sequence, every one only once.
void UChannel::KeepForLater(const FInBunch& Bunch)
{
	if (Bunch.ChSequence > Connection->InReliable[ChIndex] + 2 * RELIABLE_BUFFER)
		return;		// Nobody sends that far ahead.
	FInBunch** Place = &InRec;
	while (*Place && (*Place)->ChSequence < Bunch.ChSequence)
		Place = &(*Place)->Next;
	if (*Place && (*Place)->ChSequence == Bunch.ChSequence)
		return;
	FInBunch* Copy = new FInBunch(Bunch);
	Copy->Next = *Place;
	*Place = Copy;
	++NumInRec;
}

// Returns true if the channel is gone.
bool UChannel::ReceivedNextBunch(FInBunch& Bunch)
{
	if (Bunch.bReliable)
		Connection->InReliable[ChIndex] = Bunch.ChSequence;
	if (!bClosing)
		ReceivedBunch(Bunch);
	if (!Bunch.bClose)
		return false;

	if (InRec)
		HandleCloseAnomaly(Bunch);
	delete this;
	return true;
}

// Something was sent after the end of the channel. Both sides do not mean the same any more, so the game cannot go on.
void UChannel::HandleCloseAnomaly(const FInBunch& Bunch)
{
	debugf(NAME_Error, TEXT("Close Anomaly %i / %i, Channel info: %s"), Bunch.ChSequence, InRec->ChSequence, *Describe());
	if (Connection->Driver->ServerConnection)
	{
		// This is not to count as running away.
		if (ULoadSaveManager* Manager = Cast<ULoadSaveManager>(GLoadSaveManager))
			Manager->SetDisconnectFlag(0, 0);
	}
	else
	{
		Connection->Logf(TEXT("FAILURE FORCED"));
	}
	if (Connection->Channels[0])
		Connection->Channels[0]->Close();
	Connection->FlushNet();
}

/*-----------------------------------------------------------------------------
	Texts. Every one is its length and the characters without a zero.
-----------------------------------------------------------------------------*/

void UControlChannel::StaticConstructor()
{
	ChannelClasses[CHTYPE_Control] = GetClass();
	GetDefault<UControlChannel>()->ChType = CHTYPE_Control;
}

void UControlChannel::Destroy()
{
	if (!RouteDestroy())
		Super::Destroy();
}

FString UControlChannel::Describe()
{
	return FString(TEXT("Text ")) + UChannel::Describe();
}

void UControlChannel::ReceivedBunch(FInBunch& Bunch)
{
	while (!Bunch.AtEnd())
	{
		TCHAR Text[MAX_STRING_SERIALIZE_SIZE];
		INT Length = 0;
		Bunch << Length;
		if (Length < 0 || Length >= MAX_STRING_SERIALIZE_SIZE)
		{
			Bunch.SetInError();
			return;
		}
		for (INT i = 0; i < Length; ++i)
		{
			BYTE Char = 0;
			Bunch << Char;
			Text[i] = Char;
		}
		Text[Length] = 0;
		if (Bunch.IsError())
			return;
		Connection->Driver->Notify->NotifyReceivedText(Connection, Text);
	}
}

void UControlChannel::Serialize(const TCHAR* Data, EName Event)
{
	if (bClosing)
		return;
	FOutBunch Bunch(this, 0);
	Bunch.bReliable = true;
	INT Length = appStrlen(Data);
	Bunch << Length;
	for (INT i = 0; i < Length && !Bunch.IsError(); ++i)
	{
		BYTE Char = Data[i];
		Bunch << Char;
	}
	if (Bunch.IsError())
		debugf(NAME_Warning, TEXT("Cannot send a text of %i characters: %.80s"), Length, Data);
	else
		SendBunch(&Bunch, 1);
}
