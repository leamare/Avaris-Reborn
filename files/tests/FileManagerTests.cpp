#include <cerrno>

#include "CorePrivate.h"
#include "FFileManagerLinux.h"
#include "FMallocAnsi.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    void Write(const std::filesystem::path& Path, const char* Text) { std::ofstream(Path) << Text; }
    std::string Read(const std::filesystem::path& Path)
    {
        std::string Text;
        std::getline(std::ifstream(Path), Text);
        return Text;
    }
}

// Runtime directories link to the supplied packages. Saving a package moves Save.tmp over the
// link, which must replace the link and leave the supplied file alone.
int main()
{
    FMallocAnsi Malloc;
    GMalloc = &Malloc;
    char Name[] = "/tmp/avaris-files-XXXXXX";
    if (!mkdtemp(Name))
        return 1;
    const std::filesystem::path Directory = Name;
    Write(Directory / "supplied.u", "supplied");
    Write(Directory / "Save.tmp", "saved");
    std::filesystem::create_symlink(Directory / "supplied.u", Directory / "Package.u");

    FFileManagerLinux Files;
    const FString Base = FString(Name) + TEXT("/");
    const UBOOL Moved = Files.Move(*(Base + TEXT("Package.u")), *(Base + TEXT("Save.tmp")));
    const bool Passed = Moved && Read(Directory / "supplied.u") == "supplied" && Read(Directory / "Package.u") == "saved"
        && !std::filesystem::is_symlink(Directory / "Package.u") && !std::filesystem::exists(Directory / "Save.tmp");
    std::filesystem::remove_all(Directory);
    if (!Passed)
    {
        std::fprintf(stderr, "FileManagerTests: moving a file over a link changed the file behind it\n");
        return 1;
    }
    std::puts("FileManagerTests: a move replaces the link and keeps the file behind it");
    return 0;
}
