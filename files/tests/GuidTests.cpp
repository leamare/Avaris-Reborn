#include "CorePrivate.h"
#include "FMallocAnsi.h"

#include <cstdio>
#include <cstring>

extern CORE_API FCriticalSection* gethostbyname_mutex;

// appCreateGuid must fill exactly the 16 bytes of the identifier, packages are saved with it.
int main()
{
    FMallocAnsi Malloc;
    GMalloc = &Malloc;
    gethostbyname_mutex = GSynchronizeFactory->CreateCriticalSection();
    struct
    {
        FGuid Guid;
        BYTE Guard[16];
    } Value;
    static_assert(sizeof(FGuid) == 16);
    std::memset(static_cast<void*>(&Value), 0xa5, sizeof(Value));
    appGetGUID(&Value.Guid);
    for (BYTE Byte : Value.Guard)
        if (Byte != 0xa5)
        {
            std::fprintf(stderr, "GuidTests: the generator wrote past the identifier\n");
            return 1;
        }
    FGuid Previous = Value.Guid;
    for (INT i = 0; i < 1000; ++i)
    {
        FGuid Next = appCreateGuid();
        if (Next == Previous)
        {
            std::fprintf(stderr, "GuidTests: identifier %d repeats\n", i);
            return 1;
        }
        Previous = Next;
    }
    std::puts("GuidTests: identifiers are 16 bytes and differ");
    return 0;
}
