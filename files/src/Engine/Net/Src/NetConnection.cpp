// Started from the network code of OpenUT2k4 (Net/UE2ServerConnection.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
//
// One connection: packets, acknowledgements, speed and the channels inside.
//
// Numbers of packets and sequences are kept in full here and never start again. Only their lower part is sent.
#include "Engine.h"
#include "UnNet.h"

IMPLEMENT_CLASS(UNetConnection);
IMPLEMENT_CLASS(UChildConnection);

static const FLOAT RatePeriod = 1.f;		// Seconds.

void FBadLine::ReadCommandLine()
{
	Parse(appCmdLine(), TEXT("PktLoss="), Loss);
	Parse(appCmdLine(), TEXT("PktOrder="), Order);
	Parse(appCmdLine(), TEXT("PktDup="), Duplicates);
	Parse(appCmdLine(), TEXT("PktLag="), Lag);
}

static bool Happens(INT Percent)
{
	return Percent > 0 && appFrand() * 100.f < Percent;
}

void FBadLine::Send(UNetConnection* Connection, BYTE* Data, INT Count)
{
	for (INT Copies = Happens(Duplicates) ? 2 : 1; Copies > 0; --Copies)
	{
		if (Happens(Loss))
			continue;
		if (!Lag && !Order)
		{
			Connection->LowLevelSend(Data, Count);
			continue;
		}
		FPacket& Packet = *new(Waiting) FPacket;
		Packet.Data.Add(Count);
		appMemcpy(&Packet.Data(0), Data, Count);
		// Out of order means that some packets wait longer than those after them.
		Packet.SendTime = appSeconds() + (Lag + (Happens(Order) ? 50 : 0)) / 1000.0;
	}
}

void FBadLine::Tick(UNetConnection* Connection)
{
	for (INT i = 0; i < Waiting.Num(); )
	{
		if (appSeconds() >= Waiting(i).SendTime)
		{
			Connection->LowLevelSend(&Waiting(i).Data(0), Waiting(i).Data.Num());
			Waiting.Remove(i);
		}
		else
		{
			++i;
		}
	}
}

/*-----------------------------------------------------------------------------
	Coming and going.
-----------------------------------------------------------------------------*/

UNetConnection::UNetConnection()
{
	bInternalAck = bPassedChallenge = bForceTimeout = bValidated = bTimeSensitive = 0;
}

UNetConnection::UNetConnection(UNetDriver* InDriver, const FURL& InURL)
:	Driver(InDriver)
,	URL(InURL)
,	NegotiatedVer(ENGINE_NEGOTIATION_VERSION)
,	LastReceiveTime(InDriver->Time)
,	LastSendTime(InDriver->Time)
,	LastTickTime(InDriver->Time)
,	StatUpdateTime(InDriver->Time)
{
	bInternalAck = bPassedChallenge = bForceTimeout = bValidated = bTimeSensitive = 0;
	BadLine.ReadCommandLine();

	const UPlayer* Defaults = GetDefault<UPlayer>();
	CurrentNetSpeed = URL.HasOption(TEXT("LAN")) ? Defaults->ConfiguredLanSpeed : Defaults->ConfiguredInternetSpeed;
	CurrentNetSpeed = CurrentNetSpeed ? ::Max(CurrentNetSpeed, 1800) : 2600;

	PackageMap = new(this, NAME_None, 0) UPackageMapLevel(this);
}

void UNetConnection::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	Ar << PackageMap << Download;
	for (INT i = 0; i < MAX_CHANNELS; ++i)
		Ar << Channels[i];
	for (INT i = 0; i < Children.Num(); ++i)
		Ar << Children(i);
}

void UNetConnection::Destroy()
{
	debugf(NAME_NetComeGo, TEXT("Close %s %s %s"), GetName(), *LowLevelGetRemoteAddress(), appTimestamp());

	for (INT i = 0; i < Children.Num(); ++i)
		delete Children(i);
	Children.Empty();

	// Tell the other side.
	if (Channels[0])
		Channels[0]->Close();
	FlushNet();

	if (Driver->ServerConnection)
	{
		check(Driver->ServerConnection == this);
		Driver->ServerConnection = NULL;
	}
	else
	{
		verify(Driver->ClientConnections.RemoveItem(this) == 1);
	}

	// From here on the channels do not send.
	State = USOCK_Closed;
	while (OpenChannels.Num())
		delete OpenChannels(OpenChannels.Num() - 1);

	delete PackageMap;
	PackageMap = NULL;
	delete Download;
	Download = NULL;

	Super::Destroy();
}

