// Started from the network code of OpenUT2k4 (Net/UE2NetConnection.cpp, Net/UE2ServerConnection.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
//
// The state of one actor. The server sends what has changed since the last time, and both sides call functions.
//
//   first bunch:  the actor if it belongs to the map, else its class, location and maybe rotation
//   then:         number of a property, index if it is an array, value
//                 or number of a function, its parameters, each with a bit that tells whether it is there
#include "Engine.h"
#include "UnNet.h"

IMPLEMENT_CLASS(UActorChannel);

/*-----------------------------------------------------------------------------
	Location and rotation of new actors.
-----------------------------------------------------------------------------*/

// Whole numbers with as many bits as the largest of the three needs.
static void WriteLocation(FBitWriter& Writer, const FVector& Location)
{
	enum { LIMIT = 1 << 20 };
	INT Values[3], Largest = 0;
	for (INT i = 0; i < 3; ++i)
	{
		Values[i] = Clamp<INT>(appRound((&Location.X)[i]), -LIMIT, LIMIT - 1);
		Largest = ::Max(Largest, Abs(Values[i]));
	}
	DWORD Size = Clamp<INT>(appCeilLogTwo(1 + Largest), 1, 20) - 1;
	Writer.WriteInt(Size, 20);
	for (INT i = 0; i < 3; ++i)
		Writer.WriteInt(Values[i] + (2 << Size), 4 << Size);
}

static FVector ReadLocation(FBitReader& Reader)
{
	const DWORD Size = Reader.ReadInt(20);
	FVector Location;
	for (INT i = 0; i < 3; ++i)
		(&Location.X)[i] = (INT)Reader.ReadInt(4 << Size) - (2 << Size);
	return Location;
}

// The upper bytes of the angles, zeros are left out.
static void WriteRotation(FBitWriter& Writer, const FRotator& Rotation)
{
	const INT Angles[3] = { Rotation.Pitch, Rotation.Yaw, Rotation.Roll };
	for (INT i = 0; i < 3; ++i)
	{
		BYTE Angle = Angles[i] >> 8;
		Writer.WriteBit(Angle != 0);
		if (Angle)
			Writer << Angle;
	}
}

static FRotator ReadRotation(FBitReader& Reader)
{
	INT Angles[3];
	for (INT i = 0; i < 3; ++i)
	{
		BYTE Angle = 0;
		if (Reader.ReadBit())
			Reader << Angle;
		Angles[i] = Angle << 8;
	}
	return FRotator(Angles[0], Angles[1], Angles[2]);
}

/*-----------------------------------------------------------------------------
	Coming and going.
-----------------------------------------------------------------------------*/

void UActorChannel::StaticConstructor()
{
	ChannelClasses[CHTYPE_Actor] = GetClass();
	GetDefault<UActorChannel>()->ChType = CHTYPE_Actor;
}

void UActorChannel::Init(UNetConnection* InConnection, INT InChIndex, UBOOL InOpenedLocally)
{
	Super::Init(InConnection, InChIndex, InOpenedLocally);
	UNetDriver* Driver = Connection->Driver;
	Level = Driver->Notify->NotifyGetLevel();
	RelevantTime = Driver->Time;
	LastUpdateTime = Driver->Time - Driver->SpawnPrioritySeconds;
	LastFullUpdateTime = -1.f;
}

// From here on the channel works for this actor.
void UActorChannel::SetChannelActor(AActor* InActor)
{
	check(!bClosing && !Actor);
	Actor = InActor;
	ActorClass = Actor->GetClass();
	SendMissingSequences();
	Connection->ActorChannels.Set(Actor, this);

	RepEval.AddZeroed(Connection->PackageMap->GetClassNetCache(ActorClass)->GetRepConditionCount());
	Retirement.Empty(ActorClass->ClassReps.Num());
	for (INT i = 0; i < ActorClass->ClassReps.Num(); ++i)
		new(Retirement) FPropertyRetirement;

	// Only who sends has to know what the other side has. An actor that is sent once needs nothing.
	if (!Actor->bNetTemporary && Actor->Role == ROLE_Authority)
		Actor->CreateRecentMap(RecentMap);
}

