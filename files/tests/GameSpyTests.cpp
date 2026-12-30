#include "UnIpDrv.h"
#include "SystemMalloc.h"

#include <stdio.h>
#include <string>

IPDRV_API FString GameSpyValidate( const TCHAR* Challenge );

static INT Failures = 0;

static void Expect( const std::string& Challenge, const ANSICHAR* Answer )
{
	const FString Result = GameSpyValidate( Challenge.c_str() );
	if( Result != Answer )
	{
		fprintf( stderr, "FAIL: %s is answered with %s instead of %s\n", Challenge.substr(0,20).c_str(), *Result, Answer );
		Failures++;
	}
}

int main()
{
	static FSystemMalloc Malloc;
	GMalloc = &Malloc;

	// Calculated with another implementation of the algorithm.
	Expect( "ABCDEF", "nDhJM2/V" );
	Expect( "wookie", "ho4Ek2Hg" );

	// Whatever a stranger sends must not reach beyond the challenge.
	Expect( "ABCDEFG", "nDhJM2/V" );
	Expect( "ABCDEF" + std::string(4000,'A'), "nDhJM2/V" );
	Expect( "", "obbX6sid" );

	return Failures != 0;
}
