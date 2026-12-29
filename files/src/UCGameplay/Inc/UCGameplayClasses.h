// Starting point: UScriptWorld.h of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// What the scripts of UCGameplay and the native code have in common: classes with their members in the order of the
// scripts, events that the native code calls, and functions that the scripts call.
#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

#ifndef UCGAMEPLAY_API
	#define UCGAMEPLAY_API DLL_IMPORT
#endif

#ifndef NAMES_ONLY
#include "NativeBinding.h"
#define AUTOGENERATE_NAME(name)	extern UCGAMEPLAY_API FName UCGAMEPLAY_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#endif

AUTOGENERATE_NAME(AddBot)
AUTOGENERATE_NAME(ClientUpdateAlphaActors)
AUTOGENERATE_NAME(DrawCombo)
AUTOGENERATE_NAME(GetFirstPersonAssetList)
AUTOGENERATE_NAME(IsValidGoalForAction)
AUTOGENERATE_NAME(PlayDodge)
AUTOGENERATE_NAME(PlayDoubleDodge)
AUTOGENERATE_NAME(PlayDoubleJump)
AUTOGENERATE_NAME(RateAction)
AUTOGENERATE_NAME(RateMood)
AUTOGENERATE_NAME(RemoveAlphaActor)
AUTOGENERATE_NAME(SetFullBodyAnim)
AUTOGENERATE_NAME(SetUpperBodyAnim)
AUTOGENERATE_NAME(SetWeaponAnimType)
AUTOGENERATE_NAME(SetupMeshesAndSkins)
AUTOGENERATE_NAME(ShieldActive)
AUTOGENERATE_NAME(ShieldInactive)
AUTOGENERATE_NAME(SpawnExtraFX)

#ifndef NAMES_ONLY

class AUCPawn;
class AUCCombo;

class UCGAMEPLAY_API AUCAIController : public AAIController
{
public:
	INT	LockedMovementCount;
	FVector	DesiredDodgeDir;
	FLOAT	DesiredDodgeIntensity;
	BYTE	WallDodgeDir, LastDodgeDir;
	FVector	WallDodgeAxis GCC_PACK(4), PendingWallDodgeAxis;
	BITFIELD	bPendingWallDodge:1 GCC_PACK(4), bWallDodgingUp:1, bWallDodgeAfterDoubleJump:1;
	DECLARE_CLASS(AUCAIController, AAIController, CLASS_Config, UCGameplay)
	NO_DEFAULT_CONSTRUCTOR(AUCAIController)
};

enum ELogCategory
{
	AI_General = 0,
	AI_Combat = 1,
	AI_Weapon = 2,
	AI_Idle = 3,
	AI_Info = 4,
	AI_Error = 5,
	AI_State = 6,
	AI_Move = 7,
	AI_Aim = 8,
	AI_MAX = 9,
};
enum EMeleeAttack
{
	EMA_None = 0,
	EMA_Spin = 1,
	EMA_Heavy = 2,
	EMA_Jump = 3,
	EMA_Pounce = 4,
	EMA_Shield = 5,
	EMA_Reflect = 6,
	EMA_Finish = 7,
	EMA_MAX = 8,
};
enum EFireMode
{
	FM_Primary = 0,
	FM_Alternate = 1,
	FM_Other = 2,
	FM_None = 3,
	FM_MAX = 4,
};
#ifdef MM_MAX
#undef MM_MAX
#endif
enum EMoveMethod
{
	MM_Run = 0,
	MM_Dodge = 1,
	MM_Jump = 2,
	MM_MAX = 3,
};
struct UCGAMEPLAY_API FActionInfo
{
	FDelegateInfo	EvalFunc;
	FName	ActionState;
	FLOAT	ActionStartTime, ActionMaxDuration, BadActionTime, BadActionDuration;
};

struct UCGAMEPLAY_API FMoodInfo
{
	FName	Name;
	FDelegateInfo	EvalFunc;
	TArrayNoInit<FActionInfo>	Actions;
};

struct UCGAMEPLAY_API FGoalInfo
{
	FVector	Destination;
	class AActor*	GoalActor;
	BYTE	MoveMethod;
	BITFIELD	bReachable:1 GCC_PACK(4);
	FLOAT	AcquisitionTime GCC_PACK(4);
	INT	MaxPathLength;
};

struct UCGAMEPLAY_API FEvadeInfo
{
	FVector	EvadeDir;
	FLOAT	Weight;
	FName	Desc;
};

struct UCGAMEPLAY_API FEnemyMapInfo
{
	FLOAT	Forward, Back, Left, Right;
};

struct UCGAMEPLAY_API FCombatParamInfo
{
	FLOAT	Aggressiveness, TacticalAbility, Agility, WeaponAbility, MeleeAbility, ComboUsage, ComboAbility,
		GroundCompetency, AerialCompetency;
	FRange	CombatDistance;
	FLOAT	MinHealthPct, ReactionTime, AimPenalty;
};

struct UCGAMEPLAY_API FIdleParamInfo
{
	FLOAT	PickupWhore, HealthAffinity, AmmoAffinity, AdrenalineAffinity;
};

struct UCGAMEPLAY_API FWeaponParamInfo
{
	FStringNoInit	WeaponClassName;
	BITFIELD	bFavorite:1 GCC_PACK(4);
	FLOAT	PriFireDelayScale GCC_PACK(4), AltFireDelayScale, AddedWeighting;
	class UClass*	WeaponClass;
	FLOAT	Effectiveness;
	class AUCWeapon*	Weapon;
};

struct UCGAMEPLAY_API FcomboInfo
{
	class UClass*	ComboClass;
	FLOAT	Weight;
};

struct UCGAMEPLAY_API FPlayerInfo
{
	class APawn*	Pawn;
	class AController*	Controller;
	BITFIELD	bFriendly:1 GCC_PACK(4), bVisible:1;
	FLOAT	LastVisTime GCC_PACK(4);
	FVector	LastVisLocation;
	class UClass*	WeaponClass;
	FLOAT	LastAttackTime, Threat;
};

struct UCGAMEPLAY_API FBadPathInfo
{
	class AActor*	Actor;
	BITFIELD	bDecay:1 GCC_PACK(4);
	FLOAT	DecayTimer GCC_PACK(4);
	FName	MoodState;
};

class UCGAMEPLAY_API AUCBot : public AUCAIController
{
public:
	BITFIELD	bPendingPounceAttack:1 GCC_PACK(4), bPendingJumpAttack:1, bPendingSpinAttack:1,
		bPendingHeavyAttack:1, bDelayedInterrupt:1, bMoveThenExit:1, bJumpAttackHop:1, bWasUsingMelee:1,
		bWaitForFullAdren:1, bStuckSuicide:1, bFriendlyToBots:1, bSubtleDamageCheats:1, bRequestingFire:1,
		bWasFiring:1, bCanFire:1, bNewEnemyVis:1, bWaitingForEnemy:1, bWaitingForAttackingEnemy:1, bRetarded:1,
		bDebugAI:1, bDebugAItoLog:1, bDebugAI_PickupPath:1, bDebugCombo:1;
	INT	ActionIdx GCC_PACK(4);
	FLOAT	LastActionChangeTime;
	BYTE	StuckCnt;
	TArrayNoInit<FMoodInfo>	Moods GCC_PACK(4);
	INT	MoodIdx;
	FLOAT	LastMoodChangeTime;
	FGoalInfo	CurrentGoal;
	FCombatParamInfo	CombatParams;
	FIdleParamInfo	IdleParams;
	TArrayNoInit<FWeaponParamInfo>	WeaponParams;
	INT	WeaponParamIdx;
	FLOAT	LastReflectWarningTime;
	TArrayNoInit<FPlayerInfo>	Players;
	FLOAT	LastEnemyAcquireTime;
	class APawn*	OldEnemy;
	FGoalInfo	CombatGoal;
	BYTE	FireMode;
	FRange	CombatRange GCC_PACK(4);
	FEnemyMapInfo	EnemyMap;
	class AProjectile*	WarningProjectile;
	class ACampingSpot*	CampingSpotList;
	class AActor*	ForceAimTarget;
	class APawn*	Hunted;
	class AActor*	FastMoveTarget;
	class AUCGameAI*	GameAI;
	FGoalInfo	TeamGoal;
	FName	OriginalOrders, Orders;
	class AController*	OrderGiver;
	FVector	HoldPosition;
	FStringNoInit	OverrideVoicePack;
	FGoalInfo	WanderGoal;
	FLOAT	LastDodgeTime, LastWeaponSelectTime, LastAimTime;
	BYTE	FavoriteAmmoType;
	INT	CurrentPathLength GCC_PACK(4);
	FLOAT	LastAbilityModifier;
	class AUCDeathmatch*	UCGame;
	INT	MoveAttempts;
	TArrayNoInit<FBadPathInfo>	BadPathList;
	BYTE	NumBadPathDecay;
	FLOAT	DifficultyLevel_Jump GCC_PACK(4), DifficultyLevel_Dodge, DifficultyLevel_DoubleJump,
		DifficultyLevel_WallDodge, DifficultyLevel_SuperPickup, DifficultyLevel_ProjLead,
		DifficultyLevel_ProjDodge, DifficultyLevel_Melee, DifficultyLevel_Shield, DifficultyLevel_Reflect,
		DifficultyLevel_SpinAttack, DifficultyLevel_HeavyAttack, DifficultyLevel_JumpAttack,
		DifficultyLevel_PounceAttack, DifficultyLevel_FinishAttack, DifficultyLevel_AltFire,
		DifficultyLevel_ComboFire;
	class AFileLog*	LogFile;
	INT	LogCnt;
	FStringNoInit	LastDebugString;
	TArrayNoInit<BYTE>	SuppressAILog;
	FScriptDelegate	__RateMood__Delegate, __RateAction__Delegate, __IsValidGoalForAction__Delegate;
	BITFIELD delegateIsValidGoalForAction(FGoalInfo Goal)
	{ return Script::Delegate<BITFIELD, FGoalInfo>(this, UCGAMEPLAY_IsValidGoalForAction, __IsValidGoalForAction__Delegate, Goal); }
	FLOAT delegateRateAction(class AUCBot* Bot)
	{ return Script::Delegate<FLOAT, class AUCBot*>(this, UCGAMEPLAY_RateAction, __RateAction__Delegate, Bot); }
	FLOAT delegateRateMood(class AUCBot* Bot)
	{ return Script::Delegate<FLOAT, class AUCBot*>(this, UCGAMEPLAY_RateMood, __RateMood__Delegate, Bot); }
	DECLARE_CLASS(AUCBot, AUCAIController, CLASS_Config, UCGameplay)
	NO_DEFAULT_CONSTRUCTOR(AUCBot)
};

