// The level object: the actors, the geometry and the network connection of a running or edited map.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

/*-----------------------------------------------------------------------------
	Listener of the network code.
-----------------------------------------------------------------------------*/

enum EAcceptConnection
{
	ACCEPTC_Reject,
	ACCEPTC_Accept,
	ACCEPTC_Ignore,		// No answer at all, while the server changes the level.
};

class ENGINE_API FNetworkNotify
{
public:
	virtual EAcceptConnection NotifyAcceptingConnection() = 0;
	virtual void NotifyAcceptedConnection(class UNetConnection* Connection) = 0;
	virtual UBOOL NotifyAcceptingChannel(class UChannel* Channel) = 0;
	virtual ULevel* NotifyGetLevel() = 0;
	virtual void NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text) = 0;
	virtual UBOOL NotifySendingFile(UNetConnection* Connection, FGuid GUID) = 0;
	virtual void NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped) = 0;
	virtual void NotifyProgress(const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds) = 0;
	virtual void NotifyStandbyHack(UBOOL bStandby) = 0;
};

/*-----------------------------------------------------------------------------
	Collision between actors.
-----------------------------------------------------------------------------*/

class FCollisionHashBase
{
public:
	virtual ~FCollisionHashBase() {}
	virtual void Tick() = 0;
	virtual void AddActor(AActor* Actor) = 0;
	virtual void RemoveActor(AActor* Actor) = 0;
	virtual FCheckResult* ActorLineCheck(FMemStack& Mem, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, AActor* SourceActor) = 0;
	virtual FCheckResult* ActorPointCheck(FMemStack& Mem, const FVector& Location, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, UBOOL bSingleResult = 0) = 0;
	virtual FCheckResult* ActorRadiusCheck(FMemStack& Mem, const FVector& Location, FLOAT Radius, DWORD ExtraNodeFlags) = 0;
	virtual FCheckResult* ActorEncroachmentCheck(FMemStack& Mem, AActor* Actor, FVector Location, FRotator Rotation, DWORD TraceFlags, DWORD ExtraNodeFlags) = 0;
	virtual FCheckResult* ActorOverlapCheck(FMemStack& Mem, AActor* Actor, FBox* Box, UBOOL bBlockKarmaOnly) = 0;
	virtual void CheckActorNotReferenced(AActor* Actor) = 0;
	virtual void CheckIsEmpty() = 0;
	virtual void CheckActorLocations(ULevel* Level) = 0;
};

ENGINE_API FCollisionHashBase* GNewCollisionHash();

// What a line or point looks for.
enum ETraceFlags
{
	TRACE_Pawns				= 0x00000001,
	TRACE_Movers			= 0x00000002,
	TRACE_Level				= 0x00000004,	// BSP geometry
	TRACE_Volumes			= 0x00000008,
	TRACE_Others			= 0x00000010,	// all other kinds of actors
	TRACE_OnlyProjActor		= 0x00000020,	// others only if projectiles hit them
	TRACE_Blocking			= 0x00000040,	// others only if they block the asking actor
	TRACE_LevelGeometry		= 0x00000080,	// actors that belong to the geometry of the level
	TRACE_ShadowCast		= 0x00000100,
	TRACE_StopAtFirstHit	= 0x00000200,	// any hit will do
	TRACE_SingleResult		= 0x00000400,	// only the nearest hit is wanted
	TRACE_Debug				= 0x00000800,
	TRACE_Material			= 0x00001000,	// tell the material, too
	TRACE_Corona			= 0x00002000,
	TRACE_Projectors		= 0x00004000,
	TRACE_AcceptProjectors	= 0x00008000,	// actors that projectors fall on
	TRACE_BulletTrace		= 0x00010000,	// pawns hear bullets that pass near them
	TRACE_IgnoreExtent		= 0x00020000,	// whatever the actors say about thick and thin lines
	TRACE_Camera			= 0x00040000,	// what stops a camera
	TRACE_Melee				= 0x00080000,	// the cylinder for melee
	TRACE_Weapon			= 0x00100000,	// the cylinder for weapons

