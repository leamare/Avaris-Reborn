// Everything that a computer with a player has: windows, gamepads and the settings of the picture.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "SavedGames.h"

IMPLEMENT_CLASS(UClient);

UClient::UClient()
{
	UTexture::__Client = this;
	DynamicGamma = 1;
}

void UClient::Init(UEngine* InEngine)
{
	guard(UClient::Init);
	Engine = InEngine;
	UClass* const SavesClass = StaticLoadClass(ULoadSaveManager::StaticClass(), NULL, TEXT("ini:Engine.Engine.LoadSaveManagerClass"), NULL, LOAD_NoFail, NULL);
	LoadSaveManager = ConstructObject<ULoadSaveManager>(SavesClass, GetTransientPackage(), NAME_None, RF_Keep);
	LoadSaveManager->Init(this);
	if (!SplitScreenMgr)
	{
		SplitScreenMgr = ConstructObject<USplitScreenMgr>(USplitScreenMgr::StaticClass(), GetTransientPackage(), NAME_None, RF_Keep);
		SplitScreenMgr->Init(this);
	}
	if (!ViewportMgr)
		ViewportMgr = ConstructObject<UViewportMgr>(UViewportMgr::StaticClass(), GetTransientPackage(), NAME_None, RF_Keep);
	unguard;
}

void UClient::Destroy()
{
	guard(UClient::Destroy);
	UTexture::__Client = NULL;
	delete LoadSaveManager;
	delete SplitScreenMgr;
	delete ViewportMgr;
	LoadSaveManager = NULL;
	SplitScreenMgr = NULL;
	ViewportMgr = NULL;
	Super::Destroy();
	unguard;
}

void UClient::Serialize(FArchive& Ar)
{
	guard(UClient::Serialize);
	Super::Serialize(Ar);
	Ar << Viewports;
	unguard;
}

// =====================================================================================================================
//  Settings
// =====================================================================================================================

static UEnum* MakeEnum(UClass* Class, const TCHAR* Name, std::initializer_list<const TCHAR*> Values)
{
	UEnum* const Enum = new(Class, Name) UEnum(NULL);
	for (const TCHAR* const Value : Values)
		new(Enum->Names) FName(Value);
	return Enum;
}

void UClient::StaticConstructor()
{
	guard(UClient::StaticConstructor);
	// From more to less than the texture has by itself, which is in the middle.
	PTextureDetail = MakeEnum(GetClass(), TEXT("ETextureDetail"), { TEXT("UltraHigh"), TEXT("VeryHigh"), TEXT("High"), TEXT("Higher"),
		TEXT("Normal"), TEXT("Lower"), TEXT("Low"), TEXT("VeryLow"), TEXT("UltraLow") });
	PGamepadGlyphs = MakeEnum(GetClass(), TEXT("EGamepadGlyphs"), { TEXT("Auto"), TEXT("Xbox"), TEXT("PlayStation") });
	PGyroAim = MakeEnum(GetClass(), TEXT("EGyroAim"), { TEXT("Off"), TEXT("Always"), TEXT("Zoomed") });

	const TCHAR* const Window = TEXT("Client");
	Script::Setting<UIntProperty>(this, TEXT("WindowedViewportX"), WindowedViewportX, Window);
	Script::Setting<UIntProperty>(this, TEXT("WindowedViewportY"), WindowedViewportY, Window);
	Script::Setting<UIntProperty>(this, TEXT("FullscreenViewportX"), FullscreenViewportX, Window);
	Script::Setting<UIntProperty>(this, TEXT("FullscreenViewportY"), FullscreenViewportY, Window);

	const TCHAR* const Display = TEXT("Display");
	Script::Setting<UFloatProperty>(this, TEXT("Brightness"), Brightness, Display);
	Script::Setting<UFloatProperty>(this, TEXT("Contrast"), Contrast, Display);
	Script::Setting<UFloatProperty>(this, TEXT("Gamma"), Gamma, Display);
	Script::Setting<UBoolProperty>(this, TEXT("CaptureMouse"), CaptureMouse, Display);
	Script::Setting(this, TEXT("TextureDetailWorld"), TextureLODSet[LODSET_World], Display, PTextureDetail);
	Script::Setting(this, TEXT("TextureDetailPlayerSkin"), TextureLODSet[LODSET_PlayerSkin], Display, PTextureDetail);
	Script::Setting(this, TEXT("TextureDetailWeaponSkin"), TextureLODSet[LODSET_WeaponSkin], Display, PTextureDetail);
	Script::Setting(this, TEXT("TextureDetailTerrain"), TextureLODSet[LODSET_Terrain], Display, PTextureDetail);
	Script::Setting(this, TEXT("TextureDetailInterface"), TextureLODSet[LODSET_Interface], Display, PTextureDetail);
	Script::Setting(this, TEXT("TextureDetailRenderMap"), TextureLODSet[LODSET_RenderMap], Display, PTextureDetail);
	Script::Setting(this, TEXT("TextureDetailLightmap"), TextureLODSet[LODSET_Lightmap], Display, PTextureDetail);
	Script::Setting<UBoolProperty>(this, TEXT("NoLighting"), NoLighting, Display);
	Script::Setting<UFloatProperty>(this, TEXT("MinDesiredFrameRate"), MinDesiredFrameRate, Display);
	Script::Setting<UBoolProperty>(this, TEXT("Decals"), Decals, Display);
	Script::Setting<UBoolProperty>(this, TEXT("NoDynamicLights"), NoDynamicLights, Display);
	Script::Setting<UBoolProperty>(this, TEXT("Coronas"), Coronas, Display);
	Script::Setting<UBoolProperty>(this, TEXT("DecoLayers"), DecoLayers, Display);
	Script::Setting<UBoolProperty>(this, TEXT("Projectors"), Projectors, Display);
	Script::Setting<UBoolProperty>(this, TEXT("ReportDynamicUploads"), ReportDynamicUploads, Display);
	Script::Setting<UFloatProperty>(this, TEXT("MaxDistortion"), MaxDistortion, Display);
	Script::Setting<UIntProperty>(this, TEXT("FrameRateLimit"), FrameRateLimit, Display);
	Script::Setting<UFloatProperty>(this, TEXT("MouseSensitivityX"), MouseSensitivityX, Display);
	Script::Setting<UFloatProperty>(this, TEXT("MouseSensitivityY"), MouseSensitivityY, Display);
	Script::Setting<UBoolProperty>(this, TEXT("InvertMouse"), InvertMouse, Display);
	Script::Setting(this, TEXT("GamepadGlyphs"), GamepadGlyphs, Display, PGamepadGlyphs);
	Script::Setting(this, TEXT("GyroAim"), GyroAim, Display, PGyroAim);
	Script::Setting<UFloatProperty>(this, TEXT("GyroSensitivity"), GyroSensitivity, Display);
	Script::Setting<UBoolProperty>(this, TEXT("WideView"), WideView, Display);
	Script::Setting<UBoolProperty>(this, TEXT("WideHud"), WideHud, Display);
	Script::Setting<UBoolProperty>(this, TEXT("KeyPictures"), KeyPictures, Display);
	Script::Setting<UBoolProperty>(this, TEXT("OutlineText"), OutlineText, Display);

	// For configurations that were written before these existed.
	WideView = WideHud = KeyPictures = OutlineText = 1;
	MouseSensitivityX = 1.f;
	MouseSensitivityY = 0.9f;
	GyroSensitivity = 3.f;
	unguard;
}