enum EInputMatchAction
{
	GreaterThan = 0,
	LessThan = 1,
	_MAX = 2,
};
enum InputTypes
{
	IT_XAxis = 0,
	IT_YAxis = 1,
	IT_RightTrigger = 2,
	IT_LeftTrigger = 3,
	IT_LeftAndRightTrigger = 4,
	IT_X = 5,
	IT_A = 6,
	IT_MAX = 7,
};
struct UCGAMEPLAY_API FInputInfoItem
{
	INT	Key, bValid;
};

struct UCGAMEPLAY_API FVoiceMenuGroupInfo
{
	FName	MessageType;
	FStringNoInit	FriendlyName;
	BITFIELD	bTeamOnly:1 GCC_PACK(4), bRandomMessage:1;
};

struct UCGAMEPLAY_API FHitIndicatorInfo
{
	FLOAT	X, Y, W, H;
};

struct UCGAMEPLAY_API FColorOverlayInfo
{
	BITFIELD	bActive:1 GCC_PACK(4);
	FColor	CurrentColor GCC_PACK(4), PendingColor;
};

struct UCGAMEPLAY_API FQueuedAnnounce
{
	class UClass*	AnnClass;
	class APlayerReplicationInfo*	InstigatorPRI;
	class APlayerReplicationInfo*	VictimPRI;
	FStringNoInit	Other;
	FName	AnnCue;
};

struct UCGAMEPLAY_API FDemoScriptEntry
{
	FStringNoInit	MapName, PawnClass, EnergyWeapon, ExplosiveWeapon;
	BITFIELD	bFirstPerson:1 GCC_PACK(4);
};

struct UCGAMEPLAY_API FInputEntry
{
	BYTE	Type;
	FLOAT	Value GCC_PACK(4), Delta;
	BYTE	Action;
	FName	DisplayName GCC_PACK(4);
};

struct UCGAMEPLAY_API FInputMatchRequest
{
	TArrayNoInit<FInputEntry>	Inputs;
	INT	MatchIdx;
	FLOAT	LastMatchTime;
	class AActor*	MatchActor;
	FName	KeyEvent, MatchEvent, CancelEvent, RequestName;
	BITFIELD	bDebug:1 GCC_PACK(4);
};

struct UCGAMEPLAY_API FRandomInputItem
{
	TArrayNoInit<FInputEntry>	Inputs;
};

struct UCGAMEPLAY_API FFailInputItem
{
	BYTE	Type, Action;
	TArrayNoInit<FInputEntry>	Fails GCC_PACK(4);
};

struct UCGAMEPLAY_API FCameraInfoItem
{
	FVector	DesiredCamLoc, CurrentCamLoc;
	FRotator	CurrentCamRot;
	FVector	CamTraceHit, WpnTraceHit, CamTraceStart, WpnTraceStart, AimLoc;
	FRotator	AimRot;
};

#define UCONST_COMBO_INDEX_AWAKEN 6

class UCGAMEPLAY_API AUCPlayerController : public AUnrealPlayer
{
public:
	TArrayNoInit<FName>	SoundTestCues;
	BITFIELD	bWantsToDodge:1 GCC_PACK(4), bWantsToLock:1, bUnlockOnRelease:1, bWantsToBrake:1, bWantsToTurbo:1,
		bWantsToAccel:1, bAutoCenterPitch:1, bDisableThumbJump:1, bScreenBlood_1p:1, bScreenBlood_3p:1,
		bForceFaceEnemy:1, bIsLocked:1, bOldIsLocked:1, bApplyLock:1, bApplyLockClamp:1, bViewOutOfBounds:1,
		bTrackingFoundEnemy:1, bEndGameSpin:1, bFixedSpectatorCamera:1, bAlwaysUpdateCamera:1,
		bAllowFinishAttack:1, bPlayFinishAttackSound:1, bUseMenuPauseOverlay:1, bDebugInput:1,
		bDebugCameraTrace:1, bDebugAutoAim:1, bDebugCombo:1, bDebugLock:1, bDebugMelee:1, bDebugInv:1,
		bDebugFade:1, bDebugWeapon:1, bDebugFBW:1, bNoAutoAim:1, bBlendFullBody:1, bGetCameraInfo:1,
		bDebugHitAlways:1, bDebugFinishAttack:1;
	FLOAT	LockSearchTimer GCC_PACK(4), LockSearchThreshold, FindEnemyTimer, WeaponSwitchDelay;
	TArrayNoInit<FInputInfoItem>	HijackList;
	INT	MasterHijackKey;
	TArrayNoInit<FInputInfoItem>	RecordList;
	INT	MasterRecordKey;
	BYTE	bCombo, ComboLevel;
	FLOAT	ComboPressTime GCC_PACK(4), ComboPressThreshold;
	FName	ComboPressSoundCue, FailedComboSound, FinishHimSoundCue, FinishHerSoundCue;
	INT	LastComboIdx;
	TArrayNoInit<FVoiceMenuGroupInfo>	VoiceMenuGroups;
	FLOAT	VoiceMenuDuration;
	BYTE	VoiceMenuDepth, VoiceMenuSelection[3];
	FName	VoiceMenuScrollSound GCC_PACK(4), VoiceMenuSelectSound;
	FLOAT	fSmartJumpDodgePct, DodgeDelayTimer;
	BYTE	DodgeDelayMove;
	class AActor*	FrictionTarget GCC_PACK(4);
	class AActor*	OldFrictionTarget;
	class AActor*	AdhesionTarget;
	class AActor*	OldAdhesionTarget;
	FLOAT	FrictionDot_Lat, FrictionDot_Vert, AdhesionDot_Lat, AdhesionDot_Vert, AdhesionAlpha,
		AdhesionAlphaTime, fAutoCenterCount, fAutoCenterBegin, fAutoCenterStep, ViewOutOfBoundsTimer,
		TargetFOV_Lat, TargetFOV_Vert;
	class AActor*	OldTarget;
	class APawn*	OldEnemy;
	FRotator	LockClampLimit, MeleeClampLimit;
	FLOAT	LockPullOffStrength, LockPullOffTimer, LockBreakTimer, LockBreakDistScale;
	FRange	LockTurnScale, LockLookupScale, MeleeTurnScale, MeleeLookupScale, CurrentTurnScale,
		CurrentLookupScale, DesiredTurnScale, DesiredLookupScale;
	FVector	OldTrackingReticlePos;
	FLOAT	TrackInterpSpeed, LockedFOVShift;
	INT	MinLockAdjust_Turn, MinLockAdjust_LookUp, MinDamageFlash, MinDamageIndicate, OldPawnHealth;
	FHitIndicatorInfo	HitIndicationPosition[4];
	FLOAT	HitIndicationTimer[4], HitFadeTime;
	class UMaterial*	HitIndicationMat[4];
	class UMaterial*	ScreenBloodMat;
	FLOAT	ScreenBloodTime, NextScreenBloodTime;
	FRotator	OldPawnRotation;
	FName	LockOnSound, LockOffSound;
	class UUCScreenSniperOverlay*	SniperOverlay;
	class UUCScreenRadialBlur*	MotionBlurOverlay;
	FLOAT	RadialBlurMaxDist_1p, RadialBlurMaxDist_3p, RadialBlurMinChange, RadialBlurSpeed;
	class UUCScreenBerserk*	BerserkOverlay;
	class UUCScreenMenuPause*	MenuPauseOverlay;
	class UUCScreenDOF*	AlwaysOnDOFOverlay;
	class UUCScreenComboFlash*	ComboFlashOverlay;
	class UUCScreenComboSunFlare*	ComboSunFlareOverlay;
	class UUCScreenEmissiveWithBloom*	EmissiveAndBloom;
	class UUCScreenBlur*	ScreenBlur;
	class UUCScreenTeleportOverlay*	TeleportOverlay;
	class UUCScreenLiandri*	LiandriOverlay;
	FColorOverlayInfo	ColorOverlay;
	TArrayNoInit<FQueuedAnnounce>	CriticalAnns, TauntAnns;
	FQueuedAnnounce	CurrentCriticalAnn, CurrentTauntAnn;
	FLOAT	CriticalExpire, TauntExpire, HealthHandicap_Selection;
	FVector	CrosshairInterpSpeed;
	FRangeVector	CameraInterpSpeed, CameraMeleeInterpSpeed;
	FLOAT	CameraTransitionInterpSpeed, MaxCameraDist, MaxCameraTravelDist, MinDistFromDesired, DeathCameraDist,
		EndOfMatchRotateSpeed;
	FRange	EndOfMatchZoomScale;
	FLOAT	LastCameraDeltaTime, LastCameraDirSize, CameraInterpScale, HijackedFOV, SpectatorCollisionRadius,
		SpectatorCollisionHeight, CameraViewAdjustSpeed;
	FStringNoInit	ComboString;
	BYTE	MeleeKills, HeadShotKills, AerialKills;
	TArrayNoInit<FDemoScriptEntry>	DemoScript GCC_PACK(4);
	TArrayNoInit<FInputMatchRequest>	InputRequests;
	TArrayNoInit<FRandomInputItem>	RandomInputList;
	TArrayNoInit<FFailInputItem>	FailInputList;
	FInputMatchRequest	RandomInputRequest;
	TArrayNoInit<class UCrosshair_Base*>	ScriptedCrosshairs;
	FStringNoInit	ImpactEmitters[2], VoiceChatTeamText, VoiceChatGlobalText, NoTeamChangeMessage;
	BITFIELD	bCameraOnMover:1 GCC_PACK(4), bSetCameraLocation:1, bResetNoRoll:1, bShouldFaceEnemy:1;
	TArrayNoInit<FCameraInfoItem>	CameraInfoList GCC_PACK(4);
	void CalcThirdPersonView(FVector& CameraLocation, FRotator& CameraRotation, FLOAT Distance, FLOAT DeltaTime);
	DECLARE_FUNCTION(execCalcThirdPersonView);
	void CalculateAimInfo(FLOAT DeltaTime, Script::Optional<UBOOL> UpdateOnly);
	DECLARE_FUNCTION(execCalculateAimInfo);
	DECLARE_CLASS(AUCPlayerController, AUnrealPlayer, CLASS_Config | CLASS_NativeReplication, UCGameplay)
	INT* GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
private:
	void AimAlongView(const FVector& From, DWORD TraceFlags);
	FVector FreeCameraPlace(APawn* Seen, FVector Place, const FVector& Eyes, const FVector& Extent, UBOOL bStopAtHit, UBOOL bWholeWay);
	UBOOL PlaceCamera(APawn* Seen, const FVector& Eyes, UBOOL bAtOnce, UBOOL bStopAtHit);
	FVector EasedCamera(APawn* Seen, FLOAT Hurry, FLOAT DeltaTime);
};

