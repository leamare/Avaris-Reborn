// Limits, characters, and the names of the classes that the headers of Core need before they are there.
#pragma once

constexpr INT	MAXBYTE		= 0xff;
constexpr INT	MAXWORD		= 0xffff;
constexpr DWORD	MAXDWORD	= 0xffffffff;
constexpr INT	MAXSWORD	= 0x7fff;
constexpr INT	MAXINT		= 0x7fffffff;
constexpr INT	INDEX_NONE	= -1;

enum ENoInit { E_NoInit };		// Leaves the memory of an object as it is: it was filled before.

typedef DOUBLE FTime;

// Texts have one byte per character, in the code page 1252. The macros of the Windows headers may say something else.
#undef TCHAR
#undef TEXT
typedef ANSICHAR	TCHAR;
typedef ANSICHARU	TCHARU;
#define TEXT(Text)	Text
#define US			FString("")
#ifdef _WIN32
	enum { GUnicode = 0, GUnicodeOS = 1 };		// Does the system have the functions for Unicode?
#else
	enum { GUnicode = 0, GUnicodeOS = 0 };
#endif

inline TCHAR	FromAnsi(ANSICHAR Letter)	{ return Letter; }
inline ANSICHAR	ToAnsi(TCHAR Letter)		{ return Letter; }
inline TCHAR	FromUnicode(UNICHAR Letter)	{ return Letter < 0x100 ? Letter : 0x7f; }
inline UNICHAR	ToUnicode(TCHAR Letter)		{ return (BYTE)Letter; }

// Platforms, with the numbers that servers tell in their announcements.
enum ERunningOS
{
	OS_WINNT		= 5,
	OS_LINUX_X86	= 6,
	OS_LINUX_X86_64	= 8,
	OS_UNKNOWN		= 255,
};

class UObject;
class UExporter;
class UFactory;
class USubsystem;
class USystem;
class UPackage;
class UPackageMap;
class UTextBuffer;
class URenderDevice;
class ULinker;
class ULinkerLoad;
class ULinkerSave;

class UField;
class UConst;
class UEnum;
class UStruct;
class UFunction;
class UState;
class UClass;

class UProperty;
class UByteProperty;
class UIntProperty;
class UBoolProperty;
class UFloatProperty;
class UObjectProperty;
class UClassProperty;
class UNameProperty;
class UStrProperty;
class UArrayProperty;
class UStructProperty;
class UDelegateProperty;

class FName;
class FString;
class FGuid;
class FArray;
class FArchive;
class FLazyLoader;
class FMemCache;
class FMemStack;
class FGlobalMath;
class FFileManager;
struct FFrame;
struct FEdLoadError;

template<class T> class TArray;
template<class T> class TTransArray;
template<class T> class TLazyArray;
template<class TK, class TI, INT MinHashSize = 8> class TMap;
template<class TK, class TI, INT MinHashSize = 8> class TMultiMap;
