// What the editor does when it rebuilds a level, and how.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_REBUILDOPTIONS_H
#define AVARIS_REBUILDOPTIONS_H

// How long to look for the best plane to divide the world with.
enum EBspOptimization
{
	BSP_Lame,
	BSP_Good,
	BSP_Optimal
};

enum ERebuildOptions
{
	REBUILD_Geometry			= 0x01,
	REBUILD_BSP					= 0x02,
	REBUILD_Lighting			= 0x04,
	REBUILD_Paths				= 0x08,
	// Leaves out hidden actors, or zones without a selected one.
	REBUILD_OnlyVisible			= 0x10,
	REBUILD_OnlySelectedZones	= 0x20,
	REBUILD_Fluids				= 0x40,
	REBUILD_Default				= REBUILD_Geometry | REBUILD_BSP | REBUILD_Lighting | REBUILD_Paths | REBUILD_Fluids
};

class ENGINE_API FRebuildOptions
{
public:
	FString				Name;
	EBspOptimization	BspOpt;
	DWORD				Options;			// ERebuildOptions.
	// 0 to 100: few cuts or a flat tree, and how much portals are preferred.
	INT					Balance;
	INT					PortalBias;
	INT					LightmapFormat;		// ETextureFormat.
	UBOOL				DitherLightmaps;
	UBOOL				SaveOutLightmaps;	// As pictures, to look at them.
	UBOOL				ReportErrors;		// Checks the map after that.

	FRebuildOptions() : Name(TEXT("Default"))					{ Init(); }

	// Everything but the name as it was.
	void Init();
	const FString& GetName() const								{ return Name; }
};

// Named sets of options, kept in UnrealEd.ini.
class ENGINE_API FRebuildTools
{
public:
	TArray<FRebuildOptions>		Options;

	FRebuildTools() : Current(NULL) {}

	void Init();
	// Writes them.
	void Shutdown();

	// The ones in use, which need not be saved under a name.
	FRebuildOptions* GetCurrent();
	void SetCurrent(const FString& Name);

	FRebuildOptions* GetFromName(const FString& Name);
	INT GetIdxFromName(const FString& Name);
	// The ones in use under this name.
	FRebuildOptions* Save(const FString& Name);
	void Delete(const FString& Name);

private:
	FRebuildOptions*			Current;
};

extern ENGINE_API FRebuildTools GRebuildTools;

#endif
