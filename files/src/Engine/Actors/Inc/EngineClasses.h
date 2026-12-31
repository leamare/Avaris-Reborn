// UScriptWorld.h of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT
// License) was used as closest reference implementation.

// What the scripts of Engine and the native code have in common: classes with their members in the order of the
// scripts, events that the native code calls, and functions that the scripts call.
// tools/script_header.py writes the declarations. Only what follows DECLARE_CLASS in a class is written by hand.
#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

#ifndef ENGINE_API
	#define ENGINE_API DLL_IMPORT
#endif

#ifndef NAMES_ONLY
#define AUTOGENERATE_NAME(name)	extern ENGINE_API FName ENGINE_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#endif

AUTOGENERATE_NAME(AcceptInventory)
AUTOGENERATE_NAME(ActorEntered)
AUTOGENERATE_NAME(ActorEnteredVolume)
AUTOGENERATE_NAME(ActorLeaving)
AUTOGENERATE_NAME(ActorLeavingVolume)
AUTOGENERATE_NAME(AddCameraEffect)
AUTOGENERATE_NAME(AddChildViewport)
AUTOGENERATE_NAME(AddInteraction)
AUTOGENERATE_NAME(AddUnloadClass)
AUTOGENERATE_NAME(AllowControllerJoin)
AUTOGENERATE_NAME(AllowDetourTo)
AUTOGENERATE_NAME(AmmoCountChanged)
AUTOGENERATE_NAME(AmmoStatus)
AUTOGENERATE_NAME(AnimEnd)
AUTOGENERATE_NAME(Attach)
AUTOGENERATE_NAME(BaseChange)
AUTOGENERATE_NAME(BeginAction)
AUTOGENERATE_NAME(BeginFullQuery)
AUTOGENERATE_NAME(BeginPlay)
AUTOGENERATE_NAME(BeginSubAction)
AUTOGENERATE_NAME(Broadcast)
AUTOGENERATE_NAME(Bump)
AUTOGENERATE_NAME(ChangeAnimation)
AUTOGENERATE_NAME(CheckDisconnectFlag)
AUTOGENERATE_NAME(ClaimTarget)
AUTOGENERATE_NAME(ClientLevelDetailChange)
AUTOGENERATE_NAME(ClientMessage)
AUTOGENERATE_NAME(ClientNameChange)
AUTOGENERATE_NAME(ClientOpenMenu)
AUTOGENERATE_NAME(ClientPlaySoundCue)
AUTOGENERATE_NAME(ClientSetViewTarget)
AUTOGENERATE_NAME(CloseAll)
AUTOGENERATE_NAME(CloseMenu)
AUTOGENERATE_NAME(ContinueState)
AUTOGENERATE_NAME(Desireability)
AUTOGENERATE_NAME(Destroyed)
AUTOGENERATE_NAME(Detach)
AUTOGENERATE_NAME(DetourWeight)
AUTOGENERATE_NAME(DrawScale3DChanged)
AUTOGENERATE_NAME(DrawScaleChanged)
AUTOGENERATE_NAME(DynamicLoadAssetsFor)
AUTOGENERATE_NAME(DynamicLoadNext)
AUTOGENERATE_NAME(EncroachedBy)
AUTOGENERATE_NAME(EncroachingOn)
AUTOGENERATE_NAME(EndAction)
AUTOGENERATE_NAME(EndSubAction)
AUTOGENERATE_NAME(EndedRotation)
AUTOGENERATE_NAME(EnemyNotVisible)
AUTOGENERATE_NAME(Explode)
AUTOGENERATE_NAME(Falling)
AUTOGENERATE_NAME(FellOutOfWorld)
AUTOGENERATE_NAME(GainedChild)
AUTOGENERATE_NAME(GetAmmoAmount)
AUTOGENERATE_NAME(GetLoadClasses)
AUTOGENERATE_NAME(GetMinAmmoToFire)
AUTOGENERATE_NAME(GetSpawnURL)
AUTOGENERATE_NAME(GivePawn)
AUTOGENERATE_NAME(HeadVolumeChange)
AUTOGENERATE_NAME(HearNoise)
AUTOGENERATE_NAME(HitWall)
AUTOGENERATE_NAME(InitGame)
AUTOGENERATE_NAME(InitInputSystem)
AUTOGENERATE_NAME(Initialize)
AUTOGENERATE_NAME(InitializeController)
AUTOGENERATE_NAME(Initialized)
AUTOGENERATE_NAME(KeyFrameReached)
AUTOGENERATE_NAME(LIPSincAnimEnd)
AUTOGENERATE_NAME(Landed)
AUTOGENERATE_NAME(LevelDetailChange)
AUTOGENERATE_NAME(Login)
AUTOGENERATE_NAME(LongFall)
AUTOGENERATE_NAME(LostChild)
AUTOGENERATE_NAME(MayFall)
AUTOGENERATE_NAME(ModifyVelocity)
AUTOGENERATE_NAME(MonitoredPawnAlert)
AUTOGENERATE_NAME(MoveAutonomous)
AUTOGENERATE_NAME(Notify)
AUTOGENERATE_NAME(NotifyAddInventory)
AUTOGENERATE_NAME(NotifyBump)
AUTOGENERATE_NAME(NotifyHeadVolumeChange)
AUTOGENERATE_NAME(NotifyHitMover)
AUTOGENERATE_NAME(NotifyHitWall)
AUTOGENERATE_NAME(NotifyJumpApex)
AUTOGENERATE_NAME(NotifyLanded)
AUTOGENERATE_NAME(NotifyLevelChange)
AUTOGENERATE_NAME(NotifyMissedJump)
AUTOGENERATE_NAME(NotifyPhysicsVolumeChange)
AUTOGENERATE_NAME(OnDonePlaying)
AUTOGENERATE_NAME(OpenMenu)
AUTOGENERATE_NAME(OverRotated)
AUTOGENERATE_NAME(PausedTick)
AUTOGENERATE_NAME(PawnClassChanged)
AUTOGENERATE_NAME(PawnEnteredVolume)
AUTOGENERATE_NAME(PawnLeavingVolume)
AUTOGENERATE_NAME(PendingDestroy)
AUTOGENERATE_NAME(PhysicsChangedFor)
AUTOGENERATE_NAME(PhysicsVolumeChange)
AUTOGENERATE_NAME(PlayDying)
AUTOGENERATE_NAME(PlayFalling)
AUTOGENERATE_NAME(PlayJump)
AUTOGENERATE_NAME(PlayLandingAnimation)
AUTOGENERATE_NAME(PlayerCalcView)
AUTOGENERATE_NAME(PlayerInput)
AUTOGENERATE_NAME(PlayerSeesMe)
AUTOGENERATE_NAME(PlayerTick)
AUTOGENERATE_NAME(Popped)
AUTOGENERATE_NAME(PostBeginPlay)
AUTOGENERATE_NAME(PostLinearLoad)
AUTOGENERATE_NAME(PostLogin)
AUTOGENERATE_NAME(PostNetBeginPlay)
AUTOGENERATE_NAME(PostNetReceive)
AUTOGENERATE_NAME(PostRender)
AUTOGENERATE_NAME(PostRender3DItems)
AUTOGENERATE_NAME(PostTouch)
AUTOGENERATE_NAME(PreBeginPlay)
AUTOGENERATE_NAME(PreClientTravel)
AUTOGENERATE_NAME(PreLand)
AUTOGENERATE_NAME(PreLandEnd)
AUTOGENERATE_NAME(PreLogin)
AUTOGENERATE_NAME(PrecacheMap)
AUTOGENERATE_NAME(PrepareForMove)
AUTOGENERATE_NAME(PrepareStatWrite)
AUTOGENERATE_NAME(Process_KeyEvent)
AUTOGENERATE_NAME(Process_KeyType)
AUTOGENERATE_NAME(Process_Message)
AUTOGENERATE_NAME(Process_PostRender)
AUTOGENERATE_NAME(Process_PreRender)
AUTOGENERATE_NAME(Process_Tick)
AUTOGENERATE_NAME(Pushed)
AUTOGENERATE_NAME(RanInto)
AUTOGENERATE_NAME(ReceivedProfile)
AUTOGENERATE_NAME(ReceivedTeam)
AUTOGENERATE_NAME(ReceivedViewport)
AUTOGENERATE_NAME(ReleaseTarget)
AUTOGENERATE_NAME(RemoveCameraEffect)
AUTOGENERATE_NAME(RemoveChildViewport)
AUTOGENERATE_NAME(RemoveInteraction)
AUTOGENERATE_NAME(RenderTexture)
AUTOGENERATE_NAME(SceneEnded)
AUTOGENERATE_NAME(SceneStarted)
AUTOGENERATE_NAME(SeeMonster)
AUTOGENERATE_NAME(SeePlayer)
AUTOGENERATE_NAME(SendClientAdjustment)
AUTOGENERATE_NAME(ServerTravel)
AUTOGENERATE_NAME(SetInitialState)
AUTOGENERATE_NAME(SetPlayerOwner)
AUTOGENERATE_NAME(SetProfileName)
AUTOGENERATE_NAME(SetProgressMessage)
AUTOGENERATE_NAME(SetProgressTime)
AUTOGENERATE_NAME(SetupSpecialPathAbilities)
AUTOGENERATE_NAME(ShieldBrokenOrFailed)
AUTOGENERATE_NAME(ShowUpgradeMenu)
AUTOGENERATE_NAME(SpawnNetSpectator)
AUTOGENERATE_NAME(SpecialCost)
AUTOGENERATE_NAME(SpecialHandling)
AUTOGENERATE_NAME(StartClientDemoRec)
AUTOGENERATE_NAME(SuggestMovePreparation)
AUTOGENERATE_NAME(ThirdPersonEffects)
AUTOGENERATE_NAME(Tick)
AUTOGENERATE_NAME(Timer)
AUTOGENERATE_NAME(ToggleStandbyMode)
AUTOGENERATE_NAME(TornOff)
AUTOGENERATE_NAME(Touch)
AUTOGENERATE_NAME(TraceHitExtendedCyl)
AUTOGENERATE_NAME(TravelPostAccept)
AUTOGENERATE_NAME(TravelPreAccept)
AUTOGENERATE_NAME(Trigger)
AUTOGENERATE_NAME(TriggerEvent)
AUTOGENERATE_NAME(UnTouch)
AUTOGENERATE_NAME(UpdateEyeHeight)
AUTOGENERATE_NAME(WorldSpaceOverlays)
AUTOGENERATE_NAME(ZoneChange)

#ifndef NAMES_ONLY

enum eKillZType
{
	KILLZ_None = 0,
	KILLZ_Lava = 1,
	KILLZ_Suicide = 2,
	KILLZ_DeRes = 3,
	KILLZ_MAX = 4,
};
enum EDoubleClickDir
{
	DCLICK_None = 0,
	DCLICK_Forward = 1,
	DCLICK_Back = 2,
	DCLICK_Left = 3,
	DCLICK_Right = 4,
	DCLICK_Active = 5,
	DCLICK_Done = 6,
	DCLICK_MAX = 7,
};
enum ETravelType
{
	TRAVEL_Absolute = 0,
	TRAVEL_Partial = 1,
	TRAVEL_Relative = 2,
	TRAVEL_MAX = 3,
};
enum ERenderStyle
{
	STY_None = 0,
	STY_Normal = 1,
	STY_Masked = 2,
	STY_Translucent = 3,
	STY_Modulated = 4,
	STY_Alpha = 5,
	STY_Additive = 6,
	STY_Subtractive = 7,
	STY_Particle = 8,
	STY_AlphaZ = 9,
	STY_MAX = 10,
};
enum ENetRole
{
	ROLE_None = 0,
	ROLE_DumbProxy = 1,
	ROLE_SimulatedProxy = 2,
	ROLE_AutonomousProxy = 3,
	ROLE_Authority = 4,
	ROLE_MAX = 5,
};
enum EDetailMode
{
	DM_Low = 0,
	DM_High = 1,
	DM_SuperHigh = 2,
	DM_MAX = 3,
};
enum EAffectType
{
	AT_AffectWorld = 0,
	AT_AffectSkeletal = 1,
	AT_AffectBoth = 2,
	AT_MAX = 3,
};
enum EFilterState
{
	FS_Maybe = 0,
	FS_Yes = 1,
	FS_No = 2,
	FS_MAX = 3,
};
enum EDrawType
{
	DT_None = 0,
	DT_Sprite = 1,
	DT_Mesh = 2,
	DT_Brush = 3,
	DT_RopeSprite = 4,
	DT_VerticalSprite = 5,
	DT_Terraform = 6,
	DT_SpriteAnimOnce = 7,
	DT_StaticMesh = 8,
	DT_DrawType = 9,
	DT_Particle = 10,
	DT_AntiPortal = 11,
	DT_FluidSurface = 12,
	DT_StaticProjectorBatch = 13,
	DT_NaliPawn = 14,
	DT_MAX = 15,
};
enum EPhysics
{
	PHYS_None = 0,
	PHYS_Walking = 1,
	PHYS_Falling = 2,
	PHYS_Flying = 3,
	PHYS_Rotating = 4,
	PHYS_Projectile = 5,
	PHYS_Interpolating = 6,
	PHYS_MovingBrush = 7,
	PHYS_RootMotion = 8,
	PHYS_Karma = 9,
	PHYS_KarmaRagDoll = 10,
	PHYS_MAX = 11,
};
enum ELightEffect
{
	LE_None = 0,
	LE_TorchWaver = 1,
	LE_FireWaver = 2,
	LE_WateryShimmer = 3,
	LE_Searchlight = 4,
	LE_SlowWave = 5,
	LE_FastWave = 6,
	LE_CloudCast = 7,
	LE_StaticSpot = 8,
	LE_Shock = 9,
	LE_Disco = 10,
	LE_Warp = 11,
	LE_Spotlight = 12,
	LE_NonIncidence = 13,
	LE_Shell = 14,
	LE_OmniBumpMap = 15,
	LE_Interference = 16,
	LE_Cylinder = 17,
	LE_Rotor = 18,
	LE_Sunlight = 19,
	LE_QuadraticNonIncidence = 20,
	LE_Directional = 21,
	LE_Ambient = 22,
	LE_MAX = 23,
};
enum ELightType
{
	LT_None = 0,
	LT_Steady = 1,
	LT_Pulse = 2,
	LT_Blink = 3,
	LT_Flicker = 4,
	LT_Strobe = 5,
	LT_BackdropLight = 6,
	LT_SubtlePulse = 7,
	LT_TexturePaletteOnce = 8,
	LT_TexturePaletteLoop = 9,
	LT_FadeOut = 10,
	LT_MAX = 11,
};
struct ENGINE_API FFuncTimerInfo
{
	FName	FuncName;
	class UFunction*	FuncCache;
	FLOAT	Rate, Count, Delay;
	BITFIELD	bLoop:1 GCC_PACK(4);
};

struct ENGINE_API FStateInfo
{
	FName	StateName;
	INT	Node, StateNode, Code;
};

struct ENGINE_API FDelegateInfo
{
	FName	FuncName;
	class UObject*	FuncObject;
};

struct ENGINE_API FDLOInfo
{
	FName	PackageName, ObjectName;
	class UClass*	ObjectClass;
};

#define UCONST_MAXSTEPHEIGHT 35.0
#define UCONST_MINFLOORZ 0.7
#define UCONST_TRACEFLAG_BULLETWHIP 1
#define UCONST_TRACEFLAG_CAMERA 4
#define UCONST_TRACEFLAG_IGNOREEXTENT 2
#define UCONST_TRACEFLAG_MELEE 8
#define UCONST_TRACEFLAG_WEAPON 16

class ENGINE_API AActor : public UObject
{
public:
	BITFIELD	bSpecialLit:1 GCC_PACK(4), bActorShadows:1, bCorona:1, bLightingVisibility:1,
		bSinglePassLighting:1, bDynamicLight:1, bUseDynamicLights:1, bAcceptsProjectors:1, bDisableSorting:1,
		bUseHWOcclusionTests:1, bUseDeferredHWOcclusionTests:1, bFacePlayer:1, bUnlit:1, bShadowCast:1,
		bStaticLighting:1, bUseLightingFromBase:1, bUseOwnerVis:1, bStasis:1, bHidden:1, bNoDelete:1,
		bForceUpdateWhenAttached:1, bCanTeleport:1, bGameRelevant:1, bCollideWhenPlacing:1, bMovable:1,
		bShouldBaseAtStartup:1, bUseExtendedCollision:1, bCollideActors:1, bCollideWorld:1, bBlockActors:1,
		bBlockPlayers:1, bProjTarget:1, bBlockZeroExtentTraces:1, bBlockNonZeroExtentTraces:1, bBlockCamera:1,
		bAutoAlignToTerrain:1, bUseCylinderCollision:1, bBlockKarma:1, bAcceptExtraTraceFlags:1,
		bBulletLineTrace:1, bIgnoreOutOfWorld:1, bBounce:1, bFixedRotationDir:1, bRotateToDesired:1,
		bAlwaysRotate:1, bInterpolating:1, bJustTeleported:1, bIgnoreEncroachers:1, bHardAttach:1, bNetNotify:1,
		bPendingDelete:1, bTravel:1, bDestroyInPainVolume:1, bCanBeDamaged:1, bHurtEntry:1, bAnimByOwner:1,
		bOwnerNoSee:1, bClientAnim:1, bDisturbFluidSurface:1, bAlwaysTick:1, bPlayerControlled:1,
		bMirrorAnimToAttachments:1, bMirrorAnimFromOwner:1, bAnimByOwnerOverrideL2W:1, bLightChanged:1, bStatic:1,
		bNoRender:1, bDeleteMe:1, bTimerLoop:1, bOnlyOwnerSee:1, bOnlyDrawIfAttached:1, bWorldGeometry:1,
		bOrientOnSlope:1, bOnlyAffectPawns:1, bShowOctreeNodes:1, bWasSNFiltered:1, bNetTemporary:1,
		bOnlyRelevantToOwner:1, bAlwaysRelevant:1, bReplicateInstigator:1, bReplicateMovement:1,
		bSkipActorPropertyReplication:1, bUpdateSimulatedPosition:1, bTearOff:1, bOnlyDirtyReplication:1,
		bImmediatelyReplicateWhenDirty:1, bDisableActorSounds:1, bLoopAmbientSound:1, bNetInitial:1, bNetOwner:1,
		bNetRelevant:1, bDemoRecording:1, bClientDemoRecording:1, bRepClientDemo:1, bClientDemoNetFunc:1,
		bDemoOwner:1, bNoRepMesh:1, bReplicateDrawAttributes:1, bReplicatePrePivot:1, bNetInitialRotation:1,
		bCompressedPosition:1, bAlwaysZeroBoneOffset:1, bMaskBerserk:1, bHiddenEd:1, bHiddenEdGroup:1,
		bDirectional:1, bSelected:1, bEdShouldSnap:1, bObsolete:1, bPathColliding:1, bScriptInitialized:1,
		bLockLocation:1, bLoadedRefsIntoDefaults:1, bDestroyOnOwnerLogout:1, bDebug:1, bDebugAnim:1, bNetDebug:1,
		bTicked:1, bShouldStopKarma:1, bNetDirty:1, bEdSnap:1, bTempEditor:1, bPathTemp:1, bSkinsChanged:1;
	BYTE	LightHue GCC_PACK(4), LightSaturation, LightPeriod, LightPhase, LightCone, AmbientGlow, MaxLights,
		NumAttachedWithCollision, NumAttachedWithHardAttach, LightType, LightEffect;
	FLOAT	LightBrightness GCC_PACK(4), LightRadius;
	BYTE	Physics, DrawType;
	class UStaticMesh*	StaticMesh GCC_PACK(4);
	class AActor*	Owner;
	class AActor*	Base;
	FActorRenderDataPtr	ActorRenderData;
	FLightRenderDataPtr	LightRenderData;
	INT	RenderRevision;
	BYTE	StaticFilterState;
	TArrayNoInit<FBatchReference>	StaticSectionBatches GCC_PACK(4);
	FName	ForcedVisibilityZoneTag;
	BYTE	AffectType;
	FLOAT	ScaleLightColor GCC_PACK(4);
	BYTE	DetailLevel, RemoteRole, Role;
	INT	NetTag GCC_PACK(4);
	FLOAT	NetUpdateTime, NetUpdateFrequency, NetPriority;
	class APawn*	Instigator;
	FName	AttachmentBone;
	class ALevelInfo*	Level;
	class ULevel*	XLevel;
	FLOAT	LifeSpan;
	FPointRegion	Region;
	FLOAT	TimerRate;
	class UMesh*	Mesh;
	FLOAT	LastRenderTime;
	FName	Tag;
	TArrayNoInit<INT>	Leaves;
	FName	Event;
	FLOAT	TimerCounter;
	class UMeshInstance*	MeshInstance;
	FName	InitialState, Group;
	TArrayNoInit<class AActor*>	Touching;
	TArrayNoInit<INT>	OctreeNodes;
	FBox	OctreeBox;
	FVector	OctreeBoxCenter, OctreeBoxRadii;
	class AActor*	Deleted;
	FLOAT	LatentFloat;
	INT	CollisionTag;
	class APhysicsVolume*	PhysicsVolume;
	FVector	Location;
	FRotator	Rotation;
	FVector	Velocity, Acceleration;
	FLOAT	GravityScale;
	FName	AttachTag;
	TArrayNoInit<class AActor*>	Attached;
	FVector	RelativeLocation;
	FRotator	RelativeRotation;
	TArrayNoInit<FProjectorRenderInfoPtr>	Projectors;
	TArrayNoInit<FStaticMeshProjectorRenderInfoPtr>	StaticMeshProjectors;
	class UMaterial*	Texture;
	class UStaticMeshInstance*	StaticMeshInstance;
	class UModel*	Brush;
	FLOAT	DrawScale;
	FVector	DrawScale3D, PrePivot, OldPrePivot;
	TArrayNoInit<class UMaterial*>	Skins;
	class UConvexVolume*	AntiPortal;
	FLOAT	CullDistance;
	BYTE	Style;
	FName	AmbientSoundCue GCC_PACK(4);
	FLOAT	CollisionRadius, CollisionHeight, Mass;
	FRotator	RotationRate, DesiredRotation;
	class AActor*	PendingTouch;
	TArrayNoInit<FFuncTimerInfo>	FuncTimers;
	FLOAT	SpawnedTime;
	DECLARE_FUNCTION(execMoveVectorTo);
	DECLARE_FUNCTION(execGetFuncTimerCount);
	DECLARE_FUNCTION(execGetFuncTimerRate);
	DECLARE_FUNCTION(execFuncTimerIsActive);
	DECLARE_FUNCTION(execDisableFuncTimer);
	DECLARE_FUNCTION(execSetFuncTimer);
	DECLARE_FUNCTION(execCopyMaterialsToSkins);
	DECLARE_FUNCTION(execFindSlopeRotation);
	DECLARE_FUNCTION(execClampRotation);
	DECLARE_FUNCTION(execMultiply_ColorFloat);
	DECLARE_FUNCTION(execAdd_ColorColor);
	DECLARE_FUNCTION(execMultiply_FloatColor);
	DECLARE_FUNCTION(execSubtract_ColorColor);
	DECLARE_FUNCTION(execLocalPlayerControllers);
	DECLARE_FUNCTION(execCollidingActors);
	DECLARE_FUNCTION(execVisibleCollidingActors);
	DECLARE_FUNCTION(execVisibleActors);
	DECLARE_FUNCTION(execRadiusActors);
	DECLARE_FUNCTION(execTraceActors);
	DECLARE_FUNCTION(execAttachedActors);
	DECLARE_FUNCTION(execTouchingActors);
	DECLARE_FUNCTION(execBasedActors);
	DECLARE_FUNCTION(execChildActors);
	DECLARE_FUNCTION(execDynamicActors);
	DECLARE_FUNCTION(execAllActors);
	DECLARE_FUNCTION(execMoveCacheEntry);
	DECLARE_FUNCTION(execGetCacheEntry);
	DECLARE_FUNCTION(execGetNextIntDesc);
	DECLARE_FUNCTION(execGetNextInt);
	DECLARE_FUNCTION(execGetURLMap);
	DECLARE_FUNCTION(execGetMapName);
	DECLARE_FUNCTION(execSuggestFallVelocity);
	DECLARE_FUNCTION(execPlayerCanSeeMe);
	DECLARE_FUNCTION(execMakeNoise);
	DECLARE_FUNCTION(execSetActorSounds);
	DECLARE_FUNCTION(execSetCategoryVolume);
	DECLARE_FUNCTION(execGetCategoryVolume);
	DECLARE_FUNCTION(execGetSoundCueRadius);
	DECLARE_FUNCTION(execGetSoundCueDuration);
	DECLARE_FUNCTION(execLocalStopSoundCue);
	DECLARE_FUNCTION(execLocalPlaySoundCue);
	DECLARE_FUNCTION(execRadiusPlaySoundCue);
	DECLARE_FUNCTION(execPlaySoundCue);
	DECLARE_FUNCTION(execSetTimer);
	DECLARE_FUNCTION(execDestroy);
	DECLARE_FUNCTION(execSpawn);
	DECLARE_FUNCTION(execFastTrace);
	DECLARE_FUNCTION(execTrace);
	DECLARE_FUNCTION(execGetLatentAction);
	DECLARE_FUNCTION(execGetLandingTime);
	DECLARE_FUNCTION(execGetGravity);
	DECLARE_FUNCTION(execIsOwnedBy);
	DECLARE_FUNCTION(execStopAmbientSounds);
	DECLARE_FUNCTION(execStopAllMusic);
	DECLARE_FUNCTION(execStopMusic);
	DECLARE_FUNCTION(execPlayMusic);
	DECLARE_FUNCTION(execUnClock);
	DECLARE_FUNCTION(execClock);
	DECLARE_FUNCTION(execOnlyAffectPawns);
	DECLARE_FUNCTION(execSetPhysics);
	DECLARE_FUNCTION(execFinishInterpolation);
	DECLARE_FUNCTION(execDrawDebugSphere);
	DECLARE_FUNCTION(execDrawDebugLine);
	DECLARE_FUNCTION(execGetRenderBoundingSphere);
	DECLARE_FUNCTION(execAnimIsInGroup);
	DECLARE_FUNCTION(execGetAnimParams);
	DECLARE_FUNCTION(execSetBoneRotation);
	DECLARE_FUNCTION(execSetBoneLocation);
	DECLARE_FUNCTION(execSetBoneDirection);
	DECLARE_FUNCTION(execSetBoneScale);
	DECLARE_FUNCTION(execDetachFromBone);
	DECLARE_FUNCTION(execAttachToBone);
	DECLARE_FUNCTION(execGetClosestBone);
	DECLARE_FUNCTION(execGetRootLocation);
	DECLARE_FUNCTION(execGetBoneRotation);
	DECLARE_FUNCTION(execGetBoneCoords);
	DECLARE_FUNCTION(execHasBone);
	DECLARE_FUNCTION(execGetBlendAlphaInfo);
	DECLARE_FUNCTION(execCopyAnimation);
	DECLARE_FUNCTION(execGetAnimDuration);
	DECLARE_FUNCTION(execAnimBlendToAlpha);
	DECLARE_FUNCTION(execAnimBlendParams);
	DECLARE_FUNCTION(execBoneRefresh);
	DECLARE_FUNCTION(execLinkMesh);
	DECLARE_FUNCTION(execLinkSkelAnim);
	DECLARE_FUNCTION(execGetNotifyChannel);
	DECLARE_FUNCTION(execEnableChannelNotify);
	DECLARE_FUNCTION(execCurrentLIPSincAnim);
	DECLARE_FUNCTION(execIsPlayingLIPSincAnim);
	DECLARE_FUNCTION(execHasLIPSincAnim);
	DECLARE_FUNCTION(execStopLIPSincAnim);
	DECLARE_FUNCTION(execPlayLIPSincAnim);
	DECLARE_FUNCTION(execIsTweening);
	DECLARE_FUNCTION(execSetAnimFrame);
	DECLARE_FUNCTION(execFreezeAnimAt);
	DECLARE_FUNCTION(execStopAnimating);
	DECLARE_FUNCTION(execHasAnim);
	DECLARE_FUNCTION(execFinishAnim);
	DECLARE_FUNCTION(execIsAnimating);
	DECLARE_FUNCTION(execTweenAnim);
	DECLARE_FUNCTION(execLoopAnim);
	DECLARE_FUNCTION(execPlayAnim);
	DECLARE_FUNCTION(execGetMeshName);
	DECLARE_FUNCTION(execSetOwner);
	DECLARE_FUNCTION(execSetBase);
	DECLARE_FUNCTION(execAutonomousPhysics);
	DECLARE_FUNCTION(execMoveSmooth);
	DECLARE_FUNCTION(execSetRelativeLocation);
	DECLARE_FUNCTION(execSetRelativeRotation);
	DECLARE_FUNCTION(execSetRotation);
	DECLARE_FUNCTION(execSetLocation);
	DECLARE_FUNCTION(execMove);
	DECLARE_FUNCTION(execSetDrawType);
	DECLARE_FUNCTION(execSetStaticMesh);
	DECLARE_FUNCTION(execSetDrawScale3D);
	DECLARE_FUNCTION(execSetDrawScale);
	DECLARE_FUNCTION(execSetCollisionSize);
	DECLARE_FUNCTION(execSetCollision);
	DECLARE_FUNCTION(execSleep);
	DECLARE_FUNCTION(execError);
	DECLARE_FUNCTION(execConsoleCommand);
	void eventRanInto(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_RanInto, Other); }
	BITFIELD eventOverRotated(FRotator& out_Desired, FRotator& out_Actual)
	{ return Script::Event<BITFIELD, FRotator&, FRotator&>(this, ENGINE_OverRotated, out_Desired, out_Actual); }
	void eventTriggerEvent(FName EventName, class AActor* Other, class APawn* EventInstigator, BITFIELD bAllActors)
	{ Script::Event<void, FName, class AActor*, class APawn*, BITFIELD>(this, ENGINE_TriggerEvent, EventName, Other, EventInstigator, bAllActors); }
	void eventTravelPostAccept()
	{ Script::Event<void>(this, ENGINE_TravelPostAccept); }
	void eventTravelPreAccept()
	{ Script::Event<void>(this, ENGINE_TravelPreAccept); }
	void eventPostNetBeginPlay()
	{ Script::Event<void>(this, ENGINE_PostNetBeginPlay); }
	void eventSetInitialState()
	{ Script::Event<void>(this, ENGINE_SetInitialState); }
	void eventPostBeginPlay()
	{ Script::Event<void>(this, ENGINE_PostBeginPlay); }
	void eventPreBeginPlay()
	{ Script::Event<void>(this, ENGINE_PreBeginPlay); }
	void eventRenderTexture(class UScriptedTexture* Tex)
	{ Script::Event<void, class UScriptedTexture*>(this, ENGINE_RenderTexture, Tex); }
	void eventBeginPlay()
	{ Script::Event<void>(this, ENGINE_BeginPlay); }
	void eventClientPlaySoundCue(FName cue, BITFIELD bAmbient)
	{ Script::Event<void, FName, BITFIELD>(this, ENGINE_ClientPlaySoundCue, cue, bAmbient); }
	void eventTornOff()
	{ Script::Event<void>(this, ENGINE_TornOff); }
	void eventFellOutOfWorld(BYTE KillType)
	{ Script::Event<void, BYTE>(this, ENGINE_FellOutOfWorld, KillType); }
	void eventEndedRotation()
	{ Script::Event<void>(this, ENGINE_EndedRotation); }
	void eventEncroachedBy(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_EncroachedBy, Other); }
	BITFIELD eventEncroachingOn(class AActor* Other)
	{ return Script::Event<BITFIELD, class AActor*>(this, ENGINE_EncroachingOn, Other); }
	class AActor* eventSpecialHandling(class APawn* Other)
	{ return Script::Event<class AActor*, class APawn*>(this, ENGINE_SpecialHandling, Other); }
	void eventDetach(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_Detach, Other); }
	void eventAttach(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_Attach, Other); }
	void eventBaseChange()
	{ Script::Event<void>(this, ENGINE_BaseChange); }
	void eventBump(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_Bump, Other); }
	void eventUnTouch(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_UnTouch, Other); }
	void eventPostTouch(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_PostTouch, Other); }
	void eventTouch(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_Touch, Other); }
	void eventPhysicsVolumeChange(class APhysicsVolume* NewVolume)
	{ Script::Event<void, class APhysicsVolume*>(this, ENGINE_PhysicsVolumeChange, NewVolume); }
	void eventZoneChange(class AZoneInfo* NewZone)
	{ Script::Event<void, class AZoneInfo*>(this, ENGINE_ZoneChange, NewZone); }
	void eventLanded(FVector HitNormal)
	{ Script::Event<void, FVector>(this, ENGINE_Landed, HitNormal); }
	void eventFalling()
	{ Script::Event<void>(this, ENGINE_Falling); }
	void eventHitWall(FVector HitNormal, class AActor* HitWall)
	{ Script::Event<void, FVector, class AActor*>(this, ENGINE_HitWall, HitNormal, HitWall); }
	void eventTimer()
	{ Script::Event<void>(this, ENGINE_Timer); }
	void eventTrigger(class AActor* Other, class APawn* EventInstigator)
	{ Script::Event<void, class AActor*, class APawn*>(this, ENGINE_Trigger, Other, EventInstigator); }
	void eventPostNetReceive()
	{ Script::Event<void>(this, ENGINE_PostNetReceive); }
	void eventTick(FLOAT DeltaTime)
	{ Script::Event<void, FLOAT>(this, ENGINE_Tick, DeltaTime); }
	void eventLostChild(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_LostChild, Other); }
	void eventGainedChild(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_GainedChild, Other); }
	void eventDestroyed()
	{ Script::Event<void>(this, ENGINE_Destroyed); }
	void eventAnimEnd(INT Channel)
	{ Script::Event<void, INT>(this, ENGINE_AnimEnd, Channel); }
	void eventLIPSincAnimEnd()
	{ Script::Event<void>(this, ENGINE_LIPSincAnimEnd); }
	void eventDrawScale3DChanged()
	{ Script::Event<void>(this, ENGINE_DrawScale3DChanged); }
	void eventDrawScaleChanged()
	{ Script::Event<void>(this, ENGINE_DrawScaleChanged); }
	DECLARE_CLASS(AActor, UObject, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AActor.h"
};