void UActorChannel::SetClosingFlag()
{
	// The next channel of the same actor can be there before the end of this one.
	if (Actor && Connection->ActorChannels.FindRef(Actor) == this)
		Connection->ActorChannels.Remove(Actor);
	UChannel::SetClosingFlag();
}

void UActorChannel::Close()
{
	UChannel::Close();
	Actor = NULL;
}

void UActorChannel::FreeRecentMap()
{
	for (UProperty* Property = ActorClass ? ActorClass->PropertyLink : NULL; Property; Property = Property->PropertyLinkNext)
	{
		if (Property->PropertyFlags & CPF_NeedCtorLink)
			if (BYTE* Value = GetMapValueAddr(Property->Offset, 1))
				Property->DestroyValue(Value);
	}
	for (TMap<_WORD, TArray<BYTE>*>::TIterator It(RecentMap); It; ++It)
		delete It.Value();
	RecentMap.Empty();
}

void UActorChannel::Destroy()
{
	if (RouteDestroy())
		return;
	SetClosingFlag();
	FreeRecentMap();

	if (Connection->Driver->ServerConnection)
	{
		// The server has let go of the actor.
		if (Actor && Actor->bTearOff)
		{
			Actor->Role = ROLE_Authority;
			Actor->RemoteRole = ROLE_None;
		}
		else if (Actor && !Actor->bNetTemporary)
		{
			Actor->GetLevel()->DestroyActor(Actor, 1);
		}
	}
	else if (Actor && !bOpenAcked)
	{
		// It never arrived, so it can be sent again.
		Connection->SentTemporaries.RemoveItem(Actor);
	}
	Super::Destroy();
}

void UActorChannel::Tick()
{
	UChannel::Tick();

	// An actor that is sent once was lost. If it still exists, it is sent again on a new channel.
	if (bOpenTemporary && !bOpenAcked && Connection->Driver->Time - LastUpdateTime > 15.f)
	{
		debugf(NAME_DevNet, TEXT("Nobody confirmed %s on channel %i"), ActorClass ? ActorClass->GetName() : TEXT("None"), ChIndex);
		delete this;
	}
}

FString UActorChannel::Describe()
{
	if (Actor && !bClosing)
		return FString::Printf(TEXT("Actor=%s (Role=%i RemoteRole=%i) "), Actor->GetFullName(), Actor->Role, Actor->RemoteRole)
			+ UChannel::Describe();
	return FString::Printf(TEXT("Actor=None, ActorClass=%s, bOpenTemporary=%s, bOpenAcked=%s "),
		ActorClass ? ActorClass->GetPathName() : TEXT("None"),
		bOpenTemporary ? TEXT("True") : TEXT("False"), bOpenAcked ? TEXT("True") : TEXT("False")) + UChannel::Describe();
}

void UActorChannel::WarnMissingValue(INT Offset)
{
	const TCHAR* Name = TEXT("?");
	for (UProperty* Property = ActorClass ? ActorClass->PropertyLink : NULL; Property; Property = Property->PropertyLinkNext)
		if (Property->Offset == Offset)
			Name = Property->GetName();
	debugf(TEXT("%s of %s is neither in a replication block nor in CreateRecentMap"), Name, ActorClass ? ActorClass->GetName() : TEXT("None"));
}

// Whether the actor belongs to a player at this connection, or to one who plays here.
UBOOL UActorChannel::IsOwnedByPlayer(UPlayer* Player)
{
	if (!Player)
		return 0;
	if (Connection->Driver->ServerConnection)
		return Player->IsA(UViewport::StaticClass());
	UChildConnection* Child = Cast<UChildConnection>(Player);
	return Player == Connection || (Child && Child->Parent == Connection);
}

static UPlayer* GetPlayer(AActor* Actor)
{
	APlayerController* Top = Actor->GetTopPlayerController();
	return Top ? Top->Player : NULL;
}

// Evaluates a condition of a replication block.
static bool MeetsCondition(AActor* Actor, UStruct* Class, INT CodeOffset)
{
	DWORD Result = 0;
	FFrame(Actor, Class, CodeOffset, NULL).Step(Actor, &Result);
	return (Result & 1) != 0;
}