void UClient::PostEditChange()
{
	guard(UClient::PostEditChange);
	Super::PostEditChange();
	Brightness = Clamp(Brightness, 0.f, 1.f);
	Contrast = Clamp(Contrast, 0.f, 2.f);
	Gamma = Clamp(Gamma, 0.5f, 2.5f);
	Engine->UpdateGamma();
	for (TObjectIterator<UTexture> It; It; ++It)
		It->bRealtimeChanged = 1;				// Their detail may be another one now.
	SaveConfig();
	unguard;
}

void UClient::SaveConfig()
{
	guard(UClient::SaveConfig);
	if (!SplitScreenMgr || SplitScreenMgr->NumActiveSplitViews() < 2)
	{
		Super::SaveConfig();
		return;
	}
	static BITFIELD UClient::* const Reduced[] =
		{ &UClient::Coronas, &UClient::NoDynamicLights, &UClient::Decals, &UClient::DecoLayers, &UClient::Projectors };
	const UClient* const Configured = GetClass()->GetDefaultObject<UClient>();
	BITFIELD Present[ARRAY_COUNT(Reduced)];
	for (INT Index = 0; Index < ARRAY_COUNT(Reduced); ++Index)
	{
		Present[Index] = this->*Reduced[Index];
		this->*Reduced[Index] = Configured->*Reduced[Index];
	}
	Super::SaveConfig();
	for (INT Index = 0; Index < ARRAY_COUNT(Reduced); ++Index)
		this->*Reduced[Index] = Present[Index];
	unguard;
}

INT UClient::GetTextureLODBias(ELODSet LODSet)
{
	check(LODSet < LODSET_MAX && PTextureDetail);
	return TextureLODSet[LODSet] - PTextureDetail->Names.Num() / 2;
}

// =====================================================================================================================
//  Windows
// =====================================================================================================================

void UClient::Flush(UBOOL)
{
	guard(UClient::Flush);
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
		if (Viewports(Index)->RenDev)
			Viewports(Index)->RenDev->Flush(Viewports(Index));
	unguard;
}

void UClient::UpdateGamma()
{
	guard(UClient::UpdateGamma);
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
		if (Viewports(Index)->RenDev)
			Viewports(Index)->RenDev->UpdateGamma(Viewports(Index));
	unguard;
}

void UClient::RestoreGamma()
{
	guard(UClient::RestoreGamma);
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
		if (Viewports(Index)->RenDev)
			Viewports(Index)->RenDev->RestoreGamma();
	unguard;
}

