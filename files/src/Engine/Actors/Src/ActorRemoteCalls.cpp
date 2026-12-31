// Functions of scripts that run on the other side of a connection, or go into a demo.
//
// UE2NetActors.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4,
// MIT License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "RemoteCall.h"

typedef TFieldIterator<UProperty, CLASS_IsAUProperty> FParameters;

static bool IsParameter(const FParameters& It)
{
	return It && (It->PropertyFlags & (CPF_Parm | CPF_ReturnParm)) == CPF_Parm;
}

/*-----------------------------------------------------------------------------
	Parameters.
-----------------------------------------------------------------------------*/

FCallArguments::FCallArguments(UFunction* InFunction, void* InValues, FFrame* Stack)
:	Function(InFunction)
,	Values((BYTE*)InValues)
,	Unread(Stack)
,	bOwnsValues(0)
{}

FCallArguments::~FCallArguments()
{
	if (!bOwnsValues)
		return;
	for (UProperty* Property = Function->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
		if (Property->PropertyFlags & CPF_Parm)
			Property->DestroyValue(Values + Property->Offset);
}

void FCallArguments::Read()
{
	if (!Unread)
		return;
	appMemzero(Values, Function->ParmsSize);
	bOwnsValues = 1;
	for (FParameters It(Function); IsParameter(It); ++It)
		Unread->Step(Unread->Object, Values + It->Offset);
	checkSlow(*Unread->Code == EX_EndFunctionParms);
	Unread = NULL;
}

/*-----------------------------------------------------------------------------
	Sending.
-----------------------------------------------------------------------------*/

// The channel of the actor, ready to take a call. Only the server opens channels, and the first thing in one is the actor.
static UActorChannel* OpenChannel(AActor* Actor, UNetConnection* Connection, UBOOL bIsServer)
{
	UActorChannel* Channel = Connection->ActorChannels.FindRef(Actor);
	if (!bIsServer)
		return Channel && Channel->OpenPacketId != INDEX_NONE ? Channel : NULL;
	if (!Channel)
	{
		Channel = (UActorChannel*)Connection->CreateChannel(CHTYPE_Actor, 1);
		if (!Channel)
			return NULL;
		Channel->SetChannelActor(Actor);
	}
	if (Channel->OpenPacketId == INDEX_NONE)
		Channel->ReplicateActor();
	return Channel;
}

// The second player of a split screen uses the connection of the first one.
static UNetConnection* SharedConnection(UNetConnection* Connection)
{
	return Connection && Connection->IsA(UChildConnection::StaticClass()) ? ((UChildConnection*)Connection)->Parent : Connection;
}

void SendCall(AActor* Actor, UNetConnection* Connection, FCallArguments& Arguments, UBOOL bIsServer)
{
	guard(SendCall);
	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Net_NumRPC));
	Connection = SharedConnection(Connection);
	UFunction* const Function = Arguments.Function;

	FClassNetCache* const Fields = Connection->PackageMap->GetClassNetCache(Actor->GetClass());
	FFieldNetCache* const Field = Fields ? Fields->GetFromField(Function) : NULL;
	if (!Field)
		return;		// The other side does not have this function.
	UActorChannel* const Channel = OpenChannel(Actor, Connection, bIsServer);
	if (!Channel)
		return;

	FOutBunch Bunch(Channel, 0);
	Bunch.WriteInt(Field->FieldNetIndex, Fields->GetMaxIndex());
	Arguments.Read();
	for (FParameters It(Function); IsParameter(It); ++It)
	{
		if (Connection->PackageMap->ObjectToIndex(*It) == INDEX_NONE)
			continue;
		// A bit says whether a value follows. A bool is such a bit itself.
		UBOOL bHasValue = 1;
		if (!Cast<UBoolProperty>(*It, CLASS_IsAUBoolProperty))
		{
			bHasValue = !It->Matches(Arguments.Values, NULL, 0);
			Bunch.WriteBit(bHasValue);
		}
		if (bHasValue)
			It->NetSerializeItem(Bunch, Connection->PackageMap, Arguments.Values + It->Offset);
	}

	if (Actor->bNetDebug)
		debugf(TEXT("bNetDebug %2.1f - call of %s.%s, %i bytes"), Actor->Level->TimeSeconds, Actor->GetName(), Function->GetName(), Bunch.GetNumBytes());
	if (Bunch.IsError())
	{
		debugf(NAME_DevNet, TEXT("The call of %s.%s with %i bytes of parameters does not fit into a bunch"), Actor->GetName(), Function->GetName(), (INT)Function->ParmsSize);
		return;
	}
	if (Function->FunctionFlags & FUNC_NetReliable)
		Bunch.SetbReliable(1);
	Channel->SendBunch(&Bunch, 1);
	unguard;
}

/*-----------------------------------------------------------------------------
	Where a function runs.
-----------------------------------------------------------------------------*/

// The first declaration of a function has its condition for the network.
static UFunction* FirstDeclaration(UFunction* Function)
{
	while (Function->GetSuperFunction())
		Function = Function->GetSuperFunction();
	return Function;
}

static UBOOL IsConditionMet(AActor* Actor, UFunction* Declaration)
{
	UBOOL Result = 0;
	FFrame(Actor, Declaration->GetOwnerClass(), Declaration->RepOffset, NULL).Step(Actor, &Result);
	return Result;
}

