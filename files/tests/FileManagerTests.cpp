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
    // Profiles are directories. The list of them must not offer files or the entries "." and "..".
    std::filesystem::create_directory(Directory / "Player");
    const TArray<FString> Profiles = Files.FindFiles(*(Base + TEXT("*")), 0, 1);
    const TArray<FString> Packages = Files.FindFiles(*(Base + TEXT("*")), 1, 0);
    const bool Listed = Profiles.Num() == 1 && Profiles(0) == TEXT("Player") && Packages.Num() == 2;
    // Renaming a profile deletes the directory it had, with the save in it. Its path ends with a separator.
    Write(Directory / "Player" / "AVARIS_PROFILE.PRO", "profile");
    const bool Deleted = Files.DeleteDirectory(*(Base + TEXT("Player/")), 1, 1) && !std::filesystem::exists(Directory / "Player")
        && std::filesystem::exists(Directory / "Package.u");
    std::filesystem::remove_all(Directory);
    if (!Passed)
    {
        std::fprintf(stderr, "FileManagerTests: moving a file over a link changed the file behind it\n");
        return 1;
    }
    if (!Listed)
    {
        std::fprintf(stderr, "FileManagerTests: listed %d directories and %d files instead of 1 and 2\n", Profiles.Num(), Packages.Num());
        return 1;
    }
    if (!Deleted)
    {
        std::fprintf(stderr, "FileManagerTests: could not delete a directory with a file in it\n");
        return 1;
    }
    std::puts("FileManagerTests: a move replaces the link and keeps the file behind it, files and directories are told apart, a directory is deleted with its files");
    return 0;
}