	TRACE_Actors			= TRACE_Pawns | TRACE_Movers | TRACE_Others | TRACE_LevelGeometry,
	TRACE_AllColliding		= TRACE_Level | TRACE_Actors | TRACE_Volumes,
	TRACE_ProjTargets		= TRACE_OnlyProjActor | TRACE_AllColliding,
	TRACE_AllBlocking		= TRACE_Blocking | TRACE_AllColliding,
	TRACE_World				= TRACE_Level | TRACE_Movers | TRACE_LevelGeometry,
	TRACE_Hash				= TRACE_Pawns | TRACE_Movers | TRACE_Volumes | TRACE_Others | TRACE_LevelGeometry,
};

/*-----------------------------------------------------------------------------
	Data for drawing, built when the level is loaded.
-----------------------------------------------------------------------------*/

// The actors that touch a leaf of the BSP tree and never move.
struct ENGINE_API FLeafRenderInfo
{
	TArray<AActor*>	RenderActors;
};

struct ENGINE_API FZoneRenderInfo
{
	TArray<AActor*>	AntiPortals;
};

// Static meshes with the same material, joined into one mesh.
struct ENGINE_API FStaticMeshBatchVertex
{
	FVector	Position;
	FColor	Lighting;
	FLOAT	UVs[0];
};

struct ENGINE_API FStaticMeshBatchNormalVertex
{
	FVector	Position;
	FVector	Normal;
	FColor	Lighting;
	FLOAT	UVs[0];
};

class ENGINE_API FStaticMeshBatchVertexStream : public FVertexStream
{
public:
	class FStaticMeshBatch*	Batch;
	INT						Size;
	INT						NumUVs;
	INT						Stride;
	UBOOL					Normal;

	FStaticMeshBatchVertexStream(UMaterial* Material);

	INT GetRevision()												{ return 1; }
	virtual INT GetSize()											{ return Size; }
	virtual INT GetStride()											{ return Stride; }
	virtual INT GetComponents(FVertexComponent* Components);
	virtual void GetStreamData(void* Dest);
	virtual void GetRawStreamData(void** Dest, INT FirstVertex)		{}
};

class ENGINE_API FStaticMeshBatchIndexBuffer : public FIndexBuffer
{
public:
	class FStaticMeshBatch*	Batch;
	INT						Size;

	FStaticMeshBatchIndexBuffer();

	INT GetRevision()					{ return 1; }
	virtual INT GetSize()				{ return Size; }
	virtual INT GetIndexSize()			{ return sizeof(_WORD); }
	virtual void GetContents(void* Dest);
};

class ENGINE_API FStaticMeshBatch
{
public:
	struct FBatchElement
	{
		AActor*	Actor;
		INT		SectionIndex;
		INT		FirstIndex;
		INT		NumPrimitives;
		_WORD	MinVertexIndex;
		_WORD	MaxVertexIndex;
	};

	UMaterial*						Material;
	UBOOL							Sorted;
	TArray<FBatchElement>			Elements;
	FStaticMeshBatchVertexStream	Vertices;
	FStaticMeshBatchIndexBuffer		Indices;

	FStaticMeshBatch(UMaterial* InMaterial, UBOOL DisableSorting);
	INT AddElement(AActor* Actor, INT SectionIndex);
};

/*-----------------------------------------------------------------------------
	Level.
-----------------------------------------------------------------------------*/

// What a level that is still being joined has, too.
class ENGINE_API ULevelBase : public UObject, public FNetworkNotify
{
	DECLARE_ABSTRACT_CLASS(ULevelBase,UObject,0,Engine)

	TTransArray<AActor*>	Actors;
	class UNetDriver*		NetDriver;
	class UEngine*			Engine;
	FURL					URL;
	class UDemoRecDriver*	DemoRecDriver;

	ULevelBase(UEngine* InEngine, const FURL& InURL = FURL(NULL));

	// UObject interface.
	void Serialize(FArchive& Ar);
	void Destroy();

	// FNetworkNotify interface.
	void NotifyProgress(const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds);
	void NotifyStandbyHack(UBOOL bStandby)	{}

protected:
	ULevelBase() : Actors(this) {}
};

#if _MSC_VER
enum ELevelTick
{
	LEVELTICK_TimeOnly		= 0,
	LEVELTICK_ViewportsOnly	= 1,
	LEVELTICK_All			= 2,
};
#endif

// Checks that SpawnActor leaves out.
enum ENGINE_API EIgnoreSpawnActorFlags
{
	IGNORE_SPAWN_None			= 0,
	IGNORE_SPAWN_Collision		= 1,
	IGNORE_SPAWN_DetailLevel	= 2,
};