// The window of the game stays the first one.
void UClient::ZSortViewports()
{
	guard(UClient::ZSortViewports);
	if (Viewports.Num() > 2)
		Sort(&Viewports(1), Viewports.Num() - 1, [](const UViewport* A, const UViewport* B) { return A->OffsetZ < B->OffsetZ; });
	unguard;
}

UBOOL UClient::AllowControllerJoin() const
{
	guard(UClient::AllowControllerJoin);
	UBaseGUIController* const Menus = Viewports.Num() ? Viewports(0)->GUIController : NULL;
	return Menus && Menus->eventAllowControllerJoin();
	unguard;
}

UBOOL UClient::BeginSplitScreen(INT GamepadID)
{
	guard(UClient::BeginSplitScreen);
	return SplitScreenMgr && AllowControllerJoin() && SplitScreenMgr->CreateSplitPlayer(NULL, GamepadID) != NULL;
	unguard;
}

// =====================================================================================================================
//  Commands
// =====================================================================================================================

// BRIGHTNESS 0.6 sets it, BRIGHTNESS + goes on to the next value and begins again after the highest one, BRIGHTNESS
// alone sets the usual one.
struct FPictureSetting
{
	const TCHAR*	Name;
	FLOAT UClient::*Value;
	FLOAT			Lowest, Highest;
	FLOAT			LastStep;			// The highest one that + reaches.
	FLOAT			Usual;
	const TCHAR*	Message;
	FLOAT			Shown;				// The message has the value times this.
};

static const FPictureSetting PictureSettings[] =
{
	{ TEXT("BRIGHTNESS"),	&UClient::Brightness,	0.f,	1.f,	0.9f,	0.5f,	TEXT("Brightness %1.0f"),	10.f },
	{ TEXT("CONTRAST"),		&UClient::Contrast,		0.f,	2.f,	0.9f,	0.5f,	TEXT("Contrast %1.0f"),		10.f },
	{ TEXT("GAMMA"),		&UClient::Gamma,		0.5f,	2.5f,	2.4f,	1.7f,	TEXT("Gamma %1.1f"),		1.f },
};

static void SetPicture(UClient* Client, const FPictureSetting& Setting, const TCHAR* Text)
{
	const FLOAT Step = 0.05f;
	FLOAT& Value = Client->*Setting.Value;
	if (*Text == '+')
		Value = Value >= Setting.LastStep ? Setting.Lowest : Value + Step;
	else
		Value = *Text ? Clamp<FLOAT>(appAtof(Text), Setting.Lowest, Setting.Highest) : Setting.Usual;
	Client->Engine->UpdateGamma();
	Client->SaveConfig();
	if (Client->Viewports.Num() && Client->Viewports(0)->Actor)
		Client->Viewports(0)->Actor->eventClientMessage(FString::Printf(Setting.Message, Value * Setting.Shown), NAME_None);
}

UBOOL UClient::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UClient::Exec);
	for (const FPictureSetting& Setting : PictureSettings)
		if (ParseCommand(&Cmd, Setting.Name))
		{
			SetPicture(this, Setting, Cmd);
			return 1;
		}

	if (ParseCommand(&Cmd, TEXT("DYNAMICGAMMA")))
	{
		// It fits only one picture at a time.
		const UBOOL bWanted = *Cmd ? appAtoi(Cmd) != 0 : !DynamicGamma;
		DynamicGamma = bWanted && !(SplitScreenMgr && SplitScreenMgr->NumActiveSplitViews());
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("SPLIT")))
	{
		// SPLIT ADD: the view of a player in the upper half, to see how the HUD looks there.
		if (!Viewports.Num())
			return 1;
		UViewport* const Viewport = Viewports(0);
		INT& WholeSizeY = Viewport->GetClass()->GetDefaultObject<UViewport>()->SizeY;
		if (ParseCommand(&Cmd, TEXT("ADD")))
		{
			WholeSizeY = Viewport->SizeY;
			Viewport->SizeY = Max(Viewport->SizeY / 2, 240);
		}
		else if (ParseCommand(&Cmd, TEXT("REMOVE")) && WholeSizeY > 0)
			Viewport->SizeY = WholeSizeY;
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("NEWVP")))
	{
		// NEWVP 10 10 320 240: another view of the player. For tests.
		INT Area[4];
		for (INT& Number : Area)
			Number = appAtoi(*ParseToken(Cmd, 0));
		if (Viewports.Num())
			ViewportMgr->AddViewport(Viewports(0)->Actor, Area[0], Area[1], Area[2], Area[3], 0);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("VIEWPORTS")))
	{
		for (INT Index = 0; Index < Viewports.Num(); ++Index)
			if (Viewports(Index) && Viewports(Index)->Actor)
				Viewports(Index)->Exec(Cmd, Ar);
		return 1;
	}
	return LoadSaveManager && LoadSaveManager->Exec(Cmd, Ar);
	unguard;
}
