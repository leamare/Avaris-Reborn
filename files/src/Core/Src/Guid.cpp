#include "CorePrivate.h"

#if !defined(_WIN32) && !defined(_XBOX)

#include <unistd.h>

// Random identifiers of version 4 (RFC 9562), like CoCreateGuid makes on Windows. They say nothing about the computer that made them.
CORE_API FGuid appCreateGuid()
{
	FGuid Result( 0, 0, 0, 0 );
	verify( getentropy( &Result, sizeof(Result) ) == 0 );
	// The second number holds the version in the upper half of its low word, the third the variant in its lowest byte.
	Result.B = (Result.B & 0x0fffffff) | 0x40000000;
	Result.C = (Result.C & 0xffffff3f) | 0x00000080;
	return Result;
}

#endif
