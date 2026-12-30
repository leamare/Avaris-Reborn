#include <cerrno>

#include "CorePrivate.h"
#include "FFileManagerLinux.h"
#include "SystemMalloc.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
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
    FSystemMalloc Malloc;
    GMalloc = &Malloc;
    // Not in /tmp: what a directory looks like when opened as a file depends on the file system.
    std::string Name = (std::filesystem::current_path() / "avaris-files-XXXXXX").string();
    if (!mkdtemp(Name.data()))
        return 1;
    const std::filesystem::path Directory = Name;
    Write(Directory / "supplied.u", "supplied");
    Write(Directory / "Save.tmp", "saved");
    std::filesystem::create_symlink(Directory / "supplied.u", Directory / "Package.u");

    FFileManagerLinux Files;
    const FString Base = FString(Name.c_str()) + TEXT("/");
    const UBOOL Moved = Files.Move(*(Base + TEXT("Package.u")), *(Base + TEXT("Save.tmp")));
    const bool Passed = Moved && Read(Directory / "supplied.u") == "supplied" && Read(Directory / "Package.u") == "saved"
        && !std::filesystem::is_symlink(Directory / "Package.u") && !std::filesystem::exists(Directory / "Save.tmp");
    // Profiles are directories. The list of them must not offer files or the entries "." and "..".
    std::filesystem::create_directory(Directory / "Player");
    const TArray<FString> Profiles = Files.FindFiles(*(Base + TEXT("*")), 0, 1);
    const TArray<FString> Packages = Files.FindFiles(*(Base + TEXT("*")), 1, 0);
    const bool Listed = Profiles.Num() == 1 && Profiles(0) == TEXT("Player") && Packages.Num() == 2;
    // Loading a profile asks for its directory first, with a separator at the end.
    const bool Found = Files.Exists(*(Base + TEXT("Player/"))) && Files.Exists(*(Base + TEXT("Player")))
        && Files.Exists(*(Base + TEXT("Package.u"))) && !Files.Exists(*(Base + TEXT("Nobody/")));
    // Renaming a profile deletes the directory it had, with the save in it. Its path ends with a separator.
    Write(Directory / "Player" / "AVARIS_PROFILE.PRO", "profile");
    const bool Deleted = Files.DeleteDirectory(*(Base + TEXT("Player/")), 1, 1) && !std::filesystem::exists(Directory / "Player")
        && std::filesystem::exists(Directory / "Package.u");
    // Compressed files (.uz2) are blocks of a size, the size before compression and zlib data. Random bytes, zeros and an odd rest.
    std::string Plain;
    unsigned Seed = 1;
    for (int i = 0; i < 40000; ++i)
        Plain += static_cast<char>((Seed = Seed * 1103515245 + 12345) >> 16);
    Plain += std::string(60000, '\0') + "the end";
    std::ofstream(Directory / "Plain.bin", std::ios::binary) << Plain;
    const DWORD Packed = Files.Copy(*(Base + TEXT("Packed")), *(Base + TEXT("Plain.bin")), 1, 1, 0, FILECOPY_Compress, NULL);
    const DWORD Unpacked = Files.Copy(*(Base + TEXT("Unpacked.bin")), *(Base + TEXT("Packed")), 1, 1, 0, FILECOPY_Decompress, NULL);
    std::stringstream Result;
    Result << std::ifstream(Directory / "Unpacked.bin", std::ios::binary).rdbuf();
    const bool Compressed = Packed == COPY_OK && Unpacked == COPY_OK && Result.str() == Plain
        && std::filesystem::file_size(Directory / "Packed.uz2") < 45000;
    // A block that claims fewer bytes than it holds must be refused, not written past the buffer.
    {
        std::fstream File(Directory / "Packed.uz2", std::ios::binary | std::ios::in | std::ios::out);
        const DWORD Wrong = 16;
        File.seekp(4);
        File.write(reinterpret_cast<const char*>(&Wrong), 4);
    }
    const bool Refused = Files.Copy(*(Base + TEXT("Broken.bin")), *(Base + TEXT("Packed")), 1, 1, 0, FILECOPY_Decompress, NULL) == COPY_DecompFail;
    std::filesystem::remove_all(Directory);
    if (!Compressed || !Refused)
    {
        std::fprintf(stderr, "FileManagerTests: %s\n", Compressed ? "unpacked a block larger than its size says" : "a compressed file does not unpack to the same bytes");
        return 1;
    }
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
    if (!Found)
    {
        std::fprintf(stderr, "FileManagerTests: did not tell existing directories and files from missing ones\n");
        return 1;
    }
    if (!Deleted)
    {
        std::fprintf(stderr, "FileManagerTests: could not delete a directory with a file in it\n");
        return 1;
    }
    std::puts("FileManagerTests: a move replaces the link and keeps the file behind it, files and directories are told apart and found, a directory is deleted with its files, compressed files unpack to the same bytes");
    return 0;
}