/*-----------------------------------------------------------------------------
	Receiving.
-----------------------------------------------------------------------------*/

void UActorChannel::ReceivedBunch(FInBunch& Bunch)
{
	FUNC_CLOCK(ReceivedBunch, GStats.DWORDStats(GEngineStats.STATS_Net_ReceivedBunchCyles));
	if (bBroken || bTornOff)
		return;

	bool bSpawned = false;
	if (!Actor && !ReceiveNewActor(Bunch, bSpawned))
	{
		bBroken = 1;
		return;
	}
	Actor->bNetOwner = IsOwnedByPlayer(GetPlayer(Actor)) != 0;

	ReceiveFields(Bunch, bSpawned);
	if (!Actor)			// Scripts can destroy it any time.
		return;

	if (Actor->bTearOff && Actor->Level->NetMode == NM_Client)
		TearOff();
	else if (Connection == Connection->Driver->ServerConnection && Actor->bNetOwner && Actor->IsAPlayerController())
		AttachReceivedPlayer((APlayerController*)Actor);
}

bool UActorChannel::ReceiveNewActor(FInBunch& Bunch, bool& bSpawned)
{
	// Only the server says which actors there are.
	if (!Connection->Driver->ServerConnection)
		return false;
	if (!Bunch.bOpen)
	{
		warnf(TEXT("Channel %i begins without an actor"), ChIndex);
		return false;
	}
	UObject* Object = NULL;
	Bunch << Object;
	AActor* NewActor = Cast<AActor>(Object);
	if (!NewActor)
	{
		UClass* Class = Cast<UClass>(Object);
		if (!Class || !Class->IsChildOf(AActor::StaticClass()))
		{
			warnf(TEXT("Channel %i begins with %s, which is no actor"), ChIndex, Object ? Object->GetFullName() : TEXT("nothing"));
			return false;
		}
		const FVector Location = ReadLocation(Bunch);
		const FRotator Rotation = Class->GetDefaultActor()->bNetInitialRotation ? ReadRotation(Bunch) : FRotator(0, 0, 0);
		if (!Bunch.IsError())
			NewActor = SpawnReceivedActor(Class, Location, Rotation);
		if (!NewActor)
		{
			warnf(TEXT("Could not spawn %s"), Class->GetFullName());
			return false;
		}
		bSpawned = true;
	}
	debugf(NewActor->bNetDebug ? NAME_Log : NAME_DevNetTraffic, TEXT("Channel %i is for %s"), ChIndex, NewActor->GetFullName());
	SetChannelActor(NewActor);
	return true;
}

// The server knows best, so nothing here can prevent the actor.
AActor* UActorChannel::SpawnReceivedActor(UClass* Class, FVector Location, FRotator Rotation)
{
	AActor* NewActor = Level->SpawnActor(Class, NAME_None, Location, Rotation, NULL, IGNORE_SPAWN_Collision, 1);
	if (!NewActor)
	{
		Class->GetDefaultActor()->bNoDelete = 0;
		NewActor = Level->SpawnActor(Class, NAME_None, Location, Rotation, NULL, IGNORE_SPAWN_Collision | IGNORE_SPAWN_DetailLevel, 1);
	}
	return NewActor;
}

