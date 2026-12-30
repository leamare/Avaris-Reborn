/*=============================================================================
	UnMods.h: Mods that live in their own directory next to System.
=============================================================================*/

// Name of the running mod, which is the name of its directory. Empty in the original game.
CORE_API extern TCHAR GModName[64];

// Names of all mods. A mod is a directory with a UC2Mod.ini that has a ModTitle.
CORE_API TArray<FString> appFindMods();

// Value of a key of the [MOD] section of a mod, empty if there is none.
CORE_API FString appModValue( const TCHAR* Mod, const TCHAR* Key );

// Where the running mod keeps a file that the game has in System. Empty without a mod and
// for files in other directories.
CORE_API FString appModFile( const TCHAR* Filename );

// Where the sources of a script package are. Those of a mod are next to its own System.
CORE_API FString appPackageSource( const TCHAR* Package );

// Console commands for the list of mods.
UBOOL appModExec( const TCHAR* Cmd, FOutputDevice& Ar );

// Replaces the configuration files with those of the mod on the command line.
void appInitMod();

// Ends the game to start it again with these options. Returns 0 if they are too long.
UBOOL appRequestRelaunch( const TCHAR* Args );

// Starts the game again if a command asked for it. The last thing a process does.
void appRelaunch();
