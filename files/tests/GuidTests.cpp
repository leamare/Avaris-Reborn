#include "CorePrivate.h"
#include "SystemMalloc.h"

#include <cstdio>
#include <set>
#include <string>

// Packages are saved with an identifier of 16 bytes and found by it, so no two may be the same.
int main()
{
    static FSystemMalloc Malloc; // Outlives main, the strings of Core are freed after it.
    GMalloc = &Malloc;
    static_assert(sizeof(FGuid) == 16);
    std::set<std::string> Seen;
    for (INT i = 0; i < 1000; ++i)
    {
        const FGuid Guid = appCreateGuid();
        const BYTE* Bytes = reinterpret_cast<const BYTE*>(&Guid);
        if (!Seen.emplace(reinterpret_cast<const char*>(Bytes), 16).second)
        {
            std::fprintf(stderr, "GuidTests: identifier %d repeats\n", i);
            return 1;
        }
        if ((Bytes[7] & 0xf0) != 0x40 || (Bytes[8] & 0xc0) != 0x80)
        {
            std::fprintf(stderr, "GuidTests: identifier %d is not marked as a random one (version 4)\n", i);
            return 1;
        }
    }
    std::puts("GuidTests: identifiers are 16 bytes, random and differ");
    return 0;
}