void UNetConnection::AssertValid()
{
	check(State == USOCK_Closed || State == USOCK_Pending || State == USOCK_Open);
}

UBOOL UNetConnection::IsLoadingAssets() const
{
	return bPassedChallenge && (State == USOCK_Pending || !Actor);
}

UBOOL UNetConnection::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (ParseCommand(&Cmd, TEXT("GETPING")))
	{
		Ar.Logf(TEXT(" %i"), ::Max(5, (INT)(BestLag * 1000.f)));
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("GETLOSS")))
	{
		Ar.Logf(TEXT(" %i"), (INT)InLoss);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("GETPACKETID")))
	{
		Ar.Logf(TEXT("InPacketId: %i OutPacketId: %i OutAckPacketId: %i"), InPacketId, OutPacketId, OutAckPacketId);
		return 1;
	}
	return UPlayer::Exec(Cmd, Ar);
}

// Text for the other side.
void UNetConnection::Serialize(const TCHAR* Data, EName MsgType)
{
	debugf(NAME_DevNet, TEXT("Sending text: %s"), Data);
	if (Channels[0] && !Channels[0]->bClosing)
		((UControlChannel*)Channels[0])->Serialize(Data, MsgType);
}

/*-----------------------------------------------------------------------------
	Receiving.
-----------------------------------------------------------------------------*/

// Anybody can send anything here. What makes no sense is left out and not acknowledged.
void UNetConnection::Malformed(const TCHAR* What)
{
	if (++MalformedPackets <= 10)
		debugf(NAME_DevNet, TEXT("Malformed packet from %s: %s"), *LowLevelGetRemoteAddress(), What);
}

void UNetConnection::ReceivedRawPacket(void* Data, INT Count)
{
	In.Bytes += Count + CalcPacketOverhead(Count);
	++In.Packets;

	// The last bit that is set marks the end.
	const BYTE LastByte = Count > 0 ? ((BYTE*)Data)[Count - 1] : 0;
	if (!LastByte)
	{
		Malformed(TEXT("no end"));
		return;
	}
	INT LastBit = 7;
	while (!(LastByte & (1 << LastBit)))
		--LastBit;

	FBitReader Reader((BYTE*)Data, (Count - 1) * 8 + LastBit);
	ReceivedPacket(Reader);
}

void UNetConnection::ReceivedPacket(FBitReader& Reader)
{
	AssertValid();

	const INT PacketId = RestoreNumber(Reader.ReadInt(MAX_PACKETID), InPacketId, MAX_PACKETID);
	if (Reader.IsError() || PacketId < 0)
	{
		Malformed(TEXT("no number"));
		return;
	}
	LastReceiveTime = Driver->Time;
	if (PacketId > InPacketId)
	{
		In.Lost += PacketId - InPacketId - 1;
		InPacketId = PacketId;
	}
	else
	{
		++In.Disordered;
	}

	while (!Reader.AtEnd() && State != USOCK_Closed)
	{
		if (Reader.ReadBit())
		{
			const INT AckPacketId = RestoreNumber(Reader.ReadInt(MAX_PACKETID), OutAckPacketId, MAX_PACKETID);
			if (Reader.IsError())
			{
				Malformed(TEXT("cut acknowledgement"));
				return;
			}
			if (AckPacketId >= 0 && AckPacketId < OutPacketId)		// Others were never sent.
				ReceivedAck(AckPacketId);
		}
		else if (!ReceivedBunch(Reader, PacketId))
		{
			return;
		}
	}

	// Only now, after everything in the packet was done. Functions that were called may have sent something for an actor
	// whose channel the same packet closes. The other side has to receive that before it knows that the channel is free.
	SendAck(PacketId);
}

