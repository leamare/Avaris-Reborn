#include "Core.h"
#include <cerrno>
#include "SystemMalloc.h"
#ifdef _WIN32
#include "FFileManagerWindows.h"
#else
#include "FFileManagerLinux.h"
#endif

#include <cstdio>
#include <cstring>
#include <vector>

class FBitmapFailureArchive : public FArchive
{
public:
    FBitmapFailureArchive()
    {
        ArIsSaving = ArIsPersistent = 1;
    }
    void Serialize(void*, INT) override
    {
        ArIsError = 1;
    }
    UBOOL Close() override
    {
        ArIsError = 1;
        return 0;
    }
};

#ifdef _WIN32
class FBitmapFailureManager : public FFileManagerWindows
#else
class FBitmapFailureManager : public FFileManagerLinux
#endif
{
public:
    FArchive* CreateFileWriter(const TCHAR*, DWORD, FOutputDevice*) override
    {
        return new FBitmapFailureArchive;
    }
};

int main(int argc, char** argv)
{
    if (argc != 2)
        return 2;
    std::remove(argv[1]);
    FSystemMalloc Malloc;
    GMalloc = &Malloc;
#ifdef _WIN32
    FFileManagerWindows Files;
#else
    FFileManagerLinux Files;
#endif
    DWORD Pixels[] = {0xff030201, 0x80060504, 0xff090807, 0xff0c0b0a};
    if (!appSaveBitmap(argv[1], 2, 2, Pixels, &Files))
    {
        std::fprintf(stderr, "BitmapTests: exact-path write failed\n");
        return 1;
    }
    FILE* Input = std::fopen(argv[1], "rb");
    if (!Input)
        return 1;
    std::fseek(Input, 0, SEEK_END);
    const long Size = std::ftell(Input);
    std::fseek(Input, 0, SEEK_SET);
    std::vector<unsigned char> Bytes(Size);
    const size_t Read = std::fread(Bytes.data(), 1, Bytes.size(), Input);
    std::fclose(Input);
    auto Read32 = [&](size_t Offset) {
        return (unsigned)Bytes[Offset] | ((unsigned)Bytes[Offset + 1] << 8) |
            ((unsigned)Bytes[Offset + 2] << 16) | ((unsigned)Bytes[Offset + 3] << 24);
    };
    const unsigned char Expected[] = {7, 8, 9, 10, 11, 12, 0, 0, 1, 2, 3, 4, 5, 6, 0, 0};
    if (Read != Bytes.size() || Size != 70 || std::memcmp(Bytes.data(), "BM", 2) != 0 ||
        Read32(2) != 70 || Read32(18) != 2 || Read32(22) != 2 || Read32(28) != 24 ||
        std::memcmp(Bytes.data() + 54, Expected, sizeof(Expected)) != 0)
    {
        std::fprintf(stderr, "BitmapTests: header, channels, orientation or padding mismatch\n");
        return 1;
    }
    FBitmapFailureManager Failure;
    if (appSaveBitmap("unused.bmp", 2, 2, Pixels, &Failure))
    {
        std::fprintf(stderr, "BitmapTests: write/close failure was reported as success\n");
        return 1;
    }
    std::printf("BitmapTests: exact path, BGR channels, bottom-up rows, scanline padding and error propagation verified\n");
    return 0;
}