enum EAdrenalineChunkState
{
	ADST_None = 0,
	ADST_PartialFill = 1,
	ADST_Filled = 2,
	ADST_Popping = 3,
	ADST_Full = 4,
	ADST_WaveWait = 5,
	ADST_WavePassA = 6,
	ADST_WavePassB = 7,
	ADST_WavePassC = 8,
	ADST_PulseWait = 9,
	ADST_PulsePopping = 10,
	ADST_PulseFull = 11,
	ADST_MAX = 12,
};
struct UCGAMEPLAY_API FIconCoords
{
	FLOAT	U, V, UL, VL;
	BYTE	Style, Alpha;
	BITFIELD	bDrawStretched:1 GCC_PACK(4);
};

struct UCGAMEPLAY_API FIconPosn
{
	FLOAT	X, Y, W, H;
};

struct UCGAMEPLAY_API FColorName
{
	FName	ColorName;
	FColor	ActualColor;
};

struct UCGAMEPLAY_API FAdrenalineChunk
{
	FColor	ChunkColor;
	FLOAT	NextStateChange, StateDuration;
	BYTE	ChunkState;
};

struct UCGAMEPLAY_API FXboxButtonCode
{
	FName	ButtonName, LayoutName;
	FStringNoInit	ButtonCode;
};

#define UCONST_MAX_ADREN_CHUNKS 10

class UCGAMEPLAY_API AUCHUD : public AHUD
{
public:
	BITFIELD	bLockedOn:1 GCC_PACK(4), bAnnGameCritical:1, bShowSafeZone:1, bDrawElements:1,
		bSelectorInitialized:1, bControllerUnplugged:1, bDoNotDrawHud:1, bDrawCompass:1, bDebugNumbers:1,
		bDebugDeadHUD:1, bDebugComboHUD:1, bDebugNegComboHUD:1, bDebugSplitscreen:1;
	TArrayNoInit<class UElement_Root*>	Elements GCC_PACK(4);
	TArrayNoInit<class UCanvasElement*>	ScoreBoardElements;
	TArrayNoInit<FColorName>	Colors;
	FColor	cHUDCold, cHUDLuke, cHUDHot, cHUDWhite, cHUDBlack, cHUDAdren, cHUDGreen, cHUDBlue, cHUDGray,
		cHUDRed, cHUDGold, cHUDFaded, cWeaponOutline, cWeaponBack, cEnemyColor, cEnemyHealthBack, cLeaderColor,
		cComboFill, cComboNegFill, cComboLine, cComboUnavailable, cComboUnavailableRecent, cVitalsBack, cAdrenPan;
	class UMaterial*	tHUD;
	class UMaterial*	debugBoxMaterial;
	TArrayNoInit<FString>	RankSuffixes;
	FStringNoInit	PausedText, ControllerUnpluggedText, PickupText, AwakenText, CoupDeGracePrefixText,
		CoupDeGraceHintText, AwakenPrefixText, NowViewingUnlockedText, NowViewingLockedText, SpectatingNone,
		AnnText;
	FLOAT	AnnStartTime, AnnDuration, AnnPositionX, AnnPositionY, CriticalAnnounceX, CriticalAnnounceY;
	class UClass*	AnnClass;
	BYTE	AnnounceFontIndex, CriticalAnnounceFontIndex;
	class UMaterial*	RewardAnnZapMaterial GCC_PACK(4);
	class UMaterial*	RewardAnnBackMaterial;
	FLOAT	NamedPlayerTime;
	class APlayerReplicationInfo*	NamedPlayerInfo;
	class APawn*	NamedPlayerPawn;
	INT	OldRemainingTime;
	FLOAT	fLastHealthPercentage, fLastSuperHealthPercentage, fLastAdrenPercentage, timeOfLockChange, lockFade,
		lastEnemyHealthPortion;
	FStringNoInit	ButtonFontName;
	class UFont*	ButtonFont;
	FLOAT	ScreenWidth, ScreenHeight;
	INT	ScreenOffsetX, ScreenOffsetY;
	FLOAT	SplitScaleX, SplitScaleY, CriticalAnnounceOffset;
	FColor	cCompassCardsRot;
	class UTexRotator*	CompassCardsRot;
	FIconPosn	pos_CompassCardsRot, pos_CompassArrow, pos_CompassObjectiveDot;
	FIconCoords	coord_CompassArrow, coord_CompassObjectDot;
	FIconPosn	pos_CompassGradientFill, pos_CompassBorder, pos_CompassInnerRing, pos_CompassLatLong,
		pos_CompassCenterDot;
	FIconCoords	coord_CompassGradientFill, coord_CompassBorder, coord_CompassInnerRing, coord_CompassLatLong,
		coord_CompassCenterDot;
	FIconPosn	pos_EnemyHealthOutline, pos_EnemyHealthBackground, pos_EnemyHealthFill, pos_EnemySuperHealthFill,
		pos_EnemyNameBackground, pos_EnemyNameOutline, pos_EnemyNameIcon, pos_EnemyName;
	FIconCoords	coord_EnemyHealthOutline, coord_EnemyHealthBackground, coord_EnemyHealthFill,
		coord_EnemySuperHealthFill, coord_EnemyNameBackground, coord_EnemyNameOutline, coord_EnemyNameIcon;
	TArrayNoInit<FIconPosn>	pos_LeaderBoard;
	TArrayNoInit<FIconCoords>	coord_LeaderBoardBackground, coord_LeaderBoardOutline;
	TArrayNoInit<FIconPosn>	pos_LeaderBoardName;
	FIconPosn	pos_Rank, pos_Spread, pos_RankText, pos_SpreadText;
	FIconCoords	coord_Rank, coord_RankFill;
	TArrayNoInit<FIconPosn>	pos_Combo, pos_NegCombo, pos_ActiveCombo, pos_ComboButtons, pos_ComboName;
	class UMaterial*	ComboIconBaseMaterial;
	BYTE	ComboIconOutlineIndexX, ComboIconOutlineIndexY, ComboIconFillIndexX, ComboIconFillIndexY;
	FIconPosn	pos_HealthBackground GCC_PACK(4), pos_HealthOutline;
	FIconCoords	coord_HealthBackground, coord_HealthOutline;
	FIconPosn	pos_HealthFill, pos_HiHealthFill;
	FIconCoords	coord_HealthFill, coord_HiHealthFill, coord_HealthSymbol;
	FIconPosn	pos_HealthSymbol;
	FLOAT	HealthAlpha, DesiredHealthAlpha, HealthUpdateRate, AdrenFillPause, AdrenPopSeconds, AdrenFadeSeconds,
		AdrenWaveSeconds, AdrenPulseCycleSeconds, AdrenWaveMultiplier, AdrenCurveMultiplier;
	FIconCoords	coord_AdrenFillLeft, coord_AdrenFillRight, coord_AdrenOutlineLeft, coord_AdrenLineRight,
		coord_AdrenChunk;
	FIconPosn	pos_AdrenFillLeft, pos_AdrenFillRight, pos_AdrenOutlineLineLeft, pos_AdrenOutlineRight,
		pos_AdrenChunk;
	FIconCoords	coord_AdrenBackground;
	FIconPosn	pos_AdrenBackgroundLeft, pos_AdrenBackgroundRight;
	FIconCoords	coord_AdrenTabOutline, coord_AdrenTabBackground;
	FIconPosn	pos_AdrenTabOutline, pos_AdrenTabBackground;
	FAdrenalineChunk	AdrenalineBlock[10];
	FIconCoords	coord_AdrenSymbol;
	FIconPosn	pos_AdrenSymbol;
	class UElement_WeaponSelector*	RaceSelector;
	class UElement_WeaponSelector*	EnergySelector;
	class UElement_WeaponSelector*	ExplosiveSelector;
	class UElement_WeaponSelector*	MeleeSelector;
	class UElement_WeaponSelector*	OldPendingRoot;
	class UElement_WeaponSelector*	OldSelectedRoot;
	class UClass*	RaceSelectorClass;
	class UClass*	EnergySelectorClass;
	class UClass*	ExplosiveSelectorClass;
	class UClass*	MeleeSelectorClass;
	class UClass*	SideBarClass;
	class UElement_WeaponIcon_SideBar*	SideBar;
	class AWeapon*	LastWeapon;
	class AWeapon*	LastPendingWeapon;
	class UClass*	TargetReticleClass;
	class UElement_TargetReticle_Locking*	TargetReticle;
	class UClass*	VoiceMenuClass;
	class UElement_VoiceMenu*	VoiceMenu;
	TArrayNoInit<FXboxButtonCode>	XboxButtons;
	FLOAT	InstructionTextY, InstructionTextScaleX, InstructionTextScaleY, XboxInstructionScaleX,
		XboxInstructionScaleY;
	void DrawCompass(UCanvas* Canvas, AUCPawn* Pawn);
	DECLARE_FUNCTION(execDrawCompass);
	void DrawFFALeaderboard(UCanvas* Canvas);
	DECLARE_FUNCTION(execDrawFFALeaderboard);
	void ResetAdrenaline();
	DECLARE_FUNCTION(execResetAdrenaline);
	void DrawIcon(UCanvas* Canvas, UMaterial* Image, Script::Optional<FIconCoords> Coords, Script::Optional<FIconPosn> Posn);
	DECLARE_FUNCTION(execDrawIcon);
	void DrawComboMenu(UCanvas* Canvas, AUCPawn* Pawn);
	DECLARE_FUNCTION(execDrawComboMenu);
	void DrawVitals(UCanvas* Canvas, APawn* Pawn);
	DECLARE_FUNCTION(execDrawVitals);
	FColor GetColor(FName Name);
	DECLARE_FUNCTION(execGetColor);
	DECLARE_CLASS(AUCHUD, AHUD, CLASS_Transient | CLASS_Config, UCGameplay)
	virtual void Spawned();
	void execDrawAtSide(FFrame& Stack, RESULT_DECL);
private:
	INT GetCompassSide() const;
	INT GetLeaderboardSide() const;
	UBOOL IsSplit() const;
	void DrawPart(UCanvas* Canvas, UMaterial* Image, FIconCoords& Coords, const FIconPosn& Posn);
	void DrawMirrored(UCanvas* Canvas, const FIconCoords& Coords, const FIconPosn& Posn);
	void DrawFrames(UCanvas* Canvas, APawn* Pawn);
	void DrawHealth(UCanvas* Canvas, APawn* Pawn);
	void DrawAdrenaline(UCanvas* Canvas, APawn* Pawn);
	void DrawNumbers(UCanvas* Canvas, APawn* Pawn);
	void DrawActiveCombos(UCanvas* Canvas, AUCPawn* Pawn);
	void DrawComboIcon(UCanvas* Canvas, AUCCombo* Look, FLOAT Used, const FIconPosn& Place, FName Line, FName Fill);
	void DrawComboButton(UCanvas* Canvas, INT Slot, FLOAT CenterX, FLOAT CenterY, const FString& Title);
	void StepAdrenalineBlock(INT Index);
	void SetBlockState(FAdrenalineChunk& Block, BYTE State, FLOAT Duration) const;
	void SetBlockStates(INT Last, BYTE State, FLOAT Duration, FLOAT DelayPerBlock);
	FLOAT GetBlockProgress(const FAdrenalineChunk& Block) const;
	UFont* GetSmallFont();
};

