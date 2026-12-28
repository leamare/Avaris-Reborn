// AvarisUnpack DIRECTORY SOURCE: puts the content of the original game into a directory, without the game.
// For unpack-disc.sh; an installed game does the same with -install=.
#include "SetupWindow.h"
#include <stdio.h>

int main( int argc, char** argv )
{
	if( argc != 3 )
	{
		fprintf( stderr, "Usage: AvarisUnpack DIRECTORY SOURCE\n" );
		return 2;
	}
	return SetupAssets( argv[1], argv[2], false ) ? 0 : 1;
}