// Properties and calls of functions in any order, up to the end of the bunch.
void UActorChannel::ReceiveFields(FInBunch& Bunch, bool bSpawned)
{
	FClassNetCache* ClassCache = Connection->PackageMap->GetClassNetCache(ActorClass);
	const auto NextField = [&]() -> UField*
	{
		if (Bunch.AtEnd())
			return NULL;
		const INT Number = Bunch.ReadInt(ClassCache->GetMaxIndex());
		if (Bunch.IsError())
			return NULL;
		FFieldNetCache* Cache = ClassCache->GetFromIndex(Number);
		if (!Cache)
		{
			debugf(NAME_Warning, TEXT("%s has no field %i"), Actor->GetFullName(), Number);
			Bunch.SetInError();
		}
		return Cache ? Cache->Field : NULL;
	};

	UField* Field = NextField();
	while (Field || bSpawned)
	{
		// The server does not take any properties, so there nothing has to be compared.
		const bool bCompare = Field && Actor->Role != ROLE_Authority;
		if (bCompare)
			Actor->PreNetReceive();
		while (UProperty* Property = Cast<UProperty>(Field, CLASS_IsAUProperty))
		{
			ReceiveProperty(Bunch, Property);
			Field = NextField();
		}
		if (bCompare)
			Actor->PostNetReceive();
		if (bSpawned && Actor && Actor->Role != ROLE_Authority)
			Actor->eventPostNetBeginPlay();
		bSpawned = false;
		if (!Actor || !Field)
			return;

		if (!Cast<UFunction>(Field, CLASS_IsAUFunction))
		{
			debugf(NAME_Warning, TEXT("%s cannot be sent for %s"), Field->GetName(), Actor->GetFullName());
			Bunch.SetInError();
			return;
		}
		ReceiveFunction(Bunch, Field->GetFName());
		if (!Actor)
			return;
		Field = NextField();
	}
}

void UActorChannel::ReceiveProperty(FInBunch& Bunch, UProperty* Property)
{
	BYTE Index = 0;
	if (Property->ArrayDim != 1)
		Bunch << Index;
	if (Bunch.IsError() || Index >= Property->ArrayDim)
	{
		Bunch.SetInError();
		return;
	}
	const INT ElementOffset = Index * Property->ElementSize;

	// Packets can overtake each other, and only the server may set something.
	FPropertyRetirement& Retired = Retirement(Property->RepIndex + Index);
	if (Connection->Driver->ServerConnection && Bunch.PacketId >= Retired.InPacketId)
	{
		Retired.InPacketId = Bunch.PacketId;
		BYTE* Value = (BYTE*)Actor + Property->Offset + ElementOffset;
		Property->NetSerializeItem(Bunch, Connection->PackageMap, Value);
		if (RecentMap.Num())
			if (BYTE* Recent = GetMapValueAddr(Property->Offset))
				Property->CopySingleValue(Recent + ElementOffset, Value);
		debugf(Actor->bNetDebug ? NAME_Log : NAME_DevNetTraffic, TEXT("%s.%s received"), Actor->GetName(), Property->GetName());
		return;
	}

	// The value still has to be read, to get to the next one.
	debugf(NAME_DevNet, TEXT("Ignored %s.%s from packet %i"), Actor->GetName(), Property->GetName(), Bunch.PacketId);
	FMemMark Mark(GMem);
	BYTE* Ignored = NewZeroed<BYTE>(GMem, Property->GetSize());
	Property->NetSerializeItem(Bunch, Connection->PackageMap, Ignored + ElementOffset);
	if (Property->PropertyFlags & CPF_NeedCtorLink)
		Property->DestroyValue(Ignored);
	Mark.Pop();
}

void UActorChannel::ReceiveFunction(FInBunch& Bunch, FName Name)
{
	UFunction* Function = Actor->FindFunction(Name);
	if (!Function)
	{
		Bunch.SetInError();
		return;
	}

	// A player may only call what the replication block allows, and only for what belongs to them.
	bool bAllowed = true;
	if (!Connection->Driver->ServerConnection)
	{
		UFunction* First = Function;
		while (First->GetSuperFunction())
			First = First->GetSuperFunction();
		Exchange(Actor->Role, Actor->RemoteRole);		// The condition is written for the side that calls.
		bAllowed = MeetsCondition(Actor, First->GetOwnerClass(), First->RepOffset) && Actor->bNetOwner;
		Exchange(Actor->Role, Actor->RemoteRole);
		if (!bAllowed)
			debugf(NAME_DevNet, TEXT("Ignored the call of %s in %s"), *Name, Actor->GetFullName());
	}
	debugf(Actor->bNetDebug ? NAME_Log : NAME_DevNetTraffic, TEXT("%s.%s called"), Actor->GetName(), *Name);

	FMemMark Mark(GMem);
	BYTE* Parms = new(GMem, MEM_Zeroed, Function->ParmsSize) BYTE;
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Function); It && (It->PropertyFlags & (CPF_Parm | CPF_ReturnParm)) == CPF_Parm; ++It)
	{
		if (Connection->PackageMap->ObjectToIndex(*It) == INDEX_NONE)
			continue;		// The other side does not know it.
		if (Cast<UBoolProperty>(*It, CLASS_IsAUBoolProperty) || Bunch.ReadBit())
			It->NetSerializeItem(Bunch, Connection->PackageMap, Parms + It->Offset);
	}
	if (bAllowed && !Bunch.IsError())
	{
		Actor->bClientDemoNetFunc = 1;		// Recording a demo clears it.
		Actor->ProcessEvent(Function, Parms);
	}
	for (UProperty* Property = Function->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
		if (Property->Offset < Function->ParmsSize)
			Property->DestroyValue(Parms + Property->Offset);
	Mark.Pop();
}