enum EIdleState
{
	IS_Still = 0,
	IS_Moving = 1,
	IS_Falling = 2,
	IS_MAX = 3,
};
struct UCGAMEPLAY_API FWeaponInfo
{
	FLOAT	BasePriAccuracy, BaseAltAccuracy;
	FRange	PriFireDelay, AltFireDelay, PriBurstCnt, AltBurstCnt, WeaponRange, OptimalRange;
};

class UCGAMEPLAY_API AUCWeapon : public AWeapon
{
public:
	BITFIELD	bReadyToFire:1 GCC_PACK(4), bAllowAltFire:1, bDidComboFlag:1, bComboAvailable:1, bLobWeapon:1,
		bSuspendFire:1, bSuspendAltFire:1, bReleaseFireAfterCombo:1, bReleaseAltFireAfterCombo:1,
		bUDamageActive:1, bFiredLeft:1, bFireStart:1, bDodgeIdle:1, bOverrideHandBusyBone_Right:1,
		bOverrideHandBusyBone_Left:1, bFullFireSequence:1, bAltFullFireSequence:1, bAltFiring:1,
		bLinkHandsOverride:1, bNoHands:1, bActiveIdleAnim:1, bPlayBusyFireSound:1, bPlayWhip:1,
		bTraceThruPlayers:1, bUsePlayerAimInfo:1, bUpdateAttachServerOnly:1, bAIRequestingFire:1, bUsedLastHit:1,
		bCancelFireRumble:1, bDebugLink:1, bDebugAI:1, bDebugInput:1, bDebugAim:1, bDebugState:1;
	FName	BusyChannelBone GCC_PACK(4), BusyChannelBoneExtra;
	BYTE	WeaponAnimType;
	TArrayNoInit<FName>	FireAnim GCC_PACK(4), AltFireAnim, PreFireAnim, PreAltFireAnim, PostFireAnim,
		PostAltFireAnim, StillIdleAnim, BigTwitchIdleAnim, SmallTwitchIdleAnim;
	FName	SelectAnim, LowerAnim, MoveIdleAnim, DodgeIdleAnim[4];
	FLOAT	SelectRate, DownRate, PreFireRate, PostFireRate, BigTwitchFreq, SmallTwitchFreq,
		ActiveIdleRefreshTime, MinMoveIdleVelocity, NextIdleMoveTime, IdleJerkDelay, BusyBlendInTime,
		MovementBlendInTime, BusyBlendOutTime, MovementBlendOutTime;
	class UForceFeedbackWaveform*	PreFireRumble;
	class UForceFeedbackWaveform*	PreAltFireRumble;
	class UForceFeedbackWaveform*	FireRumble;
	class UForceFeedbackWaveform*	AltFireRumble;
	class UForceFeedbackWaveform*	PostFireRumble;
	class UForceFeedbackWaveform*	PostAltFireRumble;
	class UForceFeedbackWaveform*	ComboFireRumble;
	FName	OldStateName;
	class UMaterial*	SavedRimLight;
	BYTE	IdleAnimState;
	FStringNoInit	LinkHandsOverride GCC_PACK(4), HandAnimAbbrev;
	FName	PostFireSound, PostAltFireSound, BusyFireSound, BusyAltFireSound, AltFireSound, PreAltFireSound,
		PreFireSound, UDamageFireSound;
	FLOAT	UDamageLoopingFireSoundRate;
	FRotator	RandomFireCone, AltRandomFireCone;
	FVector	RandomFireOffset, AltRandomFireOffset;
	FLOAT	TargetFOV_Lat, TargetFOV_Vert, FrictionScale_Lat, FrictionScale_Vert, AdhesionScale_Lat,
		AdhesionScale_Vert, AutoAimFOV_Lat, AutoAimFOV_Vert, AltAutoAimFOV_Lat, AltAutoAimFOV_Vert;
	FRange	AutoAimRange, AltAutoAimRange;
	FLOAT	AltTraceDist;
	TArrayNoInit<FString>	ResEffectClass, DeResEffectClass;
	TArrayNoInit<FName>	ResEffectBone, DeResEffectBone;
	TArrayNoInit<FString>	ExtraEffectClassName;
	TArrayNoInit<class UClass*>	ExtraEffectClass;
	TArrayNoInit<class AActor*>	ExtraEffect;
	class AActor*	UDamEffect;
	BYTE	yFireSuspendPress, yAltFireSuspendPress;
	FVector	OldInstYaw GCC_PACK(4);
	class AActor*	LastHitActor;
	FVector	LastHitLocation, LastHitNormal;
	FLOAT	KnockBackDuration, KnockBackDirX, KnockBackDirY;
	FWeaponInfo	WeaponParams;
	INT	BurstCnt;
	BYTE	AIFireMode;
	FLOAT	BotShootFOV GCC_PACK(4);
	class UClass*	extraTargetClass;
	class UCrosshair_Base*	ScriptedCrosshair;
	FStringNoInit	ScriptedCrosshairClassName;
	class UClass*	ScriptedCrosshairClass;
	FName	CrosshairFireScript, CrosshairAltFireScript;
	FLOAT	fCrosshairDrawScale, CrossHairAlpha, LastAimingAtFriendlyTime;
	class UScriptObject*	ComboWatcher;
	FLOAT	SplitScreenDisplayFOVScale;
	FAnimInfo GetAnimInfo(FName Sequence, Script::Optional<FLOAT> Rate, Script::Optional<FLOAT> CurrentFrame);
	DECLARE_FUNCTION(execGetAnimInfo);
	void eventGetFirstPersonAssetList(TArray<FString>& out_List)
	{ Script::Event<void, TArray<FString>&>(this, UCGAMEPLAY_GetFirstPersonAssetList, out_List); }
	DECLARE_CLASS(AUCWeapon, AWeapon, CLASS_Config | CLASS_NativeReplication, UCGameplay)
	INT* GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
};

struct UCGAMEPLAY_API FReflectData
{
	INT	Level;
	FRange	TimeRange, FOVRange, Angle;
	FLOAT	AngleDeviation, AngleFallOff;
	FRange	HurtScale, PushScale, StunScale, damageScale, AdrenReward, SpeedScale;
	FLOAT	LeadPct, HomeSpeed;
};

struct UCGAMEPLAY_API FDamageNotifierInfo
{
	class UClass*	NotifierClass;
	class AUCNotifier*	Notifier;
	FName	AttachBoneName;
	FVector	TraceOffset;
	INT	NumTraces;
	BITFIELD	bIgnoreWorldHit:1 GCC_PACK(4);
};