class ENGINE_API ULevel : public ULevelBase
{
	DECLARE_CLASS(ULevel,ULevelBase,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(ULevel)

	enum { NUM_LEVEL_TEXT_BLOCKS = 16 };

	// Saved with the map.
	UModel*							Model;
	UTextBuffer*					TextBlocks[NUM_LEVEL_TEXT_BLOCKS];
	DOUBLE							TimeSeconds;
	TMap<FString,FString>			TravelInfo;

	// Only in memory.
	FCollisionHashBase*				Hash;
	AActor*							FirstDeleted;
	struct FActorLink*				NewlySpawned;
	UBOOL							InTick, Ticked, FinishedPrecaching;
	INT								iFirstDynamicActor, iFirstNetRelevantActor, NetTag;
	UBOOL							bShowLineChecks, bShowExtentLineChecks, bShowPointChecks;

	// For drawing. Most of it only in the game, not in the editor.
	UBOOL							BuiltRenderData;
	TArray<FStaticMeshBatch>		StaticMeshBatches;
	TArray<FLeafRenderInfo>			LeafRenderInfo;
	TArray<FZoneRenderInfo>			ZoneRenderInfo;
	TArray<FProjectorRenderInfo*>	DynamicProjectors;
	TArray<AActor*>					AntiPortals;

	ULevel(UEngine* InEngine, UBOOL RootOutside);

	// UObject interface.
	void Serialize(FArchive& Ar);
	void Destroy();
	void PostLoad();

	// The object itself.
	void Modify(UBOOL DoTransArrays = 0);
	void ShrinkLevel();
	void SetActorCollision(UBOOL bCollision, UBOOL bFastClear = 0);
	void BuildRenderData();
	void UpdateTerrainArrays();
	void DetailChange(EDetailMode NewDetailMode);
	void ForceDetailLevel(EDetailMode NewDetailMode);
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);

	// Editor.
	void ReconcileActors();
	void RememberActors();
	UBOOL ToFloor(AActor* InActor, UBOOL InAlign, AActor* InIgnoreActor);
	UBOOL EditorDestroyActor(AActor* Actor);
	ABrush* SpawnBrush();
	void SpawnViewActor(UViewport* Viewport);

	// Time.
	void Tick(ELevelTick TickType, FLOAT DeltaSeconds);
	void TickNetClient(FLOAT DeltaSeconds);
	void TickNetServer(FLOAT DeltaSeconds);
	INT ServerTickClients(FLOAT DeltaSeconds);
	INT TickDemoRecord(FLOAT DeltaSeconds);
	INT TickDemoPlayback(FLOAT DeltaSeconds);
	void UpdateTime(ALevelInfo* Info);
	UBOOL IsPaused();

	// Actors.
	AActor* SpawnActor(UClass* Class, FName InName = NAME_None, FVector Location = FVector(0,0,0), FRotator Rotation = FRotator(0,0,0), AActor* Template = NULL, DWORD IgnoreFlags = 0, UBOOL bRemoteOwned = 0, AActor* Owner = NULL, APawn* Instigator = NULL);
	UBOOL DestroyActor(AActor* Actor, UBOOL bNetForce = 0, UBOOL bForceStatic = 0, UBOOL bForceNoDelete = 0);
	void CleanupDestroyed(UBOOL bForce);
	void CompactActors();
	APlayerController* SpawnPlayActor(UPlayer* Viewport, ENetRole RemoteRole, const FURL& URL, FString& Error);
	APlayerController* SpawnChaseCameraActor(AActor* TargetActor, UViewport* Viewport, ENetRole RemoteRole);
	APlayerController* SpawnOverlayCameraActor(UViewport* Viewport, ENetRole RemoteRole);

	// Movement.
	UBOOL MoveActor(AActor* Actor, const FVector& Delta, const FRotator& NewRotation, FCheckResult& Hit, UBOOL Test = 0, UBOOL IgnorePawns = 0, UBOOL bIgnoreBases = 0, UBOOL bNoFail = 0);
	UBOOL FarMoveActor(AActor* Actor, const FVector& DestLocation, UBOOL Test = 0, UBOOL bNoCheck = 0, UBOOL bAttachedMove = 0);
	UBOOL FindSpot(FVector Extent, FVector& Location);
	UBOOL CheckEncroachment(AActor* Actor, FVector TestLocation, FRotator TestRotation, UBOOL bTouchNotify);