class ENGINE_API AAntiPortalActor : public AActor
{
public:
	DECLARE_CLASS(AAntiPortalActor, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AAntiPortalActor)
};

enum ECsgOper
{
	CSG_Active = 0,
	CSG_Add = 1,
	CSG_Subtract = 2,
	CSG_Intersect = 3,
	CSG_Deintersect = 4,
	CSG_MAX = 5,
};

class ENGINE_API ABrush : public AActor
{
public:
	BYTE	CsgOper GCC_PACK(4);
	class UObject*	UnusedLightMesh GCC_PACK(4);
	FVector	PostPivot;
	FScale	MainScale, PostScale, TempScale;
	FColor	BrushColor;
	INT	PolyFlags;
	BITFIELD	bColored:1 GCC_PACK(4);
	DECLARE_CLASS(ABrush, AActor, CLASS_Config, Engine)
	#include "ABrush.h"
};

class ENGINE_API AVolume : public ABrush
{
public:
	class AActor*	AssociatedActor;
	FName	AssociatedActorTag;
	INT	LocationPriority;
	FStringNoInit	LocationName;
	BITFIELD	bIgnoreProjectiles:1 GCC_PACK(4);
	DECLARE_FUNCTION(execEncompasses);
	DECLARE_CLASS(AVolume, ABrush, CLASS_Config, Engine)
	#include "AVolume.h"
};

class ENGINE_API ABlockingVolume : public AVolume
{
public:
	BITFIELD	bClampFluid:1 GCC_PACK(4), bPlayDodgeEffects:1, bPlayWorldBoundaryEffect:1;
	BYTE	MaterialType GCC_PACK(4);
	DECLARE_CLASS(ABlockingVolume, AVolume, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ABlockingVolume)
};

class ENGINE_API APhysicsVolume : public AVolume
{
public:
	BITFIELD	bPainCausing:1 GCC_PACK(4), bInstantDeath:1, bDetachCameraOnDeath:1, bDestructive:1,
		bNoInventory:1, bMoveProjectiles:1, bBounceVelocity:1, bNeutralZone:1, bWaterVolume:1, bDistanceFog:1,
		bAddJumpVelocity:1;
	FVector	ZoneVelocity GCC_PACK(4), Gravity;
	FLOAT	GroundFriction, TerminalVelocity, DamagePerSec;
	class UClass*	DamageType;
	INT	Priority;
	class UClass*	EntryActor;
	class UClass*	ExitActor;
	FLOAT	FluidFriction;
	FVector	ViewFlash, ViewFog, VehicleBoost;
	FLOAT	VehicleBoostDuration;
	class AInfo*	PainTimer;
	FColor	DistanceFogColor;
	FLOAT	DistanceFogStart, DistanceFogEnd, KExtraLinearDamping, KExtraAngularDamping, KBuoyancy;
	class APhysicsVolume*	NextPhysicsVolume;
	void eventPawnLeavingVolume(class APawn* Other)
	{ Script::Event<void, class APawn*>(this, ENGINE_PawnLeavingVolume, Other); }
	void eventPawnEnteredVolume(class APawn* Other)
	{ Script::Event<void, class APawn*>(this, ENGINE_PawnEnteredVolume, Other); }
	void eventActorLeavingVolume(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_ActorLeavingVolume, Other); }
	void eventActorEnteredVolume(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_ActorEnteredVolume, Other); }
	void eventPhysicsChangedFor(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_PhysicsChangedFor, Other); }
	DECLARE_CLASS(APhysicsVolume, AVolume, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "APhysicsVolume.h"
};

class ENGINE_API ADefaultPhysicsVolume : public APhysicsVolume
{
public:
	DECLARE_CLASS(ADefaultPhysicsVolume, APhysicsVolume, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ADefaultPhysicsVolume)
};

class ENGINE_API ACarriedObject : public AActor
{
public:
	BITFIELD	bHome:1 GCC_PACK(4), bHeld:1;
	class APlayerReplicationInfo*	HolderPRI GCC_PACK(4);
	class APawn*	Holder;
	class ANavigationPoint*	LastAnchor;
	FLOAT	LastValidAnchorTime;
	DECLARE_CLASS(ACarriedObject, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
};

#define UCONST_LATENT_MOVETOWARD 503

class ENGINE_API AController : public AActor
{
public:
	class APawn*	Pawn;
	class APawn*	OldPawn;
	INT	PlayerNum;
	FLOAT	SightCounter, FovAngle, Handedness;
	BITFIELD	bIsPlayer:1 GCC_PACK(4), bGodMode:1, bInfiniteAmmo:1, bInfiniteAdrenaline:1,
		bKillLockedEnemyCheat:1, bStunLockedEnemyCheat:1, bHitWallAccel:1, bPhysicsAirControl:1, bLoadedByAll:1,
		bLockingAllowed:1, bLOSflag:1, bAdvancedTactics:1, bCanOpenDoors:1, bCanDoSpecial:1, bAdjusting:1,
		bPreparingMove:1, bControlAnimations:1, bEnemyInfoValid:1, bNotifyApex:1, bUsePlayerHearing:1,
		bJumpOverWall:1, bEnemyAcquired:1, bSoaking:1, bHuntPlayer:1;
	BYTE	bFire GCC_PACK(4), bAltFire, bDpad_Up, bDpad_Down, bDpad_Left, bDpad_Right;
	FVector	AdjustLoc GCC_PACK(4);
	class AController*	nextController;
	FLOAT	Stimulus, MoveTimer;
	class AActor*	MoveTarget;
	FVector	Destination, FocalPoint;
	class AActor*	Focus;
	class AMover*	PendingMover;
	FVector	OldMoverVelocity;
	class AActor*	GoalList[4];
	class ANavigationPoint*	home;
	FLOAT	MinHitWall, RespawnPredictionTime;
	INT	AcquisitionYawRate;
	class APawn*	Enemy;
	class AActor*	Target;
	FVector	LastSeenPos, LastSeeingPos;
	FLOAT	LastSeenTime, OldMessageTime;
	BYTE	LastMessageID;
	class AActor*	RouteCache[16] GCC_PACK(4);
	INT	RouteCount;
	class UReachSpec*	CurrentPath;
	FVector	CurrentPathDir;
	class AActor*	RouteGoal;
	FLOAT	RouteDist, LastRouteFind, LastSuccessfulRouteFind;
	class APlayerReplicationInfo*	PlayerReplicationInfo;
	FLOAT	updateReplicatedLocationTimer;
	class UClass*	PawnClass;
	class UClass*	PreviousPawnClass;
	FLOAT	GroundPitchTime;
	class ANavigationPoint*	StartSpot;
	FVector	MonitorStartLoc;
	class APawn*	MonitoredPawn;
	FLOAT	MonitorMaxDistSq;
	class AAvoidMarker*	FearSpots[2];
	class AActor*	LastFailedReach;
	FLOAT	FailedReachTime;
	FVector	FailedReachLocation;
	class UClass*	LastPawnWeapon;
	FLOAT	TargetDistWeight, TargetDistExp, TargetDotPWeight, TargetDotPExp, FlagLockMetric;
	FVector	AddedVelocity;
	FLOAT	SvdAdrenaline;
	FName	AdrenalineFullCue;
	class APawn*	ShotTarget;
	TArrayNoInit<class AController*>	LoadedBy;
	DECLARE_FUNCTION(execStopWaiting);
	DECLARE_FUNCTION(execInLatentExecution);
	DECLARE_FUNCTION(execGetTargetByDot);
	DECLARE_FUNCTION(execAquireTarget);
	DECLARE_FUNCTION(execPickAnyTarget);
	DECLARE_FUNCTION(execPickTarget);
	DECLARE_FUNCTION(execRemoveController);
	DECLARE_FUNCTION(execAddController);
	DECLARE_FUNCTION(execCheckDetour);
	DECLARE_FUNCTION(execFindBestSuperPickupPath);
	DECLARE_FUNCTION(execIsSuperPickupAvailable);
	DECLARE_FUNCTION(execFindBestPickupInRangeOf);
	DECLARE_FUNCTION(execFindBestInventoryPath);
	DECLARE_FUNCTION(execWaitForLanding);
	DECLARE_FUNCTION(execPickWallAdjust);
	DECLARE_FUNCTION(execactorReachable);
	DECLARE_FUNCTION(execpointReachable);
	DECLARE_FUNCTION(execEAdjustJump);
	DECLARE_FUNCTION(execRouteActors);
	DECLARE_FUNCTION(execFindLeastVisiblePointNear);
	DECLARE_FUNCTION(execFindRandomDest);
	DECLARE_FUNCTION(execFindPathTowardNearest);
	DECLARE_FUNCTION(execFindPathToIntercept);
	DECLARE_FUNCTION(execFindPathToward);
	DECLARE_FUNCTION(execFindPathTo);
	DECLARE_FUNCTION(execCanSee);
	DECLARE_FUNCTION(execLineOfSightTo);
	DECLARE_FUNCTION(execFinishRotation);
	DECLARE_FUNCTION(execMoveToward);
	DECLARE_FUNCTION(execMoveTo);
	void eventReceivedTeam()
	{ Script::Event<void>(this, ENGINE_ReceivedTeam); }
	void eventMonitoredPawnAlert()
	{ Script::Event<void>(this, ENGINE_MonitoredPawnAlert); }
	void eventEnemyNotVisible()
	{ Script::Event<void>(this, ENGINE_EnemyNotVisible); }
	void eventSeeMonster(class APawn* Seen)
	{ Script::Event<void, class APawn*>(this, ENGINE_SeeMonster, Seen); }
	void eventSeePlayer(class APawn* Seen)
	{ Script::Event<void, class APawn*>(this, ENGINE_SeePlayer, Seen); }
	void eventHearNoise(FLOAT Loudness, class AActor* NoiseMaker)
	{ Script::Event<void, FLOAT, class AActor*>(this, ENGINE_HearNoise, Loudness, NoiseMaker); }
	void eventSetupSpecialPathAbilities()
	{ Script::Event<void>(this, ENGINE_SetupSpecialPathAbilities); }
	FLOAT eventDesireability(class APickup* P)
	{ return Script::Event<FLOAT, class APickup*>(this, ENGINE_Desireability, P); }
	void eventPrepareForMove(class ANavigationPoint* Goal, class UReachSpec* Path)
	{ Script::Event<void, class ANavigationPoint*, class UReachSpec*>(this, ENGINE_PrepareForMove, Goal, Path); }
	BITFIELD eventAllowDetourTo(class ANavigationPoint* N)
	{ return Script::Event<BITFIELD, class ANavigationPoint*>(this, ENGINE_AllowDetourTo, N); }
	void eventNotifyAddInventory(class AInventory* NewItem)
	{ Script::Event<void, class AInventory*>(this, ENGINE_NotifyAddInventory, NewItem); }
	void eventNotifyMissedJump()
	{ Script::Event<void>(this, ENGINE_NotifyMissedJump); }
	void eventNotifyJumpApex()
	{ Script::Event<void>(this, ENGINE_NotifyJumpApex); }
	void eventNotifyHitMover(FVector HitNormal, class AMover* Wall)
	{ Script::Event<void, FVector, class AMover*>(this, ENGINE_NotifyHitMover, HitNormal, Wall); }
	BITFIELD eventNotifyBump(class AActor* Other)
	{ return Script::Event<BITFIELD, class AActor*>(this, ENGINE_NotifyBump, Other); }
	BITFIELD eventNotifyHitWall(FVector HitNormal, class AActor* Wall)
	{ return Script::Event<BITFIELD, FVector, class AActor*>(this, ENGINE_NotifyHitWall, HitNormal, Wall); }
	BITFIELD eventNotifyLanded(FVector HitNormal)
	{ return Script::Event<BITFIELD, FVector>(this, ENGINE_NotifyLanded, HitNormal); }
	BITFIELD eventNotifyHeadVolumeChange(class APhysicsVolume* NewVolume)
	{ return Script::Event<BITFIELD, class APhysicsVolume*>(this, ENGINE_NotifyHeadVolumeChange, NewVolume); }
	BITFIELD eventNotifyPhysicsVolumeChange(class APhysicsVolume* NewVolume)
	{ return Script::Event<BITFIELD, class APhysicsVolume*>(this, ENGINE_NotifyPhysicsVolumeChange, NewVolume); }
	void eventLongFall()
	{ Script::Event<void>(this, ENGINE_LongFall); }
	void eventMayFall()
	{ Script::Event<void>(this, ENGINE_MayFall); }
	DECLARE_CLASS(AController, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AController.h"
};

class ENGINE_API AAIController : public AController
{
public:
	BITFIELD	bHunting:1 GCC_PACK(4), bAdjustFromWalls:1, bPendingDoubleJump:1;
	class AAIScript*	MyScript GCC_PACK(4);
	FLOAT	Skill;
	TArrayNoInit<FStateInfo>	StateStack;
	DECLARE_FUNCTION(execWaitToSeeEnemy);
	DECLARE_FUNCTION(execPopState);
	DECLARE_FUNCTION(execPushState);
	void eventContinueState()
	{ Script::Event<void>(this, ENGINE_ContinueState); }
	void eventPopped()
	{ Script::Event<void>(this, ENGINE_Popped); }
	void eventPushed()
	{ Script::Event<void>(this, ENGINE_Pushed); }
	DECLARE_CLASS(AAIController, AController, CLASS_Config, Engine)
	#include "AAIController.h"
};

enum ECameraType
{
	CAM_FirstPerson = 0,
	CAM_ThirdPerson = 1,
	CAM_MAX = 2,
};
enum ENotifyType
{
	Notify_Register = 0,
	Notify_UnRegister = 1,
	Notify_CommStatus = 2,
	Notify_Mute = 3,
	Notify_UnMute = 4,
	Notify_MAX = 5,
};
struct ENGINE_API FClientAdjustment
{
	FLOAT	TimeStamp;
	FName	newState;
	BYTE	newPhysics;
	FVector	NewLoc GCC_PACK(4), NewVel;
	class AActor*	NewBase;
	FVector	NewFloor;
};

#define UCONST_CAMERA_MAXPITCH 16000
#define UCONST_CAMERA_MAXPITCH_NORM 16000
#define UCONST_CAMERA_MINPITCH 49536
#define UCONST_CAMERA_MINPITCH_NORM -16000

class ENGINE_API APlayerController : public AController
{
public:
	BITFIELD	bLookUpStairs:1 GCC_PACK(4), bSnapToLevel:1, bAlwaysMouseLook:1, bKeyboardLook:1, bCenterView:1,
		bBehindView:1, bFrozen:1, bPressedJump:1, bDoubleJump:1, bUpdatePosition:1, bFixedCamera:1, bJumpStatus:1,
		bUpdating:1, bNeverSwitchOnPickup:1, bAlwaysLevel:1, bSetTurnRot:1, bCheatFlying:1, bFreeCamera:1,
		bZeroRoll:1, bCameraPositionLocked:1, bViewBot:1, UseFixedVisibility:1, bBlockCloseCamera:1,
		bValidBehindCamera:1, bClientDemo:1, bAllActorsRelevant:1, bShortConnectTimeOut:1, bPendingDestroy:1,
		bTauntMessages:1, bDeathMessages:1, bNoAutoTaunts:1, bAutoTaunt:1, bNoMatureLanguage:1,
		bDynamicNetSpeed:1, bStartWithMeleeWeapon:1, bFirstPersonOnly:1, bThirdPersonOnly:1, bThirdPerson:1,
		bTransThirdToFirst:1, bVisionModeActive:1, bWasInvited:1, bCheckedDisconnect:1, bAdmin:1,
		PendingTravelbItems:1;
	FStringNoInit	PendingTravelURL GCC_PACK(4);
	BYTE	PendingTravelType, AnnouncerLevel, AnnouncerVolume, bStrafe, bSnapLevel, bLook, bFreeLook, bTurn180,
		bTurnToNearest, bXAxis, bYAxis, GamepadID, NetGamepadID;
	class UPlayer*	Player GCC_PACK(4);
	class AUCCameraActor*	CameraActor;
	FName	GameAnnouncer, TauntAnnouncer;
	FLOAT	AimingHelp, MaxResponseTime, WaitDelay, aBaseX, aBaseY, aBaseZ, aMouseX, aMouseY, aForward, aTurn,
		aStrafe, aUp, aLookUp;
	BYTE	DoubleClickDir;
	INT	ShowFlags GCC_PACK(4), Misc1, Misc2, RendMap;
	FLOAT	OrthoZoom;
	class AActor*	ViewTarget;
	class AController*	RealViewTarget;
	class APlayerController*	DemoViewer;
	FLOAT	CameraDist;
	FVector	OldCameraLoc;
	FRotator	OldCameraRot;
	TArrayNoInit<class UCameraEffect*>	CameraEffects;
	FLOAT	DesiredFOV, DefaultFOV;
	FVector	FixedLocation;
	FRotator	FixedRotation;
	FMatrix	RenderWorldToCamera;
	class UScreenFade*	ScreenFade;
	class UScreenFlash*	ScreenFlash;
	FLOAT	ConstantGlowScale;
	FVector	ConstantGlowFog;
	FColor	LastDistanceFogColor;
	FLOAT	LastDistanceFogStart, LastDistanceFogEnd, CurrentDistanceFogEnd, TimeSinceLastFogChange;
	INT	LastZone;
	class AHUD*	myHUD;
	FLOAT	LastPlaySound, LastPlaySpeech, NextStatQueryTime, NextStatWriteTime;
	FStringNoInit	Song;
	class ASavedMove*	SavedMoves;
	class ASavedMove*	FreeMoves;
	class ASavedMove*	PendingMove;
	FLOAT	CurrentTimeStamp, LastUpdateTime, ServerTimeStamp, TimeMargin, ClientUpdateTime;
	FVector	LastServerMoveLocation;
	class AActor*	LastServerMoveBase;
	FVector	PredictedVelocity;
	FLOAT	MaxTimeMargin;
	class AWeapon*	OldClientWeapon;
	INT	WeaponUpdate;
	FStringNoInit	ProgressMessage[4];
	FColor	ProgressColor[4];
	FLOAT	ProgressTimeOut;
	FStringNoInit	QuickSaveString, NoPauseMessage, ViewingFrom, OwnCamera;
	class AGameReplicationInfo*	GameReplicationInfo;
	class UClass*	LocalMessageClass;
	FLOAT	MaxShakeRoll;
	FVector	MaxShakeOffset;
	FLOAT	ShakeRollRate;
	FVector	ShakeOffsetRate, ShakeOffset;
	FLOAT	ShakeRollTime;
	FVector	ShakeOffsetTime;
	class APawn*	TurnTarget;
	FRotator	EnemyTurnSpeed;
	INT	GroundPitch;
	FRotator	TurnRot180;
	FVector	OldFloor;
	class UCheatManager*	CheatManager;
	class UClass*	CheatClass;
	class UPlayerInput*	PlayerInput;
	class UClass*	InputClass;
	FVector	FailedPathStart;
	INT	DemoViewPitch, DemoViewYaw;
	FLOAT	LastPingUpdate;
	BYTE	CameraType;
	FLOAT	LastCameraTime GCC_PACK(4), LastCrosshairTime, CrosshairDist;
	FVector	DesiredCameraLocation;
	FRotator	DesiredCameraRotation;
	class AActor*	CurrentCameraViewActor;
	FRotator	CurrentAimRotation;
	FVector	CurrentAimLocation, CurrentAimNormal, CurrentAimFocus;
	class AActor*	CurrentAimActor;
	FLOAT	DistFromDesired;
	FVector	OldPawnLocation;
	FRotator	DesiredCameraViewAdjust, CameraViewAdjust;
	FLOAT	EndGameCameraDistScale;
	FStringNoInit	MACAddress;
	FLOAT	PlayerHandicap, ExactPing, OldPing, SpectateSpeed, DynamicPingThreshold, NextSpeedChange;
	INT	ClientCap;
	FLOAT	Ctrl_Move_Fwd_Pct, Ctrl_Move_Stf_Pct;
	class UClass*	AlternateAnnouncer;
	class UWaveformManager*	WaveformManager;
	FClientAdjustment	PendingAdjustment;
	FVector	CurrentCameraLocation;
	FRotator	CurrentCameraRotation;
	FLOAT	LastServerUpdateTime;
	class APawn*	AcknowledgedPawn;
	FStringNoInit	InGameMenuString, ConfirmTravelMenuString;
	class UPlayerStats*	Stats;
	class UStatsWrite*	StatsWriter;
	FLOAT	LastPawnClassChangeTime;
	FScriptDelegate	__ReceivedProfile__Delegate, __NotifyCachingComplete__Delegate;
	DECLARE_FUNCTION(execClientNotifyVoiceSystem);
	DECLARE_FUNCTION(execServerNotifyVoiceSystem);
	DECLARE_FUNCTION(execEndGame);
	DECLARE_FUNCTION(execGetBuildVersion);
	DECLARE_FUNCTION(execServerMove);
	DECLARE_FUNCTION(execFindStairRotation);
	DECLARE_FUNCTION(execScreenToWorld);
	DECLARE_FUNCTION(execWorldToScreen);
	DECLARE_FUNCTION(execRegisterUIX);
	DECLARE_FUNCTION(execUpdateLocalStatsCache);
	DECLARE_FUNCTION(execGetDisconnectFlagValue);
	DECLARE_FUNCTION(execSetDisconnectFlagValue);
	DECLARE_FUNCTION(execLoadProfile);
	DECLARE_FUNCTION(execGetProfile);
	DECLARE_FUNCTION(execGetURLOption);
	DECLARE_FUNCTION(execClearURL);
	DECLARE_FUNCTION(execUpdateURL);
	DECLARE_FUNCTION(execPasteFromClipboard);
	DECLARE_FUNCTION(execCopyToClipboard);
	DECLARE_FUNCTION(execClientTravel);
	DECLARE_FUNCTION(execSetViewTarget);
	DECLARE_FUNCTION(execConsoleCommand);
	DECLARE_FUNCTION(execGetServerNetworkAddress);
	DECLARE_FUNCTION(execGetPlayerNetworkAddress);
	DECLARE_FUNCTION(execSetNetSpeed);
	DECLARE_FUNCTION(execGetRawInputObject);
	DECLARE_FUNCTION(execIsSplitScreen);
	DECLARE_FUNCTION(execGetSplitscreenLayout);
	void eventPausedTick(FLOAT DeltaTime)
	{ Script::Event<void, FLOAT>(this, ENGINE_PausedTick, DeltaTime); }
	void eventPrepareStatWrite()
	{ Script::Event<void>(this, ENGINE_PrepareStatWrite); }
	void eventCheckDisconnectFlag(BITFIELD bForce)
	{ Script::Event<void, BITFIELD>(this, ENGINE_CheckDisconnectFlag, bForce); }
	void eventStartClientDemoRec()
	{ Script::Event<void>(this, ENGINE_StartClientDemoRec); }
	void eventClientOpenMenu(const FString& Menu, BITFIELD bDisconnect, const FString& Msg1, const FString& Msg2)
	{ Script::Event<void, FString, BITFIELD, FString, FString>(this, ENGINE_ClientOpenMenu, Menu, bDisconnect, Msg1, Msg2); }
	void eventPlayerCalcView(FLOAT DeltaTime, class AActor*& ViewActor, FVector& CameraLocation, FRotator& CameraRotation, BITFIELD bForce)
	{ Script::Event<void, FLOAT, class AActor*&, FVector&, FRotator&, BITFIELD>(this, ENGINE_PlayerCalcView, DeltaTime, ViewActor, CameraLocation, CameraRotation, bForce); }
	void eventRemoveCameraEffect(class UCameraEffect* ExEffect)
	{ Script::Event<void, class UCameraEffect*>(this, ENGINE_RemoveCameraEffect, ExEffect); }
	void eventAddCameraEffect(class UCameraEffect* NewEffect, BITFIELD RemoveExisting)
	{ Script::Event<void, class UCameraEffect*, BITFIELD>(this, ENGINE_AddCameraEffect, NewEffect, RemoveExisting); }
	void eventPlayerTick(FLOAT DeltaTime)
	{ Script::Event<void, FLOAT>(this, ENGINE_PlayerTick, DeltaTime); }
	void eventSetProgressTime(FLOAT T)
	{ Script::Event<void, FLOAT>(this, ENGINE_SetProgressTime, T); }
	void eventSetProgressMessage(INT Index, const FString& S, FColor C)
	{ Script::Event<void, INT, FString, FColor>(this, ENGINE_SetProgressMessage, Index, S, C); }
	void eventMoveAutonomous(FLOAT DeltaTime, BITFIELD NewbPressedJump, BITFIELD NewbDoubleJump, BYTE DoubleClickMove, FVector newAccel, FRotator DeltaRot, FRotator NewAimRotation)
	{ Script::Event<void, FLOAT, BITFIELD, BITFIELD, BYTE, FVector, FRotator, FRotator>(this, ENGINE_MoveAutonomous, DeltaTime, NewbPressedJump, NewbDoubleJump, DoubleClickMove, newAccel, DeltaRot, NewAimRotation); }
	void eventSendClientAdjustment()
	{ Script::Event<void>(this, ENGINE_SendClientAdjustment); }
	BITFIELD eventPreClientTravel(const FString& URL, BYTE TravelType, BITFIELD bItems)
	{ return Script::Event<BITFIELD, FString, BYTE, BITFIELD>(this, ENGINE_PreClientTravel, URL, TravelType, bItems); }
	void eventToggleStandbyMode(BITFIELD bStandbyMode)
	{ Script::Event<void, BITFIELD>(this, ENGINE_ToggleStandbyMode, bStandbyMode); }
	void eventClientMessage(const FString& S, FName Type)
	{ Script::Event<void, FString, FName>(this, ENGINE_ClientMessage, S, Type); }
	void eventGivePawn(class APawn* NewPawn)
	{ Script::Event<void, class APawn*>(this, ENGINE_GivePawn, NewPawn); }
	void delegateReceivedProfile(class UPlayerProfile* Profile)
	{ Script::Delegate<void, class UPlayerProfile*>(this, ENGINE_ReceivedProfile, __ReceivedProfile__Delegate, Profile); }
	void eventReceivedViewport()
	{ Script::Event<void>(this, ENGINE_ReceivedViewport); }
	void eventInitInputSystem()
	{ Script::Event<void>(this, ENGINE_InitInputSystem); }
	void eventClientSetViewTarget(class AActor* a)
	{ Script::Event<void, class AActor*>(this, ENGINE_ClientSetViewTarget, a); }
	DECLARE_CLASS(APlayerController, AController, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "APlayerController.h"
};

class ENGINE_API ACamera : public APlayerController
{
public:
	DECLARE_CLASS(ACamera, APlayerController, CLASS_Config, Engine)
	#include "ACamera.h"
};

class ENGINE_API AChaseCameraController : public APlayerController
{
public:
	DECLARE_CLASS(AChaseCameraController, APlayerController, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AChaseCameraController)
};

class ENGINE_API ADecoration : public AActor
{
public:
	class UClass*	EffectWhenDestroyed;
	BITFIELD	bPushable:1 GCC_PACK(4), bDamageable:1, bPushSoundPlaying:1, bSplash:1;
	FName	PushSound GCC_PACK(4), EndPushSound;
	INT	numLandings;
	class UClass*	contents;
	INT	Health;
	FLOAT	SplashTime;
	DECLARE_CLASS(ADecoration, AActor, CLASS_Config, Engine)
	#include "ADecoration.h"
};

class ENGINE_API AEmitter : public AActor
{
public:
	TArrayNoInit<class UParticleEmitter*>	Emitters;
	BITFIELD	AutoDestroy:1 GCC_PACK(4), AutoReset:1, DisableFogging:1, bUseOwnerDrawScale3D:1,
		bUseDrawScaleOnEmitters:1;
	FRangeVector	GlobalOffsetRange GCC_PACK(4);
	FRange	TimeTillResetRange;
	FVector	OldLocation;
	INT	Initialized;
	FBox	BoundingBox;
	FLOAT	EmitterRadius, EmitterHeight;
	FVector	GlobalOffset;
	FLOAT	TimeTillReset;
	class UParticleMaterial*	ParticleMaterial;
	BITFIELD	UseParticleProjectors:1 GCC_PACK(4), DeleteParticleEmitters:1;
	DECLARE_FUNCTION(execDie);
	DECLARE_FUNCTION(execReset);
	DECLARE_FUNCTION(execKill);
	DECLARE_CLASS(AEmitter, AActor, CLASS_Config, Engine)
	#include "AEmitter.h"
};

class ENGINE_API AFluidSurfaceOscillator : public AActor
{
public:
	class AFluidSurfaceInfo*	FluidInfo;
	FLOAT	Frequency;
	BYTE	Phase;
	FLOAT	Strength GCC_PACK(4), Radius, OscTime;
	DECLARE_CLASS(AFluidSurfaceOscillator, AActor, CLASS_Config, Engine)
	void UpdateOscillation(FLOAT DeltaTime);
	virtual void PostEditChange();
	virtual void Destroy();
};

struct ENGINE_API FHUDLocalizedMessage
{
	class UClass*	Message;
	FStringNoInit	StringMessage;
	INT	Switch;
	class APlayerReplicationInfo*	RelatedPRI;
	class APlayerReplicationInfo*	RelatedPRI2;
	class UObject*	OptionalObject;
	FLOAT	EndOfLife, LifeTime;
	class UFont*	StringFont;
	FColor	DrawColor;
	BITFIELD	bDrawing:1 GCC_PACK(4);
	INT	numLines GCC_PACK(4);
	FLOAT	XL, YL, PosX, PosY, DX, DY;
	BYTE	StackMode;
	BITFIELD	Drawn:1 GCC_PACK(4);
};

struct ENGINE_API FConsoleMessage
{
	FStringNoInit	Text;
	FColor	TextColor;
	FLOAT	MessageLife;
	class APlayerReplicationInfo*	PRI;
};

#define UCONST_COMBO_ICON_SIZE 32

class ENGINE_API AHUD : public AActor
{
public:
	class UFont*	SmallFont;
	class UFont*	MedFont;
	class UFont*	BigFont;
	class UFont*	LargeFont;
	class UFont*	HugeFont;
	FStringNoInit	SmallFontName, MedFontName, BigFontName, LargeFontName, HugeFontName, ProgressFontName;
	class UFont*	ProgressFontFont;
	class APlayerController*	PlayerOwner;
	class AActor*	FallbackViewActor;
	FLOAT	ProgressFadeTime;
	FColor	MOTDColor;
	class AScoreBoard*	Scoreboard;
	BITFIELD	bHideHUD:1 GCC_PACK(4), bHideWeapon:1, bShowScores:1, bShowDebugInfo:1, bHideCenterMessages:1,
		bBadConnectionAlert:1, bMessageBeep:1, bConsoleMessageRightJustified:1;
	FLOAT	HudCanvasScale GCC_PACK(4);
	FStringNoInit	LoadingMessage, SavingMessage, ConnectingMessage, PausedMessage, PrecachingMessage;
	FColor	ConsoleColor, ActionMessageColor;
	INT	ConsoleMessageCount, ConsoleFontSize, MessageFontOffset;
	FHUDLocalizedMessage	LocalMessage;
	FConsoleMessage	TextMessages[8];
	FLOAT	ConsoleMessagePosX, ConsoleMessagePosY, ConsoleMessageXL;
	FStringNoInit	FontArrayNames[9];
	class UFont*	FontArrayFonts[9];
	INT	FontScreenWidthMedium[9], FontScreenWidthSmall[9];
	class UClass*	DefaultScoreboard;
	INT	SafeZoneOffsetX, SafeZoneOffsetY;
	DECLARE_FUNCTION(execDraw3DBox);
	DECLARE_FUNCTION(execDraw3DLine);
	void eventPostRender(class UCanvas* Canvas)
	{ Script::Event<void, class UCanvas*>(this, ENGINE_PostRender, Canvas); }
	void eventPostRender3DItems(class UCanvas* Canvas)
	{ Script::Event<void, class UCanvas*>(this, ENGINE_PostRender3DItems, Canvas); }
	void eventShowUpgradeMenu()
	{ Script::Event<void>(this, ENGINE_ShowUpgradeMenu); }
	void eventWorldSpaceOverlays()
	{ Script::Event<void>(this, ENGINE_WorldSpaceOverlays); }
	DECLARE_CLASS(AHUD, AActor, CLASS_Transient | CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AHUD)
};

struct ENGINE_API FKeyValuePair
{
	FString	Key, Value;