// The server does not care about the actor any more, but it goes on here.
void UActorChannel::TearOff()
{
	AActor* Free = Actor;
	Free->Role = ROLE_Authority;
	Free->RemoteRole = ROLE_None;
	bTornOff = 1;
	Connection->ActorChannels.Remove(Free);
	Free->eventTornOff();
	Actor = NULL;
}

// This is the actor of somebody who plays here.
void UActorChannel::AttachReceivedPlayer(APlayerController* PC)
{
	if (Connection->State == USOCK_Pending)
	{
		Connection->HandleClientPlayer(PC);
		return;
	}
	if (Connection->State != USOCK_Open || PC == Connection->Actor)
		return;

	UClient* Client = PC->GetLevel()->Engine->Client;
	for (INT i = 0; i < Client->Viewports.Num(); ++i)
		if (Client->Viewports(i)->Actor == PC)
			return;
	Connection->Driver->CreateChild(Connection)->HandleClientPlayer(PC);
}

void UActorChannel::ReceivedNak(INT NakPacketId)
{
	UChannel::ReceivedNak(NakPacketId);

	// What was not sent reliably is sent again with its newest value.
	for (INT i = Retirement.Num() - 1; i >= 0; --i)
		if (Retirement(i).OutPacketId == NakPacketId && !Retirement(i).Reliable)
			Dirty.AddUniqueItem(i);
	bActorDirty = 1;
}

/*-----------------------------------------------------------------------------
	Sending.
-----------------------------------------------------------------------------*/

void UActorChannel::WriteNewActor(FOutBunch& Bunch)
{
	if (Actor->bStatic || Actor->bNoDelete)
	{
		UObject* Object = Actor;
		Bunch << Object;
		return;
	}
	UObject* Object = ActorClass;
	Bunch << Object;
	WriteLocation(Bunch, Actor->Location);
	if (Actor->bNetInitialRotation)
		WriteRotation(Bunch, Actor->Rotation);

	// So these do not have to be sent once more.
	static UProperty* const LocationProperty = FindObjectChecked<UProperty>(AActor::StaticClass(), TEXT("Location"));
	static UProperty* const RotationProperty = FindObjectChecked<UProperty>(AActor::StaticClass(), TEXT("Rotation"));
	if (BYTE* Recent = GetMapValueAddr(LocationProperty->Offset, 1))
		*(FVector*)Recent = Actor->Location;
	if (Actor->bNetInitialRotation)
		if (BYTE* Recent = GetMapValueAddr(RotationProperty->Offset, 1))
			*(FRotator*)Recent = Actor->Rotation;
}

