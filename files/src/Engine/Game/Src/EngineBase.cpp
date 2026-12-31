// What the engines of the game and of the editor share: start, sound, input, the last commands.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

IMPLEMENT_PACKAGE(Engine);

ENGINE_API FMemStack GEngineMem;
ENGINE_API FMemCache GCache;

IMPLEMENT_CLASS(UEngine);
IMPLEMENT_CLASS(URenderDevice);
IMPLEMENT_CLASS(UGlobalTempObjects)

UEngine* UEngine::GEngine = NULL;
ENGINE_API UGlobalTempObjects* GGlobalTempObjects = NULL;

// Names of the scripts' events, and the numbers of the native functions.
#define NAMES_ONLY
#define AUTOGENERATE_NAME(name) ENGINE_API FName ENGINE_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name) IMPLEMENT_FUNCTION(cls, idx, name)
#include "EngineClasses.h"
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NAMES_ONLY

#define NATIVES_ONLY
#define NAMES_ONLY
#define AUTOGENERATE_NAME(name)
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#include "EngineClasses.h"
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NATIVES_ONLY
#undef NAMES_ONLY

static void RegisterEventNames()
{
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name) ENGINE_##name = FName(TEXT(#name), FNAME_Intrinsic);
	#define AUTOGENERATE_FUNCTION(cls, idx, name)
	#include "EngineClasses.h"
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY
}

/*-----------------------------------------------------------------------------
	Start and end.
-----------------------------------------------------------------------------*/

void UEngine::StaticConstructor()
{
	new(GetClass(), TEXT("CacheSizeMegs"), RF_Public) UFloatProperty(CPP_PROPERTY(CacheSizeMegs), TEXT("Settings"), CPF_Config);
}

void UEngine::Init()
{
	guard(UEngine::Init);
	RegisterEventNames();
	FURL::StaticInit();
	GEngineMem.Init(65536);
	GCache.Init(1024 * 1024 * CacheSizeMegs);
	debugf(NAME_Init, TEXT("GCache CacheSizeMegs=%2.2f"), CacheSizeMegs);

	// A measurement should see the same match every time.
	appRandInit(GIsBenchmarking ? 0 : appCycles());

	if (!GTempLineBatcher)
		GTempLineBatcher = new FTempLineBatcher();
	Cylinder = new UPrimitive;
	AddToRoot();
	GGlobalTempObjects = new UGlobalTempObjects;

	// Classes of C++ get their defaults from the packages.
	for (TObjectIterator<UClass> It; It; ++It)
		if (!It->GetLinker())
			LoadObject<UClass>(It->GetOuter(), It->GetName(), NULL, LOAD_Quiet|LOAD_NoWarn, NULL);
	debugf(NAME_Init, TEXT("Unreal engine initialized"));
	unguard;
}

void UEngine::Destroy()
{
	guard(UEngine::Destroy);
	RemoveFromRoot();
	Audio = NULL;
	Client = NULL;
	FURL::StaticExit();
	GEngineMem.Exit();
	GCache.Exit();
	delete GTempLineBatcher;
	GTempLineBatcher = NULL;
	Super::Destroy();
	unguard;
}

void UEngine::Serialize(FArchive& Ar)
{
	guard(UEngine::Serialize);
	Super::Serialize(Ar);
	Ar << Cylinder << Client << Audio << GRenDev;
	unguardobj;
}

UAudioSubsystem* UEngine::CreateAudio(const TCHAR* ClassName)
{
	UAudioSubsystem* const Device = ConstructObject<UAudioSubsystem>(StaticLoadClass(UAudioSubsystem::StaticClass(), NULL, ClassName, NULL, LOAD_NoFail, NULL));
	if (Device->Init())
		return Device;
	debugf(NAME_Error, TEXT("Audio initialization failed."));
	delete Device;
	return NULL;
}

void UEngine::InitAudio()
{
	guard(UEngine::InitAudio);
	if (!Audio && UseSound && GIsClient && !ParseParam(appCmdLine(), TEXT("NOSOUND")))
		Audio = CreateAudio(TEXT("ini:Engine.Engine.AudioDevice"));
	if (!Audio)
		Audio = CreateAudio(TEXT("Engine.NullAudioDevice"));
	unguard;
}

void UEngine::Flush(UBOOL AllowPrecache)
{
	guard(UEngine::Flush);
	GCache.Flush();
	if (Client)
		Client->Flush(AllowPrecache);
	unguard;
}

void UEngine::UpdateGamma()
{
	if (Client)
		Client->UpdateGamma();
}

void UEngine::RestoreGamma()
{
	if (Client)
		Client->RestoreGamma();
}

FLOAT UEngine::GetMaxTickRate()
{
	return GIsEditor ? 30 : 0;
}

/*-----------------------------------------------------------------------------
	Commands.
-----------------------------------------------------------------------------*/