	friend FArchive& operator<<(FArchive& Ar, FKeyValuePair& Item)
	{
		return Ar << Item.Key << Item.Value;
	}
};

struct ENGINE_API FPlayerResponseLine
{
	INT	PlayerNum, PlayerID;
	FString	PlayerName;
	INT	Ping, Score, StatsID;
	TArray<FKeyValuePair>	PlayerInfo;

	friend FArchive& operator<<(FArchive& Ar, FPlayerResponseLine& Item)
	{
		return Ar << Item.PlayerNum << Item.PlayerID << Item.PlayerName << Item.Ping << Item.Score << Item.StatsID
			<< Item.PlayerInfo;
	}
};

struct ENGINE_API FServerResponseLine
{
	INT	ServerID;
	FString	IP;
	INT	Port, QueryPort;
	FString	ServerName, MapName, GameType;
	INT	CurrentPlayers, MaxPlayers, Ping;
	TArray<FKeyValuePair>	ServerInfo;
	TArray<FPlayerResponseLine>	PlayerInfo;

	friend FArchive& operator<<(FArchive& Ar, FServerResponseLine& Item)
	{
		return Ar << Item.ServerID << Item.IP << Item.Port << Item.QueryPort << Item.ServerName << Item.MapName <<
			Item.GameType << Item.CurrentPlayers << Item.MaxPlayers << Item.Ping << Item.ServerInfo <<
			Item.PlayerInfo;
	}
};

class ENGINE_API AInfo : public AActor
{
public:
	DECLARE_CLASS(AInfo, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AInfo)
};

class ENGINE_API AFileLog : public AInfo
{
public:
	INT	LogAr;
	FStringNoInit	LogFileName;
	DECLARE_FUNCTION(execLogf);
	DECLARE_FUNCTION(execCloseLog);
	DECLARE_FUNCTION(execFlushLog);
	DECLARE_FUNCTION(execOpenLog);
	DECLARE_CLASS(AFileLog, AInfo, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AFileLog)
};

enum EValueClassification
{
	VC_Pure = 0,
	VC_Modified = 1,
	VC_Nonstandard = 2,
	VC_MAX = 3,
};
struct ENGINE_API FLevelDataStruct
{
	FStringNoInit	Name;
	INT	MaxPlayers, RecommendedPlayers;
};

struct ENGINE_API FUnloadInfo
{
	class UClass*	PawnClass;
	TArrayNoInit<class APlayerController*>	Players;
};

class ENGINE_API AGameInfo : public AInfo
{
public:
	BITFIELD	bRestartLevel:1 GCC_PACK(4), bPauseable:1, bWeaponStay:1, bCanChangeSkin:1, bTeamGame:1,
		bGameEnded:1, bOverTime:1, bAlternateMode:1, bCanViewOthers:1, bDelayedStart:1, bWaitingToStartMatch:1,
		bChangeLevels:1, bAlreadyChanged:1, bLoggingGame:1, bEnableStatLogging:1, bAllowWeaponThrowing:1,
		bAllowBehindView:1, bAdminCanPause:1, bAllowPlayerHandicaps:1, bGameRestarted:1, bKeepSamePlayerStart:1,
		bDedicatedServer:1, bWelcomePending:1, bNukeAdrenalineOnRespawn:1, bAllAmmoCheat:1, bNoAdrenForBots:1,
		bRegisterGameOnline:1, bScoreSuicides:1, bStatsLocked:1;
	FLOAT	GameDifficulty GCC_PACK(4);
	INT	GoreLevel;
	FLOAT	AutoAim, GameSpeed, StartTime;
	FStringNoInit	DefaultPlayerClassName, ScoreboardClassName, HUDClassName, BeaconName;
	INT	MaxSpectators, NumSpectators, MaxPlayers, NumPlayers, DesiredPlayerCount, NumReservedSlots,
		NumInvitedPlayers, NumBots, CurrentID;
	FStringNoInit	DefaultPlayerName, GameName, GameDescription;
	FLOAT	FearCostFallOff;
	INT	GoalScore, MaxLives, TimeLimit, KillScore;
	class UClass*	DeathMessageClass;
	class UClass*	HitMessageClass;
	class UClass*	GameMessageClass;
	FName	OtherMesgGroup;
	FStringNoInit	MutatorClassName;
	class AMutator*	BaseMutator;
	class UClass*	LevelRulesClass;
	class ALevelGameRules*	LevelRules;
	FStringNoInit	PathManagerName;
	class APathManager*	PathManager;
	FStringNoInit	AccessControlClassName;
	class AAccessControl*	AccessControl;
	class AGameRules*	GameRulesModifiers;
	FStringNoInit	BroadcastHandlerClassName;
	class ABroadcastHandler*	BroadcastHandler;
	FStringNoInit	PlayerControllerClassName;
	class UClass*	PlayerControllerClass;
	class UClass*	AIControllerClass;
	FStringNoInit	MapPrefix, CurrentMaplistName;
	TArrayNoInit<FString>	DefaultMaplistNames;
	FStringNoInit	MaplistClassName;
	class UClass*	MaplistClass;
	FStringNoInit	NextMap;
	class UClass*	GameReplicationInfoClass;
	class AGameReplicationInfo*	GameReplicationInfo;
	class UClass*	PlayerReplicationInfoClass;
	FStringNoInit	ScreenShotName, DecoTextName, Acronym;
	FLOAT	MaxStartAdrenalineScale;
	FStringNoInit	serverBeaconClassName;
	class AInfo*	serverBeacon;
	FStringNoInit	TempOptions;
	class AScreenplay*	_Screenplay;
	TArrayNoInit<FLevelDataStruct>	LevelData;
	TArrayNoInit<FString>	Mutators, RequiredXPRs;
	TArrayNoInit<FUnloadInfo>	PendingUnloadInfo;
	DECLARE_FUNCTION(execParseKillMessage);
	DECLARE_FUNCTION(execPendingUnloadPlayer);
	DECLARE_FUNCTION(execPendingPrecacheNewPlayer);
	DECLARE_FUNCTION(execGetNetworkNumber);
	DECLARE_FUNCTION(execPreServerTravel);
	DECLARE_FUNCTION(execCalculatePurity);
	DECLARE_FUNCTION(execGetMutatorClassification);
	DECLARE_FUNCTION(execGetRuleClassification);
	class APlayerController* eventSpawnNetSpectator(class ALevelInfo* Level)
	{ return Script::Event<class APlayerController*, class ALevelInfo*>(this, ENGINE_SpawnNetSpectator, Level); }
	void eventBroadcast(class AActor* Sender, const FString& Msg, FName Type)
	{ Script::Event<void, class AActor*, FString, FName>(this, ENGINE_Broadcast, Sender, Msg, Type); }
	void eventAcceptInventory(class APawn* PlayerPawn)
	{ Script::Event<void, class APawn*>(this, ENGINE_AcceptInventory, PlayerPawn); }
	void eventPostLogin(class APlayerController* NewPlayer)
	{ Script::Event<void, class APlayerController*>(this, ENGINE_PostLogin, NewPlayer); }
	class APlayerController* eventLogin(const FString& Portal, const FString& Options, FString& Error)
	{ return Script::Event<class APlayerController*, FString, FString, FString&>(this, ENGINE_Login, Portal, Options, Error); }
	void eventPreLogin(const FString& Options, const FString& Address, FString& Error, FString& FailCode)
	{ Script::Event<void, FString, FString, FString&, FString&>(this, ENGINE_PreLogin, Options, Address, Error, FailCode); }
	void eventInitGame(const FString& Options)
	{ Script::Event<void, FString>(this, ENGINE_InitGame, Options); }
	void eventPostLinearLoad()
	{ Script::Event<void>(this, ENGINE_PostLinearLoad); }
	DECLARE_CLASS(AGameInfo, AInfo, CLASS_Config, Engine)
	UBOOL HasPropValue(EValueClassification PropType, const FString& PropertyPath, INT PropertyValue) const;
	EValueClassification GetPropertyClassification(const FString& PropName, INT PropValue) const;
	EValueClassification GetMutatorClassification(TArray<FString>& MutatorClassNames) const;
	EValueClassification CalculatePurity() const;
};

class ENGINE_API AMinimalGameInfo : public AGameInfo
{
public:
	DECLARE_CLASS(AMinimalGameInfo, AGameInfo, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AMinimalGameInfo)
};

class ENGINE_API AInternetInfo : public AInfo
{
public:
	DECLARE_CLASS(AInternetInfo, AInfo, CLASS_Transient | CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AInternetInfo)
};

class ENGINE_API AMutator : public AInfo
{
public:
	class AMutator*	NextMutator;
	class UClass*	DefaultWeapon;
	FStringNoInit	GroupName, FriendlyName, Description;
	BITFIELD	bUserAdded:1 GCC_PACK(4);
	DECLARE_CLASS(AMutator, AInfo, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AMutator)
};

class ENGINE_API APathManager : public AInfo
{
public:
	void eventReleaseTarget(class AActor* Target, class AController* C)
	{ Script::Event<void, class AActor*, class AController*>(this, ENGINE_ReleaseTarget, Target, C); }
	class AActor* eventClaimTarget(class AActor* Target, class AController* C)
	{ return Script::Event<class AActor*, class AActor*, class AController*>(this, ENGINE_ClaimTarget, Target, C); }
	DECLARE_CLASS(APathManager, AInfo, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(APathManager)
};

class ENGINE_API AReplicationInfo : public AInfo
{
public:
	DECLARE_CLASS(AReplicationInfo, AInfo, CLASS_Config, Engine)
	virtual void CreateRecentMap(TMap<_WORD, TArray<BYTE>*>& RecentMap);
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
};

class ENGINE_API AExtraPlayerReplicationInfo : public AReplicationInfo
{
public:
	class AExtraPlayerReplicationInfo*	NextExtraPRI;
	DECLARE_CLASS(AExtraPlayerReplicationInfo, AReplicationInfo, CLASS_Config | CLASS_NativeReplication, Engine)
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
};

enum ECarriedObjectState
{
	COS_Home = 0,
	COS_HeldFriendly = 1,
	COS_HeldEnemy = 2,
	COS_Down = 3,
	COS_MAX = 4,
};

class ENGINE_API AGameReplicationInfo : public AReplicationInfo
{
public:
	class UClass*	GameClass;
	BITFIELD	bTeamGame:1 GCC_PACK(4), bStopCountDown:1, bMatchHasBegun:1, bStartedCountDown:1,
		bTeamSymbolsUpdated:1, bDedicatedServer:1, bJoinable:1, bInvitable:1, bGameEnded:1, bAllowHandicap:1,
		bMatchFull:1, bHasRaceWeapons:1, bHasMeleeWeapons:1;
	INT	RemainingTime GCC_PACK(4), ElapsedTime, RemainingMinute;
	FLOAT	SecondCount;
	INT	GoalScore, TimeLimit, MaxLives;
	class ATeamInfo*	Teams[2];
	FStringNoInit	ServerName, ShortName, AdminName, AdminEmail;
	INT	ServerRegion;
	FStringNoInit	MOTDLine1, MOTDLine2, MOTDLine3, MOTDLine4;
	INT	ServerPurity;
	class AActor*	Winner;
	TArrayNoInit<class APlayerReplicationInfo*>	PRIArray;
	BYTE	CarriedObjectState[2];
	INT	MatchID GCC_PACK(4);
	DECLARE_CLASS(AGameReplicationInfo, AReplicationInfo, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AGameReplicationInfo.h"
};

class ENGINE_API APlayerReplicationInfo : public AReplicationInfo
{
public:
	FLOAT	Score, Deaths;
	class ACarriedObject*	HasFlag;
	INT	Ping;
	class AVolume*	PlayerVolume;
	class AZoneInfo*	PlayerZone;
	INT	NumLives;
	FStringNoInit	PlayerName, OldName, PreviousName, GamerTag;
	INT	PlayerID;
	class ATeamInfo*	Team;
	INT	TeamID;
	class UClass*	VoiceType;
	BITFIELD	bIsFemale:1 GCC_PACK(4), bIsSpectator:1, bDedicatedServerSpectator:1, bOnlySpectator:1,
		bWaitingPlayer:1, bDead:1, bReadyToPlay:1, bOutOfLives:1, bBot:1, bWelcomed:1, bReceivedPing:1,
		bHasFlag:1, bDoneLoading:1, bRespawnWhenDelayExpires:1, bTeamChat:1, bRegisteredUIX:1;
	class UPlayerStatCache*	StatCache GCC_PACK(4);
	class AExtraPlayerReplicationInfo*	ExtraPRI;
	class UClass*	PawnClass;
	class UMaterial*	CharacterIcon;
	INT	StartTime;
	FLOAT	Handicap;
	FStringNoInit	StringDead, StringSpectating, StringUnknown;
	INT	GoalsScored, Kills, TeamSwitches;
	FVector	replicatedLocation;
	FRotator	replicatedRotation;
	FLOAT	updateReplicatedLocationInterval;
	FStringNoInit	EnergyWeaponClassName, ExplosiveWeaponClassName;
	BYTE	RespawnDelay, XUID[12], VoiceChatStatus, PlayerSkill;
	void eventPawnClassChanged()
	{ Script::Event<void>(this, ENGINE_PawnClassChanged); }
	void eventClientNameChange()
	{ Script::Event<void>(this, ENGINE_ClientNameChange); }
	DECLARE_CLASS(APlayerReplicationInfo, AReplicationInfo, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "APlayerReplicationInfo.h"
};

struct ENGINE_API FTeamColorsScheme
{
	FStringNoInit	ColorName;
	FColor	TeamColor, AltTeamColor, HUDOutlineColor, HUDFillColor, ScoreboardTextColor, ScoreboardHeaderColor;
};

class ENGINE_API ATeamInfo : public AReplicationInfo
{
public:
	FStringNoInit	TeamName;
	INT	Size;
	FLOAT	Score;
	INT	TeamIndex;
	TArrayNoInit<FTeamColorsScheme>	TeamColors;
	class AActor*	HomeBase;
	class UClass*	DefaultPlayerClass;
	class UMaterial*	TeamIcon;
	DECLARE_CLASS(ATeamInfo, AReplicationInfo, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "ATeamInfo.h"
};

class ENGINE_API ASavedMove : public AInfo
{
public:
	class ASavedMove*	NextMove;
	FLOAT	TimeStamp, Delta;
	BITFIELD	bPressedJump:1 GCC_PACK(4), bDoubleJump:1;
	BYTE	DoubleClickMove GCC_PACK(4), SavedPhysics;
	FVector	StartLocation GCC_PACK(4), StartRelativeLocation, StartVelocity, StartFloor, SavedLocation,
		SavedVelocity, SavedRelativeLocation;
	class AActor*	StartBase;
	class AActor*	EndBase;
	DECLARE_CLASS(ASavedMove, AInfo, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ASavedMove)
};

enum EZoneAudioEffect
{
	EZA_Default = 0,
	EZA_Default2 = 1,
	EZA_Generic = 2,
	EZA_PaddedCell = 3,
	EZA_Room = 4,
	EZA_Bathroom = 5,
	EZA_LivingRoom = 6,
	EZA_StoneRoom = 7,
	EZA_Auditorium = 8,
	EZA_ConcertHall = 9,
	EZA_Cave = 10,
	EZA_Arena = 11,
	EZA_Hangar = 12,
	EZA_CarpetedHallway = 13,
	EZA_Hallway = 14,
	EZA_StoneCorridor = 15,
	EZA_Alley = 16,
	EZA_Forest = 17,
	EZA_City = 18,
	EZA_Mountains = 19,
	EZA_Quarry = 20,
	EZA_Plain = 21,
	EZA_ParkingLot = 22,
	EZA_SewerPipe = 23,
	EZA_Underwater = 24,
	EZA_NoReverb = 25,
	EZA_MAX = 26,
};

class ENGINE_API AZoneInfo : public AInfo
{
public:
	BITFIELD	bSoftKillZ:1 GCC_PACK(4), bTerrainZone:1, bDistanceFog:1, bClearToFogColor:1, bLonelyZone:1;
	class ASkyZoneInfo*	SkyZone GCC_PACK(4);
	FName	ZoneTag;
	FStringNoInit	LocationName;
	FLOAT	KillZ;
	BYTE	KillZType;
	TArrayNoInit<class ATerrainInfo*>	Terrains GCC_PACK(4);
	FVector	AmbientVector;
	BYTE	AmbientBrightness, AmbientHue, AmbientSaturation;
	FColor	DistanceFogColor GCC_PACK(4);
	FLOAT	DistanceFogStart, DistanceFogEnd, DistanceFogBlendTime;
	class UTexture*	EnvironmentMap;
	FLOAT	TexUPanSpeed, TexVPanSpeed;
	BYTE	ZoneAudioEffect;
	FColor	TeamColor GCC_PACK(4);
	TArrayNoInit<class AZoneInfo*>	ManualExcludes;
	DECLARE_FUNCTION(execZoneActors);
	void eventActorLeaving(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_ActorLeaving, Other); }
	void eventActorEntered(class AActor* Other)
	{ Script::Event<void, class AActor*>(this, ENGINE_ActorEntered, Other); }
	DECLARE_CLASS(AZoneInfo, AInfo, CLASS_Config, Engine)
	#include "AZoneInfo.h"
};

enum ENetMode
{
	NM_Standalone = 0,
	NM_DedicatedServer = 1,
	NM_ListenServer = 2,
	NM_Client = 3,
	NM_MAX = 4,
};
enum ELevelAction
{
	LEVACT_None = 0,
	LEVACT_Loading = 1,
	LEVACT_Saving = 2,
	LEVACT_Connecting = 3,
	LEVACT_Precaching = 4,
	LEVACT_MAX = 5,
};
struct ENGINE_API FXPRInfo
{
	class UClass*	ActorClass;
	TArrayNoInit<FString>	XPRGroupNames;
};

class ENGINE_API ALevelInfo : public AZoneInfo
{
public:
	FLOAT	TimeDilation, TimeSeconds;
	INT	Year, Month, Day, DayOfWeek, Hour, Minute, Second, Millisecond;
	FStringNoInit	Title, Author;
	INT	RecommendedNumPlayers;
	FLOAT	DecalStayScale;
	FStringNoInit	LevelEnterText, LocalizedPkg;
	class APlayerReplicationInfo*	Pauser;
	class ULevelSummary*	Summary;
	FStringNoInit	VisibleGroups, SelectedGroups;
	BYTE	DetailMode, ClientDetailMode;
	BITFIELD	HideFromMenus:1 GCC_PACK(4), bLonePlayer:1, bBegunPlay:1, bPlayersOnly:1, bDropDetail:1,
		bAggressiveLOD:1, bStartup:1, bLowSoundDetail:1, bPathsRebuilt:1, bHasPathNodes:1, bCapFramerate:1,
		bLevelChange:1, bNextItems:1, bAllowQuickReset:1, bNeverPrecache:1, bLanPlay:1, bColdEnvironment:1,
		bTutorial:1, bDebugScreenplay:1, bUseDynamicDrawScale:1, bPendingNetTeamGame:1, bForceDynamicLoadAll:1;
	FRange	ParticleAttenRange GCC_PACK(4);
	FLOAT	DynamicParticleAtten, SpawnParticleAtten;
	FVector	CameraLocationDynamic, CameraLocationTop, CameraLocationFront, CameraLocationSide;
	FRotator	CameraRotationDynamic;
	FStringNoInit	Song;
	FLOAT	PlayerDoppler, MusicVolumeOverride, Brightness;
	class UTexture*	Screenshot;
	class UTexture*	DefaultTexture;
	class UTexture*	WireframeTexture;
	class UTexture*	WhiteSquareTexture;
	class UTexture*	LargeVertex;
	INT	HubStackLevel;
	BYTE	LevelAction;
	FLOAT	LevelGamma GCC_PACK(4), LevelContrast, LevelBrightness;
	class AGameReplicationInfo*	GRI;
	BYTE	NetMode;
	FStringNoInit	ComputerName GCC_PACK(4), EngineVersion, MinNetVersion, DefaultGameType, PreCacheGame;
	class AGameInfo*	Game;
	FLOAT	DefaultGravity;
	class ANavigationPoint*	NavigationPointList;
	INT	NumNavigationPoints;
	class AController*	ControllerList;
	class APawn*	PawnList;
	FStringNoInit	NextURL;
	FLOAT	NextSwitchCountdown;
	TArrayNoInit<class UMaterial*>	PrecacheMaterials;
	TArrayNoInit<class UStaticMesh*>	PrecacheStaticMeshes;
	TArrayNoInit<class UMesh*>	PrecacheMeshes;
	FLOAT	MoveRepSize;
	class APlayerController*	ReplicationViewer;
	class AActor*	ReplicationViewTarget;
	FLOAT	LastForcedNetUpdateTime;
	FStringNoInit	MovieName;
	class AProjectile*	ProjectileList;
	FLOAT	FocusCameraDist;
	TArrayNoInit<FDLOInfo>	DynamicLoadList;
	INT	DynamicLoadIndex;
	TArrayNoInit<FXPRInfo>	LoadingXPRs;
	TArrayNoInit<class UClass*>	UnloadClasses;
	TArrayNoInit<FString>	RequiredXPRs;
	FStringNoInit	ScreenplayName;
	FScriptDelegate	__DynamicLoadingFinished__Delegate;
	DECLARE_FUNCTION(execDynamicLoadAll);
	DECLARE_FUNCTION(execPostUnload);
	DECLARE_FUNCTION(execPreUnload);
	DECLARE_FUNCTION(execPostDynamicLoad);
	DECLARE_FUNCTION(execAllNavigationPoints);
	DECLARE_FUNCTION(execGetClosestNavigationPointTo);
	DECLARE_FUNCTION(execSetPauser);
	DECLARE_FUNCTION(execWouldXPRGroupUnload);
	DECLARE_FUNCTION(execUnloadXPRGroup);
	DECLARE_FUNCTION(execIsXPRGroupLoaded);
	DECLARE_FUNCTION(execLoadXPRGroup);
	DECLARE_FUNCTION(execIsLoadingMovieReady);
	DECLARE_FUNCTION(execLoadLoadingMovie);
	DECLARE_FUNCTION(execIsCachingDone);
	DECLARE_FUNCTION(execBackgroundCacheFile);
	DECLARE_FUNCTION(execGetAddressURL);
	DECLARE_FUNCTION(execIsLinLoad);
	DECLARE_FUNCTION(execIsXBox);
	DECLARE_FUNCTION(execIsDemoBuild);
	DECLARE_FUNCTION(execGetDefaultURL);
	DECLARE_FUNCTION(execGetLocalURL);
	DECLARE_FUNCTION(execDetailChange);
	void eventPrecacheMap(const FString& NextMap)
	{ Script::Event<void, FString>(this, ENGINE_PrecacheMap, NextMap); }
	void eventDynamicLoadAssetsFor(class UClass* ActorClass)
	{ Script::Event<void, class UClass*>(this, ENGINE_DynamicLoadAssetsFor, ActorClass); }
	void eventAddUnloadClass(class UClass* ActorClass)
	{ Script::Event<void, class UClass*>(this, ENGINE_AddUnloadClass, ActorClass); }
	void eventDynamicLoadNext()
	{ Script::Event<void>(this, ENGINE_DynamicLoadNext); }
	void eventServerTravel(const FString& URL, BITFIELD bItems)
	{ Script::Event<void, FString, BITFIELD>(this, ENGINE_ServerTravel, URL, bItems); }
	void eventClientLevelDetailChange()
	{ Script::Event<void>(this, ENGINE_ClientLevelDetailChange); }
	void eventLevelDetailChange(BYTE NewDetailMode, BITFIELD bSetClient)
	{ Script::Event<void, BYTE, BITFIELD>(this, ENGINE_LevelDetailChange, NewDetailMode, bSetClient); }
	DECLARE_CLASS(ALevelInfo, AZoneInfo, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "ALevelInfo.h"
};

class ENGINE_API ASkyZoneInfo : public AZoneInfo
{
public:
	DECLARE_CLASS(ASkyZoneInfo, AZoneInfo, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ASkyZoneInfo)
};

class ENGINE_API AInventory : public AActor
{
public:
	BITFIELD	bDisplayableInv:1 GCC_PACK(4), bTossedOut:1, bDrawingFirstPerson:1;
	BYTE	InventoryGroup GCC_PACK(4), GroupOffset;
	class UClass*	PickupClass GCC_PACK(4);
	INT	Charge;
	FVector	PlayerViewOffset;
	FRotator	PlayerViewPivot;
	FLOAT	BobDamping;
	class AActor*	ThirdPersonActor;
	class UClass*	AttachmentClass;
	class AActor*	ThirdPersonActorDual;
	class UClass*	AttachmentClassDual;
	FStringNoInit	ItemName;
	class AInventory*	Inventory;
	DECLARE_CLASS(AInventory, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AInventory.h"
};

enum EAmmoCategory
{
	AC_None = 0,
	AC_Race = 1,
	AC_Energy = 2,
	AC_Explosive = 3,
	AC_MAX = 4,
};

class ENGINE_API AAmmunition : public AInventory
{
public:
	BYTE	AmmoType GCC_PACK(4);
	FLOAT	MaxAmmo GCC_PACK(4), AmmoAmount;
	INT	PickupAmmo;
	BITFIELD	bRecommendSplashDamage:1 GCC_PACK(4), bTossed:1, bTrySplash:1, bLeadTarget:1, bInstantHit:1,
		bSplashDamage:1, bAltRecommendSplashDamage:1, bAltTossed:1, bAltTrySplash:1, bAltLeadTarget:1,
		bAltInstantHit:1, bAltSplashDamage:1;
	class UClass*	AltProjectileClass GCC_PACK(4);
	class UClass*	AltMyDamageType;
	class UClass*	ProjectileClass;
	class UClass*	MyDamageType;
	FLOAT	RefireRate, MaxAutoAimRange, fAmmoRatio, fAltAmmoRatio;
	DECLARE_CLASS(AAmmunition, AInventory, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AAmmunition.h"
};

struct ENGINE_API FAnimInfo
{
	FName	Anim;
	FLOAT	Duration;
	INT	NotifierIdx;
	BYTE	NotifierCount;
};

struct ENGINE_API FAnimNotifierInfo
{
	FName	Anim, Function;
	FLOAT	Time;
};

class ENGINE_API AWeapon : public AInventory
{
public:
	class UClass*	AmmoClass;
	INT	PickupAmmoCount;
	FLOAT	AmmoAmount;
	BITFIELD	bPointing:1 GCC_PACK(4), bWeaponUp:1, bChangeWeapon:1, bCanThrow:1, bSpectated:1;
	class AWeapon*	OldWeapon GCC_PACK(4);
	FLOAT	StopFiringTime;
	INT	AutoSwitchPriority;
	FVector	FireOffset, FireOffsetAvg;
	FLOAT	ShakeMag, ShakeTime;
	FVector	ShakeVert, ShakeSpeed;
	class UMaterial*	CrossHair;
	FLOAT	TraceAccuracy;
	BITFIELD	bMeleeWeapon:1 GCC_PACK(4), bSniping:1;
	FLOAT	AimError GCC_PACK(4), AIRating, MeleeAIRating, CurrentRating, TraceDist, MaxRange;
	FRotator	AdjustedAim;
	FLOAT	LastFireTime;
	FName	FireSound, SelectSound, LowerSound;
	FStringNoInit	MessageNoAmmo, WeaponDescription;
	FColor	NameColor;
	BITFIELD	bSteadyToggle:1 GCC_PACK(4), bForceFire:1, bForceAltFire:1;
	FStringNoInit	LeftHandedMesh GCC_PACK(4);
	FLOAT	DisplayFOV;
	BYTE	FlashCount;
	FStringNoInit	MF_ClassName GCC_PACK(4), MF_Class2Name, MF_ClassAltName;
	class UClass*	MF_Class;
	class UClass*	MF_Class2;
	class UClass*	MF_Class_Alt;
	class AEmitter*	MF_Emitter;
	class AEmitter*	MF_Emitter2;
	class AEmitter*	MF_Emitter_Alt;
	FName	MF_Bone, MF_Bone2;
	FVector	MF_RelativeLocation, MF_RelativeLocation2;
	FRotator	MF_RelativeRotation, MF_RelativeRotation2;
	FStringNoInit	MF_LightClassName;
	class UClass*	MF_LightClass;
	class AActor*	MF_Light;
	FVector	MF_LightRelLoc;
	BITFIELD	bIsZoomed:1 GCC_PACK(4), bCanLock:1;
	FStringNoInit	MeshName GCC_PACK(4);
	TArrayNoInit<FString>	AnimationSets;
	TArrayNoInit<FAnimInfo>	AnimList;
	TArrayNoInit<FAnimNotifierInfo>	NotifierList;
	FLOAT	FireAdjust;
	class UMaterial*	IconMaterial;
	INT	FillIconU, FillIconV, FillIconUL, FillIconVL, LineIconU, LineIconV, LineIconUL, LineIconVL;
	FName	StatsName;
	TArrayNoInit<FDLOInfo>	GeneralDLOList, SpecificDLOList;
	FLOAT eventGetAmmoAmount()
	{ return Script::Event<FLOAT>(this, ENGINE_GetAmmoAmount); }
	FLOAT eventGetMinAmmoToFire()
	{ return Script::Event<FLOAT>(this, ENGINE_GetMinAmmoToFire); }
	FLOAT eventAmmoStatus()
	{ return Script::Event<FLOAT>(this, ENGINE_AmmoStatus); }
	DECLARE_CLASS(AWeapon, AInventory, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AWeapon.h"
};

class ENGINE_API AInventoryAttachment : public AActor
{
public:
	DECLARE_CLASS(AInventoryAttachment, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	NO_DEFAULT_CONSTRUCTOR(AInventoryAttachment)
};

class ENGINE_API AWeaponAttachment : public AInventoryAttachment
{
public:
	BYTE	FlashCount GCC_PACK(4);
	FName	FiringMode GCC_PACK(4);
	FLOAT	FiringSpeed;
	BITFIELD	bReplicateToAll:1 GCC_PACK(4), bPendingDestroy:1;
	void eventThirdPersonEffects()
	{ Script::Event<void>(this, ENGINE_ThirdPersonEffects); }
	void eventPendingDestroy()
	{ Script::Event<void>(this, ENGINE_PendingDestroy); }
	DECLARE_CLASS(AWeaponAttachment, AInventoryAttachment, CLASS_Transient | CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AWeaponAttachment.h"
};

class ENGINE_API AKeypoint : public AActor
{
public:
	DECLARE_CLASS(AKeypoint, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AKeypoint)
};

class ENGINE_API AAIScript : public AKeypoint
{
public:
	class UClass*	ControllerClass;
	BITFIELD	bNavigate:1 GCC_PACK(4), bLoggingEnabled:1;
	class AAIMarker*	myMarker GCC_PACK(4);
	DECLARE_CLASS(AAIScript, AKeypoint, CLASS_Config, Engine)
	virtual INT AddMyMarker(AActor* S);
	virtual void ClearMarker();
};

class ENGINE_API AAmbientSound : public AKeypoint
{
public:
	DECLARE_CLASS(AAmbientSound, AKeypoint, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AAmbientSound)
};

class ENGINE_API AClipMarker : public AKeypoint
{
public:
	DECLARE_CLASS(AClipMarker, AKeypoint, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AClipMarker)
};

class ENGINE_API AInterpolationPoint : public AKeypoint
{
public:
	DECLARE_CLASS(AInterpolationPoint, AKeypoint, CLASS_Config, Engine)
	#include "AInterpolationPoint.h"
};

class ENGINE_API ALookTarget : public AKeypoint
{
public:
	DECLARE_CLASS(ALookTarget, AKeypoint, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ALookTarget)
};

class ENGINE_API APolyMarker : public AKeypoint
{
public:
	DECLARE_CLASS(APolyMarker, AKeypoint, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(APolyMarker)
};

class ENGINE_API ALight : public AActor
{
public:
	FLOAT	MinCoronaSize, MaxCoronaSize, CoronaRotation, CoronaRotationOffset;
	BITFIELD	UseOwnFinalBlend:1 GCC_PACK(4);
	DECLARE_CLASS(ALight, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ALight)
};

class ENGINE_API AMatDemoActor : public AActor
{
public:
	DECLARE_CLASS(AMatDemoActor, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AMatDemoActor)
};

enum EBumpType
{
	BT_PlayerBump = 0,
	BT_PawnBump = 1,
	BT_AnyBump = 2,
	BT_MAX = 3,
};
enum EMoverGlideType
{
	MV_MoveByTime = 0,
	MV_GlideByTime = 1,
	MV_MAX = 2,
};
enum EMoverEncroachType
{
	ME_StopWhenEncroach = 0,
	ME_ReturnWhenEncroach = 1,
	ME_CrushWhenEncroach = 2,
	ME_IgnoreWhenEncroach = 3,
	ME_MAX = 4,
};

class ENGINE_API AMover : public AActor
{
public:
	BITFIELD	bTriggerOnceOnly:1 GCC_PACK(4), bSlave:1, bUseTriggered:1, bDamageTriggered:1,
		bDynamicLightMover:1, bUseShortestRotation:1, bIsLeader:1, bLiftJumpBonusAlways:1, bLiftJumpBonusByDir:1,
		bOpening:1, bDelaying:1, bClientPause:1, bClosed:1, bPlayerOnly:1, bAutoDoor:1, bNoAIRelevance:1;
	BYTE	MoverEncroachType GCC_PACK(4), MoverGlideType, BumpType, KeyNum, PrevKeyNum, NumKeys,
		WorldRaytraceKey, BrushRaytraceKey;
	FLOAT	MoveTime GCC_PACK(4), StayOpenTime, OtherTime;
	INT	EncroachDamage;
	FVector	LiftJumpBonusVelocity;
	FName	PlayerBumpEvent, BumpEvent;
	class AActor*	SavedTrigger;
	FLOAT	DamageThreshold;
	INT	numTriggerEvents;
	class AMover*	Leader;
	class AMover*	Follower;
	FName	ReturnGroup;
	FLOAT	DelayTime;
	FName	OpeningSoundCue, OpenedSoundCue, ClosingSoundCue, ClosedSoundCue, MoveAmbientSoundCue, LoopSoundCue,
		OpeningEvent, OpenedEvent, ClosingEvent, ClosedEvent, LoopEvent;
	FVector	KeyPos[24];
	FRotator	KeyRot[24];
	FVector	BasePos, OldPos, SavedPos;
	FRotator	BaseRot, OldRot, SavedRot;
	FLOAT	PhysAlpha, PhysRate;
	class ANavigationPoint*	myMarker;
	FVector	SimOldPos;
	INT	SimOldRotPitch, SimOldRotYaw, SimOldRotRoll;
	FVector	SimInterpolate, RealPosition;
	FRotator	RealRotation;
	INT	ClientUpdate;
	TArrayNoInit<class AAntiPortalActor*>	AntiPortals;
	FName	AntiPortalTag;
	void eventKeyFrameReached()
	{ Script::Event<void>(this, ENGINE_KeyFrameReached); }
	DECLARE_CLASS(AMover, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AMover.h"
};

#define UCONST_INFINITE_PATH_COST 10000000
#define UCONST_PATHMANAGER_CLAIMED 1

class ENGINE_API ANavigationPoint : public AActor
{
public:
	TArrayNoInit<class UReachSpec*>	PathList;
	FName	ProscribedPaths[4], ForcedPaths[4];
	INT	visitedWeight, bestPathWeight;
	class ANavigationPoint*	nextNavigationPoint;
	class ANavigationPoint*	nextOrdered;
	class ANavigationPoint*	prevOrdered;
	class ANavigationPoint*	previousPath;
	INT	cost, ExtraCost;
	FRange	ExtraCostRange;
	INT	FearCost;
	BITFIELD	taken:1 GCC_PACK(4), bBlocked:1, bPropagatesSound:1, bOneWayPath:1, bNeverUseStrafing:1,
		bAlwaysUseStrafing:1, bForceNoStrafing:1, bAutoBuilt:1, bSpecialMove:1, bNoAutoConnect:1, bNotBased:1,
		bPathsChanged:1, bDestinationOnly:1, bSourceOnly:1, bSpecialForced:1, bMustBeReachable:1,
		bAcceptRaidenTeleport:1, bEndPoint:1, bTransientEndPoint:1;
	class APickup*	InventoryCache GCC_PACK(4);
	TArrayNoInit<FLOAT>	ObjectiveDist;
	BYTE	Visibility, ManagerFlags;
	DECLARE_FUNCTION(execIsForcedPathTo);
	DECLARE_FUNCTION(execSetObjectiveDistance);
	BITFIELD eventSuggestMovePreparation(class APawn* Other)
	{ return Script::Event<BITFIELD, class APawn*>(this, ENGINE_SuggestMovePreparation, Other); }
	FLOAT eventDetourWeight(class APawn* Other, FLOAT PathWeight)
	{ return Script::Event<FLOAT, class APawn*, FLOAT>(this, ENGINE_DetourWeight, Other, PathWeight); }
	INT eventSpecialCost(class APawn* Seeker, class UReachSpec* Path)
	{ return Script::Event<INT, class APawn*, class UReachSpec*>(this, ENGINE_SpecialCost, Seeker, Path); }
	DECLARE_CLASS(ANavigationPoint, AActor, CLASS_Config, Engine)
	#include "ANavigationPoint.h"
};

class ENGINE_API ADoor : public ANavigationPoint
{
public:
	FName	DoorTag;
	class AMover*	MyDoor;
	FName	DoorTrigger;
	class AActor*	RecommendedTrigger;
	BITFIELD	bInitiallyClosed:1 GCC_PACK(4), bBlockedWhenClosed:1, bDoorOpen:1, bTempNoCollide:1;
	DECLARE_CLASS(ADoor, ANavigationPoint, CLASS_Config, Engine)
	#include "ADoor.h"
};

class ENGINE_API AJumpDest : public ANavigationPoint
{
public:
	BITFIELD	bOptionalJumpDest:1 GCC_PACK(4);
	INT	NumUpstreamPaths GCC_PACK(4);
	class UReachSpec*	UpstreamPaths[8];
	FVector	NeededJump[8];
	FLOAT	CalculatedGravityZ[8];
	DECLARE_CLASS(AJumpDest, ANavigationPoint, CLASS_Config, Engine)
	void AcceptForcedPath(class AScout* Scout, UReachSpec* Path);
	void ClearPaths();
	void ReviewPaths();
};

class ENGINE_API AJumpPad : public ANavigationPoint
{
public:
	FVector	JumpVelocity;
	class AActor*	JumpTarget;
	FLOAT	JumpZModifier;
	FName	JumpSound;
	BITFIELD	bNoAirControl:1 GCC_PACK(4), bAffectProjectiles:1;
	DECLARE_CLASS(AJumpPad, ANavigationPoint, CLASS_Config, Engine)
	void AddPaths(class AScout* Scout, UBOOL OnlyChanged);
	void RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);
};

class ENGINE_API ALiftCenter : public ANavigationPoint
{
public:
	FName	LiftTag;
	class AMover*	MyLift;
	FName	LiftTrigger;
	class ATrigger*	RecommendedTrigger;
	FLOAT	MaxDist2D;
	FVector	LiftOffset;
	DECLARE_CLASS(ALiftCenter, ANavigationPoint, CLASS_Config, Engine)
	#include "ALiftCenter.h"
};

class ENGINE_API ALiftExit : public ANavigationPoint
{
public:
	BITFIELD	bLiftJumpExit:1 GCC_PACK(4), bNoAirControl:1;
	FName	LiftTag GCC_PACK(4);
	class AMover*	MyLift;
	BYTE	SuggestedKeyFrame, KeyFrame;
	DECLARE_CLASS(ALiftExit, ANavigationPoint, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ALiftExit)
};

class ENGINE_API APathNode : public ANavigationPoint
{
public:
	DECLARE_CLASS(APathNode, ANavigationPoint, CLASS_Config, Engine)
	void ReviewPaths();
	INT AddMyMarker(AActor* Scout);
};

class ENGINE_API ASmallNavigationPoint : public ANavigationPoint
{
public:
	DECLARE_CLASS(ASmallNavigationPoint, ANavigationPoint, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ASmallNavigationPoint)
};

class ENGINE_API AAIMarker : public ASmallNavigationPoint
{
public:
	class AAIScript*	markedScript;
	DECLARE_CLASS(AAIMarker, ASmallNavigationPoint, CLASS_Config, Engine)
	UBOOL IsCalled(FName Name);
};

class ENGINE_API AInventorySpot : public ASmallNavigationPoint
{
public:
	class APickup*	markedItem;
	DECLARE_CLASS(AInventorySpot, ASmallNavigationPoint, CLASS_Config, Engine)
	UBOOL IsCalled(FName Name);
	virtual AInventorySpot* GetAInventorySpot() { return this; }
};

class ENGINE_API APlayerStart : public ASmallNavigationPoint
{
public:
	BYTE	TeamNumber GCC_PACK(4);
	BITFIELD	bSinglePlayerStart:1 GCC_PACK(4), bCoopStart:1, bEnabled:1, bPrimaryStart:1, bBotOnly:1;
	FLOAT	LastSpawnCampTime GCC_PACK(4);
	DECLARE_CLASS(APlayerStart, ASmallNavigationPoint, CLASS_Config, Engine)
	#include "APlayerStart.h"
};

class ENGINE_API ATeleporter : public ASmallNavigationPoint
{
public:
	FStringNoInit	URL;
	FName	ProductRequired;
	BITFIELD	bChangesVelocity:1 GCC_PACK(4), bChangesYaw:1, bReversesX:1, bReversesY:1, bReversesZ:1,
		bEnabled:1;
	FVector	TargetVelocity GCC_PACK(4);
	class AActor*	TriggerActor;
	class AActor*	TriggerActor2;
	FLOAT	LastFired;
	DECLARE_CLASS(ATeleporter, ASmallNavigationPoint, CLASS_Config, Engine)
	#include "ATeleporter.h"
};

class ENGINE_API ANote : public AActor
{
public:
	FStringNoInit	Text;
	DECLARE_CLASS(ANote, AActor, CLASS_Config, Engine)
	#include "ANote.h"
};

enum EAutoAimType
{
	AAT_None = 0,
	AAT_Direct = 1,
	AAT_Lead = 2,
	AAT_Seek = 3,
	AAT_MAX = 4,
};

class ENGINE_API APawn : public AActor
{
public:
	class AController*	Controller;
	class APawn*	NextPawn;
	FLOAT	NetRelevancyTime;
	class APlayerController*	LastRealViewer;
	class AActor*	LastViewer;
	BITFIELD	bJustLanded:1 GCC_PACK(4), bWarping:1, bReducedSpeed:1, bJumpCapable:1, bCanJump:1, bCanFly:1,
		bCanStrafe:1, bCanDodge:1, bCanDoubleJump:1, bCanWallDodge:1, bAvoidLedges:1, bStopAtLedges:1,
		bNoJumpAdjust:1, bSimulateGravity:1, bUpdateEyeheight:1, bIgnoreForces:1, bNoVelocityUpdate:1,
		bCanWalkOffLedges:1, bCheckLedges:1, bCanBeBaseForPawns:1, bClientCollision:1, bSimGravityDisabled:1,
		bDirectHitWall:1, bForceTeamVisionMode:1, bJustZoomed:1, bAdjustSpinePitch:1, bThumped:1,
		bInvulnerableBody:1, bIsFemale:1, bCanPickupInventory:1, bUpdatingDisplay:1, bAmbientCreature:1,
		bLOSHearing:1, bSameZoneHearing:1, bAdjacentZoneHearing:1, bMuffledHearing:1, bAroundCornerHearing:1,
		bDontPossess:1, bRollToDesired:1, bIgnorePlayFiring:1, bCachedRelevant:1, bUseCompressedPosition:1,
		bWeaponBob:1, bHideRegularHUD:1, bSpecialHUD:1, bSpecialCalcView:1, bNoWeaponFiring:1,
		bPhysicsAnimUpdate:1, bWasOnGround:1, bInitializeAnimation:1, bResetMovementChannelBinding:1,
		bPlayedDeath:1, bReflectedDeath:1, bIsShielded:1, bShieldFailed:1, bShieldBroken:1, bAdrenalineEnabled:1,
		bDrawAdrenalineOnHUD:1, bLimitViewRot:1, bPreLanded:1, bIsStunned:1, bStunLocked:1, bCanLock:1,
		bIsLockable:1, bSeeStatsLOS:1, bSeeStatsLock:1, bUseLockTex:1, bUseLockTexIfLocked:1, bLockBreakable:1,
		bServerMoveSetPawnRot:1, bUseDesiredPrePivot:1;
	BYTE	Visibility GCC_PACK(4), SpinePitch;
	FLOAT	DesiredSpeed GCC_PACK(4), MaxDesiredSpeed;
	FName	AIScriptTag;
	FLOAT	HearingThreshold, Alertness, SightRadius, PeripheralVision, SkillModifier, AvgPhysicsTime,
		MeleeRange;
	class ANavigationPoint*	Anchor;
	class ANavigationPoint*	LastAnchor;
	FLOAT	FindAnchorFailedTime, LastValidAnchorTime, DestinationOffset, NextPathRadius;
	FVector	SerpentineDir;
	FLOAT	SerpentineDist, SerpentineTime, SpawnTime, GroundSpeed, AirSpeed, AccelRate, JumpZ, AirControl,
		MaxFallSpeed;
	INT	MaxWallDodgeCount;
	FVector	ConstantAcceleration;
	FStringNoInit	OwnerName;
	class AWeapon*	Weapon;
	class AWeapon*	PendingWeapon;
	class AWeapon*	BestRangedWeapon;
	FLOAT	BaseEyeHeight, EyeHeight;
	FVector	Floor;
	FLOAT	SplashTime, OldZ;
	class APhysicsVolume*	HeadVolume;
	INT	Health;
	FLOAT	LastPainTime;
	class UClass*	ReducedDamageType;
	FVector	noise1spot;
	FLOAT	noise1time;
	class APawn*	noise1other;
	FLOAT	noise1loudness;
	FVector	noise2spot;
	FLOAT	noise2time;
	class APawn*	noise2other;
	FLOAT	noise2loudness, LastPainSound, Bob, LandBob, AppliedBob, bobtime;
	FVector	WalkBob;
	FLOAT	SoundDampening, DamageScaling;
	FStringNoInit	MenuName;
	class AShadowProjector*	PlayerShadow;
	class UClass*	ControllerClass;
	class APlayerReplicationInfo*	PlayerReplicationInfo;
	FName	LandMovementState;
	class APlayerStart*	LastStartSpot;
	FLOAT	LastStartTime;
	class UClass*	HitDamageType;
	FVector	TearOffMomentum;
	BYTE	OldPhysics;
	FLOAT	OldRotYaw GCC_PACK(4);
	FVector	OldAcceleration;
	FLOAT	BaseMovementRate;
	FName	MovementAnims[4], TurnLeftAnim, TurnRightAnim;
	FLOAT	BlendChangeTime, MovementBlendStartTime, ForwardStrafeBias, BackwardStrafeBias;
	FName	HeadBone;
	FLOAT	HeadRadius;
	FVector	HeadOffset;
	INT	StartHealthAmount, MaxHealthAmount, SuperHealthAmount;
	class AController*	DamageByController;
	FLOAT	Adrenaline, AdrenalineMax, StartAdrenaline, fAdrenalineReturnRate, fAdrenalineScoreMult;
	class UPSSkinShader*	UniqueSkinShader;
	class UPSSkinShader*	UniqueHeadSkinShader;
	class UMaterial*	VisionModeMaterial;
	class UMaterial*	TeamVisionModeMaterial;
	FLOAT	EnergyAmmoAmount, ExplosiveAmmoAmount, MaxEnergyAmmo, MaxExplosiveAmmo;
	FRotator	ViewRotLimit_High, ViewRotLimit_Low, ViewBaseRot;
	FVector	IdealCameraOffset_High, IdealCameraOffset_Mid, IdealCameraOffset_Low, MeleeCameraOffset_High,
		MeleeCameraOffset_Mid, MeleeCameraOffset_Low;
	FLOAT	CameraNoRenderScale;
	class ASceneManager*	CurrentSceneManager;
	FLOAT	BackPedalPct, PreLandTraceDist, PreLandMinTimePct;
	FRange	InclineJumpBoost;
	FLOAT	InclineJumpThreshold, MaxHitWallVelocity;
	FVector	DesiredPrePivot;
	INT	MaxRotationInterp, StunnedHijackIndex, StunnedHijackKey;
	class APawn*	StunInstigator;
	FLOAT	StunDuration, StunMeter, StunMeterBleed, StunLength;
	FCompressedPosition	PawnPosition;
	FLOAT	LastLocTime, CameraInterpScale;
	BYTE	AutoAimType;
	FLOAT	OpponentTraceDist GCC_PACK(4), ReticleFOV_Lat, ReticleFOV_Vert, MeleeCollisionRadius,
		MeleeCollisionHeight;
	class APawn*	MeleeInstigator;
	FLOAT	ToughnessScale, FallStartTime;
	BITFIELD	bUpdateAlphaActors:1 GCC_PACK(4), bDisableAlphaUpdates:1;
	BYTE	RepAdrenaline GCC_PACK(4);
	class AInventory*	Inventory GCC_PACK(4);
	DECLARE_FUNCTION(execReachedDestination);
	void eventGetLoadClasses(TArray<FString>& ClassNames)
	{ Script::Event<void, TArray<FString>&>(this, ENGINE_GetLoadClasses, ClassNames); }
	void eventPlayLandingAnimation(FLOAT ImpactVel)
	{ Script::Event<void, FLOAT>(this, ENGINE_PlayLandingAnimation, ImpactVel); }
	void eventPreLandEnd()
	{ Script::Event<void>(this, ENGINE_PreLandEnd); }
	BITFIELD eventPreLand(FLOAT TimeToLand)
	{ return Script::Event<BITFIELD, FLOAT>(this, ENGINE_PreLand, TimeToLand); }
	void eventPlayFalling()
	{ Script::Event<void>(this, ENGINE_PlayFalling); }
	void eventPlayJump()
	{ Script::Event<void>(this, ENGINE_PlayJump); }
	void eventChangeAnimation()
	{ Script::Event<void>(this, ENGINE_ChangeAnimation); }
	void eventPlayDying(class UClass* DamageType)
	{ Script::Event<void, class UClass*>(this, ENGINE_PlayDying, DamageType); }
	void eventHeadVolumeChange(class APhysicsVolume* newHeadVolume)
	{ Script::Event<void, class APhysicsVolume*>(this, ENGINE_HeadVolumeChange, newHeadVolume); }
	void eventUpdateEyeHeight(FLOAT DeltaTime)
	{ Script::Event<void, FLOAT>(this, ENGINE_UpdateEyeHeight, DeltaTime); }
	void eventModifyVelocity(FLOAT DeltaTime, FVector OldVelocity)
	{ Script::Event<void, FLOAT, FVector>(this, ENGINE_ModifyVelocity, DeltaTime, OldVelocity); }
	void eventClientMessage(const FString& S, FName Type)
	{ Script::Event<void, FString, FName>(this, ENGINE_ClientMessage, S, Type); }
	void eventShieldBrokenOrFailed(BITFIELD bBroken, BITFIELD bFailed)
	{ Script::Event<void, BITFIELD, BITFIELD>(this, ENGINE_ShieldBrokenOrFailed, bBroken, bFailed); }
	void eventAmmoCountChanged(FLOAT OldAmt, FLOAT NewAmt, BYTE AmmoType)
	{ Script::Event<void, FLOAT, FLOAT, BYTE>(this, ENGINE_AmmoCountChanged, OldAmt, NewAmt, AmmoType); }
	void eventTraceHitExtendedCyl(FVector HitLocation, class AActor* Source, class AActor* HitActor)
	{ Script::Event<void, FVector, class AActor*, class AActor*>(this, ENGINE_TraceHitExtendedCyl, HitLocation, Source, HitActor); }
	DECLARE_CLASS(APawn, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "APawn.h"
};

class ENGINE_API AScout : public APawn
{
public:
	FLOAT	MaxLandingVelocity;
	DECLARE_CLASS(AScout, APawn, CLASS_Config, Engine)
	#include "AScout.h"
};

class ENGINE_API APickup : public AActor
{
public:
	BITFIELD	bInstantRespawn:1 GCC_PACK(4), bOnlyReplicateHidden:1, bDropped:1, bPredictRespawns:1,
		bSuperPickup:1;
	FLOAT	MaxDesireability GCC_PACK(4);
	class AInventorySpot*	MyMarker;
	class ANavigationPoint*	PickupCache;
	class UClass*	InventoryType;
	FLOAT	RespawnTime, RespawnEffectTime;
	FStringNoInit	PickupMessage;
	FName	PickupSound;
	class UClass*	MessageClass;
	class AInventory*	Inventory;
	DECLARE_FUNCTION(execSetOnlyReplicateHidden);
	DECLARE_FUNCTION(execRemoveFromNavigation);
	DECLARE_FUNCTION(execAddToNavigation);
	FLOAT eventDetourWeight(class APawn* Other, FLOAT PathWeight)
	{ return Script::Event<FLOAT, class APawn*, FLOAT>(this, ENGINE_DetourWeight, Other, PathWeight); }
	DECLARE_CLASS(APickup, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "APickup.h"
};

class ENGINE_API AAmmo : public APickup
{
public:
	INT	AmmoAmount;
	DECLARE_CLASS(AAmmo, APickup, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AAmmo)
};

class ENGINE_API AProjectile : public AActor
{
public:
	BITFIELD	bSwitchToZeroCollision:1 GCC_PACK(4), bIgnoreMe:1, bAlwaysRepPhysic:1;
	FLOAT	Speed GCC_PACK(4), MaxSpeed, TossZ;
	class AActor*	ZeroCollider;
	FLOAT	Damage, DamageRadius, MomentumTransfer;
	class UClass*	MyDamageType;
	FName	ImpactSound;
	class UClass*	ExplosionDecal;
	FLOAT	ExploWallOut;
	class AProjectile*	NextProjectile;
	void eventExplode(FVector HitLocation, FVector HitNormal, class AActor* Other)
	{ Script::Event<void, FVector, FVector, class AActor*>(this, ENGINE_Explode, HitLocation, HitNormal, Other); }
	DECLARE_CLASS(AProjectile, AActor, CLASS_Config | CLASS_NativeReplication, Engine)
	#include "AProjectile.h"
};

enum EProjectorBlending
{
	PB_None = 0,
	PB_Modulate = 1,
	PB_AlphaBlend = 2,
	PB_Add = 3,
	PB_MAX = 4,
};

class ENGINE_API AProjector : public AActor
{
public:
	BYTE	MaterialBlendingOp GCC_PACK(4), FrameBufferBlendingOp;
	class UMaterial*	ProjTexture GCC_PACK(4);
	INT	FOV, MaxTraceDistance;
	BITFIELD	bProjectBSP:1 GCC_PACK(4), bProjectTerrain:1, bProjectStaticMesh:1, bProjectParticles:1,
		bProjectActor:1, bLevelStatic:1, bClipBSP:1, bClipStaticMesh:1, bProjectOnUnlit:1, bGradient:1,
		bProjectOnBackfaces:1, bProjectOnAlpha:1, bProjectOnParallelBSP:1;
	FName	ProjectTag GCC_PACK(4);
	BITFIELD	bDynamicAttach:1 GCC_PACK(4);
	FLOAT	DistanceAttenScale GCC_PACK(4);
	TArrayNoInit<class UStaticProjectorClippedPrim*>	StaticPrims;
	FPlane	FrustumPlanes[6];
	FVector	FrustumVertices[8];
	FBox	Box;
	FProjectorRenderInfoPtr	RenderInfo;
	class UTexture*	GradientTexture;
	FMatrix	GradientMatrix, Matrix;
	FVector	OldLocation;
	DECLARE_FUNCTION(execUpdate);
	DECLARE_FUNCTION(execDetachActor);
	DECLARE_FUNCTION(execAttachActor);
	DECLARE_FUNCTION(execAbandonProjector);
	DECLARE_FUNCTION(execDetachProjector);
	DECLARE_FUNCTION(execAttachProjector);
	DECLARE_CLASS(AProjector, AActor, CLASS_Config, Engine)
	#include "AProjector.h"
};

enum EShadowDetail
{
	SD_Low = 0,
	SD_Normal = 1,
	SD_High = 2,
	SD_SuperHigh = 3,
	SD_MAX = 4,
};

class ENGINE_API AShadowProjector : public AProjector
{
public:
	class AActor*	ShadowActor;
	FVector	LightDirection;
	FLOAT	LightDistance;
	BITFIELD	RootMotion:1 GCC_PACK(4), bBlobShadow:1, bShadowActive:1;
	class UShadowBitmapMaterial*	ShadowTexture GCC_PACK(4);
	FLOAT	UpdateRate, DeltaUpdateTime;
	BITFIELD	bShadowFromLights:1 GCC_PACK(4);
	FLOAT	ScaleBounds GCC_PACK(4);
	BYTE	ShadowDetail;
	DECLARE_CLASS(AShadowProjector, AProjector, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AShadowProjector)
};

enum ERootMotionMode
{
	RMM_None = 0,
	RMM_Lock = 1,
	RMM_Normal = 2,
	RMM_MAX = 3,
};

class ENGINE_API ARootMotionActor : public AActor
{
public:
	BYTE	RootMotionMode GCC_PACK(4);
	FVector	LastRootPosition GCC_PACK(4);
	DECLARE_CLASS(ARootMotionActor, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ARootMotionActor)
};

enum EAffect
{
	AFFECT_ViewportCamera = 0,
	AFFECT_Actor = 1,
	AFFECT_MAX = 2,
};

class ENGINE_API ASceneManager : public AActor
{
public:
	TArrayNoInit<class UMatAction*>	Actions;
	BYTE	Affect;
	class AActor*	TriggerActor GCC_PACK(4);
	class AActor*	AffectedActor;
	BITFIELD	bLooping:1 GCC_PACK(4), bCinematicView:1, bHideHud:1;
	FName	PlayerScriptTag GCC_PACK(4), NextSceneTag;
	FLOAT	PctSceneComplete;
	class UMatAction*	CurrentAction;
	FLOAT	SceneSpeed, TotalSceneTime;
	class AActor*	Viewer;
	class AActor*	InterpActor;
	class APawn*	OldPawn;
	BITFIELD	bInitialized:1 GCC_PACK(4), bIsRunning:1, bIsSceneStarted:1;
	FLOAT	CurrentTime GCC_PACK(4);
	TArrayNoInit<FVector>	SampleLocations;
	TArrayNoInit<class UMatSubAction*>	SubActions;
	FOrientation	CamOrientation, PrevOrientation;
	FInterpolator	RotInterpolator;
	FVector	CameraShake, DollyOffset;
	DECLARE_FUNCTION(execGetTotalSceneTime);
	void eventSceneEnded()
	{ Script::Event<void>(this, ENGINE_SceneEnded); }
	void eventSceneStarted()
	{ Script::Event<void>(this, ENGINE_SceneStarted); }
	DECLARE_CLASS(ASceneManager, AActor, CLASS_Config, Engine)
	#include "ASceneManager.h"
};

struct ENGINE_API FRelativePositionRotation
{
	FVector	RelativeLocation;
	FRotator	RelativeRotation;
	class UClass*	ActorClass;
	FName	ActorTag;
};

class ENGINE_API AUCComboSceneManager : public ASceneManager
{
public:
	TArrayNoInit<FRelativePositionRotation>	IPSpawnPositions;
	TArrayNoInit<class AInterpolationPoint*>	InterpolationPoints;
	TArrayNoInit<FRelativePositionRotation>	ActorSpawnPositions;
	TArrayNoInit<class AActor*>	ActorList;
	class AActor*	MoveRelativeTo;
	FVector	LastPosition, TotalPositionChange;
	BITFIELD	bViewerThirdPerson:1 GCC_PACK(4), bSpawnAtBone:1;
	FName	SpawnAtBone GCC_PACK(4);
	DECLARE_FUNCTION(execBuildInterpolationPointSamples);
	DECLARE_FUNCTION(execReleaseObjects);
	DECLARE_CLASS(AUCComboSceneManager, ASceneManager, CLASS_Config, Engine)
	#include "AUCComboSceneManager.h"
};

class ENGINE_API AStaticMeshActor : public AActor
{
public:
	BITFIELD	bExactProjectileCollision:1 GCC_PACK(4), bManualBatching:1;
	DECLARE_CLASS(AStaticMeshActor, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AStaticMeshActor)
};

class ENGINE_API ATriggers : public AActor
{
public:
	DECLARE_CLASS(ATriggers, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ATriggers)
};

class ENGINE_API AAvoidMarker : public ATriggers
{
public:
	DECLARE_CLASS(AAvoidMarker, ATriggers, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AAvoidMarker)
};

class ENGINE_API ALineOfSightTrigger : public ATriggers
{
public:
	FLOAT	MaxViewDist, OldTickTime;
	BITFIELD	bEnabled:1 GCC_PACK(4), bTriggered:1;
	FName	SeenActorTag GCC_PACK(4);
	class AActor*	SeenActor;
	INT	MaxViewAngle;
	FLOAT	RequiredViewDir;
	void eventPlayerSeesMe(class APlayerController* P)
	{ Script::Event<void, class APlayerController*>(this, ENGINE_PlayerSeesMe, P); }
	DECLARE_CLASS(ALineOfSightTrigger, ATriggers, CLASS_Config, Engine)
	#include "ALineOfSightTrigger.h"
};

enum ETriggerType
{
	TT_PlayerProximity = 0,
	TT_PawnProximity = 1,
	TT_ClassProximity = 2,
	TT_AnyProximity = 3,
	TT_Shoot = 4,
	TT_HumanPlayerProximity = 5,
	TT_MAX = 6,
};

class ENGINE_API ATrigger : public ATriggers
{
public:
	BYTE	TriggerType GCC_PACK(4);
	FStringNoInit	Message GCC_PACK(4);
	BITFIELD	bTriggerOnceOnly:1 GCC_PACK(4), bInitiallyActive:1;
	class UClass*	ClassProximityType GCC_PACK(4);
	FLOAT	RepeatTriggerTime, ReTriggerDelay, TriggerTime, DamageThreshold;
	class AActor*	TriggerActor;
	class AActor*	TriggerActor2;
	BITFIELD	bSavedInitialCollision:1 GCC_PACK(4), bSavedInitialActive:1;
	DECLARE_CLASS(ATrigger, ATriggers, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(ATrigger)
};

class ENGINE_API AUCCameraActor : public AActor
{
public:
	DECLARE_CLASS(AUCCameraActor, AActor, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(AUCCameraActor)
};

enum EWeatherType
{
	WT_Rain = 0,
	WT_Snow = 1,
	WT_Dust = 2,
	WT_MAX = 3,
};
struct ENGINE_API FWeatherPcl
{
	FVector	Pos, Vel;
	FLOAT	Life, Size, HitTime, InvLifeSpan, DistAtten;
	BYTE	frame, Dummy1, Visible, Dummy2;
};

class ENGINE_API AxWeatherEffect : public AActor
{
public:
	BYTE	WeatherType GCC_PACK(4);
	INT	numParticles GCC_PACK(4), numActive;
	FBox	box;
	FVector	eyePos, eyeDir, spawnOrigin, eyeMoveVec;
	FLOAT	eyeVel, deviation, maxPclEyeDist, numCols, numRows, numFrames, texU, texV;
	BITFIELD	noReference:1 GCC_PACK(4);
	FVector	spawnVecU GCC_PACK(4), spawnVecV, spawnVel;
	FRangeVector	Position;
	FRange	Speed, Life, Size, EyeSizeClamp;
	BITFIELD	bForceAffected:1 GCC_PACK(4);
	TArrayNoInit<FWeatherPcl>	pcl GCC_PACK(4);
	TArrayNoInit<class AVolume*>	pclBlockers;
	DECLARE_CLASS(AxWeatherEffect, AActor, CLASS_Config, Engine)
	void PostEditChange();
	void PostEditLoad();
	void PostLoad();
	void Destroy();
	void Spawned();
	void SetZone(UBOOL bTest, UBOOL bForceRefresh);
	void PreCalc();
	void CacheBlockers();
	UBOOL Tick(FLOAT DeltaTime, ELevelTick TickType);
	void Render(FLevelSceneNode* SceneNode, FRenderInterface* RI);
	void UpdateViewer(FLevelSceneNode* SceneNode);
	void InitParticle(FWeatherPcl& Particle);
};

class ENGINE_API UAnimNotify : public UObject
{
public:
	INT	Revision;
	DECLARE_CLASS(UAnimNotify, UObject, 0, Engine)
	virtual void Notify(UMeshInstance* Instance, AActor* Owner) {}
	virtual void PostEditChange();
};

class ENGINE_API UAnimNotify_DestroyEffect : public UAnimNotify
{
public:
	FName	DestroyTag;
	BITFIELD	bExpireParticles:1 GCC_PACK(4);
	DECLARE_CLASS(UAnimNotify_DestroyEffect, UAnimNotify, 0, Engine)
	void Notify(UMeshInstance* Instance, AActor* Owner);
};

class ENGINE_API UAnimNotify_Effect : public UAnimNotify
{
public:
	class UClass*	EffectClass;
	FName	Bone;
	FVector	OffsetLocation;
	FRotator	OffsetRotation;
	BITFIELD	Attach:1 GCC_PACK(4);
	FName	Tag GCC_PACK(4);
	FLOAT	DrawScale;
	FVector	DrawScale3D;
	class AActor*	LastSpawnedEffect;
	DECLARE_CLASS(UAnimNotify_Effect, UAnimNotify, 0, Engine)
	void Notify(UMeshInstance* Instance, AActor* Owner);
};

class ENGINE_API UAnimNotify_LIPSinc : public UAnimNotify
{
public:
	FName	LIPSincAnimName;
	FLOAT	Volume;
	INT	Radius;
	FLOAT	Pitch;
	DECLARE_CLASS(UAnimNotify_LIPSinc, UAnimNotify, 0, Engine)
	void Notify(UMeshInstance* Instance, AActor* Owner);
};

class ENGINE_API UAnimNotify_MatSubAction : public UAnimNotify
{
public:
	class UMatSubAction*	SubAction;
	DECLARE_CLASS(UAnimNotify_MatSubAction, UAnimNotify, 0, Engine)
	void Notify(UMeshInstance* Instance, AActor* Owner);
};

class ENGINE_API UAnimNotify_Script : public UAnimNotify
{
public:
	FName	NotifyName;
	class UFunction*	FuncCache;
	DECLARE_CLASS(UAnimNotify_Script, UAnimNotify, 0, Engine)
	void Notify(UMeshInstance* Instance, AActor* Owner);
};

class ENGINE_API UAnimNotify_Scripted : public UAnimNotify
{
public:
	void eventNotify(class AActor* Owner)
	{ Script::Event<void, class AActor*>(this, ENGINE_Notify, Owner); }
	DECLARE_CLASS(UAnimNotify_Scripted, UAnimNotify, 0, Engine)
	void Notify(UMeshInstance* Instance, AActor* Owner);
};

class ENGINE_API UAnimNotify_Sound : public UAnimNotify
{
public:
	FName	Sound;
	FLOAT	Volume;
	INT	Radius;
	DECLARE_CLASS(UAnimNotify_Sound, UAnimNotify, 0, Engine)
	void Notify(UMeshInstance* Instance, AActor* Owner);
};

class ENGINE_API UCameraEffect : public UObject
{
public:
	FLOAT	Alpha;
	BITFIELD	FinalEffect:1 GCC_PACK(4), Reset:1;
	BYTE	Enabled GCC_PACK(4);
	BITFIELD	FullscreenOnly:1 GCC_PACK(4);
	DECLARE_CLASS(UCameraEffect, UObject, 0, Engine)
	virtual void PreRender(UViewport* Viewport, FRenderInterface* RI) {}
	virtual void PostRender(UViewport* Viewport, FRenderInterface* RI) {}
	virtual void DestroyRenderTargets() {}
};

class ENGINE_API UScreenFade : public UCameraEffect
{
public:
	FColor	FadeColor;
	BITFIELD	bFadeOut:1 GCC_PACK(4);
	FLOAT	FadeTime GCC_PACK(4);
	BITFIELD	bDisableOnComplete:1 GCC_PACK(4);
	FLOAT	ElapsedFadeTime GCC_PACK(4), LastFadeTime;
	DECLARE_CLASS(UScreenFade, UCameraEffect, 0, Engine)
	virtual void PostRender(UViewport* Viewport, FRenderInterface* RI);
};

class ENGINE_API UScreenFlash : public UCameraEffect
{
public:
	FVector	FlashScale, FlashFog;
	BITFIELD	bIsThirdPerson:1 GCC_PACK(4), bAllowThirdPersonFlash:1;
	DECLARE_CLASS(UScreenFlash, UCameraEffect, 0, Engine)
	virtual void PostRender(UViewport* Viewport, FRenderInterface* RI);
};

class ENGINE_API UCheatManager : public UObject
{
public:
	FRotator	LockedRotation;
	BITFIELD	bAllowCheating:1 GCC_PACK(4);
	DECLARE_CLASS(UCheatManager, UObject, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UCheatManager)
};

#include "MaterialClasses.h"

enum EDmgType
{
	DmgType_None = 0,
	DmgType_Race_Nakhti = 1,
	DmgType_Race_Skaarj = 2,
	DmgType_Race_Necris = 3,
	DmgType_Race_Liandri = 4,
	DmgType_Race_Terran = 5,
	DmgType_Race_Nali = 6,
	DmgType_Race_Jugg = 7,
	DmgType_Energy = 8,
	DmgType_Explosive = 9,
	DmgType_MAX = 10,
};

class ENGINE_API UDamageType : public UObject
{
public:
	FStringNoInit	DeathString, FemaleSuicide, MaleSuicide;
	BITFIELD	bArmorStops:1 GCC_PACK(4), bInstantHit:1, bFastInstantHit:1, bAlwaysGibs:1, bNeverGibs:1,
		bNoSpecificLocation:1, bSkeletize:1, bCausesBlood:1, bInstantDeRes:1, bIgnoreShield:1, bBreakShield:1,
		bReflectable:1, bInstantReflectRecover:1, bDamageByController:1, bIgnoreDamageScale:1, bCancelStun:1,
		bAnnihilatesBody:1, bCausedByCombo:1, bMeleeDamage:1, bHeadShot:1;
	FLOAT	GibModifier GCC_PACK(4);
	class UClass*	PawnDamageEmitter;
	FName	PawnDamageSound, DeathSound;
	class UClass*	LowGoreDamageEmitter;
	FName	LowGoreDamageSound;
	class UClass*	LowDetailEmitter;
	FLOAT	FlashScale;
	FVector	FlashFog;
	INT	DamageDesc, DamageThreshold;
	FVector	DamageKick;
	INT	ScoreBonus, TeamScoreBonus;
	FLOAT	AdrenalineBonus, TeamAdrenalineBonus;
	BYTE	DmgType;
	class UForceFeedbackWaveform*	DamagedWaveform GCC_PACK(4);
	class UForceFeedbackWaveform*	KilledWaveform;
	DECLARE_CLASS(UDamageType, UObject, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UDamageType)
};

struct ENGINE_API FKeyValue
{
	FStringNoInit	Key, Value;
	INT	PlayerIndex;
};

class ENGINE_API UGameStartInfoBase : public UObject
{
public:
	BITFIELD	bUsingXboxLive:1 GCC_PACK(4), bDebugGameStart:1;
	FStringNoInit	IP GCC_PACK(4), Map, PlayerName[2];
	class UAbstractUIXInteraction*	UIX;
	class UGameStartInfoBase*	GGameStart;
	TArrayNoInit<FKeyValue>	URLInformation;
	FString eventGetSpawnURL(INT PlayerIndex, class UPlayerProfile* Profile)
	{ return Script::Event<FString, INT, class UPlayerProfile*>(this, ENGINE_GetSpawnURL, PlayerIndex, Profile); }
	DECLARE_CLASS(UGameStartInfoBase, UObject, 0, Engine)
	static UGameStartInfoBase* GetGameStart() { return Cast<UGameStartInfoBase>(StaticClass()->GetDefaultObject())->GGameStart; }
};

enum EInputKey
{
	IK_None = 0,
	IK_LeftMouse = 1,
	IK_RightMouse = 2,
	IK_Cancel = 3,
	IK_MiddleMouse = 4,
	IK_Unknown05 = 5,
	IK_Unknown06 = 6,
	IK_Unknown07 = 7,
	IK_Backspace = 8,
	IK_Tab = 9,
	IK_Unknown0A = 10,
	IK_Unknown0B = 11,
	IK_Unknown0C = 12,
	IK_Enter = 13,
	IK_Unknown0E = 14,
	IK_Unknown0F = 15,
	IK_Shift = 16,
	IK_Ctrl = 17,
	IK_Alt = 18,
	IK_Pause = 19,
	IK_CapsLock = 20,
	IK_Unknown15 = 21,
	IK_Unknown16 = 22,
	IK_Unknown17 = 23,
	IK_Unknown18 = 24,
	IK_Unknown19 = 25,
	IK_Unknown1A = 26,
	IK_Escape = 27,
	IK_Unknown1C = 28,
	IK_Unknown1D = 29,
	IK_Unknown1E = 30,
	IK_Unknown1F = 31,
	IK_Space = 32,
	IK_PageUp = 33,
	IK_PageDown = 34,
	IK_End = 35,
	IK_Home = 36,
	IK_Left = 37,
	IK_Up = 38,
	IK_Right = 39,
	IK_Down = 40,
	IK_Select = 41,
	IK_Print = 42,
	IK_Execute = 43,
	IK_PrintScrn = 44,
	IK_Insert = 45,
	IK_Delete = 46,
	IK_Help = 47,
	IK_0 = 48,
	IK_1 = 49,
	IK_2 = 50,
	IK_3 = 51,
	IK_4 = 52,
	IK_5 = 53,
	IK_6 = 54,
	IK_7 = 55,
	IK_8 = 56,
	IK_9 = 57,
	IK_Unknown3A = 58,
	IK_Unknown3B = 59,
	IK_Unknown3C = 60,
	IK_Unknown3D = 61,
	IK_Unknown3E = 62,
	IK_Unknown3F = 63,
	IK_Unknown40 = 64,
	IK_A = 65,
	IK_B = 66,
	IK_C = 67,
	IK_D = 68,
	IK_E = 69,
	IK_F = 70,
	IK_G = 71,
	IK_H = 72,
	IK_I = 73,
	IK_J = 74,
	IK_K = 75,
	IK_L = 76,
	IK_M = 77,
	IK_N = 78,
	IK_O = 79,
	IK_P = 80,
	IK_Q = 81,
	IK_R = 82,
	IK_S = 83,
	IK_T = 84,
	IK_U = 85,
	IK_V = 86,
	IK_W = 87,
	IK_X = 88,
	IK_Y = 89,
	IK_Z = 90,
	IK_Unknown5B = 91,
	IK_Unknown5C = 92,
	IK_Unknown5D = 93,
	IK_Unknown5E = 94,
	IK_Unknown5F = 95,
	IK_NumPad0 = 96,
	IK_NumPad1 = 97,
	IK_NumPad2 = 98,
	IK_NumPad3 = 99,
	IK_NumPad4 = 100,
	IK_NumPad5 = 101,
	IK_NumPad6 = 102,
	IK_NumPad7 = 103,
	IK_NumPad8 = 104,
	IK_NumPad9 = 105,
	IK_GreyStar = 106,
	IK_GreyPlus = 107,
	IK_Separator = 108,
	IK_GreyMinus = 109,
	IK_NumPadPeriod = 110,
	IK_GreySlash = 111,
	IK_F1 = 112,
	IK_F2 = 113,
	IK_F3 = 114,
	IK_F4 = 115,
	IK_F5 = 116,
	IK_F6 = 117,
	IK_F7 = 118,
	IK_F8 = 119,
	IK_F9 = 120,
	IK_F10 = 121,
	IK_F11 = 122,
	IK_F12 = 123,
	IK_F13 = 124,
	IK_F14 = 125,
	IK_F15 = 126,
	IK_F16 = 127,
	IK_F17 = 128,
	IK_F18 = 129,
	IK_F19 = 130,
	IK_F20 = 131,
	IK_F21 = 132,
	IK_F22 = 133,
	IK_F23 = 134,
	IK_F24 = 135,
	IK_Unknown88 = 136,
	IK_Unknown89 = 137,
	IK_Unknown8A = 138,
	IK_Unknown8B = 139,
	IK_Unknown8C = 140,
	IK_Unknown8D = 141,
	IK_Unknown8E = 142,
	IK_Unknown8F = 143,
	IK_NumLock = 144,
	IK_ScrollLock = 145,
	IK_Unknown92 = 146,
	IK_Unknown93 = 147,
	IK_Unknown94 = 148,
	IK_Unknown95 = 149,
	IK_Unknown96 = 150,
	IK_Unknown97 = 151,
	IK_Unknown98 = 152,
	IK_Unknown99 = 153,
	IK_Unknown9A = 154,
	IK_Unknown9B = 155,
	IK_Unknown9C = 156,
	IK_Unknown9D = 157,
	IK_Unknown9E = 158,
	IK_Unknown9F = 159,
	IK_LShift = 160,
	IK_RShift = 161,
	IK_LControl = 162,
	IK_RControl = 163,
	IK_UnknownA4 = 164,
	IK_UnknownA5 = 165,
	IK_UnknownA6 = 166,
	IK_UnknownA7 = 167,
	IK_UnknownA8 = 168,
	IK_UnknownA9 = 169,
	IK_UnknownAA = 170,
	IK_UnknownAB = 171,
	IK_UnknownAC = 172,
	IK_UnknownAD = 173,
	IK_UnknownAE = 174,
	IK_UnknownAF = 175,
	IK_UnknownB0 = 176,
	IK_UnknownB1 = 177,
	IK_UnknownB2 = 178,
	IK_UnknownB3 = 179,
	IK_UnknownB4 = 180,
	IK_UnknownB5 = 181,
	IK_UnknownB6 = 182,
	IK_UnknownB7 = 183,
	IK_UnknownB8 = 184,
	IK_Unicode = 185,
	IK_Semicolon = 186,
	IK_Equals = 187,
	IK_Comma = 188,
	IK_Minus = 189,
	IK_Period = 190,
	IK_Slash = 191,
	IK_Tilde = 192,
	IK_Mouse4 = 193,
	IK_Mouse5 = 194,
	IK_Mouse6 = 195,
	IK_Mouse7 = 196,
	IK_Mouse8 = 197,
	IK_UnknownC6 = 198,
	IK_UnknownC7 = 199,
	IK_Joy1 = 200,
	IK_Joy2 = 201,
	IK_Joy3 = 202,
	IK_Joy4 = 203,
	IK_Joy5 = 204,
	IK_Joy6 = 205,
	IK_Joy7 = 206,
	IK_Joy8 = 207,
	IK_Joy9 = 208,
	IK_Joy10 = 209,
	IK_Joy11 = 210,
	IK_Joy12 = 211,
	IK_Joy13 = 212,
	IK_Joy14 = 213,
	IK_Joy15 = 214,
	IK_Joy16 = 215,
	IK_UnknownD8 = 216,
	IK_UnknownD9 = 217,
	IK_UnknownDA = 218,
	IK_LeftBracket = 219,
	IK_Backslash = 220,
	IK_RightBracket = 221,
	IK_SingleQuote = 222,
	IK_UnknownDF = 223,
	IK_UnknownE0 = 224,
	IK_UnknownE1 = 225,
	IK_UnknownE2 = 226,
	IK_UnknownE3 = 227,
	IK_MouseX = 228,
	IK_MouseY = 229,
	IK_MouseZ = 230,
	IK_MouseW = 231,
	IK_JoyU = 232,
	IK_JoyV = 233,
	IK_JoySlider1 = 234,
	IK_JoySlider2 = 235,
	IK_MouseWheelUp = 236,
	IK_MouseWheelDown = 237,
	IK_Unknown10E = 238,
	IK_Unknown10F = 239,
	IK_JoyX = 240,
	IK_JoyY = 241,
	IK_JoyZ = 242,
	IK_JoyR = 243,
	IK_UnknownF4 = 244,
	IK_UnknownF5 = 245,
	IK_Attn = 246,
	IK_CrSel = 247,
	IK_ExSel = 248,
	IK_ErEof = 249,
	IK_Play = 250,
	IK_Zoom = 251,
	IK_NoName = 252,
	IK_PA1 = 253,
	IK_OEMClear = 254,
	IK_MAX = 255,
};
enum EInputAction
{
	IST_None = 0,
	IST_Press = 1,
	IST_Hold = 2,
	IST_Release = 3,
	IST_Axis = 4,
	IST_Repeat = 5,
	IST_MAX = 6,
};

class ENGINE_API UInteractions : public UObject
{
public:
	DECLARE_CLASS(UInteractions, UObject, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UInteractions)
};

struct ENGINE_API FPlayerRungData
{
	FString	Nickname;
	BYTE	XUID[12];
	INT	Rank GCC_PACK(4);
	FLOAT	BestTimeInSeconds;
};

struct ENGINE_API FRungDataSummary
{
	FName	RungName;
	INT	LadderIndex, RungIndex;
	FPlayerRungData	BestPlayerData, LocalPlayerData;
};

struct ENGINE_API FRungDataDetailed
{
	FName	RungName;
	INT	LadderIndex, RungIndex;
	TArray<FPlayerRungData>	PlayersData;
};

struct ENGINE_API FCachedLadderData
{
	TArray<FRungDataSummary>	RungData;
};

struct ENGINE_API FCachedRungData
{
	TArray<FRungDataDetailed>	RungData;
};

class ENGINE_API UInteraction : public UInteractions
{
public:
	BITFIELD	bActive:1 GCC_PACK(4), bVisible:1, bRequiresTick:1, bNativeEvents:1;
	class UPlayer*	ViewportOwner GCC_PACK(4);
	class UInteractionMaster*	Master;
	DECLARE_FUNCTION(execConsoleCommand);
	DECLARE_FUNCTION(execInitialize);
	void eventInitialized()
	{ Script::Event<void>(this, ENGINE_Initialized); }
	DECLARE_CLASS(UInteraction, UInteractions, 0, Engine)
	#include "UInteraction.h"
};

class ENGINE_API UAbstractUIXInteraction : public UInteraction
{
public:
	DECLARE_FUNCTION(execIsPlayerTalking);
	DECLARE_FUNCTION(execUpdateOnlineState);
	DECLARE_FUNCTION(execShowPlayers);
	DECLARE_FUNCTION(execShowFriends);
	DECLARE_FUNCTION(execEndSession);
	DECLARE_FUNCTION(execUpdateSession);
	DECLARE_FUNCTION(execRegisterSession);
	DECLARE_FUNCTION(execGetGamerTag);
	DECLARE_FUNCTION(execStartSignOut);
	DECLARE_FUNCTION(execSignedIn);
	DECLARE_FUNCTION(execStartSignIn);
	DECLARE_FUNCTION(execDestroyed);
	DECLARE_FUNCTION(execGetUIXInteraction);
	DECLARE_CLASS(UAbstractUIXInteraction, UInteraction, 0, Engine)
	static UAbstractUIXInteraction* UIXInteractionSingleton;
	virtual void InitUIX() {}
	virtual void DestroyUIX() {}
	virtual void StartSignIn(UBOOL bSilent = 0) {}
	virtual void StartSignOut() {}
	virtual UBOOL SignedIn() { return 0; }
	virtual void GetGamerTag(INT GamepadID, FString& out_GamerTag) {}
	virtual void UpdateOnlineState() {}
	virtual void RegisterSession() {}
	virtual void UpdateSession() {}
	virtual void EndSession(UBOOL bBlocking) {}
	virtual void ShowFriends(INT GamepadID) {}
	virtual void ShowPlayers(INT GamepadID) {}
	virtual UBOOL IsPlayerTalking(const APlayerReplicationInfo* PRI) const { return false; }
};

#define UCONST_CONTENT_Map 1
#define UCONST_CONTENT_Mutator 2

class ENGINE_API UBaseGUIController : public UInteraction
{
public:
	class UMaterial*	DefaultPens[3];
	BITFIELD	bIsConsole:1 GCC_PACK(4), bLostConnection:1;
	FScriptDelegate	__OnAdminReply__Delegate GCC_PACK(4);
	DECLARE_FUNCTION(execHasContent);
	BITFIELD eventAllowControllerJoin()
	{ return Script::Event<BITFIELD>(this, ENGINE_AllowControllerJoin); }
	void eventRemoveChildViewport(class UPlayer* Viewport)
	{ Script::Event<void, class UPlayer*>(this, ENGINE_RemoveChildViewport, Viewport); }
	void eventAddChildViewport(class UPlayer* Viewport)
	{ Script::Event<void, class UPlayer*>(this, ENGINE_AddChildViewport, Viewport); }
	void eventInitializeController()
	{ Script::Event<void>(this, ENGINE_InitializeController); }
	void eventCloseAll(BITFIELD bCancel)
	{ Script::Event<void, BITFIELD>(this, ENGINE_CloseAll, bCancel); }
	BITFIELD eventCloseMenu(BITFIELD bCanceled, BITFIELD bForce)
	{ return Script::Event<BITFIELD, BITFIELD, BITFIELD>(this, ENGINE_CloseMenu, bCanceled, bForce); }
	BITFIELD eventOpenMenu(const FString& NewMenuName, const FString& Param1, const FString& Param2)
	{ return Script::Event<BITFIELD, FString, FString, FString>(this, ENGINE_OpenMenu, NewMenuName, Param1, Param2); }
	DECLARE_CLASS(UBaseGUIController, UInteraction, 0, Engine)
	virtual void InitializeController();
	virtual void ResetInput() {}
	static UBOOL HasContent(INT ContentType, const FString& ContentId);
};

class ENGINE_API UConsole : public UInteraction
{
public:
	class UFont*	ConsoleFont;
	BYTE	ConsoleKey;
	INT	HistoryTop GCC_PACK(4), HistoryBot, HistoryCur;
	FStringNoInit	TypedStr, History[16];
	INT	TypedStrPos;
	BITFIELD	bTyping:1 GCC_PACK(4), bIgnoreKeys:1;
	INT	ConsoleX GCC_PACK(4), ConsoleY;
	DECLARE_CLASS(UConsole, UInteraction, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UConsole)
};

class ENGINE_API UInteractionMaster : public UInteractions
{
public:
	class UClient*	Client;
	class UInteraction*	Console;
	class UAbstractUIXInteraction*	UIX;
	TArrayNoInit<class UInteraction*>	GlobalInteractions;
	BITFIELD	bRequireRawJoystick:1 GCC_PACK(4);
	class AGameInfo*	GameInfo GCC_PACK(4);
	DECLARE_FUNCTION(execTravel);
	void eventProcess_Message(const FString& Msg, FLOAT MsgLife, const TArray<class UInteraction*>& InteractionArray)
	{ Script::Event<void, FString, FLOAT, TArray<class UInteraction*>>(this, ENGINE_Process_Message, Msg, MsgLife, InteractionArray); }
	void eventProcess_Tick(const TArray<class UInteraction*>& InteractionArray, FLOAT DeltaTime)
	{ Script::Event<void, TArray<class UInteraction*>, FLOAT>(this, ENGINE_Process_Tick, InteractionArray, DeltaTime); }
	void eventProcess_PostRender(const TArray<class UInteraction*>& InteractionArray, class UCanvas* Canvas)
	{ Script::Event<void, TArray<class UInteraction*>, class UCanvas*>(this, ENGINE_Process_PostRender, InteractionArray, Canvas); }
	void eventProcess_PreRender(const TArray<class UInteraction*>& InteractionArray, class UCanvas* Canvas)
	{ Script::Event<void, TArray<class UInteraction*>, class UCanvas*>(this, ENGINE_Process_PreRender, InteractionArray, Canvas); }
	BITFIELD eventProcess_KeyEvent(const TArray<class UInteraction*>& InteractionArray, BYTE& Key, BYTE& Action, FLOAT Delta)
	{ return Script::Event<BITFIELD, TArray<class UInteraction*>, BYTE&, BYTE&, FLOAT>(this, ENGINE_Process_KeyEvent, InteractionArray, Key, Action, Delta); }
	BITFIELD eventProcess_KeyType(const TArray<class UInteraction*>& InteractionArray, BYTE& Key, const FString& Unicode)
	{ return Script::Event<BITFIELD, TArray<class UInteraction*>, BYTE&, FString>(this, ENGINE_Process_KeyType, InteractionArray, Key, Unicode); }
	void eventNotifyLevelChange()
	{ Script::Event<void>(this, ENGINE_NotifyLevelChange); }
	void eventRemoveInteraction(class UInteraction* RemoveMe)
	{ Script::Event<void, class UInteraction*>(this, ENGINE_RemoveInteraction, RemoveMe); }
	class UInteraction* eventAddInteraction(const FString& InteractionName, class UPlayer* AttachTo, BITFIELD bInFront)
	{ return Script::Event<class UInteraction*, FString, class UPlayer*, BITFIELD>(this, ENGINE_AddInteraction, InteractionName, AttachTo, bInFront); }
	DECLARE_CLASS(UInteractionMaster, UInteractions, CLASS_Transient, Engine)
	#include "UInteractionMaster.h"
};

class ENGINE_API ULevelSummary : public UObject
{
public:
	FStringNoInit	Title, Author;
	INT	IdealPlayerCount;
	FStringNoInit	LevelEnterText;
	DECLARE_CLASS(ULevelSummary, UObject, 0, Engine)
	#include "ULevelSummary.h"
};

enum ESAStatus
{
	SASTATUS_Waiting = 0,
	SASTATUS_Running = 1,
	SASTATUS_Ending = 2,
	SASTATUS_Expired = 3,
	SASTATUS_MAX = 4,
};

class ENGINE_API UMatObject : public UObject
{
public:
	DECLARE_CLASS(UMatObject, UObject, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UMatObject)
};

class ENGINE_API UMatAction : public UMatObject
{
public:
	class AInterpolationPoint*	IntPoint;
	FStringNoInit	Comment;
	FLOAT	Duration;
	TArrayNoInit<class UMatSubAction*>	SubActions;
	BITFIELD	bSmoothCorner:1 GCC_PACK(4);
	FVector	StartControlPoint GCC_PACK(4), EndControlPoint;
	BITFIELD	bConstantPathVelocity:1 GCC_PACK(4);
	FLOAT	PathVelocity GCC_PACK(4);
	BITFIELD	bSetsLocation:1 GCC_PACK(4), bSetsRotation:1;
	FLOAT	PathLength GCC_PACK(4);
	TArrayNoInit<FVector>	SampleLocations;
	FLOAT	PctStarting, PctEnding, PctDuration;
	BYTE	Status;
	void eventEndAction(class ASceneManager* SM)
	{ Script::Event<void, class ASceneManager*>(this, ENGINE_EndAction, SM); }
	void eventBeginAction(class ASceneManager* SM)
	{ Script::Event<void, class ASceneManager*>(this, ENGINE_BeginAction, SM); }
	DECLARE_CLASS(UMatAction, UMatObject, 0, Engine)
	#include "UMatAction.h"
};

class ENGINE_API UActionAttachCameraToBone : public UMatAction
{
public:
	class AActor*	AttachTo;
	FName	BoneName;
	FVector	OffsetBy;
	FRotator	RotateBy;
	BITFIELD	bOldForceUpdateWhenAttached:1 GCC_PACK(4), bOldCollideActors:1, bOldBlockActors:1,
		bOldBlockPlayers:1;
	DECLARE_CLASS(UActionAttachCameraToBone, UMatAction, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UActionAttachCameraToBone)
};

enum EPathStyle
{
	PATHSTYLE_Linear = 0,
	PATHSTYLE_Bezier = 1,
	PATHSTYLE_MAX = 2,
};

class ENGINE_API UActionMoveCamera : public UMatAction
{
public:
	BYTE	PathStyle GCC_PACK(4);
	DECLARE_CLASS(UActionMoveCamera, UMatAction, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UActionMoveCamera)
};

class ENGINE_API UActionPause : public UMatAction
{
public:
	DECLARE_CLASS(UActionPause, UMatAction, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UActionPause)
};

class ENGINE_API UMatSubAction : public UMatObject
{
public:
	FLOAT	Delay, Duration;
	class UTexture*	Icon;
	BYTE	Status;
	FStringNoInit	Desc GCC_PACK(4);
	FLOAT	PctStarting, PctEnding, PctDuration;
	void eventEndSubAction(class ASceneManager* SM)
	{ Script::Event<void, class ASceneManager*>(this, ENGINE_EndSubAction, SM); }
	void eventBeginSubAction(class ASceneManager* SM)
	{ Script::Event<void, class ASceneManager*>(this, ENGINE_BeginSubAction, SM); }
	DECLARE_CLASS(UMatSubAction, UMatObject, 0, Engine)
	#include "UMatSubAction.h"
};

class ENGINE_API USubActionCameraShake : public UMatSubAction
{
public:
	FRangeVector	Shake;
	DECLARE_CLASS(USubActionCameraShake, UMatSubAction, 0, Engine)
	#include "SubActionMethods.h"
};

class ENGINE_API USubActionFade : public UMatSubAction
{
public:
	FColor	FadeColor;
	BITFIELD	bFadeOut:1 GCC_PACK(4);
	DECLARE_CLASS(USubActionFade, UMatSubAction, 0, Engine)
	#include "SubActionMethods.h"
};

class ENGINE_API USubActionFOV : public UMatSubAction
{
public:
	FRange	FOV;
	DECLARE_CLASS(USubActionFOV, UMatSubAction, 0, Engine)
	#include "SubActionMethods.h"
};

class ENGINE_API USubActionGameSpeed : public UMatSubAction
{
public:
	FRange	GameSpeed;
	DECLARE_CLASS(USubActionGameSpeed, UMatSubAction, 0, Engine)
	#include "SubActionMethods.h"
};

class ENGINE_API USubActionOrientation : public UMatSubAction
{
public:
	FOrientation	CamOrientation;
	DECLARE_CLASS(USubActionOrientation, UMatSubAction, 0, Engine)
	#include "SubActionMethods.h"
	UBOOL IsRunning();
	void PostLoad();
};

class ENGINE_API USubActionSceneSpeed : public UMatSubAction
{
public:
	FRange	SceneSpeed;
	DECLARE_CLASS(USubActionSceneSpeed, UMatSubAction, 0, Engine)
	#include "SubActionMethods.h"
};

class ENGINE_API USubActionTrigger : public UMatSubAction
{
public:
	FName	EventName;
	DECLARE_CLASS(USubActionTrigger, UMatSubAction, 0, Engine)
	#include "SubActionMethods.h"
};

enum EBoneTranslationMethod
{
	BTM_Automatic = 0,
	BTM_UseKeyPosition = 1,
	BTM_UseBoneLength = 2,
	BTM_MAX = 3,
};
enum EAnimCompressMethod
{
	ACM_Raw = 0,
	ACM_Classic = 1,
	ACM_Quantized16bit = 2,
	ACM_MAX = 3,
};
enum EMeshHardwareStreamDesired
{
	MHW_SoftwareOnly = 0,
	MHW_GPUSkinning = 1,
	MHW_GPUSingleInfluence = 2,
	MHW_MAX = 3,
};
enum EMeshSectionMethod
{
	MSM_SmoothOnly = 0,
	MSM_RigidOnly = 1,
	MSM_Mixed = 2,
	MSM_SinglePiece = 3,
	MSM_ForcedRigid = 4,
	MSM_MAX = 5,
};
enum EImpLightMode
{
	ILM_Unlit = 0,
	ILM_PseudoShaded = 1,
	ILM_Uniform = 2,
	ILM_MAX = 3,
};
enum EImpDrawMode
{
	IDM_Normal = 0,
	IDM_Fading = 1,
	IDM_MAX = 2,
};
enum EImpSpaceMode
{
	ISM_Sprite = 0,
	ISM_Fixed = 1,
	ISM_PivotVertical = 2,
	ISM_PivotHorizontal = 3,
	ISM_MAX = 4,
};

class ENGINE_API UMeshObject : public UObject
{
public:
	DECLARE_CLASS(UMeshObject, UObject, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UMeshObject)
};

enum ESkelLocationUpdate
{
	PTSU_None = 0,
	PTSU_SpawnOffset = 1,
	PTSU_Location = 2,
	PTSU_MAX = 3,
};
enum EParticleMeshSpawning
{
	PTMS_None = 0,
	PTMS_Linear = 1,
	PTMS_Random = 2,
	PTMS_MAX = 3,
};
enum EParticleCollisionSound
{
	PTSC_None = 0,
	PTSC_LinearGlobal = 1,
	PTSC_LinearLocal = 2,
	PTSC_Random = 3,
	PTSC_MAX = 4,
};
enum EParticleEffectAxis
{
	PTEA_NegativeX = 0,
	PTEA_PositiveZ = 1,
	PTEA_MAX = 2,
};
enum EParticleStartLocationShape
{
	PTLS_Box = 0,
	PTLS_Sphere = 1,
	PTLS_Polar = 2,
	PTLS_All = 3,
	PTLS_MAX = 4,
};
enum EParticleVelocityDirection
{
	PTVD_None = 0,
	PTVD_StartPositionAndOwner = 1,
	PTVD_OwnerAndStartPosition = 2,
	PTVD_AddRadial = 3,
	PTVD_MAX = 4,
};
enum EParticleRotationSource
{
	PTRS_None = 0,
	PTRS_Actor = 1,
	PTRS_Offset = 2,
	PTRS_Normal = 3,
	PTRS_MAX = 4,
};
enum EParticleCoordinateSystem
{
	PTCS_Independent = 0,
	PTCS_Relative = 1,
	PTCS_Absolute = 2,
	PTCS_MAX = 3,
};
enum EParticleDrawStyle
{
	PTDS_Regular = 0,
	PTDS_AlphaBlend = 1,
	PTDS_Modulated = 2,
	PTDS_Translucent = 3,
	PTDS_AlphaModulate_MightNotFogCorrectly = 4,
	PTDS_Darken = 5,
	PTDS_Brighten = 6,
	PTDS_SourceDarken = 7,
	PTDS_MAX = 8,
};
enum EBlendMode
{
	BM_MODULATE = 0,
	BM_MODULATE2X = 1,
	BM_MODULATE4X = 2,
	BM_ADD = 3,
	BM_ADDSIGNED = 4,
	BM_ADDSIGNED2X = 5,
	BM_SUBTRACT = 6,
	BM_ADDSMOOTH = 7,
	BM_BLENDDIFFUSEALPHA = 8,
	BM_BLENDTEXTUREALPHA = 9,
	BM_BLENDFACTORALPHA = 10,
	BM_BLENDTEXTUREALPHAPM = 11,
	BM_BLENDCURRENTALPHA = 12,
	BM_PREMODULATE = 13,
	BM_MODULATEALPHA_ADDCOLOR = 14,
	BM_MODULATEINVALPHA_ADDCOLOR = 15,
	BM_MODULATEINVCOLOR_ADDALPHA = 16,
	BM_HACK = 17,
	BM_MAX = 18,
};

class ENGINE_API UParticleEmitter : public UObject
{
public:
	BITFIELD	bTransformAccel:1 GCC_PACK(4), UseCollision:1, UseCollisionPlanes:1, UseMaxCollisions:1,
		UseSpawnedVelocityScale:1, UseColorScale:1, FadeOut:1, FadeIn:1, ResetAfterChange:1,
		RespawnDeadParticles:1, RespawnDeadParticlesOnReset:1, AutoDestroy:1, AutoReset:1, Disabled:1,
		DisableFogging:1, DisableWhenKillPending:1, FadeWhenKillPending:1, VelocityFromMesh:1, UniformMeshScale:1,
		UniformVelocityScale:1, UseColorFromMesh:1, SpawnOnlyInDirectionOfNormal:1, AlphaTest:1,
		AcceptsProjectors:1, ZTest:1, ZWrite:1, UseRevolution:1, UseRevolutionScale:1, SpinParticles:1,
		DampRotation:1, bUseRotationOverride:1, UseSizeScale:1, UseRegularSizeScale:1, UniformSize:1,
		bUseEmitterDrawScale3D:1, AutomaticInitialSpawning:1, bOnlySpawnIfSpace:1, BlendBetweenSubdivisions:1,
		UseSubdivisionScale:1, UseRandomSubdivision:1, TriggerDisabled:1, ResetOnTrigger:1, UseVelocityScale:1,
		bIsInstanced:1;
	FVector	Acceleration GCC_PACK(4), ExtentMultiplier;
	FRangeVector	DampingFactorRange;
	TArrayNoInit<FPlane>	CollisionPlanes;
	FRange	MaxCollisions;
	INT	SpawnFromOtherEmitter, SpawnAmount;
	FRangeVector	SpawnedVelocityScaleRange;
	TArrayNoInit<FParticleColorScale>	ColorScale;
	FLOAT	ColorScaleRepeats;
	FRangeVector	ColorMultiplierRange;
	FLOAT	Opacity;
	FPlane	FadeOutFactor;
	FLOAT	FadeOutStartTime;
	FPlane	FadeInFactor;
	FLOAT	FadeInEndTime;
	BYTE	CoordinateSystem;
	INT	MaxParticles GCC_PACK(4);
	BYTE	EffectAxis;
	FRange	AutoResetTimeRange GCC_PACK(4);
	FStringNoInit	PEName;
	FVector	StartLocationOffset;
	FRangeVector	StartLocationRange;
	INT	AddLocationFromOtherEmitter;
	BYTE	StartLocationShape;
	FRange	SphereRadiusRange GCC_PACK(4);
	FRangeVector	StartLocationPolarRange;
	class UStaticMesh*	MeshSpawningStaticMesh;
	BYTE	MeshSpawning;
	FRangeVector	VelocityScaleRange GCC_PACK(4), MeshScaleRange;
	FVector	MeshNormal;
	FRange	MeshNormalThresholdRange;
	INT	AlphaRef;
	FRangeVector	RevolutionCenterOffsetRange, RevolutionsPerSecondRange;
	TArrayNoInit<FParticleRevolutionScale>	RevolutionScale;
	FLOAT	RevolutionScaleRepeats;
	BYTE	UseRotationFrom;
	FRotator	RotationOffset GCC_PACK(4);
	FVector	SpinCCWorCW;
	FRangeVector	SpinsPerSecondRange, StartSpinRange, RotationDampingFactorRange;
	FVector	RotationNormal;
	FRotator	RotationOverride;
	TArrayNoInit<FParticleTimeScale>	SizeScale;
	FLOAT	SizeScaleRepeats;
	FRangeVector	StartSizeRange;
	FLOAT	ParticlesPerSecond, InitialParticlesPerSecond;
	BYTE	DrawStyle;
	class UMaterial*	Texture GCC_PACK(4);
	INT	TextureUSubdivisions, TextureVSubdivisions;
	TArrayNoInit<FLOAT>	SubdivisionScale;
	INT	SubdivisionStart, SubdivisionEnd;
	FLOAT	SecondsBeforeInactive, MinSquaredVelocity;
	FRange	InitialTimeRange, LifetimeRange, SubdivisionPlayTimeRange, InitialDelayRange, SpawnOnTriggerRange;
	FLOAT	SpawnOnTriggerPPS;
	FRangeVector	StartVelocityRange;
	FRange	StartVelocityRadialRange;
	FVector	MaxAbsVelocity;
	FRangeVector	VelocityLossRange;
	INT	AddVelocityFromOtherEmitter;
	FRangeVector	AddVelocityMultiplierRange;
	BYTE	GetVelocityDirectionFrom;
	TArrayNoInit<FParticleVelocityScale>	VelocityScale GCC_PACK(4);
	FLOAT	VelocityScaleRepeats, WarmupTicksPerSecond, RelativeWarmupTime;
	BYTE	DetailLevel;
	class AEmitter*	Owner GCC_PACK(4);
	FLOAT	InactiveTime;
	TArrayNoInit<INT>	Particles;
	INT	ParticleIndex, ActiveParticles;
	FLOAT	PPSFraction;
	FBox	BoundingBox;
	FVector	RealExtentMultiplier;
	INT	OtherIndex;
	FLOAT	InitialDelay;
	FVector	GlobalOffset;
	FLOAT	TimeTillReset;
	INT	MaxActiveParticles, CurrentMeshSpawningIndex;
	FLOAT	MaxSizeScale;
	INT	KillPending, DeferredParticles;
	FVector	RealMeshNormal;
	INT	CurrentSpawnOnTrigger;
	FLOAT	LastUpdateTime, LastVBBuildTime;
	INT	VBStream1, VBStream2, VBCurrent;
	FCoords	RelRotCoords, RelRotAdjZCoords;
	FRotator	LastOwnerRot;
	FVector	Accel;
	FLOAT	DynAttenMaxActive, InitAttenMax;
	INT	HasPostProcessMaterial;
	BITFIELD	Initialized:1 GCC_PACK(4), Inactive:1, RealDisableFogging:1, AllParticlesDead:1, WarmedUp:1;
	DECLARE_FUNCTION(execDie);
	DECLARE_FUNCTION(execReset);
	DECLARE_FUNCTION(execTrigger);
	DECLARE_FUNCTION(execSpawnParticle);
	DECLARE_CLASS(UParticleEmitter, UObject, 0, Engine)
	#include "UParticleEmitter.h"
};

enum EBeamEndPointType
{
	PTEP_Velocity = 0,
	PTEP_Distance = 1,
	PTEP_Offset = 2,
	PTEP_Actor = 3,
	PTEP_TraceOffset = 4,
	PTEP_OffsetAsAbsolute = 5,
	PTEP_None = 6,
	PTEP_MAX = 7,
};

class ENGINE_API UBeamEmitter : public UParticleEmitter
{
public:
	FRange	BeamDistanceRange;
	TArrayNoInit<FParticleBeamEndPoint>	BeamEndPoints;
	BYTE	DetermineEndPointBy;
	FLOAT	BeamTextureUScale GCC_PACK(4), BeamTextureVScale;
	INT	RotatingSheets;
	BITFIELD	TriggerEndpoint:1 GCC_PACK(4);
	FRangeVector	LowFrequencyNoiseRange GCC_PACK(4);
	INT	LowFrequencyPoints;
	FRangeVector	HighFrequencyNoiseRange;
	INT	HighFrequencyPoints;
	TArrayNoInit<FParticleBeamScale>	LFScaleFactors, HFScaleFactors;
	FLOAT	LFScaleRepeats, HFScaleRepeats;
	BITFIELD	UseHighFrequencyScale:1 GCC_PACK(4), UseLowFrequencyScale:1, NoiseDeterminesEndPoint:1;
	FRangeVector	DynamicHFNoiseRange GCC_PACK(4);
	FRange	DynamicHFNoisePointsRange, DynamicTimeBetweenNoiseRange;
	BITFIELD	UseBranching:1 GCC_PACK(4);
	FRange	BranchProbability GCC_PACK(4), BranchHFPointsRange;
	INT	BranchEmitter;
	FRange	BranchSpawnAmountRange;
	BITFIELD	LinkupLifetime:1 GCC_PACK(4);
	INT	SheetsUsed GCC_PACK(4), VerticesPerParticle, IndicesPerParticle, PrimitivesPerParticle;
	FLOAT	BeamValueSum;
	TArrayNoInit<FParticleBeamData>	HFPoints;
	TArrayNoInit<FVector>	LFPoints;
	TArrayNoInit<class AActor*>	HitActors;
	FLOAT	TimeSinceLastDynamicNoise;
	DECLARE_CLASS(UBeamEmitter, UParticleEmitter, 0, Engine)
	#include "UBeamEmitter.h"
};

class ENGINE_API UMeshEmitter : public UParticleEmitter
{
public:
	class UStaticMesh*	StaticMesh;
	TArrayNoInit<class UMaterial*>	Skins;
	BITFIELD	UseMeshBlendMode:1 GCC_PACK(4), RenderTwoSided:1, UseParticleColor:1, bUnlit:1, bMaskBerserk:1;
	FVector	MeshExtent GCC_PACK(4);
	DECLARE_CLASS(UMeshEmitter, UParticleEmitter, 0, Engine)
	#include "UMeshEmitter.h"
};

class ENGINE_API USparkEmitter : public UParticleEmitter
{
public:
	FRange	LineSegmentsRange, TimeBeforeVisibleRange, TimeBetweenSegmentsRange;
	TArrayNoInit<FParticleSparkData>	SparkData;
	class UVertexBuffer*	VertexBuffer;
	class UIndexBuffer*	IndexBuffer;
	INT	NumSegments, VerticesPerParticle, IndicesPerParticle, PrimitivesPerParticle;
	DECLARE_CLASS(USparkEmitter, UParticleEmitter, 0, Engine)
	#include "USparkEmitter.h"
};

enum EParticleDirectionUsage
{
	PTDU_None = 0,
	PTDU_Up = 1,
	PTDU_Right = 2,
	PTDU_Forward = 3,
	PTDU_Normal = 4,
	PTDU_UpAndNormal = 5,
	PTDU_RightAndNormal = 6,
	PTDU_Scale = 7,
	PTDU_NormalAndUp = 8,
	PTDU_EmitterRotationAndUp = 9,
	PTDU_MAX = 10,
};

class ENGINE_API USpriteEmitter : public UParticleEmitter
{
public:
	BYTE	UseDirectionAs GCC_PACK(4);
	FVector	ProjectionNormal GCC_PACK(4), RealProjectionNormal;
	DECLARE_CLASS(USpriteEmitter, UParticleEmitter, 0, Engine)
	#include "USpriteEmitter.h"
};

enum EInterpMethod
{
	INTERP_NONE = 0,
	INTERP_LINEAR = 1,
	INTERP_CUBIC = 2,
	INTERP_HERMITE = 3,
	INTERP_MAX = 4,
};
enum EGetPointAxis
{
	PAXIS_OwnerX = 0,
	PAXIS_OwnerY = 1,
	PAXIS_OwnerZ = 2,
	PAXIS_BoneNormal = 3,
	PAXIS_StartBoneDirection = 4,
	PAXIS_AxisNormal = 5,
	PAXIS_MAX = 6,
};
struct ENGINE_API FRibbonPoint
{
	FVector	Location, AxisNormal;
	FLOAT	Width;
};

class ENGINE_API UUCRibbonEmitter : public UParticleEmitter
{
public:
	FLOAT	SampleRate, DecayRate;
	INT	NumPoints;
	FLOAT	RibbonWidth, WidthDecay;
	BYTE	GetPointAxisFrom;
	FVector	AxisNormal GCC_PACK(4);
	FLOAT	MinSampleDist, MinSampleDot, PointOriginOffset, RibbonTextureUScale, RibbonTextureVScale;
	INT	NumSheets;
	TArrayNoInit<FLOAT>	SheetScale;
	FVector	StartBoneOffset, EndBoneOffset;
	FName	BoneNameStart, BoneNameEnd;
	TArrayNoInit<FRibbonPoint>	RibbonPoints;
	BYTE	SmoothMethod;
	INT	SmoothLevel GCC_PACK(4);
	BITFIELD	bSamplePoints:1 GCC_PACK(4), bDecayPoints:1, bLengthBasedTextureU:1, bUseSheetScale:1,
		bUseBones:1, bUseBoneDistance:1, bFadeRibbonAlpha:1;
	FLOAT	SampleTimer GCC_PACK(4), DecayTimer, RealSampleRate, RealDecayRate;
	INT	SheetsUsed;
	FRibbonPoint	LastSampledPoint;
	INT	RealNumPoints;
	BITFIELD	bKilled:1 GCC_PACK(4), bDecaying:1;
	DECLARE_CLASS(UUCRibbonEmitter, UParticleEmitter, 0, Engine)
	#include "UUCRibbonEmitter.h"
};

enum EUCTrailLocation
{
	PTTL_AttachedToParticle = 0,
	PTTL_FollowEmitter = 1,
	PTTL_MAX = 2,
};
enum EUCTrailShadeType
{
	PTTST_None = 0,
	PTTST_RandomStatic = 1,
	PTTST_RandomDynamic = 2,
	PTTST_Linear = 3,
	PTTST_PointLife = 4,
	PTTST_MAX = 5,
};

class ENGINE_API UUCTrailEmitter : public UParticleEmitter
{
public:
	BYTE	TrailShadeType GCC_PACK(4), TrailLocation;
	INT	MaxPointsPerTrail GCC_PACK(4);
	FLOAT	DistanceThreshold;
	BITFIELD	UseCrossedSheets:1 GCC_PACK(4);
	INT	MaxTrailTwistAngle GCC_PACK(4);
	FLOAT	PointLifeTime;
	TArrayNoInit<FUCParticleTrailData>	TrailData;
	TArrayNoInit<FUCParticleTrailInfo>	TrailInfo;
	class UVertexBuffer*	VertexBuffer;
	class UIndexBuffer*	IndexBuffer;
	INT	VerticesPerParticle, IndicesPerParticle, PrimitivesPerParticle;
	DECLARE_CLASS(UUCTrailEmitter, UParticleEmitter, 0, Engine)
	#include "UUCTrailEmitter.h"
};

class ENGINE_API UPlayerInput : public UObject
{
public:
	BITFIELD	bInvertMouse:1 GCC_PACK(4), bWasForward:1, bWasBack:1, bWasLeft:1, bWasRight:1, bEdgeForward:1,
		bEdgeBack:1, bEdgeLeft:1, bEdgeRight:1, bAdjustSampling:1;
	BYTE	MouseSmoothingMode GCC_PACK(4);
	FLOAT	MouseSmoothingStrength GCC_PACK(4), MouseSensitivity, MouseSamplingTime, MouseAccelThreshold,
		SmoothedMouse[2], ZeroTime[2], SamplingTime[2], MaybeTime[2], OldSamples[4];
	INT	MouseSamples[2];
	FLOAT	DoubleClickTimer, DoubleClickTime;
	void eventPlayerInput(FLOAT DeltaTime)
	{ Script::Event<void, FLOAT>(this, ENGINE_PlayerInput, DeltaTime); }
	DECLARE_CLASS(UPlayerInput, UObject, CLASS_Transient | CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UPlayerInput)
};

struct ENGINE_API FGameConfiguration
{
	INT	GoalScore, TimeLimit, NumberOfBots, NumberOfHostBots, MinPlayers, MaxPlayers, ReservedSlots;
};

struct ENGINE_API FCustomMaplist
{
	FStringNoInit	MapPrefix;
	TArrayNoInit<FName>	Maps;
	INT	Current;
};

struct ENGINE_API FCharacterProgression
{
	BYTE	CurrentRung[3], Difficulty;
};

struct ENGINE_API FOptimatchParameters
{
	INT	GameIndex, MinPlayerIndex, MaxPlayerIndex, PurityIndex, DedicatedIndex;
};

#define UCONST_kTransientProfile 2

class ENGINE_API UPlayerProfile : public UObject
{
public:
	BYTE	DirtyMask GCC_PACK(4);
	FStringNoInit	CustomText GCC_PACK(4), MaplistText;
	class APlayerController*	thePlayerController;
	class UControllerConfiguration*	ButtonLayout;
	class UPlayerStats*	Stats;
	FStringNoInit	PlayerName, ProfileName, EnergyWeaponClassName, ExplosiveWeaponClassName, CharacterClassName,
		ServerName;
	FLOAT	MusicVolume, VoiceVolume, VoiceChatVolume, SoundFXVolume, PlayerHandicap;
	TArrayNoInit<FGameConfiguration>	GameRules;
	TArrayNoInit<FString>	WeaponPriority, Mutators, RosterDM, RosterRed, RosterBlue, BannedPlayers;
	TArrayNoInit<FCustomMaplist>	Maplists;
	FOptimatchParameters	OptimatchData;
	FLOAT	SensitivityX, SensitivityY, SensitivityRumble;
	INT	buttonConfiguration, FirstPersonMask, AvailableCharacterMask, AvailableMutatorMask, UnlockableMask;
	BITFIELD	bInvertY:1 GCC_PACK(4), bSwapJoysticks:1, bAutoCenter:1, bMessageTaunt:1, bMessageDeath:1,
		bMatureTaunts:1, bTutorialCaptions:1, bCinematicCaptions:1, bAutoswitchWeapon:1, bInstantZoom:1,
		bCameraAdhesion:1, bStartWithMelee:1, bEnableMutators:1, bRequireReady:1, bRequireReadyLive:1,
		bPlayersVsBots:1, bDedicatedServer:1, bAllowHandicaps:1, bAppearOffline:1, bVoiceOverSpeakers:1,
		bAlternateAnnouncer:1, bDisableBotRosters:1, bUseVariantCharacter:1;
	BYTE	VoiceMaskingType GCC_PACK(4), GoreLevel, GameDifficulty, ChallengeDifficulty;
	FCharacterProgression	RungProgressions[15] GCC_PACK(4);
	TArrayNoInit<BYTE>	ChallengesCompleted;
	BYTE	CurrentLadder, CurrentRung[3], CombatantCount;
	FScriptDelegate	__UpdateOnlineState__Delegate GCC_PACK(4), __SetPlayerName__Delegate;
	DECLARE_FUNCTION(execMergeStats);
	DECLARE_FUNCTION(execDeleteProfile);
	DECLARE_FUNCTION(execSaveProfile);
	DECLARE_FUNCTION(execListProfiles);
	DECLARE_FUNCTION(execSpaceAvailable);
	void eventInitialize()
	{ Script::Event<void>(this, ENGINE_Initialize); }
	void eventSetProfileName(const FString& NewPlayerName)
	{ Script::Event<void, FString>(this, ENGINE_SetProfileName, NewPlayerName); }
	BITFIELD eventSetPlayerOwner(class APlayerController* pc)
	{ return Script::Event<BITFIELD, class APlayerController*>(this, ENGINE_SetPlayerOwner, pc); }
	DECLARE_CLASS(UPlayerProfile, UObject, CLASS_Config, Engine)
	#include "UPlayerProfile.h"
};

class ENGINE_API UPlayerStatCache : public UPlayerStats
{
public:
	BITFIELD	bQueryStarted:1 GCC_PACK(4), bQueryComplete:1, bNetOwner:1, bRefreshCache:1;
	FScriptDelegate	__OnQueryComplete__Delegate GCC_PACK(4);
	DECLARE_FUNCTION(execGetQueriedStats);
	BITFIELD eventBeginFullQuery(class UStatsQuery*& Query)
	{ return Script::Event<BITFIELD, class UStatsQuery*&>(this, ENGINE_BeginFullQuery, Query); }
	DECLARE_CLASS(UPlayerStatCache, UPlayerStats, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UPlayerStatCache)
};

class ENGINE_API UReachSpec : public UObject
{
public:
	INT	Distance;
	class ANavigationPoint*	Start;
	class ANavigationPoint*	End;
	INT	CollisionRadius, CollisionHeight, reachFlags, MaxLandingVelocity;
	DECLARE_FUNCTION(execIsForced);
	DECLARE_CLASS(UReachSpec, UObject, 0, Engine)
	#include "UReachSpec.h"
};

enum ESScreenSplitType
{
	SS_SPlit_Horizontal = 0,
	SS_SPlit_Vertical = 1,
	SS_MAX = 2,
};
struct ENGINE_API FSplitScreenDetailLevel
{
	INT	DetailMode, PhysicsDetailLevel;
	BITFIELD	bCoronas:1 GCC_PACK(4), bDynamicLights:1, bDecals:1, bTerrainDecoLayers:1, bProjectors:1,
		bBlobShadows:1, bCameraEffects:1;
	FLOAT	ReduceFOV GCC_PACK(4), ReduceParticles;
};

class ENGINE_API USplitScreenMgr : public UObject
{
public:
	TArrayNoInit<FSplitScreenDetailLevel>	SSDetailLevels;
	FColor	BorderColor;
	INT	BorderThickness, MaxSplitScreens;
	BYTE	SplitScreenType;
	TArrayNoInit<class UViewport*>	ActiveSplitViews GCC_PACK(4);
	class UViewport*	OverlayView;
	INT	bClientPlayerActive;
	class UClient*	Client;
	void eventNotifyLevelChange()
	{ Script::Event<void>(this, ENGINE_NotifyLevelChange); }
	DECLARE_CLASS(USplitScreenMgr, UObject, CLASS_Transient, Engine)
	#include "USplitScreenMgr.h"
};

struct ENGINE_API FViewportEntry
{
	class UObject*	Viewport;
	class AActor*	PlayerController;
	class AActor*	ViewActor;
};

class ENGINE_API UViewportMgr : public UObject
{
public:
	TArrayNoInit<FViewportEntry>	ViewportEntries;
	DECLARE_FUNCTION(execRemoveViewport);
	DECLARE_FUNCTION(execAddViewport);
	DECLARE_CLASS(UViewportMgr, UObject, CLASS_Transient, Engine)
	virtual INT AddViewport(AActor* ViewActor, INT OffsetX, INT OffsetY, INT SizeX, INT SizeY, INT Z);
	virtual void RemoveViewport(INT RemoveIndex);
};

class ENGINE_API UWaveformManager : public UObject
{
public:
	BITFIELD	bAllowsForceFeedback:1 GCC_PACK(4);
	class UForceFeedbackWaveform*	FFWaveform GCC_PACK(4);
	BITFIELD	bIsPaused:1 GCC_PACK(4);
	INT	CurrentSample GCC_PACK(4);
	FLOAT	ElapsedTime, ScaleAllWaveformsBy;
	DECLARE_CLASS(UWaveformManager, UObject, CLASS_Transient, Engine)
	#include "UWaveformManager.h"
};

#endif

AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execIsPlayerTalking)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execUpdateOnlineState)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execShowPlayers)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execShowFriends)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execEndSession)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execUpdateSession)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execRegisterSession)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execGetGamerTag)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execStartSignOut)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execSignedIn)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execStartSignIn)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execDestroyed)
AUTOGENERATE_FUNCTION(UAbstractUIXInteraction, -1, execGetUIXInteraction)
AUTOGENERATE_FUNCTION(AActor, -1, execMoveVectorTo)
AUTOGENERATE_FUNCTION(AActor, -1, execGetFuncTimerCount)
AUTOGENERATE_FUNCTION(AActor, -1, execGetFuncTimerRate)
AUTOGENERATE_FUNCTION(AActor, -1, execFuncTimerIsActive)
AUTOGENERATE_FUNCTION(AActor, -1, execDisableFuncTimer)
AUTOGENERATE_FUNCTION(AActor, -1, execSetFuncTimer)
AUTOGENERATE_FUNCTION(AActor, -1, execCopyMaterialsToSkins)
AUTOGENERATE_FUNCTION(AActor, -1, execFindSlopeRotation)
AUTOGENERATE_FUNCTION(AActor, -1, execClampRotation)
AUTOGENERATE_FUNCTION(AActor, 552, execMultiply_ColorFloat)
AUTOGENERATE_FUNCTION(AActor, 551, execAdd_ColorColor)
AUTOGENERATE_FUNCTION(AActor, 550, execMultiply_FloatColor)
AUTOGENERATE_FUNCTION(AActor, 549, execSubtract_ColorColor)
AUTOGENERATE_FUNCTION(AActor, -1, execLocalPlayerControllers)
AUTOGENERATE_FUNCTION(AActor, 321, execCollidingActors)
AUTOGENERATE_FUNCTION(AActor, 312, execVisibleCollidingActors)
AUTOGENERATE_FUNCTION(AActor, 311, execVisibleActors)
AUTOGENERATE_FUNCTION(AActor, 310, execRadiusActors)
AUTOGENERATE_FUNCTION(AActor, 309, execTraceActors)
AUTOGENERATE_FUNCTION(AActor, -1, execAttachedActors)
AUTOGENERATE_FUNCTION(AActor, 307, execTouchingActors)
AUTOGENERATE_FUNCTION(AActor, 306, execBasedActors)
AUTOGENERATE_FUNCTION(AActor, 305, execChildActors)
AUTOGENERATE_FUNCTION(AActor, 313, execDynamicActors)
AUTOGENERATE_FUNCTION(AActor, 304, execAllActors)
AUTOGENERATE_FUNCTION(AActor, -1, execMoveCacheEntry)
AUTOGENERATE_FUNCTION(AActor, -1, execGetCacheEntry)
AUTOGENERATE_FUNCTION(AActor, -1, execGetNextIntDesc)
AUTOGENERATE_FUNCTION(AActor, -1, execGetNextInt)
AUTOGENERATE_FUNCTION(AActor, 547, execGetURLMap)
AUTOGENERATE_FUNCTION(AActor, 539, execGetMapName)
AUTOGENERATE_FUNCTION(AActor, -1, execSuggestFallVelocity)
AUTOGENERATE_FUNCTION(AActor, 532, execPlayerCanSeeMe)
AUTOGENERATE_FUNCTION(AActor, 512, execMakeNoise)
AUTOGENERATE_FUNCTION(AActor, -1, execSetActorSounds)
AUTOGENERATE_FUNCTION(AActor, -1, execSetCategoryVolume)
AUTOGENERATE_FUNCTION(AActor, -1, execGetCategoryVolume)
AUTOGENERATE_FUNCTION(AActor, -1, execGetSoundCueRadius)
AUTOGENERATE_FUNCTION(AActor, -1, execGetSoundCueDuration)
AUTOGENERATE_FUNCTION(AActor, -1, execLocalStopSoundCue)
AUTOGENERATE_FUNCTION(AActor, -1, execLocalPlaySoundCue)
AUTOGENERATE_FUNCTION(AActor, -1, execRadiusPlaySoundCue)
AUTOGENERATE_FUNCTION(AActor, -1, execPlaySoundCue)
AUTOGENERATE_FUNCTION(AActor, 280, execSetTimer)
AUTOGENERATE_FUNCTION(AActor, 279, execDestroy)
AUTOGENERATE_FUNCTION(AActor, 278, execSpawn)
AUTOGENERATE_FUNCTION(AActor, 548, execFastTrace)
AUTOGENERATE_FUNCTION(AActor, 277, execTrace)
AUTOGENERATE_FUNCTION(AActor, -1, execGetLatentAction)
AUTOGENERATE_FUNCTION(AActor, -1, execGetLandingTime)
AUTOGENERATE_FUNCTION(AActor, -1, execGetGravity)
AUTOGENERATE_FUNCTION(AActor, -1, execIsOwnedBy)
AUTOGENERATE_FUNCTION(AActor, -1, execStopAmbientSounds)
AUTOGENERATE_FUNCTION(AActor, -1, execStopAllMusic)
AUTOGENERATE_FUNCTION(AActor, -1, execStopMusic)
AUTOGENERATE_FUNCTION(AActor, -1, execPlayMusic)
AUTOGENERATE_FUNCTION(AActor, -1, execUnClock)
AUTOGENERATE_FUNCTION(AActor, -1, execClock)
AUTOGENERATE_FUNCTION(AActor, -1, execOnlyAffectPawns)
AUTOGENERATE_FUNCTION(AActor, 3970, execSetPhysics)
AUTOGENERATE_FUNCTION(AActor, 301, execFinishInterpolation)
AUTOGENERATE_FUNCTION(AActor, -1, execDrawDebugSphere)
AUTOGENERATE_FUNCTION(AActor, -1, execDrawDebugLine)
AUTOGENERATE_FUNCTION(AActor, -1, execGetRenderBoundingSphere)
AUTOGENERATE_FUNCTION(AActor, -1, execAnimIsInGroup)
AUTOGENERATE_FUNCTION(AActor, -1, execGetAnimParams)
AUTOGENERATE_FUNCTION(AActor, -1, execSetBoneRotation)
AUTOGENERATE_FUNCTION(AActor, -1, execSetBoneLocation)
AUTOGENERATE_FUNCTION(AActor, -1, execSetBoneDirection)
AUTOGENERATE_FUNCTION(AActor, -1, execSetBoneScale)
AUTOGENERATE_FUNCTION(AActor, -1, execDetachFromBone)
AUTOGENERATE_FUNCTION(AActor, -1, execAttachToBone)
AUTOGENERATE_FUNCTION(AActor, -1, execGetClosestBone)
AUTOGENERATE_FUNCTION(AActor, -1, execGetRootLocation)
AUTOGENERATE_FUNCTION(AActor, -1, execGetBoneRotation)
AUTOGENERATE_FUNCTION(AActor, -1, execGetBoneCoords)
AUTOGENERATE_FUNCTION(AActor, -1, execHasBone)
AUTOGENERATE_FUNCTION(AActor, -1, execGetBlendAlphaInfo)
AUTOGENERATE_FUNCTION(AActor, -1, execCopyAnimation)
AUTOGENERATE_FUNCTION(AActor, -1, execGetAnimDuration)
AUTOGENERATE_FUNCTION(AActor, -1, execAnimBlendToAlpha)
AUTOGENERATE_FUNCTION(AActor, -1, execAnimBlendParams)
AUTOGENERATE_FUNCTION(AActor, -1, execBoneRefresh)
AUTOGENERATE_FUNCTION(AActor, -1, execLinkMesh)
AUTOGENERATE_FUNCTION(AActor, -1, execLinkSkelAnim)
AUTOGENERATE_FUNCTION(AActor, -1, execGetNotifyChannel)
AUTOGENERATE_FUNCTION(AActor, -1, execEnableChannelNotify)
AUTOGENERATE_FUNCTION(AActor, -1, execCurrentLIPSincAnim)
AUTOGENERATE_FUNCTION(AActor, -1, execIsPlayingLIPSincAnim)
AUTOGENERATE_FUNCTION(AActor, -1, execHasLIPSincAnim)
AUTOGENERATE_FUNCTION(AActor, -1, execStopLIPSincAnim)
AUTOGENERATE_FUNCTION(AActor, -1, execPlayLIPSincAnim)
AUTOGENERATE_FUNCTION(AActor, -1, execIsTweening)
AUTOGENERATE_FUNCTION(AActor, -1, execSetAnimFrame)
AUTOGENERATE_FUNCTION(AActor, -1, execFreezeAnimAt)
AUTOGENERATE_FUNCTION(AActor, -1, execStopAnimating)
AUTOGENERATE_FUNCTION(AActor, 263, execHasAnim)
AUTOGENERATE_FUNCTION(AActor, 261, execFinishAnim)
AUTOGENERATE_FUNCTION(AActor, 282, execIsAnimating)
AUTOGENERATE_FUNCTION(AActor, 294, execTweenAnim)
AUTOGENERATE_FUNCTION(AActor, 260, execLoopAnim)
AUTOGENERATE_FUNCTION(AActor, 259, execPlayAnim)
AUTOGENERATE_FUNCTION(AActor, -1, execGetMeshName)
AUTOGENERATE_FUNCTION(AActor, 272, execSetOwner)
AUTOGENERATE_FUNCTION(AActor, 298, execSetBase)
AUTOGENERATE_FUNCTION(AActor, 3971, execAutonomousPhysics)
AUTOGENERATE_FUNCTION(AActor, 3969, execMoveSmooth)
AUTOGENERATE_FUNCTION(AActor, -1, execSetRelativeLocation)
AUTOGENERATE_FUNCTION(AActor, -1, execSetRelativeRotation)
AUTOGENERATE_FUNCTION(AActor, 299, execSetRotation)
AUTOGENERATE_FUNCTION(AActor, 267, execSetLocation)
AUTOGENERATE_FUNCTION(AActor, 266, execMove)
AUTOGENERATE_FUNCTION(AActor, -1, execSetDrawType)
AUTOGENERATE_FUNCTION(AActor, -1, execSetStaticMesh)
AUTOGENERATE_FUNCTION(AActor, -1, execSetDrawScale3D)
AUTOGENERATE_FUNCTION(AActor, -1, execSetDrawScale)
AUTOGENERATE_FUNCTION(AActor, 283, execSetCollisionSize)
AUTOGENERATE_FUNCTION(AActor, 262, execSetCollision)
AUTOGENERATE_FUNCTION(AActor, 256, execSleep)
AUTOGENERATE_FUNCTION(AActor, 233, execError)
AUTOGENERATE_FUNCTION(AActor, -1, execConsoleCommand)
AUTOGENERATE_FUNCTION(AAIController, 510, execWaitToSeeEnemy)
AUTOGENERATE_FUNCTION(AAIController, -1, execPopState)
AUTOGENERATE_FUNCTION(AAIController, -1, execPushState)
AUTOGENERATE_FUNCTION(UBaseGUIController, -1, execHasContent)
AUTOGENERATE_FUNCTION(AController, -1, execStopWaiting)
AUTOGENERATE_FUNCTION(AController, -1, execInLatentExecution)
AUTOGENERATE_FUNCTION(AController, 1001, execGetTargetByDot)
AUTOGENERATE_FUNCTION(AController, 1000, execAquireTarget)
AUTOGENERATE_FUNCTION(AController, 534, execPickAnyTarget)
AUTOGENERATE_FUNCTION(AController, 531, execPickTarget)
AUTOGENERATE_FUNCTION(AController, 530, execRemoveController)
AUTOGENERATE_FUNCTION(AController, 529, execAddController)
AUTOGENERATE_FUNCTION(AController, -1, execCheckDetour)
AUTOGENERATE_FUNCTION(AController, -1, execFindBestSuperPickupPath)
AUTOGENERATE_FUNCTION(AController, -1, execIsSuperPickupAvailable)
AUTOGENERATE_FUNCTION(AController, -1, execFindBestPickupInRangeOf)
AUTOGENERATE_FUNCTION(AController, 540, execFindBestInventoryPath)
AUTOGENERATE_FUNCTION(AController, 527, execWaitForLanding)
AUTOGENERATE_FUNCTION(AController, 526, execPickWallAdjust)
AUTOGENERATE_FUNCTION(AController, 520, execactorReachable)
AUTOGENERATE_FUNCTION(AController, 521, execpointReachable)
AUTOGENERATE_FUNCTION(AController, 523, execEAdjustJump)
AUTOGENERATE_FUNCTION(AController, -1, execRouteActors)
AUTOGENERATE_FUNCTION(AController, -1, execFindLeastVisiblePointNear)
AUTOGENERATE_FUNCTION(AController, 525, execFindRandomDest)
AUTOGENERATE_FUNCTION(AController, -1, execFindPathTowardNearest)
AUTOGENERATE_FUNCTION(AController, -1, execFindPathToIntercept)
AUTOGENERATE_FUNCTION(AController, 517, execFindPathToward)
AUTOGENERATE_FUNCTION(AController, 518, execFindPathTo)
AUTOGENERATE_FUNCTION(AController, 533, execCanSee)
AUTOGENERATE_FUNCTION(AController, 514, execLineOfSightTo)
AUTOGENERATE_FUNCTION(AController, 508, execFinishRotation)
AUTOGENERATE_FUNCTION(AController, 502, execMoveToward)
AUTOGENERATE_FUNCTION(AController, 500, execMoveTo)
AUTOGENERATE_FUNCTION(AEmitter, -1, execDie)
AUTOGENERATE_FUNCTION(AEmitter, -1, execReset)
AUTOGENERATE_FUNCTION(AEmitter, -1, execKill)
AUTOGENERATE_FUNCTION(AFileLog, -1, execLogf)
AUTOGENERATE_FUNCTION(AFileLog, -1, execCloseLog)
AUTOGENERATE_FUNCTION(AFileLog, -1, execFlushLog)
AUTOGENERATE_FUNCTION(AFileLog, -1, execOpenLog)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execParseKillMessage)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execPendingUnloadPlayer)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execPendingPrecacheNewPlayer)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execGetNetworkNumber)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execPreServerTravel)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execCalculatePurity)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execGetMutatorClassification)
AUTOGENERATE_FUNCTION(AGameInfo, -1, execGetRuleClassification)
AUTOGENERATE_FUNCTION(AHUD, -1, execDraw3DBox)
AUTOGENERATE_FUNCTION(AHUD, -1, execDraw3DLine)
AUTOGENERATE_FUNCTION(UInteraction, -1, execConsoleCommand)
AUTOGENERATE_FUNCTION(UInteraction, -1, execInitialize)
AUTOGENERATE_FUNCTION(UInteractionMaster, -1, execTravel)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execDynamicLoadAll)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execPostUnload)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execPreUnload)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execPostDynamicLoad)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execAllNavigationPoints)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execGetClosestNavigationPointTo)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execSetPauser)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execWouldXPRGroupUnload)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execUnloadXPRGroup)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execIsXPRGroupLoaded)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execLoadXPRGroup)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execIsLoadingMovieReady)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execLoadLoadingMovie)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execIsCachingDone)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execBackgroundCacheFile)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execGetAddressURL)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execIsLinLoad)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execIsXBox)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execIsDemoBuild)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execGetDefaultURL)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execGetLocalURL)
AUTOGENERATE_FUNCTION(ALevelInfo, -1, execDetailChange)
AUTOGENERATE_FUNCTION(UMovieMaterial, -1, execStopStreaming)
AUTOGENERATE_FUNCTION(UMovieMaterial, -1, execStartStreaming)
AUTOGENERATE_FUNCTION(UMovieMaterial, -1, execDispose)
AUTOGENERATE_FUNCTION(ANavigationPoint, -1, execIsForcedPathTo)
AUTOGENERATE_FUNCTION(ANavigationPoint, -1, execSetObjectiveDistance)
AUTOGENERATE_FUNCTION(UParticleEmitter, -1, execDie)
AUTOGENERATE_FUNCTION(UParticleEmitter, -1, execReset)
AUTOGENERATE_FUNCTION(UParticleEmitter, -1, execTrigger)
AUTOGENERATE_FUNCTION(UParticleEmitter, -1, execSpawnParticle)
AUTOGENERATE_FUNCTION(APawn, -1, execReachedDestination)
AUTOGENERATE_FUNCTION(APickup, -1, execSetOnlyReplicateHidden)
AUTOGENERATE_FUNCTION(APickup, -1, execRemoveFromNavigation)
AUTOGENERATE_FUNCTION(APickup, -1, execAddToNavigation)
AUTOGENERATE_FUNCTION(APlayerController, -1, execClientNotifyVoiceSystem)
AUTOGENERATE_FUNCTION(APlayerController, -1, execServerNotifyVoiceSystem)
AUTOGENERATE_FUNCTION(APlayerController, -1, execEndGame)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetBuildVersion)
AUTOGENERATE_FUNCTION(APlayerController, -1, execServerMove)
AUTOGENERATE_FUNCTION(APlayerController, 524, execFindStairRotation)
AUTOGENERATE_FUNCTION(APlayerController, -1, execScreenToWorld)
AUTOGENERATE_FUNCTION(APlayerController, -1, execWorldToScreen)
AUTOGENERATE_FUNCTION(APlayerController, -1, execRegisterUIX)
AUTOGENERATE_FUNCTION(APlayerController, -1, execUpdateLocalStatsCache)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetDisconnectFlagValue)
AUTOGENERATE_FUNCTION(APlayerController, -1, execSetDisconnectFlagValue)
AUTOGENERATE_FUNCTION(APlayerController, -1, execLoadProfile)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetProfile)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetURLOption)
AUTOGENERATE_FUNCTION(APlayerController, -1, execClearURL)
AUTOGENERATE_FUNCTION(APlayerController, 546, execUpdateURL)
AUTOGENERATE_FUNCTION(APlayerController, -1, execPasteFromClipboard)
AUTOGENERATE_FUNCTION(APlayerController, -1, execCopyToClipboard)
AUTOGENERATE_FUNCTION(APlayerController, -1, execClientTravel)
AUTOGENERATE_FUNCTION(APlayerController, -1, execSetViewTarget)
AUTOGENERATE_FUNCTION(APlayerController, -1, execConsoleCommand)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetServerNetworkAddress)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetPlayerNetworkAddress)
AUTOGENERATE_FUNCTION(APlayerController, -1, execSetNetSpeed)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetRawInputObject)
AUTOGENERATE_FUNCTION(APlayerController, -1, execIsSplitScreen)
AUTOGENERATE_FUNCTION(APlayerController, -1, execGetSplitscreenLayout)
AUTOGENERATE_FUNCTION(UPlayerProfile, -1, execMergeStats)
AUTOGENERATE_FUNCTION(UPlayerProfile, -1, execDeleteProfile)
AUTOGENERATE_FUNCTION(UPlayerProfile, -1, execSaveProfile)
AUTOGENERATE_FUNCTION(UPlayerProfile, -1, execListProfiles)
AUTOGENERATE_FUNCTION(UPlayerProfile, -1, execSpaceAvailable)
AUTOGENERATE_FUNCTION(UPlayerStatCache, -1, execGetQueriedStats)
AUTOGENERATE_FUNCTION(AProjector, -1, execUpdate)
AUTOGENERATE_FUNCTION(AProjector, -1, execDetachActor)
AUTOGENERATE_FUNCTION(AProjector, -1, execAttachActor)
AUTOGENERATE_FUNCTION(AProjector, -1, execAbandonProjector)
AUTOGENERATE_FUNCTION(AProjector, -1, execDetachProjector)
AUTOGENERATE_FUNCTION(AProjector, -1, execAttachProjector)
AUTOGENERATE_FUNCTION(UReachSpec, -1, execIsForced)
AUTOGENERATE_FUNCTION(ASceneManager, -1, execGetTotalSceneTime)
AUTOGENERATE_FUNCTION(UScriptedTexture, -1, execDrawPortal)
AUTOGENERATE_FUNCTION(UScriptedTexture, -1, execDrawTile)
AUTOGENERATE_FUNCTION(UScriptedTexture, -1, execTextSize)
AUTOGENERATE_FUNCTION(UScriptedTexture, -1, execDrawText)
AUTOGENERATE_FUNCTION(UScriptedTexture, -1, execSetSize)
AUTOGENERATE_FUNCTION(AUCComboSceneManager, -1, execBuildInterpolationPointSamples)
AUTOGENERATE_FUNCTION(AUCComboSceneManager, -1, execReleaseObjects)
AUTOGENERATE_FUNCTION(UViewportMgr, -1, execRemoveViewport)
AUTOGENERATE_FUNCTION(UViewportMgr, -1, execAddViewport)
AUTOGENERATE_FUNCTION(AVolume, -1, execEncompasses)
AUTOGENERATE_FUNCTION(AZoneInfo, 308, execZoneActors)

