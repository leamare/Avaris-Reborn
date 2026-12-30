// The flags of objects, classes, variables and packages. Packages hold most of these numbers.
#pragma once

/*-----------------------------------------------------------------------------
	Objects.
-----------------------------------------------------------------------------*/

// Some bits mean something else for the name of an object, for a variable of script or while a certain thing is going on.
enum EObjectFlags
{
	// Who may use it.
	RF_Public				= 0x00000004,	// Everybody.
	RF_Final				= 0x00000080,	// Only its class.
	RF_Protected			= 0x00000800,	// Only its class and those that extend it.

	// Where it is loaded.
	RF_LoadForClient		= 0x00010000,
	RF_LoadForServer		= 0x00020000,
	RF_LoadForEdit			= 0x00040000,
	RF_NotForClient			= 0x00100000,
	RF_NotForServer			= 0x00200000,
	RF_NotForEdit			= 0x00400000,

	// What it is.
	RF_Transactional		= 0x00000001,	// The editor can undo changes of it.
	RF_SourceModified		= 0x00000020,	// It is not like in the file that it was imported from.
	RF_PerObjectLocalized	= 0x00000100,	// Its texts are in the translation by its own name, not by that of the class.
	RF_Transient			= 0x00004000,	// It is never saved.
	RF_Standalone			= 0x00080000,	// The editor keeps it, also when nothing uses it.
	RF_HasStack				= 0x02000000,	// It runs script.
	RF_Native				= 0x04000000,	// It has a C++ side, and so it always stays.
	RF_TagPersist			= 0x80000000,	// It stays when the next map is loaded.

	// How far it is.
	RF_NeedLoad				= 0x00000200,	// Its data is still in the file,
	RF_Preloading			= 0x00008000,	// is being read,
	RF_NeedPostLoad			= 0x01000000,	// or was read, but the object is not finished.
	RF_Destroyed			= 0x00800000,
	RF_ErrorShutdown		= 0x10000000,	// It has given back what the system needs after a crash.

	// Its script.
	RF_InSingularFunc		= 0x00000800,
	RF_StateChanged			= 0x00001000,
	RF_InEndState			= 0x00002000,

	// Marks of somebody who goes through objects.
	RF_TagImp				= 0x00000008,
	RF_TagExp				= 0x00000010,
	RF_Marked				= 0x08000000,	// OBJ MARK
	RF_Unreachable			= 0x00000002,	// Garbage collection: nothing was found that uses it.
	RF_EliminateObject		= 0x00000400,	// It goes, whoever uses it.
	RF_DebugPostLoad		= 0x20000000,	// The function of this name in UObject was reached. Classes that extend one of
	RF_DebugSerialize		= 0x40000000,	// them must not forget to call it.
	RF_DebugDestroy			= 0x80000000,

	// Of names.
	RF_HighlightedName		= 0x00000400,	// The editor writes it in another colour.
	RF_RemappedName			= 0x00000800,
	RF_Suppress				= 0x00001000,	// The log leaves out lines of this kind.

	RF_ContextFlags			= RF_NotForClient | RF_NotForServer | RF_NotForEdit,
	RF_LoadContextFlags		= RF_LoadForClient | RF_LoadForServer | RF_LoadForEdit,
	RF_Load					= RF_ContextFlags | RF_LoadContextFlags | RF_Public | RF_Final | RF_Protected | RF_Standalone | RF_Native
							| RF_SourceModified | RF_Transactional | RF_HasStack | RF_PerObjectLocalized,	// Are read from packages.
	RF_Keep					= RF_Native | RF_Marked | RF_PerObjectLocalized,	// Stay when an object is loaded over an old one.
	RF_ScriptMask			= RF_ContextFlags | RF_Transactional | RF_Public | RF_Final | RF_Transient | RF_Standalone,	// Can be set with new().
	RF_ALL					= 0xffffffff,
};

/*-----------------------------------------------------------------------------
	Classes and their variables.
-----------------------------------------------------------------------------*/