// Adds the properties from replication blocks in scripts that differ from what the other side has.
INT* UActorChannel::FindScriptChanges(FClassNetCache* ClassCache, INT* LastRep)
{
	enum { Unknown = 0, Forbidden = 1, Allowed = 2 };		// Every condition is evaluated once, and only if needed.
	appMemzero(&RepEval(0), RepEval.Num());

	for (INT i = 0; i < ClassCache->RepProperties.Num(); ++i)
	{
		FFieldNetCache* Cache = ClassCache->RepProperties(i);
		UProperty* Property = (UProperty*)Cache->Field;
		BYTE& Condition = RepEval(Cache->ConditionIndex);
		const bool bObject = Cast<UObjectProperty>(Property, CLASS_IsAUObjectProperty) != NULL;

		for (INT Index = 0; Index < Property->ArrayDim && Condition != Forbidden; ++Index)
		{
			const INT ElementOffset = Index * Property->ElementSize;
			BYTE* Value = (BYTE*)Actor + Property->Offset + ElementOffset;
			if (bObject)
			{
				UObject* Object = *(UObject**)Value;
				if (!Connection->PackageMap->CanSerializeObject(Object))
				{
					// The other side does not have it yet, so it gets None and the real one later.
					if (!Object->IsPendingKill())
						bActorMustStayDirty = 1;
					Value = NULL;
				}
			}

			BYTE* Recent = GetMapValueAddr(Property->Offset, Actor->bNetTemporary);
			Recent = Recent ? Recent + ElementOffset : ActorClass->GetDefaultsSafe(Property->Offset + ElementOffset);
			if (!Recent || Property->Identical(Recent, Value))
				continue;

			if (Condition == Unknown)
				Condition = MeetsCondition(Actor, Property->RepOwner->GetOwnerClass(), Property->RepOwner->RepOffset) ? Allowed : Forbidden;
			if (Condition == Allowed)
				*LastRep++ = Property->RepIndex + Index;
		}
	}
	return LastRep;
}

void UActorChannel::SetRecentValue(UProperty* Property, INT Index)
{
	const INT ElementOffset = Index * Property->ElementSize;
	if (BYTE* Recent = GetMapValueAddr(Property->Offset))
		Property->CopySingleValue(Recent + ElementOffset, (BYTE*)Actor + Property->Offset + ElementOffset);
}

// Returns the end of those that fit.
INT* UActorChannel::WriteProperties(FOutBunch& Bunch, FClassNetCache* ClassCache, INT* Reps, INT* LastRep, TArray<INT>& Unmapped)
{
	UNetDriver* Driver = Connection->Driver;
	for (INT* Rep = Reps; Rep < LastRep; ++Rep)
	{
		const FRepRecord& Record = ActorClass->ClassReps(*Rep);
		UProperty* Property = Record.Property;

		// The role here is the remote role there.
		UProperty* SentAs = Property;
		if (Property->GetFName() == NAME_Role)
			SentAs = Driver->RemoteRoleProperty;
		else if (Property->GetFName() == NAME_RemoteRole)
			SentAs = Driver->RoleProperty;

		FBitWriterMark Mark(Bunch);
		Bunch.WriteInt(ClassCache->GetFromField(SentAs)->FieldNetIndex, ClassCache->GetMaxIndex());
		if (Property->ArrayDim != 1)
		{
			BYTE Index = Record.Index;
			Bunch << Index;
		}
		const UBOOL bMapped = Property->NetSerializeItem(Bunch, Connection->PackageMap,
			(BYTE*)Actor + Property->Offset + Record.Index * Property->ElementSize);

		if (Bunch.IsError())
		{
			Mark.Pop(Bunch);
			if (Mark.GetNumBits())
				return Rep;
			// Alone in a bunch and still too large. It would hold up the others forever.
			debugf(NAME_Warning, TEXT("%s of %s does not fit into a packet"), Property->GetName(), Actor->GetFullName());
		}
		if (RecentMap.Num())
		{
			if (bMapped)
				SetRecentValue(Property, Record.Index);
			else
				Unmapped.AddUniqueItem(*Rep);
		}
		STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Net_NumReps));
	}
	return LastRep;
}