// What is not important waits for nobody.
static UBOOL IsTooBusy(UNetConnection* Connection, UFunction* Function)
{
	return !(Function->FunctionFlags & FUNC_NetReliable) && !Connection->IsNetReady(0);
}

// To each client that knows the actor, or that will learn of it in a moment.
static void SendToAll(AActor* Actor, FCallArguments& Arguments, UBOOL bIsServer)
{
	UNetDriver* const Driver = Actor->XLevel->NetDriver;
	if (!Driver)
		return;
	const UBOOL bIsNew = Actor->XLevel->TimeSeconds - Actor->SpawnedTime <= 0.2f;
	for (INT Index = 0; Index < Driver->ClientConnections.Num(); ++Index)
	{
		UNetConnection* const Connection = Driver->ClientConnections(Index);
		if (Connection->State != USOCK_Open || !Connection->Actor || IsTooBusy(Connection, Arguments.Function))
			continue;
		if (bIsNew || Connection->ActorChannels.FindRef(Actor))
			SendCall(Actor, Connection, Arguments, bIsServer);
	}
}

// Whether the function shall not run on this side, because it ran on the other one or because it runs nowhere. Parms has the
// parameters; if there is a Stack they still have to be read from its code.
UBOOL AActor::ProcessRemoteFunction(UFunction* Function, void* Parms, FFrame* Stack)
{
	guard(AActor::ProcessRemoteFunction);
	const DWORD Flags = Function->FunctionFlags;
	if (Flags & FUNC_Static || bDeleteMe)
		return 0;

	// A copy of an actor of the server only runs what is made for copies.
	const UBOOL bIgnored = Role <= ROLE_SimulatedProxy && !(Flags & (FUNC_Simulated | FUNC_Native));
	if (bIgnored && Level->NetMode == NM_Client && Function->GetReturnProperty())
		debugf(NAME_DevNet, TEXT("%s is not simulated and gives no result on a client"), Function->GetFullName());

	if (UNetDriver* const Demo = XLevel->DemoRecDriver)
	{
		if (Demo->ServerConnection)
			return bIgnored;
		ProcessDemoRecFunction(Function, Parms, Stack);
	}
	if (Level->NetMode == NM_Standalone)
		return 0;
	if (!(Flags & FUNC_Net))
		return bIgnored;

	// A client can only be told something about what belongs to its player.
	const UBOOL bToAll = Flags & FUNC_Multicast;
	APlayerController* const Player = GetTopPlayerController();
	UNetConnection* const Client = Player ? Cast<UNetConnection>(Player->Player) : NULL;
	if (Role == ROLE_Authority && !bToAll && !Client)
		return bIgnored;
	UFunction* const Declaration = FirstDeclaration(Function);
	if (!IsConditionMet(this, Declaration))
		return bIgnored;

	const UBOOL bIsServer = Level->NetMode == NM_DedicatedServer || Level->NetMode == NM_ListenServer;
	FCallArguments Arguments(Declaration, Parms, Stack);
	if (bToAll)
	{
		BYTE* const Code = Stack ? Stack->Code : NULL;
		SendToAll(this, Arguments, bIsServer);
		if (Stack)
			Stack->Code = Code;
		return Level->NetMode != NM_ListenServer;		// There is a player on this side, too.
	}

	UNetConnection* const Connection = bIsServer ? Client : XLevel->NetDriver ? XLevel->NetDriver->ServerConnection : NULL;
	if (!Connection)
		debugf(TEXT("There is no connection for the call of %s.%s"), GetName(), Function->GetName());
	else if (!IsTooBusy(SharedConnection(Connection), Declaration))
		SendCall(this, Connection, Arguments, bIsServer);
	return 1;
	unguardf((TEXT("(%s)"), Function->GetFullName()));
}

// Records a call.
void AActor::ProcessDemoRecFunction(UFunction* Function, void* Parms, FFrame* Stack)
{
	guard(AActor::ProcessDemoRecFunction);
	if ((Function->FunctionFlags & (FUNC_Static | FUNC_Net)) != FUNC_Net || bNetTemporary)
		return;
	const UBOOL bIsClient = Level->NetMode == NM_Client;
	if (bIsClient && Role == ROLE_Authority)
		return;		// An actor of this client only.

	// A client records as if it were the server.
	UFunction* const Declaration = FirstDeclaration(Function);
	if (bIsClient)
		Exchange(RemoteRole, Role);
	bDemoRecording = 1;
	bClientDemoRecording = bIsClient;
	const UBOOL bWanted = IsConditionMet(this, Declaration);
	bDemoRecording = 0;
	bClientDemoRecording = 0;
	if (bIsClient)
		Exchange(RemoteRole, Role);
	bClientDemoNetFunc = 0;

	const TArray<UNetConnection*>& Connections = XLevel->DemoRecDriver->ClientConnections;
	if (!bWanted || !Connections.Num() || !Connections(0))
		return;
	BYTE* const Code = Stack ? Stack->Code : NULL;
	FCallArguments Arguments(Declaration, Parms, Stack);
	SendCall(this, Connections(0), Arguments, 1);
	if (Stack)
		Stack->Code = Code;
	unguardf((TEXT("(%s, %s)"), GetName(), Function->GetFullName()));
}
