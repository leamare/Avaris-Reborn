// Makes the module known to the scripts: its package, the names of its events and its native functions. A module
// includes this file once, in one of its sources, after it has defined
//
//	NATIVE_PACKAGE			the name of the package
//	NATIVE_CLASSES			the header with the classes of the package, in quotation marks
//	NATIVE_NAME(name)		the variable for the name of an event
//
// The names are set when the module is loaded. A module that may be loaded before there are any names defines
// NATIVE_NAMES_LATER and calls RegisterNativeNames() itself.
#ifndef NATIVE_CLASSES
	#error "NATIVE_PACKAGE, NATIVE_CLASSES and NATIVE_NAME have to be defined"
#endif

#define NATIVE_EXPAND(macro, argument)	macro(argument)
NATIVE_EXPAND(IMPLEMENT_PACKAGE, NATIVE_PACKAGE);

// The header of the classes lists the names and the functions; what becomes of the list depends on these two macros.
#define NAMES_ONLY
#define AUTOGENERATE_NAME(name)					FName NATIVE_NAME(name);
#define AUTOGENERATE_FUNCTION(cls, idx, name)	IMPLEMENT_FUNCTION(cls, idx, name)
#include NATIVE_CLASSES
#undef AUTOGENERATE_NAME
#undef AUTOGENERATE_FUNCTION

static void RegisterNativeNames()
{
	#define AUTOGENERATE_NAME(name)				NATIVE_NAME(name) = FName(TEXT(#name), FNAME_Intrinsic);
	#define AUTOGENERATE_FUNCTION(cls, idx, name)
	#include NATIVE_CLASSES
	#undef AUTOGENERATE_NAME
	#undef AUTOGENERATE_FUNCTION
}
#undef NAMES_ONLY
#undef NATIVE_EXPAND

#ifndef NATIVE_NAMES_LATER
// The type is private to the module: the loader merges functions of the same name, and then only the names of the
// module that was loaded first would be set.
namespace
{
	struct FNativeNames
	{
		FNativeNames()	{ RegisterNativeNames(); }
	} NativeNames;
}
#endif