void UNetConnection::ReceivedAck(INT AckPacketId)
{
	// Everything between the last acknowledgement and this one got lost.
	if (AckPacketId > OutAckPacketId)
	{
		for (INT Lost = OutAckPacketId + 1; Lost < AckPacketId; ++Lost)
		{
			++Sent.Lost;
			ReceivedNak(Lost);
		}
		OutAckPacketId = AckPacketId;
	}

	if (SendTimes[AckPacketId & 255].PacketId == AckPacketId)
	{
		LagSum += Driver->Time - SendTimes[AckPacketId & 255].Time - FrameTime / 2.f;
		++LagCount;
	}

	for (INT i = OpenChannels.Num() - 1; i >= 0; --i)
	{
		if (i >= OpenChannels.Num())
			continue;
		UChannel* Channel = OpenChannels(i);
		for (FOutBunch* Bunch = Channel->OutRec; Bunch; Bunch = Bunch->Next)
		{
			if (Bunch->PacketId == AckPacketId)
			{
				Bunch->bAcknowledged = true;
				if (Bunch->bOpen)
					Channel->bOpenAcked = 1;
			}
		}
		if (Channel->OpenPacketId == AckPacketId)		// For channels without reliable bunches.
			Channel->bOpenAcked = 1;
		Channel->ReceivedAcks();
	}
}

void UNetConnection::ReceivedNak(INT NakPacketId)
{
	debugf(NAME_DevNetTraffic, TEXT("Packet %i got lost"), NakPacketId);
	for (INT i = OpenChannels.Num() - 1; i >= 0; --i)
		OpenChannels(i)->ReceivedNak(NakPacketId);
}

// Returns false if the rest of the packet cannot be used.
bool UNetConnection::ReceivedBunch(FBitReader& Reader, INT PacketId)
{
	FInBunch Bunch(this);
	Bunch.Read(Reader, MaxPacket);
	if (Reader.IsError())
	{
		Malformed(TEXT("cut bunch"));
		return false;
	}
	Bunch.PacketId = PacketId;
	if (Bunch.bReliable)
		Bunch.ChSequence = RestoreNumber(Bunch.ChSequence, InReliable[Bunch.ChIndex], MAX_CHSEQUENCE);
	if (Bunch.DataBits > Reader.GetNumBits() - Reader.GetPosBits())
	{
		Malformed(TEXT("cut data"));
		return false;
	}
	Bunch.SetData(Reader, Bunch.DataBits);

	UChannel* Channel = Channels[Bunch.ChIndex];
	if (!Channel && !Channels[0] && (Bunch.ChIndex != 0 || Bunch.ChType != CHTYPE_Control))
	{
		// The first packet is still on its way. Without an acknowledgement this one is sent again.
		Malformed(TEXT("a bunch before the connection is open"));
		return false;
	}
	if (Bunch.bReliable && Bunch.ChSequence <= InReliable[Bunch.ChIndex])
		return true;		// Received before.
	if (!Bunch.bReliable && !(Bunch.bOpen && Bunch.bClose) && (!Channel || Channel->OpenPacketId == INDEX_NONE))
		return true;		// The channel is not open yet or not any more.

	if (!Channel)
	{
		if (!UChannel::IsKnownChannelType(Bunch.ChType))
		{
			Malformed(TEXT("unknown type of channel"));
			return false;
		}
		Channel = CreateChannel((EChannelType)Bunch.ChType, 0, Bunch.ChIndex);
		if (!AcceptChannel(Channel))
			return true;
	}
	if (Bunch.bOpen)
	{
		Channel->bOpenAcked = 1;
		Channel->OpenPacketId = PacketId;
	}

	Channel->ReceivedRawBunch(Bunch);		// Can delete the channel.
	++In.Bunches;

	if (!Driver->ServerConnection && Bunch.IsCriticalError())
	{
		debugf(NAME_DevNet, TEXT("Broken data from %s, closing the connection"), *LowLevelGetRemoteAddress());
		State = USOCK_Closed;
	}
	return true;
}

// Asks the level. If it says no, the channel is closed at once.
bool UNetConnection::AcceptChannel(UChannel* Channel)
{
	if (Driver->Notify->NotifyAcceptingChannel(Channel))
		return true;

	const INT Index = Channel->ChIndex;
	Channel->Close();
	FlushNet();
	delete Channel;
	if (Index == 0)
		State = USOCK_Closed;
	return false;
}