// Sends what has changed.
void UActorChannel::ReplicateActor()
{
	check(Actor && !bClosing);
	FOutBunch Bunch(this, 0);
	if (Bunch.IsError())
		return;

	const bool bFirst = OpenPacketId == INDEX_NONE;
	Actor->bNetInitial = bFirst;
	if (bFirst)
	{
		Bunch.bClose = Actor->bNetTemporary;
		Bunch.bReliable = !Actor->bNetTemporary;
	}
	else if (bOpenAcked && !bSpawnAcked)
	{
		// What came before the actor itself was ignored there.
		bSpawnAcked = 1;
		for (INT i = Retirement.Num() - 1; i >= 0; --i)
			if (Retirement(i).OutPacketId != INDEX_NONE && !Retirement(i).Reliable)
				Dirty.AddUniqueItem(i);
	}

	// Whose actor is it?
	APlayerController* Top = Actor->GetTopPlayerController();
	UPlayer* Player = Top ? Top->Player : NULL;
	const bool bDemo = Connection->Driver->IsDemoDriver() != 0;
	bool bDemoOwner = false;
	if (bDemo)
	{
		Actor->bNetOwner = 1;
		bDemoOwner = Actor->Level->NetMode == NM_Client ? Cast<UViewport>(Player) != NULL : Actor->bDemoOwner;
	}
	else
	{
		Actor->bNetOwner = IsOwnedByPlayer(Player) != 0;
	}
	Actor->bRepClientDemo = Actor->bNetOwner && Top && Top->bClientDemo;

	if (bFirst && bOpenedLocally)
		WriteNewActor(Bunch);

	// Only the owner may move it on their own.
	const BYTE RealRemoteRole = Actor->RemoteRole;
	if (Actor->RemoteRole == ROLE_AutonomousProxy)
	{
		const bool bOfAnother = Actor->Instigator && !Actor->Instigator->bNetOwner && !Actor->bNetOwner;
		if (bOfAnother || (bDemo && !bDemoOwner))
			Actor->RemoteRole = ROLE_SimulatedProxy;
	}

	Actor->bNetDirty = bActorDirty || bFirst || Actor->bDemoRecording;
	Actor->bNetInitial = bFirst || bActorStillInitial;
	bActorMustStayDirty = 0;
	bActorStillInitial = 0;

	// Collect the properties.
	FClassNetCache* ClassCache = Connection->PackageMap->GetClassNetCache(ActorClass);
	check(ClassCache);
	FMemMark Mark(GMem);
	INT* Reps = New<INT>(GMem, Retirement.Num());
	INT* LastRep = Actor->GetOptimizedRepList(&ActorClass->Defaults(0), &Retirement(0), Reps, Connection->PackageMap, this);
	if (Actor->bNetDirty)
	{
		if (Actor->DelayScriptReplication(LastFullUpdateTime))
			bActorMustStayDirty = 1;
		else
			LastRep = FindScriptChanges(ClassCache, LastRep);
	}
	for (INT i = Dirty.Num() - 1; i >= 0; --i)
	{
		INT* Rep = Reps;
		while (Rep < LastRep && *Rep != Dirty(i))
			++Rep;
		if (Rep == LastRep)
			*LastRep++ = Dirty(i);
	}

	// Send as many as fit, the others have their turn next time.
	TArray<INT> Unmapped;
	INT* const SentEnd = WriteProperties(Bunch, ClassCache, Reps, LastRep, Unmapped);
	const bool bAllSent = SentEnd == LastRep;
	if (Bunch.GetNumBits())
	{
		const INT PacketId = SendBunch(&Bunch, 1);
		for (INT* Rep = Reps; Rep < SentEnd; ++Rep)
		{
			Dirty.RemoveItem(*Rep);
			Retirement(*Rep).OutPacketId = PacketId;
			Retirement(*Rep).Reliable = Bunch.bReliable;
		}
		if (Actor->bNetTemporary)
			Connection->SentTemporaries.AddItem(Actor);
	}
	for (INT i = 0; i < Unmapped.Num(); ++i)
		Dirty.AddUniqueItem(Unmapped(i));

	if (bAllSent)
		LastUpdateTime = Connection->Driver->Time;
	bActorDirty = bActorMustStayDirty || !bAllSent;
	bActorStillInitial = Actor->bNetInitial && (!bAllSent || (!Actor->bNetTemporary && bActorMustStayDirty));

	Actor->bNetOwner = 0;
	Actor->bNetDirty = 0;
	Actor->RemoteRole = RealRemoteRole;
	Mark.Pop();
}
