// Random identifiers of version 4 (RFC 9562). They say nothing about the computer that made them.
#include "CorePrivate.h"

#ifdef _WIN32
#include <objbase.h>
#else
#include <unistd.h>
#endif

CORE_API FGuid appCreateGuid()
{
	FGuid Result( 0, 0, 0, 0 );
#ifdef _WIN32
	verify( CoCreateGuid( (GUID*)&Result ) == S_OK );
#else
	verify( getentropy( &Result, sizeof(Result) ) == 0 );
	// The second number holds the version in the upper half of its low word, the third the variant in its lowest byte.
	Result.B = (Result.B & 0x0fffffff) | 0x40000000;
	Result.C = (Result.C & 0xffffff3f) | 0x00000080;
#endif
	return Result;
}