/*-----------------------------------------------------------------------------
	Sending.
-----------------------------------------------------------------------------*/

void UNetConnection::InitOut()
{
	if (Out.GetByteCount() == MaxPacket)
		Out.Reset();
	else
		Out = FBitWriter(MaxPacket);
}

INT UNetConnection::IsNetReady(UBOOL Saturate)
{
	if (Saturate)
		QueuedBytes = -Out.GetNumBytes();
	return QueuedBytes + Out.GetNumBytes() <= 0;
}

UBOOL UNetConnection::HasPendingData()
{
	return Out.GetNumBits()
		|| ((Driver->ServerConnection || bPassedChallenge) && Driver->Time - LastSendTime > Driver->KeepAliveTime);
}

// Makes room in the packet and starts a new one if needed.
void UNetConnection::PreSend(INT SizeBits)
{
	if (Out.GetNumBits() + SizeBits + MAX_PACKET_TRAILER_BITS > MaxPacket * 8)
		FlushNet();
	if (!Out.GetNumBits())
		Out.WriteInt(OutPacketId & (MAX_PACKETID - 1), MAX_PACKETID);
	if (Out.GetNumBits() + SizeBits + MAX_PACKET_TRAILER_BITS > MaxPacket * 8)
		appErrorf(TEXT("%i bits do not fit into a packet of %i bytes"), SizeBits, MaxPacket);
}

void UNetConnection::PostSend()
{
	if (Out.GetNumBits() == MaxPacket * 8)
		FlushNet();
}

void UNetConnection::FlushNet()
{
	check(!Out.IsError());
	LastEnd = FBitWriterMark();
	bTimeSensitive = 0;

	if (HasPendingData())
	{
		if (!Out.GetNumBits())
			PreSend(0);
		Out.WriteBit(1);
		while (Out.GetNumBits() & 7)
			Out.WriteBit(0);
		check(!Out.IsError());

		const INT Count = Out.GetNumBytes();
		BadLine.Send(this, Out.GetData(), Count);

		SendTimes[OutPacketId & 255].PacketId = OutPacketId;
		SendTimes[OutPacketId & 255].Time = Driver->Time;
		++OutPacketId;
		LastSendTime = Driver->Time;

		const INT Size = Count + CalcPacketOverhead(Count);
		QueuedBytes += Size;
		Sent.Bytes += Size;
		++Sent.Packets;
		InitOut();
	}

	for (INT i = 0; i < QueuedAcks.Num(); ++i)
		ResendAcks.AddItem(QueuedAcks(i));
	QueuedAcks.Empty(32);
}

void UNetConnection::SendAck(INT PacketId, UBOOL FirstTime)
{
	if (bInternalAck)
		return;
	if (FirstTime)
	{
		PurgeAcks();
		QueuedAcks.AddItem(PacketId);
	}
	PreSend(1 + appCeilLogTwo(MAX_PACKETID));
	Out.WriteBit(1);
	Out.WriteInt(PacketId & (MAX_PACKETID - 1), MAX_PACKETID);
	bMergeAllowed = false;
	PostSend();
}

// Sends the acknowledgements of the last packet again. The list can grow meanwhile.
void UNetConnection::PurgeAcks()
{
	for (INT i = 0; i < ResendAcks.Num(); ++i)
		SendAck(ResendAcks(i), 0);
	ResendAcks.Empty(32);
}

INT UNetConnection::SendRawBunch(FOutBunch& Bunch, UBOOL bCanMergeNext)
{
	check(!Bunch.IsError());
	Bunch.DataBits = Bunch.GetNumBits();

	FBitWriter Header(MAX_BUNCH_HEADER_BITS / 8);
	Header.WriteBit(0);
	Bunch.Write(Header, MaxPacket);
	check(!Header.IsError());

	bTimeSensitive = 1;
	PreSend(Header.GetNumBits() + Bunch.GetNumBits());

	bMergeAllowed = bCanMergeNext != 0;
	Bunch.PacketId = OutPacketId;
	Bunch.Time = Driver->Time;
	++Sent.Bunches;

	LastStart = FBitWriterMark(Out);
	Out.SerializeBits(Header.GetData(), Header.GetNumBits());
	Out.SerializeBits(Bunch.GetData(), Bunch.GetNumBits());
	PostSend();
	return Bunch.PacketId;
}