// STAT with a page turns it on or off.
UBOOL UEngine::ExecStat(const TCHAR* Cmd)
{
	static const struct
	{
		const TCHAR*		Name;
		UBOOL UEngine::*	Page;
		UBOOL				bInAll;
	} Pages[] =
	{
		{ TEXT("FPS"),		&UEngine::bShowFrameRate,		1 },
		{ TEXT("SUMMARY"),	&UEngine::bShowStatsSummary,	1 },
		{ TEXT("RENDER"),	&UEngine::bShowRenderStats,		1 },
		{ TEXT("GAME"),		&UEngine::bShowGameStats,		1 },
		{ TEXT("NET"),		&UEngine::bShowNetStats,		1 },
		{ TEXT("CANVAS"),	&UEngine::bShowCanvasStats,		0 },
		{ TEXT("ANIM"),		&UEngine::bShowAnimStats,		0 },
	};
	for (const auto& Entry : Pages)
		if (ParseCommand(&Cmd, Entry.Name))
		{
			this->*Entry.Page = !(this->*Entry.Page);
			return 1;
		}

	if (ParseCommand(&Cmd, TEXT("SLOWEST")))
	{
		const FLOAT Limit = appAtof(*ParseToken(Cmd, 0));
		bShowSlowestStats = Limit > 0.f;
		if (bShowSlowestStats)
			MinStatMSec = Limit;
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("ALL")))
	{
		for (const auto& Entry : Pages)
			if (Entry.bInAll)
				this->*Entry.Page = 1;
		return 1;
	}

	// The number of frames and the summary may stay.
	const UBOOL bNone = ParseCommand(&Cmd, TEXT("NONE"));
	if (!bNone && !ParseCommand(&Cmd, TEXT("DEFAULT")) && !ParseCommand(&Cmd, TEXT("RESET")))
		return 0;
	for (const auto& Entry : Pages)
		if (bNone || (Entry.Page != &UEngine::bShowFrameRate && Entry.Page != &UEngine::bShowStatsSummary))
			this->*Entry.Page = 0;
	return 1;
}

static void ExplainURL(const TCHAR* Text, FOutputDevice& Ar)
{
	const FURL URL(NULL, Text, TRAVEL_Absolute);
	if (!URL.Valid)
	{
		Ar.Logf(TEXT("BAD URL"));
		return;
	}
	Ar.Logf(TEXT("     Protocol: %s"), *URL.Protocol);
	Ar.Logf(TEXT("         Host: %s"), *URL.Host);
	Ar.Logf(TEXT("         Port: %i"), URL.Port);
	Ar.Logf(TEXT("          Map: %s"), *URL.Map);
	for (INT Index = 0; Index < URL.Op.Num(); ++Index)
		Ar.Logf(TEXT("     Option %i: %s"), Index, *URL.Op(Index));
	Ar.Logf(TEXT("       Portal: %s"), *URL.Portal);
	Ar.Logf(TEXT("       String: '%s'"), *URL.String());
}

UBOOL UEngine::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UEngine::Exec);
	if ((GSys && GSys->Exec(Cmd, Ar)) || UObject::StaticExec(Cmd, Ar) || GCache.Exec(Cmd, Ar) || (GExec && GExec->Exec(Cmd, Ar))
		|| (Client && Client->Exec(Cmd, Ar)) || (Audio && Audio->Exec(Cmd, Ar)) || GStatGraph.Exec(Cmd, Ar))
		return 1;

	if (ParseCommand(&Cmd, TEXT("STAT")))
		return ExecStat(Cmd);
	if (ParseCommand(&Cmd, TEXT("FLUSH")))
	{
		Flush(1);
		Ar.Log(TEXT("Flushed engine caches"));
	}
	else if (ParseCommand(&Cmd, TEXT("SHOWSLOWCOLL")))
		bShowSlowCollisionMeshes = !bShowSlowCollisionMeshes;
	else if (ParseCommand(&Cmd, TEXT("DEBUGLIGHTS")))
		bShowLightStats = !bShowLightStats;
	else if (ParseCommand(&Cmd, TEXT("CRACKURL")))
		ExplainURL(Cmd, Ar);
	else
		return 0;
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Input.
-----------------------------------------------------------------------------*/

UBOOL UEngine::Key(UViewport* Viewport, EInputKey Key, TCHAR Unicode)
{
	guard(UEngine::Key);
	return GIsRunning && Client->InteractionMaster && Client->InteractionMaster->MasterProcessKeyType(Key, Unicode);
	unguard;
}

// The menus and the console come first, then the keys of the player.
UBOOL UEngine::InputEvent(UViewport* Viewport, EInputKey iKey, EInputAction State, FLOAT Delta)
{
	guard(UEngine::InputEvent);
	if (!GIsRunning)
		return 0;

	// Prompts show the buttons of what was used last.
	const UBOOL bMouseMoved = State == IST_Axis && Delta != 0.f && (iKey == IK_MouseX || iKey == IK_MouseY);
	if (State == IST_Press || bMouseMoved)
		Viewport->UsingGamepad = UInput::IsGamepadKey(iKey);

	UInteractionMaster* const Menus = Client->InteractionMaster;
	if (Menus && Menus->MasterProcessKeyEvent(iKey, State, Delta))
	{
		// The input has to know about released keys, or they would stay pressed.
		if (State == IST_Release || Menus->bRequireRawJoystick)
			Viewport->Input->PreProcess(iKey, State, Delta);
		return 1;
	}
	return Viewport->Input->PreProcess(iKey, State, Delta) && Viewport->Input->Process(*GLog, iKey, State, Delta);
	unguard;
}

/*-----------------------------------------------------------------------------
	UGlobalTempObjects.
-----------------------------------------------------------------------------*/

void UGlobalTempObjects::Serialize(FArchive& Ar)
{
	guard(UGlobalTempObjects::Serialize);
	Super::Serialize(Ar);
	// While the garbage is collected: nothing holds these objects any more.
	if (GIsProcessMarkPass && !Ar.IsLoading() && !Ar.IsSaving())
	{
		for (INT Index = 0; Index < GlobalObjectPtrs.Num(); ++Index)
			if (*GlobalObjectPtrs(Index))
				(*GlobalObjectPtrs(Index))->ClearFlags(RF_TagPersist);
		EmptyAll();
	}
	unguard;
}

void UGlobalTempObjects::Destroy()
{
	EmptyAll();
	Super::Destroy();
}

void UGlobalTempObjects::EmptyAll()
{
	for (INT Index = 0; Index < GlobalObjectPtrs.Num(); ++Index)
		*GlobalObjectPtrs(Index) = NULL;
	GlobalObjectPtrs.Empty();
}
