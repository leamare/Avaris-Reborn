// The types and the compiler of the platform: Linux with GCC or Clang, Windows with clang-cl.
#ifndef AVARIS_PLATFORM_H
#define AVARIS_PLATFORM_H

#include <float.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
	#include <windows.h>
	#include <malloc.h>
#else
	#include <alloca.h>
	#include <signal.h>
	#include <strings.h>
	#define __UNIX__ 1
	#define __LINUX__ 1
#endif

// The byte order of the files, and that of every processor the game is built for.
#define __INTEL_BYTE_ORDER__ 1
#if defined(__i386__) || defined(__x86_64__)
	#define __INTEL__ 1
#endif
static_assert((char)-1 < 0, "Characters must be signed");

// The engine has its own constants with these names.
#undef MAXBYTE
#undef MAXWORD
#undef MAXDWORD
#undef MAXINT
#undef NULL
#define NULL 0

/*-----------------------------------------------------------------------------
	Types.
-----------------------------------------------------------------------------*/

typedef unsigned char		BYTE;
typedef signed char			SBYTE;
typedef unsigned short		_WORD;
typedef signed short		SWORD;
typedef signed int			INT;
typedef unsigned long long	QWORD;
typedef signed long long	SQWORD;
typedef float				FLOAT;
typedef double				DOUBLE;
typedef signed int			UBOOL;
typedef intptr_t			PTRINT;
typedef uintptr_t			UPTRINT;

typedef char				ANSICHAR;
typedef unsigned char		ANSICHARU;
typedef unsigned short		UNICHAR;
typedef unsigned short		UNICHARU;

#ifdef _WIN32
	typedef unsigned long	DWORD;
	typedef unsigned long	BITFIELD;
#else
	typedef unsigned int	DWORD;
	typedef unsigned int	BITFIELD;
	typedef size_t			SIZE_T;
#endif
static_assert(sizeof(DWORD) == 4 && sizeof(BITFIELD) == 4, "The files have numbers with 32 bits here");

#ifndef TRUE
	#define TRUE 1
	#define FALSE 0
#endif

enum { DEFAULT_ALIGNMENT = 8 };		// Of memory, unless something else is asked for.

/*-----------------------------------------------------------------------------
	The compiler.
-----------------------------------------------------------------------------*/

#undef CDECL
#undef FORCEINLINE
#define __FUNC_NAME__			__func__
#define ZEROARRAY

#ifdef _WIN32
	#define DLL_IMPORT			__declspec(dllimport)
	#define DLL_EXPORT			__declspec(dllexport)
	#define DLL_EXPORT_CLASS	__declspec(dllexport)
	#define VARARGS				__cdecl
	#define CDECL				__cdecl
	#define STDCALL				__stdcall
	#define FORCEINLINE			__forceinline
	#define GCC_PACK(n)
	#define GCC_ALIGN(n)

	// Used with #pragma.
	#define DISABLE_OPTIMIZATION	optimize("", off)
	#define ENABLE_OPTIMIZATION		optimize("", on)
#else
	#define DLL_IMPORT
	#define DLL_EXPORT			extern "C"
	#define DLL_EXPORT_CLASS
	#define VARARGS
	#define CDECL
	#define STDCALL
	#define __cdecl
	#define FORCEINLINE			inline
	#define GCC_PACK(n)			__attribute__((aligned(n)))	// Less than usual only inside of "#pragma pack".
	#define GCC_ALIGN(n)		__attribute__((aligned(n)))
	#define DISABLE_OPTIMIZATION
	#define ENABLE_OPTIMIZATION
	#define __noop(...)			((void)0)
#endif

// What a module needs besides its classes.
#ifdef _WIN32
	extern "C" HINSTANCE hInstance;
	#define IMPLEMENT_PACKAGE_PLATFORM(Name) \
		extern "C" { HINSTANCE hInstance; } \
		INT DLL_EXPORT STDCALL DllMain(HINSTANCE Module, DWORD, void*) { hInstance = Module; return 1; }
#else
	extern ANSICHAR GModule[32];	// The name of the program. Files are named after it.
	#define IMPLEMENT_PACKAGE_PLATFORM(Name) BYTE GLoaded##Name;
#endif

/*-----------------------------------------------------------------------------
	Texts.
-----------------------------------------------------------------------------*/

#ifdef _WIN32
	#define LINE_TERMINATOR		TEXT("\r\n")
	#define PATH_SEPARATOR		TEXT("\\")
	#define DLLEXT				TEXT(".dll")
	#define FORCE_ANSI_LOG		1
#else
	#define LINE_TERMINATOR		TEXT("\n")
	#define PATH_SEPARATOR		TEXT("/")
	#define DLLEXT				TEXT(".so")
	#define FORCE_ANSI_LOG		0
	#define stricmp				strcasecmp
	#define strnicmp			strncasecmp
	CORE_API char* strupr(char* Text);
#endif

// The texts of the engine are already those of the system.
#define TCHAR_CALL_OS(Wide, Narrow)	(Narrow)
#define TCHAR_TO_ANSI(Text)			((ANSICHAR*)(Text))
#define ANSI_TO_TCHAR(Text)			((ANSICHAR*)(Text))

// Writes the arguments after Last into Text, which has room for Size characters. It is ended on Windows too.
#define GET_VARARGS(Text, Size, Last, Format) \
{ \
	va_list Arguments; \
	va_start(Arguments, Last); \
	VSNPRINTF(Text, Size, Format, Arguments); \
	va_end(Arguments); \
	(Text)[(Size) - 1] = 0; \
}
#ifdef _WIN32
	#define VSNPRINTF _vsnprintf
#else
	#define VSNPRINTF vsnprintf
#endif

/*-----------------------------------------------------------------------------
	Memory, time and numbers.
-----------------------------------------------------------------------------*/

// Memory that is given back when the function ends.
#define appAlloca(Size) ((Size) == 0 ? 0 : alloca(((Size) + 7) & ~7))

inline void appMemcpy(void* Dest, const void* Src, INT Count)	{ memcpy(Dest, Src, Count); }
inline void appMemzero(void* Dest, INT Count)					{ memset(Dest, 0, Count); }

CORE_API DWORD appCycles();			// Nanoseconds since the start.
CORE_API SQWORD appCycles64();
CORE_API DOUBLE appSeconds();

#define appTrunc(Value) ((INT)(Value))
CORE_API FLOAT appSqrt(FLOAT Value);
FORCEINLINE FLOAT appInvSqrt(FLOAT Value)						{ return 1.f / appSqrt(Value); }

#endif