UBOOL UNetConnection::CanMerge(FOutBunch& Bunch)
{
	const INT Overhead = (MAX_BUNCH_HEADER_BITS + MAX_PACKET_TRAILER_BITS + 7) / 8;
	return bMergeAllowed
		&& LastOut.ChIndex == Bunch.ChIndex
		&& LastEnd.GetNumBits()
		&& LastEnd.GetNumBits() == Out.GetNumBits()
		&& Out.GetNumBytes() + Bunch.GetNumBytes() + Overhead <= MaxPacket;
}

// Takes the last bunch out of the packet and adds the new one to it. The result has to be sent again.
FOutBunch* UNetConnection::MergeWithLast(FOutBunch& Bunch)
{
	LastOut.SerializeBits(Bunch.GetData(), Bunch.GetNumBits());
	check(!LastOut.IsError());
	LastOut.bReliable |= Bunch.bReliable;
	LastOut.bOpen |= Bunch.bOpen;
	LastOut.bClose |= Bunch.bClose;
	LastStart.Pop(Out);
	--Sent.Bunches;
	return LastKept;
}

void UNetConnection::SetLastBunch(FOutBunch& SentBunch, FOutBunch* Kept)
{
	if (&SentBunch != &LastOut)
		LastOut = SentBunch;
	LastKept = Kept;
	LastEnd = FBitWriterMark(Out);
}

/*-----------------------------------------------------------------------------
	Channels.
-----------------------------------------------------------------------------*/

// A script has changed the actor.
void UNetConnection::SetActorDirty(AActor* DirtyActor)
{
	UActorChannel* const Channel = Actor && State == USOCK_Open ? ActorChannels.FindRef(DirtyActor) : NULL;
	if (Channel)
		Channel->bActorDirty = true;
}

UChannel* UNetConnection::CreateChannel(EChannelType Type, UBOOL bOpenedLocally, INT ChannelIndex)
{
	check(UChannel::IsKnownChannelType(Type));
	AssertValid();

	if (ChannelIndex == INDEX_NONE)
	{
		// Number 0 is only for the control channel.
		for (ChannelIndex = Type == CHTYPE_Control ? 0 : 1; ChannelIndex < MAX_CHANNELS; ++ChannelIndex)
			if (!Channels[ChannelIndex])
				break;
		if (ChannelIndex == MAX_CHANNELS)
			return NULL;
	}
	check(ChannelIndex < MAX_CHANNELS && !Channels[ChannelIndex]);

	UChannel* Channel = ConstructObject<UChannel>(UChannel::ChannelClasses[Type]);
	Channel->Init(this, ChannelIndex, bOpenedLocally);
	Channels[ChannelIndex] = Channel;
	OpenChannels.AddItem(Channel);
	return Channel;
}

static FString NameWithoutPath(const FString& Path)
{
	const TCHAR* Name = *Path;
	for (const TCHAR* Char = Name; *Char; ++Char)
		if (*Char == '/' || *Char == '\\' || *Char == ':')
			Name = Char + 1;
	return Name;
}

// Tells a player which packages the game needs and where to get them.
void UNetConnection::SendPackageMap()
{
	for (INT i = 0; i < PackageMap->List->Num(); ++i)
	{
		FPackageInfo& Info = (*PackageMap->List)(i);
		Logf(TEXT("USES GUID=%s PKG=%s FLAGS=%i SIZE=%i GEN=%i FNAME=%s"),
			Info.Guid.String(), Info.Parent->GetName(), Info.PackageFlags, Info.FileSize, Info.LocalGeneration, *NameWithoutPath(Info.URL));
	}
	for (INT i = 0; i < Driver->DownloadManagers.Num(); ++i)
	{
		UClass* Class = StaticLoadClass(UDownload::StaticClass(), NULL, *Driver->DownloadManagers(i), NULL, LOAD_NoWarn, NULL);
		if (!Class)
			continue;
		const UDownload* Defaults = CastChecked<UDownload>(Class->GetDefaultObject());
		if (Defaults->DownloadParams.Len())
			Logf(TEXT("DLMGR CLASS=%s PARAMS=%s COMPRESSION=%d"), Class->GetPathName(), *Defaults->DownloadParams, Defaults->UseCompression);
	}
}