struct UCGAMEPLAY_API FSAttackInfo
{
	BYTE	AttackType;
	FLOAT	Weight GCC_PACK(4);
};

class UCGAMEPLAY_API AUCWeap_Melee : public AUCWeapon
{
public:
	BITFIELD	bHighDamageMeleeWeapon:1 GCC_PACK(4), bSuspendAttack:1, bFinishAttackInitalized:1,
		bCharFinishActive:1, bRandFinishActive:1, bForceCancelFinishAttack:1, bDidSpinAttack:1,
		bUseShieldEnergy:1, bNoShieldWithFlag:1, bCanReflectProjectiles:1, bReflectProjSpawnedAfterStart:1,
		bUseReflectEnergy:1, bBonusAdded:1, bLastAttackHitPawn:1, bSpecialFinishAttack:1, bDebugReflect:1,
		bDebugDamage:1, bDebugShield:1;
	class AUCMeleeAttack*	CurrentAttack GCC_PACK(4);
	TArrayNoInit<FReflectData>	ProjReflectList;
	FLOAT	ReflectProjDelay;
	TArrayNoInit<FReflectData>	InstReflectList;
	FLOAT	LastReflectStartTime, LastPerfectReflectTime, LastReflectSoundTime;
	FName	ReflectLevelSound[3], ReflectTypeSound[3];
	class UClass*	ReflectLevelEmitterClass[3];
	class UForceFeedbackWaveform*	ReflectLevelForceFeedback[3];
	FColor	ReflectLevelColor[3];
	FLOAT	ReflectProjFOV, ReflectMeleeFOV, ReflectInstFOV, ReflectionWidth, ReflectionTime, ActiveReflectTime,
		BonusReflectTime, BonusTimeOut, ReflectionDelay;
	INT	CancelOnReflectLevel;
	FLOAT	DrainPerFailReflect;
	BYTE	ReflectSuccessCount, FinishActiveCount;
	FLOAT	ShieldEnergy GCC_PACK(4), DrainPerSecond, RegenPerSecond, MinShieldEnergy, DrainPerBump,
		NextBumpTime, FlagShieldDrainMultiplier;
	class UClass*	StunEffectCombo;
	FName	ReflectSound, HitWorldSound, HitPlayerSound, NoShieldSound;
	TArrayNoInit<FDamageNotifierInfo>	Notifiers;
	FLOAT	GroundSpeedModifier, GroundSpeedBonus, GroundSpeedBonusDuration;
	class UClass*	LightAttack;
	class UClass*	HeavyAttack;
	class UClass*	JumpAttack;
	class UClass*	FinishAttack;
	class UClass*	PounceAttack;
	INT	FinishHijackKey, FinishHijackIndex;
	FInputMatchRequest	FinishAttackRequest;
	INT	NumRandomInputs;
	TArrayNoInit<class UClass*>	SpinAttacks;
	INT	SpinAttackIdx;
	FLOAT	LastAttackTime, LastAttackEndTime;
	FName	ShieldOnSound, RaiseShieldSound, LowerShieldSound, BreakShieldSound;
	class UForceFeedbackWaveform*	HitWorldRumble;
	class UForceFeedbackWaveform*	HitPlayerRumble;
	class UForceFeedbackWaveform*	ShieldOnRumble;
	class UForceFeedbackWaveform*	ShieldFailRumble;
	FRange	AI_ShieldRange;
	FLOAT	AI_ShieldTime;
	DECLARE_CLASS(AUCWeap_Melee, AUCWeapon, CLASS_Config, UCGameplay)
	NO_DEFAULT_CONSTRUCTOR(AUCWeap_Melee)
};

class UCGAMEPLAY_API AUCWeaponAttachment : public AWeaponAttachment
{
public:
	class UClass*	InventoryClass;
	BITFIELD	bReplicateFXVars:1 GCC_PACK(4), bPersistentEmitter:1, bServerOnlyEmitter:1, bClientOnlyEmitter:1,
		bAttachToBone:1, bSpawnAtBone:1, bSpawnAtLocation:1, bUse1stPerson:1, bInFirstPerson:1,
		bUpdateThirdPersonEffects:1, bIgnorePlayFiring:1, bAlwaysSpawnEffect:1;
	class UClass*	FX_Class GCC_PACK(4);
	class AEmitter*	FX_Emitter;
	FName	FX_Bone, FX_Bone_1P;
	FVector	FX_RelativeLoc, FX_RelativeLoc_1P;
	FRotator	FX_RelativeRot;
	class AActor*	ExtraEffect;
	FStringNoInit	ResEmitterClass, DeResEmitterClass;
	FName	ResEmitterBone, DeResEmitterBone;
	INT	AlphaActorIndex;
	FLOAT	AlphaTimer, StartScaleDistance, EndScaleDistance, MaxDistanceScaling;
	class AActor*	FX_Actor;
	FVector	FX_Location, FX_Normal;
	class UStaticMesh*	LoadedStaticMesh;
	TArrayNoInit<FDLOInfo>	GeneralDLOList, SpecificDLOList;
	DECLARE_CLASS(AUCWeaponAttachment, AWeaponAttachment, CLASS_Transient | CLASS_Config | CLASS_NativeReplication, UCGameplay)
	UBOOL Tick(FLOAT DeltaSeconds, ELevelTick TickType);
	INT* GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
};

enum EMovementState
{
	MS_None = 0,
	MS_Up = 1,
	MS_Down = 2,
	MS_WallFall = 3,
	MS_PreLand = 4,
	MS_Land = 5,
	MS_MAX = 6,
};
enum EWeaponAnimType
{
	WAT_Race = 0,
	WAT_Rifle = 1,
	WAT_Melee = 2,
	WAT_MAX = 3,
};
struct UCGAMEPLAY_API FAlphaActorInfo
{
	class AActor*	AlphaActor;
	BITFIELD	bUseTeamColor:1 GCC_PACK(4);
	TArrayNoInit<class UMaterial*>	BaseSkins GCC_PACK(4);
	TArrayNoInit<class UColorModifier*>	Modifiers;
	TArrayNoInit<class UFinalBlend*>	FinalBlends;
	BITFIELD	bForceAlpha:1 GCC_PACK(4);
	INT	ForceAlpha GCC_PACK(4);
};

struct UCGAMEPLAY_API FRotateBoneByViewItem
{
	FName	BoneName;
	FRotator	Up, Center, Down;
	BYTE	WAT;
	FLOAT	Alpha GCC_PACK(4);
};

#define UCONST_UBANIM_REFLECT_Active 2
#define UCONST_FBANIM_Death_HeadShot 151
#define UCONST_FBANIM_MELEE_ATTACK 50
#define UCONST_FBANIM_WALLJUMP_Rt 22
#define UCONST_FBANIM_WALLJUMP_Lft 21
#define UCONST_FBANIM_WALLJUMP_Bwd 20
#define UCONST_FBANIM_WALLJUMP_Fwd 19
#define UCONST_FBANIM_FLIP_Rt 18
#define UCONST_FBANIM_FLIP_Lft 17
#define UCONST_FBANIM_FLIP_Bwd 16
#define UCONST_FBANIM_FLIP_Fwd 15
#define UCONST_FBANIM_DODGE_Rt 14
#define UCONST_FBANIM_DODGE_Lft 13
#define UCONST_FBANIM_DODGE_Bwd 12
#define UCONST_FBANIM_DODGE_Fwd 11
#define UCONST_FBANIM_DBLJUMP_Up 10
#define UCONST_FBANIM_DBLJUMP_Rt 9
#define UCONST_FBANIM_DBLJUMP_Lft 8
#define UCONST_FBANIM_DBLJUMP_Bwd 7
#define UCONST_FBANIM_DBLJUMP_Fwd 6
#define UCONST_FBANIM_JUMP_Up 5
#define UCONST_FBANIM_JUMP_Rt 4
#define UCONST_FBANIM_JUMP_Lft 3
#define UCONST_FBANIM_JUMP_Bwd 2
#define UCONST_FBANIM_JUMP_Fwd 1
#define UCONST_FBANIM_None 0

