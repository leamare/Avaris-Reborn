// AssetInstallProbe ROOT SOURCE [BYTES]: installs like the game does, cancels after BYTES. For asset_install.py.
#include "AssetInstall.h"
#include <stdio.h>
#include <stdlib.h>
#include <thread>

int main( int argc, char** argv )
{
	if( argc < 3 )
	{
		for( const std::string& Path : GetAssetList() )
			puts( Path.c_str() );
		return 0;
	}
	FAssetInstall Install( argv[1] );
	FInstallProgress Progress;
	std::string Error;
	const std::unique_ptr<FAssetSource> Source = OpenAssetSource( argv[2], Error );
	bool Good = Source && Install.Prepare( *Source, Error );
	if( Good )
	{
		std::atomic<bool> Finished{false};
		std::thread Watch( [&]
		{
			while( argc > 3 && !Finished && Progress.Done < strtoull( argv[3], nullptr, 10 ) )
				std::this_thread::yield();
			Progress.Cancel = argc > 3;
		} );
		Good = Install.Run( *Source, Progress, Error );
		Finished = true;
		Watch.join();
	}
	if( Good )
		Error = Install.DescribeSkipped();
	printf( "result=%d installed=%d complete=%d interrupted=%d done=%llu total=%llu error=%s\n", Good, Install.IsInstalled(), Install.IsComplete(), Install.IsInterrupted(),
		(unsigned long long)Progress.Done, (unsigned long long)Progress.Total, Error.c_str() );
	return 0;
}