// Starts a download. NotifyReceivedFile tells how it ended.
void UNetConnection::ReceiveFile(INT PackageIndex)
{
	check(PackageMap->List->IsValidIndex(PackageIndex));
	if (!DownloadInfo.Num())
	{
		DownloadInfo.AddZeroed();
		DownloadInfo(0).Class = UChannelDownload::StaticClass();
		DownloadInfo(0).ClassName = TEXT("Engine.UChannelDownload");
	}
	delete Download;
	Download = ConstructObject<UDownload>(DownloadInfo(0).Class);
	Download->ReceiveFile(this, PackageIndex, *DownloadInfo(0).Params, DownloadInfo(0).Compression);
}

/*-----------------------------------------------------------------------------
	Time.
-----------------------------------------------------------------------------*/

void UNetConnection::MeasureFrame()
{
	const DOUBLE Now = appSeconds();
	FrameTime = LastFrame > 0.0 ? Now - LastFrame : 0.0;
	LastFrame = Now;

	FrameTimeSum += FrameTime;
	++FrameCount;
	if (FrameTimeSum > 1.f)
	{
		AverageFrameTime = FrameTimeSum / FrameCount;
		FrameTimeSum = 0.f;
		FrameCount = 0;
	}
}

// Nothing gets lost in a file.
void UNetConnection::AcknowledgeAll()
{
	LastReceiveTime = Driver->Time;
	for (INT i = OpenChannels.Num() - 1; i >= 0; --i)
	{
		if (i >= OpenChannels.Num())
			continue;
		UChannel* Channel = OpenChannels(i);
		for (FOutBunch* Bunch = Channel->OutRec; Bunch; Bunch = Bunch->Next)
			Bunch->bAcknowledged = true;
		Channel->bOpenAcked = 1;
		Channel->ReceivedAcks();
	}
}

void UNetConnection::UpdateRates()
{
	const FLOAT Period = Driver->Time - StatUpdateTime;
	if (Period <= RatePeriod)
		return;

	InRate = In.Bytes / Period;
	OutRate = Sent.Bytes / Period;
	InPackets = In.Packets / Period;
	OutPackets = Sent.Packets / Period;
	InBunches = In.Bunches / Period;
	OutBunches = Sent.Bunches / Period;
	InOrder = In.Disordered / Period;
	OutOrder = Sent.Disordered / Period;
	InLoss = 100.f * In.Lost / ::Max(In.Packets + In.Lost, 1);
	OutLoss = 100.f * Sent.Lost / ::Max(Sent.Packets, 1);
	if (LagCount)
		AvgLag = LagSum / LagCount;
	BestLag = AvgLag;

	if (Actor && Actor->myHUD)
	{
		const FLOAT Loss = ::Max(InLoss, OutLoss) * 0.01f;
		const bool bSlow = BestLag + 1.2f * Loss > 0.8f || CurrentNetSpeed * (1.f - Loss) < 2000.f;
		Actor->myHUD->bBadConnectionAlert = InPackets < 2.f || (!bInternalAck && bSlow && ActorChannels.FindRef(Actor));
	}

	In = Sent = FNetCounters();
	LagSum = 0.f;
	LagCount = 0;
	StatUpdateTime = Driver->Time;
}

// The line works off what was sent. It saves up unused time for two frames.
void UNetConnection::UpdateQueue()
{
	const FLOAT Bytes = CurrentNetSpeed * (Driver->Time - LastTickTime);
	LastTickTime = Driver->Time;
	QueuedBytes = ::Max(QueuedBytes - (INT)Bytes, (INT)(-2.f * Bytes));
}