	// Lines and points.
	UBOOL EncroachingWorldGeometry(FCheckResult& Hit, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags, ALevelInfo* Level);
	UBOOL SingleLineCheck(FCheckResult& Hit, AActor* SourceActor, const FVector& End, const FVector& Start, DWORD TraceFlags, FVector Extent = FVector(0,0,0));
	FCheckResult* MultiPointCheck(FMemStack& Mem, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags, ALevelInfo* Level, UBOOL bActors, UBOOL bOnlyWorldGeometry = 0, UBOOL bSingleResult = 0);
	FCheckResult* MultiLineCheck(FMemStack& Mem, const FVector& End, const FVector& Start, const FVector& Extent, ALevelInfo* LevelInfo, DWORD TraceFlags, AActor* SourceActor);

	// Network.
	UBOOL Listen(FString& Error);
	UBOOL IsServer();
	void WelcomePlayer(UNetConnection* Connection, const TCHAR* Optional = TEXT(""));
	EAcceptConnection NotifyAcceptingConnection();
	void NotifyAcceptedConnection(class UNetConnection* Connection);
	UBOOL NotifyAcceptingChannel(class UChannel* Channel);
	ULevel* NotifyGetLevel()				{ return this; }
	void NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text);
	void NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped);
	UBOOL NotifySendingFile(UNetConnection* Connection, FGuid GUID);
	void NotifyStandbyHack(UBOOL bStandby);

	// The first two actors have fixed places in the list.
	ALevelInfo* GetLevelInfo()
	{
		checkSlow(Actors(0) && Actors(0)->IsA(ALevelInfo::StaticClass()));
		return (ALevelInfo*)Actors(0);
	}
	ABrush* Brush()
	{
		check(Actors.Num() >= 2 && Actors(1) && Actors(1)->Brush);
		return (ABrush*)Actors(1);
	}
	AZoneInfo* GetZoneActor(INT iZone)
	{
		AZoneInfo* const Zone = Model->Zones[iZone].ZoneActor;
		return Zone ? Zone : GetLevelInfo();
	}
	INT GetActorIndex(AActor* Actor)
	{
		const INT Index = Actors.FindItemIndex(Actor);
		if (Index == INDEX_NONE)
			appErrorf(TEXT("Actor not found: %s"), Actor->GetFullName());
		return Index;
	}

private:
	UBOOL CheckSlice(FVector& Location, FVector Extent, INT& bKeepTrying);
	void TickActors(ELevelTick TickType, FLOAT DeltaSeconds);
	void TickPausedActors(ELevelTick TickType, FLOAT DeltaSeconds);
	void CollectNetActors(TArray<AActor*>& Shared, FLOAT DeltaSeconds);
	void UpdateSoon(AActor* Actor);
	INT ReplicateTo(UNetConnection* Connection, const TArray<AActor*>& Shared, FLOAT DeltaSeconds);
	void BuildStaticMeshBatches();
	void AddToBatches(AActor* Actor);
	void SpawnServerActors(const TArray<FString>& Descriptions);
	void RefuseClient(UNetConnection* Connection, const TCHAR* Reason);
	void ReceivedFromServer(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedFromClient(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedHello(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedLogin(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedJoin(UNetConnection* Connection);
	void ReceivedJoinSplit(UNetConnection* Connection, const TCHAR* Text);
	void RecordDemo(const TCHAR* Cmd, FOutputDevice& Ar);
	void PlayDemo(const TCHAR* Cmd, FOutputDevice& Ar);
};

// Goes through the brushes of a level that belong to its geometry.
class FStaticBrushIterator
{
public:
	FStaticBrushIterator(ULevel* InLevel) : Level(InLevel), Index(-1)	{ ++*this; }

	void operator++()
	{
		do
			++Index;
		while (Index < Level->Actors.Num() && !(Level->Actors(Index) && Level->Actors(Index)->IsStaticBrush()));
	}
	ABrush* operator*() const	{ return (ABrush*)Level->Actors(Index); }
	ABrush* operator->() const	{ return **this; }
	operator UBOOL() const		{ return Index < Level->Actors.Num(); }

private:
	ULevel*	Level;
	INT		Index;
};