class UCGAMEPLAY_API AUCPawn : public AUnrealPawn
{
public:
	BITFIELD	bForceMelee:1 GCC_PACK(4), bInvis:1, bOldInvis:1, bUDamage:1, bOldUDamage:1, bDisplacement:1,
		bOldDisplacement:1, bVampire:1, bNimble:1, bSunFlare:1, bIronSpirit:1, bOldIronSpirit:1, bQuakeRun:1,
		bAllowedToGib:1, bGibbed:1, bWraith:1, bOldWraith:1, bSilent:1, bOldSilent:1, bComboShield:1,
		bOldComboShield:1, bMeleeSetPhysicsNone:1, bAllowMeleeJumpAttack:1, bFlashHead:1,
		bBodyUseLightingForSpecular:1, bHeadUseLightingForSpecular:1, bLoopFullBodyAnim:1, bLoopUpperBodyAnim:1,
		bSuperUpperBodyAnim:1, bDodgeClimb:1, bAirDodge:1, bPlayWallDodgeEffect:1, bNoDeRes:1, bDeRes:1,
		bInstantDeRes:1, bDeResAfterAnim:1, bOrganicCreature:1, bOldIsShielded:1, bImmuneToNegCombo:1, bStepped:1,
		bCanBeStunned:1, bWasWalking:1, bHeadShotAnim:1, bSpawnProtection:1, bOldSpawnProtection:1, bDisplayCDG:1,
		bPlayNextDoubleDodgeSound:1, bCanBeShieldBumped:1, bDebugShield:1, bDebugOptions:1, bDebugBoost:1,
		bDebugCombo:1, bDebugInv:1, bDebugDeath:1, bDebugHeadShots:1;
	FLOAT	LowHealthPct GCC_PACK(4);
	FStringNoInit	sCharacterName;
	class UClass*	SpeciesClass;
	class AController*	OldController;
	TArrayNoInit<class UClass*>	ComboList;
	TArrayNoInit<BYTE>	ComboListValid;
	class AUCCombo*	CurrentCombo;
	INT	NumCurrentCombos;
	FName	UDamageAnim;
	BYTE	ComboShieldDmgType;
	class UClass*	ComboShieldHitEffect GCC_PACK(4);
	FLOAT	ComboShieldImpactDist;
	class UClass*	ComboIronSpirit3pMeshClass;
	class UMaterial*	InvisMaterial;
	class UMaterial*	UDamageMaterial;
	class UMaterial*	IronSpiritMaterial;
	class UMaterial*	WraithMaterial;
	class UMaterial*	SilentMaterial;
	TArrayNoInit<FAlphaActorInfo>	AlphaActors;
	FStringNoInit	ShieldClassString;
	FVector	ShieldOffset;
	class AUCShield*	Shield;
	FLOAT	HealthPickupScale, WeaponAttachmentScale;
	class AUCWeap_Melee*	MeleeWeapon;
	class AUCWeapon*	EnergyWeapon;
	class AUCWeapon*	ExplosiveWeapon;
	class AUCWeapon*	RaceWeapon;
	FLOAT	fMeleeKnockbackScale;
	class APickupNotifier*	PickupNotifier;
	class UMaterial*	DamageFlashSkin;
	class UMaterial*	DamageFlashSuperSkin;
	class UMaterial*	SavedRimLight;
	class UMaterial*	SavedHeadRimLight;
	BYTE	DamageFlashCount, OldDamageFlashCount;
	FLOAT	DamageFlashTime GCC_PACK(4);
	BYTE	WeaponAnimType, LastWeaponAnimType;
	FLOAT	WeaponAnimRateScale GCC_PACK(4);
	INT	FullBodyID, FullBodyCnt, LastFullBodyID;
	FName	FullBodyAnim, FallingAnim, PreLandAnim, LandingAnim;
	INT	FullBodyLoopCount;
	FLOAT	FullBodyBlendTime, AuxFullBodyBlendTime, FullBodyRate;
	FName	UpperBodyAnim;
	INT	UpperBodyLoopCount;
	FLOAT	UpperBlendInTime, UpperBlendOutTime, UpperBodyRate;
	INT	UpperBodyID, UpperBodyCnt;
	BYTE	MovementState;
	FLOAT	MinFlipLandingTime GCC_PACK(4), MinDblJumpLandingTime, LandingPuffVelocity, MaxStationaryVelocity,
		fFallDamageRate, fWaterFallSlowdown;
	TArrayNoInit<FString>	AnimationSets;
	FStringNoInit	CharacterPrefix;
	FName	ReloadAnim, RaceChargeStartAnim, RaceChargeCancelAnim, RaceChargeCancel2Anim, RaceChargeHoldAnim,
		RaceChargeFireAnim, RaceToRifleAnim, RaceToRaceAnim, RaceToMeleeAnim, RifleToRaceAnim, RifleToRifleAnim,
		RifleToMeleeAnim, MeleeToRaceAnim, MeleeToRifleAnim, MeleeToMeleeAnim, ReflectActiveAnim, ShieldBlockAnim;
	INT	MultiJumpRemaining, MaxMultiJump;
	FLOAT	ExtraMultiJumpAdrenCost;
	INT	MultiJumpBoost;
	FLOAT	MultiJumpApex, DodgeSpeedZ, DodgeSpeedFactor, fDodgeDelayTime, fAirDodgeDelayTime,
		fWallDodgeDelayTime, WallJumpTestDist, NextDodgeTime, NextWallDodgeTime, fDodgeTraceDist,
		fDodgeAngleScale;
	FVector	LastDodgeDir;
	INT	WallDodgeCount;
	FVector	WallDodgeEffectLocation, WallDodgeEffectNormal;
	class UClass*	HandsClass;
	class AUCHands*	Hands;
	class UClass*	HeadClass;
	FStringNoInit	HeadMeshString, HeadSkinString;
	class AUCHead*	Head;
	TArrayNoInit<FString>	BodySkinStrings;
	FStringNoInit	BodyMeshString;
	class AActor*	HeadShotEffect;
	FLOAT	DeResTime, DeResGravScale, DeResFriction, DeResStartDelay, DeResPopUp;
	class AUCTeleport*	Teleport;
	class UMaterial*	DissolveMaterial;
	class UMaterial*	HeadDissolveMaterial;
	TArrayNoInit<FName>	DblJumpEmitterBone;
	TArrayNoInit<class UClass*>	DblJumpEmitterClass;
	class UClass*	LandingPuffClass;
	class UClass*	BreathEmitterClass;
	class AUCEmitter*	BreathEmitter;
	FLOAT	NextBoundaryEffectTime;
	TArrayNoInit<class AActor*>	FirstPersonComboEffect;
	class UStaticMesh*	HeadShotStaticMesh;
	INT	OldUpperBodyCnt, OldFullBodyCnt;
	BYTE	OldWeaponAnimType;
	TArrayNoInit<FName>	FootStepSounds GCC_PACK(4);
	FName	JumpSound, DoubleJumpSound, LandSound, WaterLandSound, DodgeSound, BulletWhipSound, PainSnd,
		DeathSnd, GibSound;
	TArrayNoInit<FString>	TeamSkins, TeamHeadSkins;
	FStringNoInit	OverrideSkin;
	FLOAT	StartScaleDistance, EndScaleDistance, MaxDistanceScaling;
	TArrayNoInit<FRotateBoneByViewItem>	RotateBoneByView;
	FLOAT	DebugSpinePitchAlpha;
	BITFIELD	bSetupTeamSkins:1 GCC_PACK(4), bSetupMeshesAndSkins:1;
	TArrayNoInit<class AUCSP_Trigger*>	UCSPTriggerList GCC_PACK(4);
	class UScriptObject*	DeathWatcher;
	class UScriptObject*	HitWatcher;
	class UScriptObject*	ComboWatcher;
	class UScriptObject*	AmmoWatcher;
	FStringNoInit	VoicePackName;
	TArrayNoInit<FDLOInfo>	GeneralDLOList, SpecificDLOList, NonTeamGameDLOList, TeamGameDLOList;
	void ApplyAlphaSkins();
	DECLARE_FUNCTION(execApplyAlphaSkins);
	INT AddAlphaActor(AActor* Actor, Script::Optional<UBOOL> UseTeamColor, Script::Optional<UBOOL> CopySkins);
	DECLARE_FUNCTION(execAddAlphaActor);
	INT GetAlphaActorIdx(AActor* Actor);
	DECLARE_FUNCTION(execGetAlphaActorIdx);
	void eventShieldInactive()
	{ Script::Event<void>(this, UCGAMEPLAY_ShieldInactive); }
	void eventShieldActive()
	{ Script::Event<void>(this, UCGAMEPLAY_ShieldActive); }
	void eventSetFullBodyAnim(INT NewAnim)
	{ Script::Event<void, INT>(this, UCGAMEPLAY_SetFullBodyAnim, NewAnim); }
	void eventSetUpperBodyAnim(INT NewAnim)
	{ Script::Event<void, INT>(this, UCGAMEPLAY_SetUpperBodyAnim, NewAnim); }
	void eventPlayDoubleDodge(BITFIELD bPlaySound)
	{ Script::Event<void, BITFIELD>(this, UCGAMEPLAY_PlayDoubleDodge, bPlaySound); }
	void eventPlayDodge()
	{ Script::Event<void>(this, UCGAMEPLAY_PlayDodge); }
	void eventPlayDoubleJump()
	{ Script::Event<void>(this, UCGAMEPLAY_PlayDoubleJump); }
	void eventSetWeaponAnimType(BYTE newWAT)
	{ Script::Event<void, BYTE>(this, UCGAMEPLAY_SetWeaponAnimType, newWAT); }
	void eventSetupMeshesAndSkins()
	{ Script::Event<void>(this, UCGAMEPLAY_SetupMeshesAndSkins); }
	void eventClientUpdateAlphaActors()
	{ Script::Event<void>(this, UCGAMEPLAY_ClientUpdateAlphaActors); }
	void eventRemoveAlphaActor(INT AlphaIdx, BITFIELD bKeepEntry)
	{ Script::Event<void, INT, BITFIELD>(this, UCGAMEPLAY_RemoveAlphaActor, AlphaIdx, bKeepEntry); }
	DECLARE_CLASS(AUCPawn, AUnrealPawn, CLASS_Config | CLASS_NativeReplication, UCGameplay)
	INT* GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	UBOOL Tick(FLOAT DeltaSeconds, ELevelTick TickType);
	void TickSpecial(FLOAT DeltaSeconds);
	void UpdatePawnSpinePitch(FLOAT DeltaTime);
	void PostScriptDestroyed();
	FVector GetExtendedCylinder()	{ return FVector(75.f, 75.f, 100.f); }
private:
	void ReplicateAdrenaline();
	void RegainAdrenaline(FLOAT DeltaSeconds);
	void PrepareLook();
	void UpdateLook();
	void ShowRimLight(UMaterial* Light);
	void RestoreRimLight();
	void UpdateNetAnimations();
	UBOOL PlayRemoteMove();
	void ScaleByDistance();
};

class UCGAMEPLAY_API APickupNotifier : public AActor
{
public:
	class APickup*	Pickup;
	DECLARE_CLASS(APickupNotifier, AActor, CLASS_Config, UCGameplay)
	NO_DEFAULT_CONSTRUCTOR(APickupNotifier)
};