#ifndef NAMES_ONLY
#undef AUTOGENERATE_NAME
#undef AUTOGENERATE_FUNCTION
#endif

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif

#ifdef VERIFY_CLASS_SIZES
VERIFY_CLASS_SIZE_NODIE(AAIController)
VERIFY_CLASS_SIZE_NODIE(AAIMarker)
VERIFY_CLASS_SIZE_NODIE(AAIScript)
VERIFY_CLASS_SIZE_NODIE(AActor)
VERIFY_CLASS_SIZE_NODIE(AAmbientSound)
VERIFY_CLASS_SIZE_NODIE(AAmmo)
VERIFY_CLASS_SIZE_NODIE(AAmmunition)
VERIFY_CLASS_SIZE_NODIE(AAntiPortalActor)
VERIFY_CLASS_SIZE_NODIE(AAvoidMarker)
VERIFY_CLASS_SIZE_NODIE(ABlockingVolume)
VERIFY_CLASS_SIZE_NODIE(ABrush)
VERIFY_CLASS_SIZE_NODIE(ACamera)
VERIFY_CLASS_SIZE_NODIE(ACarriedObject)
VERIFY_CLASS_SIZE_NODIE(AChaseCameraController)
VERIFY_CLASS_SIZE_NODIE(AClipMarker)
VERIFY_CLASS_SIZE_NODIE(AController)
VERIFY_CLASS_SIZE_NODIE(ADecoration)
VERIFY_CLASS_SIZE_NODIE(ADefaultPhysicsVolume)
VERIFY_CLASS_SIZE_NODIE(ADoor)
VERIFY_CLASS_SIZE_NODIE(AEmitter)
VERIFY_CLASS_SIZE_NODIE(AExtraPlayerReplicationInfo)
VERIFY_CLASS_SIZE_NODIE(AFileLog)
VERIFY_CLASS_SIZE_NODIE(AFluidSurfaceOscillator)
VERIFY_CLASS_SIZE_NODIE(AGameInfo)
VERIFY_CLASS_SIZE_NODIE(AGameReplicationInfo)
VERIFY_CLASS_SIZE_NODIE(AHUD)
VERIFY_CLASS_SIZE_NODIE(AInfo)
VERIFY_CLASS_SIZE_NODIE(AInternetInfo)
VERIFY_CLASS_SIZE_NODIE(AInterpolationPoint)
VERIFY_CLASS_SIZE_NODIE(AInventory)
VERIFY_CLASS_SIZE_NODIE(AInventoryAttachment)
VERIFY_CLASS_SIZE_NODIE(AInventorySpot)
VERIFY_CLASS_SIZE_NODIE(AJumpDest)
VERIFY_CLASS_SIZE_NODIE(AJumpPad)
VERIFY_CLASS_SIZE_NODIE(AKeypoint)
VERIFY_CLASS_SIZE_NODIE(ALevelInfo)
VERIFY_CLASS_SIZE_NODIE(ALiftCenter)
VERIFY_CLASS_SIZE_NODIE(ALiftExit)
VERIFY_CLASS_SIZE_NODIE(ALight)
VERIFY_CLASS_SIZE_NODIE(ALineOfSightTrigger)
VERIFY_CLASS_SIZE_NODIE(ALookTarget)
VERIFY_CLASS_SIZE_NODIE(AMatDemoActor)
VERIFY_CLASS_SIZE_NODIE(AMinimalGameInfo)
VERIFY_CLASS_SIZE_NODIE(AMover)
VERIFY_CLASS_SIZE_NODIE(AMutator)
VERIFY_CLASS_SIZE_NODIE(ANavigationPoint)
VERIFY_CLASS_SIZE_NODIE(ANote)
VERIFY_CLASS_SIZE_NODIE(APathManager)
VERIFY_CLASS_SIZE_NODIE(APathNode)
VERIFY_CLASS_SIZE_NODIE(APawn)
VERIFY_CLASS_SIZE_NODIE(APhysicsVolume)
VERIFY_CLASS_SIZE_NODIE(APickup)
VERIFY_CLASS_SIZE_NODIE(APlayerController)
VERIFY_CLASS_SIZE_NODIE(APlayerReplicationInfo)
VERIFY_CLASS_SIZE_NODIE(APlayerStart)
VERIFY_CLASS_SIZE_NODIE(APolyMarker)
VERIFY_CLASS_SIZE_NODIE(AProjectile)
VERIFY_CLASS_SIZE_NODIE(AProjector)
VERIFY_CLASS_SIZE_NODIE(AReplicationInfo)
VERIFY_CLASS_SIZE_NODIE(ARootMotionActor)
VERIFY_CLASS_SIZE_NODIE(ASavedMove)
VERIFY_CLASS_SIZE_NODIE(ASceneManager)
VERIFY_CLASS_SIZE_NODIE(AScout)
VERIFY_CLASS_SIZE_NODIE(AShadowProjector)
VERIFY_CLASS_SIZE_NODIE(ASkyZoneInfo)
VERIFY_CLASS_SIZE_NODIE(ASmallNavigationPoint)
VERIFY_CLASS_SIZE_NODIE(AStaticMeshActor)
VERIFY_CLASS_SIZE_NODIE(ATeamInfo)
VERIFY_CLASS_SIZE_NODIE(ATeleporter)
VERIFY_CLASS_SIZE_NODIE(ATrigger)
VERIFY_CLASS_SIZE_NODIE(ATriggers)
VERIFY_CLASS_SIZE_NODIE(AUCCameraActor)
VERIFY_CLASS_SIZE_NODIE(AUCComboSceneManager)
VERIFY_CLASS_SIZE_NODIE(AVolume)
VERIFY_CLASS_SIZE_NODIE(AWeapon)
VERIFY_CLASS_SIZE_NODIE(AWeaponAttachment)
VERIFY_CLASS_SIZE_NODIE(AZoneInfo)
VERIFY_CLASS_SIZE_NODIE(AxWeatherEffect)
VERIFY_CLASS_SIZE_NODIE(UAbstractUIXInteraction)
VERIFY_CLASS_SIZE_NODIE(UActionAttachCameraToBone)
VERIFY_CLASS_SIZE_NODIE(UActionMoveCamera)
VERIFY_CLASS_SIZE_NODIE(UActionPause)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify_DestroyEffect)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify_Effect)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify_LIPSinc)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify_MatSubAction)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify_Script)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify_Scripted)
VERIFY_CLASS_SIZE_NODIE(UAnimNotify_Sound)
VERIFY_CLASS_SIZE_NODIE(UBaseGUIController)
VERIFY_CLASS_SIZE_NODIE(UBeamEmitter)
VERIFY_CLASS_SIZE_NODIE(UCameraEffect)
VERIFY_CLASS_SIZE_NODIE(UCheatManager)
VERIFY_CLASS_SIZE_NODIE(UColorModifier)
VERIFY_CLASS_SIZE_NODIE(UCombiner)
VERIFY_CLASS_SIZE_NODIE(UConsole)
VERIFY_CLASS_SIZE_NODIE(UConstantColor)
VERIFY_CLASS_SIZE_NODIE(UConstantMaterial)
VERIFY_CLASS_SIZE_NODIE(UDamageType)
VERIFY_CLASS_SIZE_NODIE(UFadeColor)
VERIFY_CLASS_SIZE_NODIE(UFinalBlend)
VERIFY_CLASS_SIZE_NODIE(UGameStartInfoBase)
VERIFY_CLASS_SIZE_NODIE(UInteraction)
VERIFY_CLASS_SIZE_NODIE(UInteractionMaster)
VERIFY_CLASS_SIZE_NODIE(UInteractions)
VERIFY_CLASS_SIZE_NODIE(ULevelSummary)
VERIFY_CLASS_SIZE_NODIE(UMatAction)
VERIFY_CLASS_SIZE_NODIE(UMatObject)
VERIFY_CLASS_SIZE_NODIE(UMatSubAction)
VERIFY_CLASS_SIZE_NODIE(UMaterialSequence)
VERIFY_CLASS_SIZE_NODIE(UMaterialSwitch)
VERIFY_CLASS_SIZE_NODIE(UMeshEmitter)
VERIFY_CLASS_SIZE_NODIE(UMeshObject)
VERIFY_CLASS_SIZE_NODIE(UModifier)
VERIFY_CLASS_SIZE_NODIE(UMovieMaterial)
VERIFY_CLASS_SIZE_NODIE(UMultiPassMaterial)
VERIFY_CLASS_SIZE_NODIE(UOpacityModifier)
VERIFY_CLASS_SIZE_NODIE(UPSAdditiveDistortion)
VERIFY_CLASS_SIZE_NODIE(UPSBackBufferEffect)
VERIFY_CLASS_SIZE_NODIE(UPSBaseShader)
VERIFY_CLASS_SIZE_NODIE(UPSBlendedDistortionMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSBloomSelectMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSBlurMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSColorRemapMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSDepthOfFieldMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSDiffuseOpacity)
VERIFY_CLASS_SIZE_NODIE(UPSDiffuseOpacitySpecularMask)
VERIFY_CLASS_SIZE_NODIE(UPSDistortionBaseMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSDistortionMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSDualDiffuse)
VERIFY_CLASS_SIZE_NODIE(UPSEmissiveConstColor)
VERIFY_CLASS_SIZE_NODIE(UPSEmissiveShader)
VERIFY_CLASS_SIZE_NODIE(UPSEmissiveSkinShader)
VERIFY_CLASS_SIZE_NODIE(UPSEmissiveSpecular)
VERIFY_CLASS_SIZE_NODIE(UPSLuminanceTexIndexMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSModulatedDistortionMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSMotionBlurMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSPlayerCamMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSRefractionMaterial)
VERIFY_CLASS_SIZE_NODIE(UPSShenuSkin)
VERIFY_CLASS_SIZE_NODIE(UPSSkinShader)
VERIFY_CLASS_SIZE_NODIE(UPSSkinShaderOpacity)
VERIFY_CLASS_SIZE_NODIE(UPSSubtractiveDistortion)
VERIFY_CLASS_SIZE_NODIE(UPSTeamShader)
VERIFY_CLASS_SIZE_NODIE(UPSTeamSkinShader)
VERIFY_CLASS_SIZE_NODIE(UPSTeamSkinShaderOpacity)
VERIFY_CLASS_SIZE_NODIE(UPSUseTexIndexMaterial)
VERIFY_CLASS_SIZE_NODIE(UParticleEmitter)
VERIFY_CLASS_SIZE_NODIE(UParticleMaterial)
VERIFY_CLASS_SIZE_NODIE(UPixelShaderMaterial)
VERIFY_CLASS_SIZE_NODIE(UPlayerInput)
VERIFY_CLASS_SIZE_NODIE(UPlayerProfile)
VERIFY_CLASS_SIZE_NODIE(UPlayerStatCache)
VERIFY_CLASS_SIZE_NODIE(UProjectorMaterial)
VERIFY_CLASS_SIZE_NODIE(UProjectorMultiMaterial)
VERIFY_CLASS_SIZE_NODIE(UReachSpec)
VERIFY_CLASS_SIZE_NODIE(UScreenFade)
VERIFY_CLASS_SIZE_NODIE(UScreenFlash)
VERIFY_CLASS_SIZE_NODIE(UScriptedTexture)
VERIFY_CLASS_SIZE_NODIE(UShader)
VERIFY_CLASS_SIZE_NODIE(UShadowBitmapMaterial)
VERIFY_CLASS_SIZE_NODIE(USparkEmitter)
VERIFY_CLASS_SIZE_NODIE(USplitScreenMgr)
VERIFY_CLASS_SIZE_NODIE(USpriteEmitter)
VERIFY_CLASS_SIZE_NODIE(USubActionCameraShake)
VERIFY_CLASS_SIZE_NODIE(USubActionFOV)
VERIFY_CLASS_SIZE_NODIE(USubActionFade)
VERIFY_CLASS_SIZE_NODIE(USubActionGameSpeed)
VERIFY_CLASS_SIZE_NODIE(USubActionOrientation)
VERIFY_CLASS_SIZE_NODIE(USubActionSceneSpeed)
VERIFY_CLASS_SIZE_NODIE(USubActionTrigger)
VERIFY_CLASS_SIZE_NODIE(UTerrainMaterial)
VERIFY_CLASS_SIZE_NODIE(UTexCoordSource)
VERIFY_CLASS_SIZE_NODIE(UTexEnvMap)
VERIFY_CLASS_SIZE_NODIE(UTexMatrix)
VERIFY_CLASS_SIZE_NODIE(UTexModifier)
VERIFY_CLASS_SIZE_NODIE(UTexOscillator)
VERIFY_CLASS_SIZE_NODIE(UTexOscillatorTriggered)
VERIFY_CLASS_SIZE_NODIE(UTexPanner)
VERIFY_CLASS_SIZE_NODIE(UTexPannerTriggered)
VERIFY_CLASS_SIZE_NODIE(UTexRotator)
VERIFY_CLASS_SIZE_NODIE(UTexScaler)
VERIFY_CLASS_SIZE_NODIE(UUCRibbonEmitter)
VERIFY_CLASS_SIZE_NODIE(UUCTrailEmitter)
VERIFY_CLASS_SIZE_NODIE(UUserVertexShaderConfigs)
VERIFY_CLASS_SIZE_NODIE(UVertexColor)
VERIFY_CLASS_SIZE_NODIE(UVertexShaderCache)
VERIFY_CLASS_SIZE_NODIE(UVertexShaderConfigs)
VERIFY_CLASS_SIZE_NODIE(UViewportMgr)
VERIFY_CLASS_SIZE_NODIE(UWaveformManager)
#endif