enum EClassFlags
{
	CLASS_None					= 0,
	CLASS_Abstract				= 0x00000001,	// There are no objects of it.
	CLASS_Compiled				= 0x00000002,
	CLASS_Config				= 0x00000004,	// Has variables in the settings.
	CLASS_Transient				= 0x00000008,	// Its objects are never saved.
	CLASS_Parsed				= 0x00000010,
	CLASS_Localized				= 0x00000020,	// Has texts in the translations.
	CLASS_SafeReplace			= 0x00000040,	// Without it, None or another object will do.
	CLASS_RuntimeStatic			= 0x00000080,	// Its objects do not change in the game.
	CLASS_NoExport				= 0x00000100,	// Is left out of the headers for C++.
	CLASS_Placeable				= 0x00000200,	// Can be put into maps.
	CLASS_PerObjectConfig		= 0x00000400,	// Each object has its own settings, by its name.
	CLASS_NativeReplication		= 0x00000800,	// C++ decides what is replicated.
	CLASS_EditInlineNew			= 0x00001000,	// The property window can make objects of it.
	CLASS_CollapseCategories	= 0x00002000,	// The property window shows no categories.

	// Kinds of classes that are asked for all the time.
	CLASS_IsAUProperty			= 0x00008000,
	CLASS_IsAUObjectProperty	= 0x00010000,
	CLASS_IsAUBoolProperty		= 0x00020000,
	CLASS_IsAUState				= 0x00040000,
	CLASS_IsAUFunction			= 0x00080000,

	CLASS_NeedsDefProps			= 0x00100000,	// The compiler has not read the default properties yet.
	CLASS_AutoInstancedProps	= 0x00200000,	// Copies of an object get copies of its subobjects.
	CLASS_Deprecated			= 0x00400000,
	CLASS_AutoPrecache			= 0x00800000,	// What variables of this type name is loaded with the map.
	CLASS_Poolable				= 0x01000000,	// The memory of deleted objects is kept for the next ones.
	CLASS_NativeSkipAutoLoad	= 0x02000000,	// Is not loaded at the start, although it is native.
	CLASS_TaggedDefaults		= 0x04000000,	// The package has only the default properties that differ from the base class,
	CLASS_FullDefaults			= 0x08000000,	// or all of them,
	CLASS_FullDefaultsBase		= 0x40000000,	// also for all classes that it extends.
	CLASS_ConfigLoaded			= 0x10000000,	// The settings are in the default properties already,
	CLASS_LocalizedLoaded		= 0x20000000,	// and so are the texts.

	// Of the base class.
	CLASS_Inherit				= CLASS_Config | CLASS_Localized | CLASS_PerObjectConfig | CLASS_Transient | CLASS_Placeable
								| CLASS_SafeReplace | CLASS_RuntimeStatic | CLASS_Deprecated | CLASS_Poolable | CLASS_AutoPrecache
								| CLASS_IsAUProperty | CLASS_IsAUObjectProperty | CLASS_IsAUBoolProperty | CLASS_IsAUState | CLASS_IsAUFunction,
	CLASS_ScriptInherit			= CLASS_Inherit | CLASS_EditInlineNew | CLASS_CollapseCategories | CLASS_AutoInstancedProps,
	CLASS_RecompilerClear		= CLASS_Inherit | CLASS_Abstract | CLASS_NoExport | CLASS_NativeReplication,
};

enum EPropertyFlags
{
	// Parameters.
	CPF_Parm					= 0x00000080,
	CPF_OptionalParm			= 0x00000010,
	CPF_OutParm					= 0x00000100,	// The function can change it for the caller.
	CPF_SkipParm				= 0x00000200,	// It is only calculated when it is needed: the right side of && and ||.
	CPF_ReturnParm				= 0x00000400,
	CPF_CoerceParm				= 0x00000800,	// Takes values of other types.

