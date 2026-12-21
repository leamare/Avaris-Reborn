#include <windows.h>

extern "C" int main()
{
	HMODULE Core = LoadLibraryA("Core.dll");
	if (!Core)
		return (int)GetLastError();
	FARPROC RegisterClass = GetProcAddress(Core, "autoclassUObject");
	if (!RegisterClass)
	{
		FreeLibrary(Core);
		return 5;
	}
	return FreeLibrary(Core) ? 0 : 6;
}
