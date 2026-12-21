#include "Core.h"
#include <cstdlib>

class FTestMalloc : public FMalloc
{
public:
	void* Malloc(DWORD Size, const ANSICHAR* = __FILE__, INT = __LINE__) { return malloc(Size); }
	void* Realloc(void* Ptr, DWORD Size, const ANSICHAR* = __FILE__, INT = __LINE__) { return realloc(Ptr, Size); }
	void Free(void* Ptr) { free(Ptr); }
	void DumpAllocs() {}
	void HeapCheck() {}
	void Init() {}
	void Exit() {}
};

static FTestMalloc Malloc;

int main()
{
	GMalloc = &Malloc;
	GMalloc->Init();
	FCriticalSection Critical;
	Critical.Lock();
	Critical.Lock();
	Critical.Unlock();
	Critical.Unlock();
	HMODULE Core = GetModuleHandleA("Core.dll");
	if (!Core)
		return 4;
	FARPROC RegisterClass = GetProcAddress(Core, "autoclassUObject");
	return RegisterClass ? 0 : 5;
}