enum EProjType
{
	PT_Energy = 0,
	PT_Explosive = 1,
	PT_Other = 2,
	PT_MAX = 3,
};

class UCGAMEPLAY_API AUCProjectile : public AProjectile
{
public:
	BYTE	ProjType;
	BITFIELD	bEMPDestroys:1 GCC_PACK(4), bEMPExplode:1, bRepulsable:1, bCanHitInstigator:1, bExploded:1,
		bDestroyByLifeSpan:1, bReflectable:1, bTrailRotationByVelocity:1, bInitRandomRotation:1,
		bDamageHiddenActors:1, bExplodeOnInstigatorDeath:1, bAlwaysExplode:1, bComboReplaceTrails:1,
		bHomeToTarget:1, bHomeToLocation:1, bPerfectHome:1, bIsGuided:1, bRotationByVelocity:1,
		bRotationInverted:1, bDestroyTrailOnLand:1, bSmoothKillTrail:1, bNoTrails:1, bTrailsDelayed:1,
		bCancelComboOnDestroy:1, bDisplayReflectIcon:1, bImpactedPlayer:1, bDebugDamage:1, bDebugReflect:1;
	class AActor*	HomeTarget GCC_PACK(4);
	FVector	HomeLocation;
	FLOAT	HomeLeadPct, HomeAccelScale;
	FRange	spinRate, SpeedRange;
	FLOAT	NextReflectTime;
	BYTE	ReflectCount, OldReflectCount;
	FLOAT	BadReflectDetonateTime GCC_PACK(4), GoodReflectDetonateTime;
	class AActor*	LastHit;
	class UClass*	TrailEmitterClass;
	TArrayNoInit<class AEmitter*>	TrailEmitter;
	class UClass*	ExplosionEmitterClass;
	class AEmitter*	ExplosionEmitter;
	class UClass*	CollisionActorClass;
	FVector	ExploLocation, ExploNormal;
	FLOAT	VelocityDampingFactor, TrailSpawnDelay, DrawDelay, StunTime;
	INT	Health;
	TArrayNoInit<class UClass*>	ShotDownTypes;
	FVector	TravelDirection;
	class AUCCombo*	Combo;
	FLOAT	ReflectAdrenBonus[3];
	FColor	ReflectIconColor;
	class UMaterial*	ReflectIcon;
	FVector	ReflectDir;
	FLOAT	ReflectRatio;
	INT	ReflectDataIdx;
	class UClass*	ReflectWpnClass;
	class APawn*	ReflectTarget;
	FName	ImpactPlayerSound, RicochetSound;
	FStringNoInit	UDamageTrailEmitterClass, VampireTrailEmitterClass;
	FName	TravelCue;
	class AAvoidMarker*	FearSpot;
	void eventSpawnExtraFX(const FString& ClassString)
	{ Script::Event<void, FString>(this, UCGAMEPLAY_SpawnExtraFX, ClassString); }
	DECLARE_CLASS(AUCProjectile, AProjectile, CLASS_Transient | CLASS_Config | CLASS_NativeReplication, UCGameplay)
	INT* GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	void PreNetReceive();
	void PostNetReceive();
	UBOOL Tick(FLOAT DeltaSeconds, ELevelTick TickType);
	FVector GetExtendedCylinder()	{ return bUseExtendedCollision ? FVector(48.f, 48.f, 48.f) : AActor::GetExtendedCylinder(); }
private:
	void SteerTo(const FVector& Place, const FVector& PlaceAhead);
};

class UCGAMEPLAY_API AUCAmbient_Creature : public ARootMotionActor
{
public:
	FName	LoopAnimation;
	FLOAT	Rate, InitialDelay;
	class AUCAmbient_Creature*	AnimationInstance;
	BITFIELD	bUsePivotOscillation:1 GCC_PACK(4), bBacktrack:1;
	FRangeVector	OscRange GCC_PACK(4);
	FLOAT	OscLoopDuration, OscSpeed, OscTimer;
	INT	OscDirection;
	class AShadowProjector*	PlayerShadow;
	BITFIELD	bPlayerShadows:1 GCC_PACK(4), bBlobShadow:1;
	FVector	LightDirection GCC_PACK(4);
	FLOAT	LightDistance, MaxTraceDistance;
	BYTE	ShadowDetail;
	BITFIELD	bDisableBlobAtDistance:1 GCC_PACK(4);
	DECLARE_CLASS(AUCAmbient_Creature, ARootMotionActor, CLASS_Config, UCGameplay)
	void TickSpecial(FLOAT DeltaSeconds);
};

class UCGAMEPLAY_API AUCCombo : public AActor
{
public:
	BITFIELD	bInfiniteAdrenaline:1 GCC_PACK(4), bInstantDuration:1, bIsStackable:1, bEffectsStackable:1,
		bNegativeCombo:1, bCancelOnStun:1, bCancelOnUnstun:1, bCancelOnHeal:1, bAttachToOwner:1,
		bOwnerThirdPerson:1, bNoDraw:1, bAllowWhenStunned:1, bKillEmitters:1, bInfiniteDuration:1, bPowerup:1,
		bPowerupStackable:1, bForced:1, bAnnounceToInstigator:1, bIgnoreForStats:1, bOnlyInView:1, bHasFlag:1,
		bAttachPersistent:1, bAttachActivation:1, bAttachTermination:1, bActivationCast:1, bTerminationCast:1;
	class UClass*	PersistentEffectClass GCC_PACK(4);
	class UClass*	ActivationEffectClass;
	class UClass*	TerminationEffectClass;
	FName	PersistentEffectBone, ActivationEffectBone, TerminationEffectBone;
	FVector	PersistentLocOffset, ActivationLocOffset, TerminationLocOffset;
	FRotator	PersistentRotOffset, ActivationRotOffset, TerminationRotOffset;
	class AActor*	PersistentEffect;
	FLOAT	PersistentEffectDelay;
	INT	OwnerHijackKey, OwnerHijackIndex;
	class UClass*	SceneManagerClass;
	FLOAT	AdrenalineCost, Duration, TotalDuration, LastDuration;
	class AUCCombo*	NextCombo;
	FName	ActivateSound, TerminationSound, FadingSound, LoopingSound, WeaponOverlaySound;
	FLOAT	FadeTimeThreshold;
	FName	ComboAnnouncement;
	FLOAT	ComboAnnounceRadius, ComboAnnounceDelay;
	class UMaterial*	IconMaterial;
	BYTE	IconIndexX, IconIndexY;
	class UClass*	PersistentEffectClass_1p GCC_PACK(4);
	class UClass*	ActivationEffectClass_1p;
	class UClass*	TerminationEffectClass_1p;
	class UClass*	NegativeComboClass;
	FStringNoInit	PickupClass, ExecMessage, ComboTitle, ComboDescription;
	FLOAT	FlagDurationModifier;
	TArrayNoInit<FString>	ComboFailStrings;
	FName	StatsName;
	void eventDrawCombo(class UCanvas* Canvas, class AUCHUD* HUD)
	{ Script::Event<void, class UCanvas*, class AUCHUD*>(this, UCGAMEPLAY_DrawCombo, Canvas, HUD); }
	DECLARE_CLASS(AUCCombo, AActor, CLASS_Config | CLASS_NativeReplication, UCGameplay)
	void CreateRecentMap(TMap<_WORD, TArray<BYTE>*>& RecentMap);
	INT* GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
};

class UCGAMEPLAY_API AUCHead : public AActor
{
public:
	class AUCTeleport*	HeadTeleport;
	class UMaterial*	HeadDissolveMaterial;
	FLOAT	DeResTime;
	class UClass*	TeleportClass;
	DECLARE_CLASS(AUCHead, AActor, CLASS_Transient | CLASS_Config, UCGameplay)
	UBOOL IsNoRender(const UPlayer* Viewport) const;
};

class UCGAMEPLAY_API AUCManualJumpPad : public AActor
{
public:
	TArrayNoInit<FName>	JumpTargets;
	FVector	JumpVelocity;
	FName	JumpSound;
	BITFIELD	bAutomaticJumpVelocity:1 GCC_PACK(4);
	class ANavigationPoint*	myMarker GCC_PACK(4);
	DECLARE_CLASS(AUCManualJumpPad, AActor, CLASS_Config, UCGameplay)
	INT AddMyMarker(AActor* Builder);
	void RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);
private:
	void ConnectTargets(AScout* Scout);
	void ChooseVelocity(AScout* Scout);
};

class UCGAMEPLAY_API AUCShield : public AActor
{
public:
	class UClass*	OnEffectClass;
	class AEmitter*	OnEffect;
	class UClass*	HandEffectClass;
	class AEmitter*	HandEffect[2];
	class UClass*	HitEffectClass;
	class UClass*	BrokenEffectClass;
	class UClass*	FailedEffectClass;
	class UClass*	BumpEffectClass;
	FName	ImpactSound;
	FLOAT	ShieldFOV, damageScale, MomentumScale, MeleeMomentumScale, PushBackStrength, PopBackStrength,
		MovementScale;
	class UScriptObject*	BlockWatcher;
	DECLARE_CLASS(AUCShield, AActor, CLASS_Config, UCGameplay)
	NO_DEFAULT_CONSTRUCTOR(AUCShield)
};

class UCGAMEPLAY_API UUCScreenBerserk : public UCameraEffect
{
public:
	FLOAT	LastFrameTime, ElapsedTime;
	class UMaterial*	RemapTexture;
	class UMaterial*	RemapMask;
	FLOAT	BerserkFadeTime;
	BITFIELD	bFading:1 GCC_PACK(4);
	FLOAT	ElapsedBerserkFadeTime GCC_PACK(4), BerserkFadeDirection;
	DECLARE_CLASS(UUCScreenBerserk, UCameraEffect, 0, UCGameplay)
	void PreRender(UViewport* Viewport, FRenderInterface* RI);
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
	NO_DEFAULT_CONSTRUCTOR(UUCScreenBerserk)
};