	// Values.
	CPF_Const					= 0x00000002,
	CPF_Input					= 0x00000004,	// Keys and axes can change it.
	CPF_Net						= 0x00000020,	// Is replicated.
	CPF_Native					= 0x00001000,	// C++ takes care of it.
	CPF_Transient				= 0x00002000,	// Is not saved.
	CPF_Config					= 0x00004000,
	CPF_GlobalConfig			= 0x00040000,	// All classes have the setting of the one that declares it.
	CPF_Localized				= 0x00008000,
	CPF_Travel					= 0x00010000,	// Goes to the next map with the player.
	CPF_OnDemand				= 0x00100000,
	CPF_New						= 0x00200000,	// The object in it is made with the owner.
	CPF_NeedCtorLink			= 0x00400000,	// Has memory of its own.
	CPF_AutoPrecache			= 0x02000000,	// What it names is loaded with the map.
	CPF_Deprecated				= 0x20000000,	// Is read, but not saved.
	CPF_Automated				= 0x80000000,	// A part of a menu page.

	// The editor.
	CPF_Edit					= 0x00000001,
	CPF_EditConst				= 0x00020000,	// Is shown, but cannot be changed.
	CPF_EditConstArray			= 0x00000040,	// The array keeps its size.
	CPF_EditInline				= 0x04000000,	// Shows the variables of the object in it.
	CPF_EditInlineUse			= 0x10000000,	// The same with a button to take the object that is selected.
	CPF_EditInlineNotify		= 0x40000000,	// The owner is told about changes.
	CPF_EdFindable				= 0x08000000,	// Can be picked in a view.
	CPF_Button					= 0x01000000,
	CPF_ExportObject			= 0x00000008,	// The object in it is written with the owner.
	CPF_NoExport				= 0x00800000,	// Is left out of the headers for C++.

	CPF_ParmFlags				= CPF_Parm | CPF_OptionalParm | CPF_OutParm | CPF_SkipParm | CPF_ReturnParm | CPF_CoerceParm,
	CPF_PropagateFromStruct		= CPF_Const | CPF_Native | CPF_Transient,
	CPF_PropagateToArrayInner	= CPF_ExportObject | CPF_EditInline | CPF_EditInlineUse | CPF_EditInlineNotify | CPF_Localized,
};

/*-----------------------------------------------------------------------------
	Packages.
-----------------------------------------------------------------------------*/

enum EPackageFlags
{
	PKG_AllowDownload	= 0x0001,		// Clients can get it from the server.
	PKG_ClientOptional	= 0x0002,		// Clients can do without it.
	PKG_ServerSideOnly	= 0x0004,		// Clients never hear of it.
	PKG_BrokenLinks		= 0x0008,		// Something that it uses was missing.
	PKG_Unsecure		= 0x0010,
	PKG_Need			= 0x8000,		// This client has to download it.
};

enum ELoadFlags
{
	LOAD_None			= 0,
	LOAD_Propagate		= 0,			// What is handed on to everything that a package needs.

	// When it does not work.
	LOAD_NoFail			= 0x0001,		// The program ends.
	LOAD_NoWarn			= 0x0002,		// Nobody is told,
	LOAD_Quiet			= 0x2000,		// not even the log.
	LOAD_Throw			= 0x0008,
	LOAD_Forgiving		= 0x1000,		// What a package uses and is missing becomes None.

	LOAD_Verify			= 0x0010,		// Only look whether it is there.
	LOAD_AllowDll		= 0x0020,		// A module without a package will do.
	LOAD_DisallowFiles	= 0x0040,		// Only what is loaded already.
	LOAD_NoVerify		= 0x0080,		// What the package uses is not looked for yet.
};

/*-----------------------------------------------------------------------------
	Calls.
-----------------------------------------------------------------------------*/

enum EGotoState
{
	GOTOSTATE_NotFound	= 0,
	GOTOSTATE_Success	= 1,
	GOTOSTATE_Preempted	= 2,			// The script went to another state on the way.
};

// They tell constructors and operator new apart.
enum ENativeConstructor		{ EC_NativeConstructor };	// For the classes of C++, before main.
enum EInPlaceConstructor	{ EC_InPlaceConstructor };
enum ECppProperty			{ EC_CppProperty };			// For variables that C++ has.
enum EInternal				{ EC_Internal };			// The memory is there.
