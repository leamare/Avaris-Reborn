// The program in the root of an installed game: starts System/Avaris, which has to run in its own directory.
#ifdef _WIN32
#include <windows.h>
#include <string>

int WINAPI wWinMain( HINSTANCE, HINSTANCE, wchar_t* Options, int )
{
	wchar_t Path[MAX_PATH];
	GetModuleFileNameW( NULL, Path, MAX_PATH );
	std::wstring System( Path );
	System = System.substr( 0, System.rfind( L'\\' ) ) + L"\\System";
	for( const wchar_t* Library : { L"vcruntime140.dll", L"msvcp140.dll" } )
		if( !LoadLibraryW( Library ) )
		{
			MessageBoxW( NULL, L"The game needs the Microsoft Visual C++ Redistributable, the x86 version for Visual Studio 2015-2022:\n\n"
				L"https://aka.ms/vs/17/release/vc_redist.x86.exe", L"Unreal Championship 2", MB_ICONERROR );
			return 1;
		}
	const std::wstring Game = System + L"\\Avaris.exe";
	std::wstring Command = L"\"" + Game + L"\" " + Options + (*Options ? L" " : L"") + L"-INI=Default.ini -USERINI=User.ini -nohomedir";
	STARTUPINFOW Start = { sizeof(Start) };
	PROCESS_INFORMATION Process;
	if( !CreateProcessW( Game.c_str(), &Command[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, System.c_str(), &Start, &Process ) )
	{
		MessageBoxW( NULL, (L"Cannot start " + Game).c_str(), L"Unreal Championship 2", MB_ICONERROR );
		return 1;
	}
	DWORD Result = 1;
	WaitForSingleObject( Process.hProcess, INFINITE );
	GetExitCodeProcess( Process.hProcess, &Result );
	return (int)Result;
}

#else
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <unistd.h>
#include <vector>

int main( int argc, char** argv )
{
	char Path[PATH_MAX];
	if( !realpath( "/proc/self/exe", Path ) )
		return 1;
	std::string System( Path );
	System = System.substr( 0, System.rfind( '/' ) ) + "/System";
	// The place to install from may be relative to where the player is.
	std::vector<std::string> Options( argv, argv + argc );
	for( std::string& Option : Options )
		if( Option.compare( 0, 9, "-install=" ) == 0 && realpath( Option.c_str() + 9, Path ) )
			Option = std::string( "-install=" ) + Path;
	Options[0] = "./Avaris";
	for( const char* Option : { "-INI=Default.ini", "-USERINI=User.ini", "-nohomedir" } )
		Options.push_back( Option );
	std::vector<char*> Pointers;
	for( std::string& Option : Options )
		Pointers.push_back( &Option[0] );
	Pointers.push_back( nullptr );
	if( chdir( System.c_str() ) == 0 )
		execv( Options[0].c_str(), Pointers.data() );
	perror( (System + "/Avaris").c_str() );
	return 1;
}
#endif