class UCGAMEPLAY_API UUCScreenBlur : public UCameraEffect
{
public:
	class UPSBlurMaterial*	BlurMaterial;
	FLOAT	BlurTime, LastBlurTime;
	DECLARE_CLASS(UUCScreenBlur, UCameraEffect, 0, UCGameplay)
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
	NO_DEFAULT_CONSTRUCTOR(UUCScreenBlur)
};

class UCGAMEPLAY_API UUCScreenLiandri : public UCameraEffect
{
public:
	class UMaterial*	Noise1;
	class UMaterial*	Noise2;
	class UMaterial*	Noise3;
	FLOAT	LastFrameTime, ElapsedTime, FadeInTime, FadeOutTime, BlendAmount;
	BITFIELD	bIsFading:1 GCC_PACK(4), bFadeIn:1;
	DECLARE_CLASS(UUCScreenLiandri, UCameraEffect, 0, UCGameplay)
	void PreRender(UViewport* Viewport, FRenderInterface* RI);
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
	NO_DEFAULT_CONSTRUCTOR(UUCScreenLiandri)
};

enum EMenuPauseFadeMode
{
	MPFM_NoFade = 0,
	MPFM_FadeIn = 1,
	MPFM_FadeOut = 2,
	MPFM_MAX = 3,
};

class UCGAMEPLAY_API UUCScreenMenuPause : public UCameraEffect
{
public:
	class UMaterial*	RemapTexture;
	FLOAT	FadeTime;
	BITFIELD	bUseAlphaWhileFading:1 GCC_PACK(4);
	FLOAT	ElapsedFadeTime GCC_PACK(4);
	BYTE	FadeMode, LastFadeMode;
	DECLARE_CLASS(UUCScreenMenuPause, UCameraEffect, 0, UCGameplay)
	void PreRender(UViewport* Viewport, FRenderInterface* RI);
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
	NO_DEFAULT_CONSTRUCTOR(UUCScreenMenuPause)
};

class UCGAMEPLAY_API UUCScreenSniperOverlay : public UCameraEffect
{
public:
	class UUCScreenDOF*	DOFOverlay;
	class UUCScreenRadialBlur*	RadialBlurOverlay;
	class UMaterial*	RemapTexture;
	class UMaterial*	RemapMask;
	FLOAT	RadialBlurAmount;
	class UPSMotionBlurMaterial*	SniperRadialMaterial;
	DECLARE_CLASS(UUCScreenSniperOverlay, UCameraEffect, 0, UCGameplay)
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
	void Destroy();
	NO_DEFAULT_CONSTRUCTOR(UUCScreenSniperOverlay)
};

enum ETeleportType
{
	TELET_In = 0,
	TELET_Out = 1,
	TELET_Both = 2,
	TELET_None = 3,
	TELET_MAX = 4,
};

class UCGAMEPLAY_API UUCScreenTeleportOverlay : public UCameraEffect
{
public:
	class UUCScreenRadialBlur*	RadialBlurOverlay;
	class UMaterial*	RemapTexture;
	FLOAT	MinRadialBlurAmount, MaxRadialBlurAmount, CurrentBlurAmount, TeleportOutTime, TeleportInTime,
		ElapsedTime, LastTime;
	BYTE	TeleportType;
	FLOAT	OriginalFOV GCC_PACK(4), CurrentFOV, MaxFOV;
	class UPSMotionBlurMaterial*	RadialBlurMaterial;
	DECLARE_CLASS(UUCScreenTeleportOverlay, UCameraEffect, 0, UCGameplay)
	void PreRender(UViewport* Viewport, FRenderInterface* RI);
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
	void Destroy();
	NO_DEFAULT_CONSTRUCTOR(UUCScreenTeleportOverlay)
};

class UCGAMEPLAY_API UCharacterMemoryUsageCommandlet : public UCommandlet
{
public:
	INT GetXPRSize(TArray<FString>& GroupNames);
	DECLARE_FUNCTION(execGetXPRSize);
	DECLARE_CLASS(UCharacterMemoryUsageCommandlet, UCommandlet, CLASS_Transient, UCGameplay)
	NO_DEFAULT_CONSTRUCTOR(UCharacterMemoryUsageCommandlet)
};

class UCGAMEPLAY_API USubActionDepthOfField : public USubActionCameraEffect
{
public:
	class AActor*	FirstTarget;
	class AActor*	SecondTarget;
	FLOAT	InterpolateTime, ElapsedInterpTime, InitialFocusTime, ElapsedFocusTime, FocusRadius, ElapsedTime;
	BITFIELD	bUseStencilMask:1 GCC_PACK(4);
	DECLARE_CLASS(USubActionDepthOfField, USubActionCameraEffect, 0, UCGameplay)
	UBOOL Update(FLOAT ScenePct, ASceneManager* Manager);
};

class UCGAMEPLAY_API UContactEffectsModifier : public UModifier
{
public:
	class UClass*	FootEmitters[3];
	class UClass*	ImpactEmitters[3];
	class UClass*	FootProjectors[3];
	class UClass*	ImpactProjectors[3];
	BITFIELD	bUseDefaultFootEmitters:1 GCC_PACK(4), bUseDefaultImpactEmitters:1, bUseDefaultFootProjectors:1,
		bUseDefaultImpactProjectors:1;
	DECLARE_CLASS(UContactEffectsModifier, UModifier, 0, UCGameplay)
	NO_DEFAULT_CONSTRUCTOR(UContactEffectsModifier)
};

struct UCGAMEPLAY_API FWeaponSelectionInfo
{
	FStringNoInit	ExplosiveWeapon, EnergyWeapon;
};

class UCGAMEPLAY_API UTournamentLadderRung : public UObject
{
public:
	FStringNoInit	GameClassName, Map, CharacterClassName;
	TArrayNoInit<FString>	MutatorClassNames, Opponents, OpponentVoicePackOverrides;
	TArrayNoInit<FLOAT>	OpponentSkillModifiers;
	TArrayNoInit<FWeaponSelectionInfo>	OpponentWeaponSelections;
	TArrayNoInit<BYTE>	bOpponentCheats;
	TArrayNoInit<INT>	OpponentInitialScores;
	TArrayNoInit<FString>	Teammates, TeammateVoicePackOverrides;
	FStringNoInit	IntroCinematic, OutroCinematic, ScriptedSequence;
	INT	PlayerInitialScore, InitialScore[2], TimeLimit, GoalScore;
	FLOAT	DifficultyModifier;
	FStringNoInit	PlayerStartTag;
	INT	PlayerTeamNum;
	BYTE	BotStartDelay;
	INT	RequiredPlace GCC_PACK(4);
	BITFIELD	bSpecialEndDeaths:1 GCC_PACK(4), bAllowWeaponSelection:1, bQuickStart:1, bBotsTeamUp:1,
		bForceRespawn:1, bPlayerWonMatch:1, bPlayerAdvanced:1, bAllowRestartMatch:1, bDebug:1;
	TArrayNoInit<FString>	ValidEnergyWeapons GCC_PACK(4), ValidExplosiveWeapons;
	FStringNoInit	RungName;
	INT	RungIndex, LadderIndex;
	FStringNoInit	LargePreviewMaterialName;
	class UMaterial*	LargePreviewMaterial;
	FStringNoInit	ThumbnailPreviewMaterialName;
	class UMaterial*	ThumbnailPreviewMaterial;
	FStringNoInit	Title, Description, IntroDescription, OutroDescription, IntroName, OutroName;
	INT	BestEpicScore;
	FStringNoInit	BriefingMenu, TeamBriefingMenu, ReviewMenu, TeamReviewMenu;
	FScriptDelegate	__AddBot__Delegate;
	class AAIController* delegateAddBot(INT BotTeam, const FString& botName)
	{ return Script::Delegate<class AAIController*, INT, FString>(this, UCGAMEPLAY_AddBot, __AddBot__Delegate, BotTeam, botName); }
	DECLARE_CLASS(UTournamentLadderRung, UObject, CLASS_Config, UCGameplay)
	void LoadConfig(UBOOL Propagate = 0, UClass* Class = NULL, const TCHAR* Filename = NULL);
private:
	void LoadSection(const TCHAR* Filename, const TCHAR* Section);
};

#endif

AUTOGENERATE_FUNCTION(AUCHUD, -1, execDrawCompass)
AUTOGENERATE_FUNCTION(AUCHUD, -1, execDrawFFALeaderboard)
AUTOGENERATE_FUNCTION(AUCHUD, -1, execResetAdrenaline)
AUTOGENERATE_FUNCTION(AUCHUD, -1, execDrawIcon)
AUTOGENERATE_FUNCTION(AUCHUD, -1, execDrawComboMenu)
AUTOGENERATE_FUNCTION(AUCHUD, -1, execDrawVitals)
AUTOGENERATE_FUNCTION(AUCHUD, -1, execGetColor)
AUTOGENERATE_FUNCTION(AUCPawn, -1, execApplyAlphaSkins)
AUTOGENERATE_FUNCTION(AUCPawn, -1, execAddAlphaActor)
AUTOGENERATE_FUNCTION(AUCPawn, -1, execGetAlphaActorIdx)
AUTOGENERATE_FUNCTION(AUCPlayerController, 1751, execCalcThirdPersonView)
AUTOGENERATE_FUNCTION(AUCPlayerController, 1750, execCalculateAimInfo)
AUTOGENERATE_FUNCTION(AUCWeapon, -1, execGetAnimInfo)
AUTOGENERATE_FUNCTION(UCharacterMemoryUsageCommandlet, -1, execGetXPRSize)

#ifndef NAMES_ONLY
#undef AUTOGENERATE_NAME
#undef AUTOGENERATE_FUNCTION
#endif

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif
