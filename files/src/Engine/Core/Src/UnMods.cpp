/*=============================================================================
	UnMods.cpp: Mods that live in their own directory next to System.

	../MyMod/UC2Mod.ini				[MOD] ModTitle, ModDesc, ModLogo, ModCmdLine, ModURL
	../MyMod/System/Default.ini		Changes to the settings for the mod.
	../MyMod/System/DefUser.ini		Changes to the settings of the player.
	../MyMod/System/MyMod.ini		Made from the above when the mod is started the first time.
	../MyMod/System/MyModUser.ini
=============================================================================*/

#include "CorePrivate.h"
#include "FConfigCacheIni.h"

#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif

CORE_API TCHAR GModName[64] = TEXT("");

static const TCHAR* ModInfoName = TEXT("UC2Mod.ini");

// Survives the memory allocator. Empty as long as the game is not to be started again.
static UBOOL	WantsRelaunch = 0;
static ANSICHAR	RelaunchArgs[1000];

/*-----------------------------------------------------------------------------
	Descriptions.
-----------------------------------------------------------------------------*/

// The name becomes a part of paths and of the command line.
static UBOOL IsModName( const TCHAR* Name )
{
	INT Length = 0;
	for( ; Name[Length]; Length++ )
		if( !appIsAlnum(Name[Length]) && Name[Length]!='_' && Name[Length]!='-' )
			return 0;
	return Length>0 && Length<ARRAY_COUNT(GModName) && Name[0]!='-';
}

static FString ModDirectory( const TCHAR* Mod )
{
	return FString(TEXT("..")) * Mod;
}

CORE_API FString appModValue( const TCHAR* Mod, const TCHAR* Key )
{
	guard(appModValue);
	if( !IsModName(Mod) )
		return FString();

	FConfigFile File;
	File.Read( *(ModDirectory(Mod) * ModInfoName) );
	FConfigSection* Section = File.Find( TEXT("MOD") );
	const FString* Value = Section ? Section->Find( FName(Key) ) : NULL;
	return Value ? *Value : FString();
	unguard;
}

static INT CDECL CompareNames( const void* A, const void* B )
{
	return appStricmp( **(const FString*)A, **(const FString*)B );
}

CORE_API TArray<FString> appFindMods()
{
	guard(appFindMods);
	TArray<FString> Mods;
	const TArray<FString> Directories = GFileManager->FindFiles( *(FString(TEXT("..")) * TEXT("*")), 0, 1 );
	for( INT i=0; i<Directories.Num(); i++ )
		if( appModValue(*Directories(i),TEXT("ModTitle")).Len() )
			new(Mods)FString( Directories(i) );
	if( Mods.Num() )
		appQsort( &Mods(0), Mods.Num(), sizeof(FString), CompareNames );
	return Mods;
	unguard;
}

CORE_API FString appModFile( const TCHAR* Filename )
{
	guard(appModFile);
	if( !GModName[0] || !Filename[0] || Filename[0]=='.' || Filename[0]=='/' || Filename[0]=='\\' || appStrchr(Filename,':') )
		return FString();
	return ModDirectory(GModName) * TEXT("System") * Filename;
	unguard;
}

CORE_API FString appPackageSource( const TCHAR* Package )
{
	guard(appPackageSource);
	if( GModName[0] )
	{
		const FString Source = ModDirectory(GModName) * Package;
		if( GFileManager->FindFiles( *(Source * TEXT("Classes") * TEXT("*.uc")), 1, 0 ).Num() )
			return Source;
	}
	return FString(TEXT("..")) * Package;
	unguard;
}

/*-----------------------------------------------------------------------------
	Configuration.
-----------------------------------------------------------------------------*/

// The content of the mod comes before that of the game.
static void AddModPaths( FConfigFile& File )
{
	guard(AddModPaths);
	static const TCHAR* Content[][2] =
	{
		{ TEXT("System"),		TEXT("*.u")   },
		{ TEXT("Maps"),			TEXT("*.unr") },
		{ TEXT("Textures"),		TEXT("*.utx") },
		{ TEXT("Sounds"),		TEXT("*.uax") },
		{ TEXT("Music"),		TEXT("*.umx") },
		{ TEXT("StaticMeshes"),	TEXT("*.usx") },
		{ TEXT("Animations"),	TEXT("*.ukx") },
	};
	FConfigSection* Section = File.Find( TEXT("Core.System") );
	if( !Section )
		return;

	TArray<FString> Paths;
	Section->MultiFind( FName(TEXT("Paths")), Paths );
	Section->Remove( TEXT("Paths") );
	for( INT i=0; i<ARRAY_COUNT(Content); i++ )
	{
		const FString Path = FString(TEXT("../")) + FString(GModName) + TEXT("/") + Content[i][0] + TEXT("/") + Content[i][1];
		if( Paths.FindItemIndex(Path)==INDEX_NONE )
			Section->Add( TEXT("Paths"), *Path );
	}
	// The newest comes first in what was found.
	for( INT i=Paths.Num()-1; i>=0; i-- )
		Section->Add( TEXT("Paths"), *Paths(i) );
	unguard;
}

static void MakeModConfig( TCHAR (&Ini)[256], const TCHAR* Suffix, const TCHAR* Changes, UBOOL HasPaths )
{
	guard(MakeModConfig);
	const FString System = ModDirectory(GModName) * TEXT("System");
	const FString Filename = System * GModName + Suffix;
	if( GFileManager->FileSize(*Filename)<0 )
	{
		FConfigFile File;
		File.Read( Ini );
		File.Combine( *(System * Changes) );
		if( HasPaths )
			AddModPaths( File );
		File.Dirty = 1;
		GFileManager->MakeDirectory( *System, 1 );
		if( !File.Write(*Filename) )
			appErrorf( TEXT("Cannot write the settings of the mod to %s"), *Filename );
	}
	appStrcpy( Ini, *Filename );
	unguard;
}

void appInitMod()
{
	guard(appInitMod);
	TCHAR Name[ARRAY_COUNT(GModName)] = TEXT("");
	if( !Parse( appCmdLine(), TEXT("-MOD="), Name, ARRAY_COUNT(Name) ) )
		return;
	if( !appModValue(Name,TEXT("ModTitle")).Len() )
		appErrorf( TEXT("There is no mod %s, looked for a ModTitle in ../%s/%s"), Name, Name, ModInfoName );

	appStrcpy( GModName, Name );
	MakeModConfig( GIni, TEXT(".ini"), TEXT("Default.ini"), 1 );
	MakeModConfig( GUserIni, TEXT("User.ini"), TEXT("DefUser.ini"), 0 );
	debugf( NAME_Init, TEXT("Mod: %s"), GModName );
	unguard;
}

/*-----------------------------------------------------------------------------
	Starting a mod.
-----------------------------------------------------------------------------*/

// Everything the game was started with except the map and what belongs to the mod that ends.
static FString KeptOptions()
{
	guard(KeptOptions);
	TArray<FString> Options, ModOptions;
	FString( appCmdLine() ).ParseIntoArray( TEXT(" "), &Options );
	if( GModName[0] )
		appModValue( GModName, TEXT("ModCmdLine") ).ParseIntoArray( TEXT(" "), &ModOptions );

	FString Kept;
	for( INT i=0; i<Options.Num(); i++ )
		if( Options(i).Left(1)==TEXT("-") && appStrnicmp(*Options(i),TEXT("-MOD="),5)!=0 && ModOptions.FindItemIndex(Options(i))==INDEX_NONE )
			Kept += FString(TEXT(" ")) + Options(i);
	return Kept;
	unguard;
}

static UBOOL LaunchMod( const TCHAR* Mod )
{
	guard(LaunchMod);
	FString Args;
	if( Mod[0] )
	{
		if( !appModValue(Mod,TEXT("ModTitle")).Len() )
			return 0;
		// A map has to come first.
		Args = appModValue( Mod, TEXT("ModCmdLine") ) + TEXT(" -MOD=") + Mod;
	}
	return appRequestRelaunch( *(Args + KeptOptions()) );
	unguard;
}

UBOOL appRequestRelaunch( const TCHAR* Args )
{
	guard(appRequestRelaunch);
	if( appStrlen(Args)>=ARRAY_COUNT(RelaunchArgs) )
		return 0;

	// Without any option the start would ask the player again what to do.
	while( *Args==' ' )
		Args++;
	appStrcpy( RelaunchArgs, *Args ? Args : TEXT("-PLAY") );
	WantsRelaunch = 1;
	GConfig->Flush( 0 );
	appRequestExit( 0 );
	return 1;
	unguard;
}

UBOOL appModExec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	guard(appModExec);
	if( ParseCommand(&Cmd,TEXT("GETMODS")) )
	{
		FString List;
		const TArray<FString> Mods = appFindMods();
		for( INT i=0; i<Mods.Num(); i++ )
			List += (i ? FString(TEXT(" ")) : FString()) + Mods(i);
		Ar.Log( *List );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("GETMOD")) )
	{
		Ar.Log( GModName );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("GETMODVALUE")) )
	{
		FString Mod, Key;
		if( ParseToken(Cmd,Mod,0) && ParseToken(Cmd,Key,0) )
			Ar.Log( *appModValue(*Mod,*Key) );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("GETMODLOGO")) )
	{
		// The path of the picture, which stays in memory until the garbage is collected.
		FString Mod;
		UClass* MaterialClass = FindObject<UClass>( ANY_PACKAGE, TEXT("Material") );
		if( ParseToken(Cmd,Mod,0) && MaterialClass )
		{
			const FString Logo = appModValue( *Mod, TEXT("ModLogo") );
			const INT Dot = Logo.InStr( TEXT(".") );
			const FString Package = Logo.Left( Dot );
			if( Dot>0 && IsModName(*Package) )
			{
				FString Filename = ModDirectory(*Mod) * TEXT("Textures") * Package + TEXT(".utx");
				if( GFileManager->FileSize(*Filename)<0 )
					Filename = ModDirectory(*Mod) * TEXT("System") * Package + TEXT(".u");
				if( GFileManager->FileSize(*Filename)>=0 )
				{
					UObject* Material = UObject::StaticLoadObject( MaterialClass, NULL, *Logo, *Filename, LOAD_NoWarn, NULL );
					if( Material )
						Ar.Log( Material->GetPathName() );
				}
			}
		}
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("LAUNCHMOD")) )
	{
		// Without a name it is the original game.
		FString Mod;
		ParseToken( Cmd, Mod, 0 );
		if( LaunchMod(*Mod) )
			Ar.Log( TEXT("1") );
		return 1;
	}
	return 0;
	unguard;
}

void appRelaunch()
{
	if( !WantsRelaunch || GIsCriticalError )
		return;

#ifdef _WIN32
	static ANSICHAR File[MAX_PATH], Line[MAX_PATH + ARRAY_COUNT(RelaunchArgs) + 8];
	const DWORD Length = GetModuleFileNameA( NULL, File, ARRAY_COUNT(File) );
	if( !Length || Length>=ARRAY_COUNT(File) )
		return;
	sprintf( Line, "\"%s\" %s", File, RelaunchArgs );

	STARTUPINFOA Startup;
	PROCESS_INFORMATION Process;
	memset( &Startup, 0, sizeof(Startup) );
	Startup.cb = sizeof(Startup);
	if( CreateProcessA( File, Line, NULL, NULL, 0, 0, NULL, NULL, &Startup, &Process ) )
	{
		CloseHandle( Process.hThread );
		CloseHandle( Process.hProcess );
	}
#else
	static char File[4096];
	const ssize_t Length = readlink( "/proc/self/exe", File, sizeof(File)-1 );
	if( Length<=0 )
		return;
	File[Length] = 0;

	// The options were joined with spaces when the game was started.
	static char* Args[ARRAY_COUNT(RelaunchArgs)/2 + 2];
	INT Count = 0;
	Args[Count++] = File;
	for( char* Arg=strtok(RelaunchArgs," "); Arg; Arg=strtok(NULL," ") )
		Args[Count++] = Arg;
	Args[Count] = NULL;

	// Sockets and devices that are still open belong to this process only.
	const long MaxFiles = sysconf( _SC_OPEN_MAX );
	for( int i=3; i<MaxFiles && i<65536; i++ )
	{
		const int Flags = fcntl( i, F_GETFD );
		if( Flags>=0 )
			fcntl( i, F_SETFD, Flags|FD_CLOEXEC );
	}
	execv( File, Args );
	fprintf( stderr, "Cannot start %s again: %s\n", File, strerror(errno) );
#endif
}
