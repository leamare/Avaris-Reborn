// Settings that every render device has.

#include "Engine.h"
#include "NativeBinding.h"

INT URenderDevice::NumFlushes = 0;

void URenderDevice::StaticConstructor()
{
	guard(URenderDevice::StaticConstructor);
	const TCHAR* const Category = TEXT("Client");
	Script::Setting<UBoolProperty>(this, TEXT("HighDetailActors"), HighDetailActors, Category);
	Script::Setting<UBoolProperty>(this, TEXT("SuperHighDetailActors"), SuperHighDetailActors, Category);
	Script::Setting<UBoolProperty>(this, TEXT("DetailTextures"), DetailTextures, Category);
	Script::Setting<UBoolProperty>(this, TEXT("UseCompressedLightmaps"), UseCompressedLightmaps, Category);
	Script::Setting<UBoolProperty>(this, TEXT("UseStencil"), UseStencil, Category);
	Script::Setting<UBoolProperty>(this, TEXT("Use16bit"), Use16bit, Category);
	Script::Setting<UBoolProperty>(this, TEXT("Use16bitTextures"), Use16bitTextures, Category);
	Script::Setting<UBoolProperty>(this, TEXT("LowQualityTerrain"), LowQualityTerrain, Category);
	Script::Setting<UBoolProperty>(this, TEXT("SkyboxHack"), SkyboxHack, Category);
	Script::Setting<UIntProperty>(this, TEXT("TerrainLOD"), TerrainLOD, Category);
	unguard;
}