FLOAT UNetConnection::GetTimeout() const
{
	if (State != USOCK_Pending && Actor)
	{
		if (Actor->bPendingDestroy)
			return 2.f;
		if (Actor->bShortConnectTimeOut)		// The player has told that everything is loaded.
			return Driver->ConnectionTimeout;
	}
	return Driver->InitialConnectTimeout;
}

void UNetConnection::Tick()
{
	AssertValid();
	BadLine.Tick(this);
	MeasureFrame();
	if (bInternalAck)
		AcknowledgeAll();
	UpdateRates();
	UpdateQueue();

	const FLOAT Silence = Driver->Time - LastReceiveTime;
	if (Silence > GetTimeout())
	{
		if (State != USOCK_Closed)
			debugf(NAME_DevNet, TEXT("Connection timed out after %f seconds"), Silence);
		State = USOCK_Closed;
	}
	else
	{
		for (INT i = OpenChannels.Num() - 1; i >= 0; --i)
			if (i < OpenChannels.Num())
				OpenChannels(i)->Tick();

		// It was open and is gone.
		if (!Channels[0] && (OutReliable[0] || InReliable[0]))
			State = USOCK_Closed;
	}

	PurgeAcks();
	if (bTimeSensitive || Driver->Time - LastSendTime > Driver->KeepAliveTime)
		FlushNet();

	if (Download)
		Download->Tick();
}

/*-----------------------------------------------------------------------------
	Players.
-----------------------------------------------------------------------------*/

static void PreparePlayer(APlayerController* PC)
{
	PC->Role = ROLE_AutonomousProxy;
	PC->ShowFlags = SHOW_GameDefault;
	PC->RendMap = REN_DynLight;
	PC->Level->LevelAction = LEVACT_None;
}

// The server has sent the actor of this player: the game begins.
void UNetConnection::HandleClientPlayer(APlayerController* PC)
{
	check(State == USOCK_Pending);
	UEngine* Engine = PC->GetLevel()->Engine;
	UClient* Client = Engine->Client;
	check(Client && Client->Viewports.Num());

	UViewport* Viewport = Client->Viewports(0);
	if (Viewport->Actor)
		Viewport->Actor->Player = NULL;
	Viewport->CurrentNetSpeed = CurrentNetSpeed;

	PreparePlayer(PC);
	PC->SetPlayer(Viewport);
	debugf(TEXT("%s plays in %s"), PC->GetName(), Viewport->GetName());
	Viewport->Input->ResetInput();
	Engine->Flush(1);

	State = USOCK_Open;
	Actor = PC;
	if (USplitScreenMgr* SplitScreen = Client->GetSplitScreenMgr())
		SplitScreen->NotifyReceivedClientPlayer();
}

void UChildConnection::Destroy()
{
	check(!OpenChannels.Num());
	UPlayer::Destroy();		// The connection itself belongs to the parent.
}

// Another player on this machine: finds their part of the screen by the number of the gamepad.
void UChildConnection::HandleClientPlayer(APlayerController* PC)
{
	ULevel* Level = PC->GetLevel();
	USplitScreenMgr* SplitScreen = Level->Engine->Client->GetSplitScreenMgr();
	check(SplitScreen);
	PreparePlayer(PC);

	UViewport* Viewport = NULL;
	for (INT i = 0; i < SplitScreen->NumActiveSplitViews() && !Viewport; ++i)
	{
		UViewport* View = SplitScreen->GetSplitView(i);
		if (View && View->GamepadID == PC->NetGamepadID)
			Viewport = View;
	}
	if (!Viewport)
	{
		Viewport = SplitScreen->CreateSplitViewport();
		check(Viewport);
		SplitScreen->ShareMenus(Viewport);
	}
	else if (Viewport->Actor)
	{
		// Somebody was there only until the real player arrives.
		if (!Level->DestroyActor(Viewport->Actor))
			debugf(NAME_DevSplitScreen, TEXT("Could not remove %s"), Viewport->Actor->GetName());
		Viewport->Actor = NULL;
	}
	PC->SetPlayer(Viewport);
	Viewport->SetGamepadID(PC->NetGamepadID);
	debugf(NAME_DevSplitScreen, TEXT("%s plays in %s with gamepad %d"), PC->GetName(), Viewport->GetName(), PC->NetGamepadID);
}
