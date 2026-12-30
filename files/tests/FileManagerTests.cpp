#include <cerrno>

#include "CorePrivate.h"
#include "SystemFiles.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>

namespace
{
    int Failures = 0;
    void Expect(bool Condition, const char* What)
    {
        if (!Condition)
        {
            std::fprintf(stderr, "FileManagerTests: %s\n", What);
            ++Failures;
        }
    }

    void Write(const std::filesystem::path& Path, const char* Text) { std::ofstream(Path) << Text; }
    std::string Read(const std::filesystem::path& Path)
    {
        std::string Text;
        std::getline(std::ifstream(Path), Text);
        return Text;
    }
}

namespace
{
    std::string Names(FFileManager& Files, const FString& Pattern, UBOOL WithFiles = 1, UBOOL WithDirectories = 0)
    {
        std::string Text;
        const TArray<FString> Found = Files.FindFiles(*Pattern, WithFiles, WithDirectories);
        for (INT i = 0; i < Found.Num(); ++i)
            Text += (i ? " " : "") + std::string(*Found(i));
        return Text;
    }

    void TestNames(FFileManager& Files, const std::filesystem::path& Directory, const FString& Base)
    {
        std::filesystem::create_directories(Directory / "Maps" / "Inner");
        for (const char* Name : {"DM-b.unr", "dm-A.unr", "CTF-a.unr", "Other.u", "noextension"})
            Write(Directory / "Maps" / Name, "map");
        Expect(Names(Files, Base + TEXT("Maps/*.unr")) == "CTF-a.unr dm-A.unr DM-b.unr", "a pattern does not give the names in order");
        Expect(Names(Files, Base + TEXT("maps\\DM-*.UNR")) == "dm-A.unr DM-b.unr", "a pattern depends on the case of letters or the kind of slash");
        Expect(Names(Files, Base + TEXT("Maps/*.u")) == "Other.u", "*.u finds other extensions");
        Expect(Names(Files, Base + TEXT("Maps/DM-?.unr")) == "dm-A.unr DM-b.unr", "? does not stand for one letter");
        Expect(Names(Files, Base + TEXT("Maps/*.*")) == "CTF-a.unr dm-A.unr DM-b.unr noextension Other.u", "*.* does not find everything");
        Expect(Names(Files, Base + TEXT("Maps/*"), 0, 1) == "Inner", "the list of directories is wrong");
        Expect(Names(Files, Base + TEXT("Maps/ctf-A.unr")) == "CTF-a.unr", "a name without wildcards is not found");
        Expect(Names(Files, Base + TEXT("Nothing/*")).empty(), "found something in a missing directory");

        Expect(Files.FileSize(*(Base + TEXT("mAPS\\dM-B.UNR"))) == 3, "a name with other letter case is not found");
        Expect(Files.FileSize(*(Base + TEXT("maps/inner"))) == -1 && Files.Exists(*(Base + TEXT("maps/inner"))), "a directory has a size or does not exist");
        Expect(!Files.CreateFileReader(*(Base + TEXT("Maps"))), "a directory was opened as a file");
        Expect(!Files.CreateFileReader(TEXT("")) && !Files.CreateFileReader(*(Base + TEXT("Missing"))), "opened a file that is not there");
        Expect(Files.ResolvePath(*(Base + TEXT("maps/other.U"))) == Base + TEXT("Maps/Other.u"), "the name for the system is wrong");

#ifndef _WIN32
        // An archive that was unpacked over the game on Linux can leave directories that differ only in the case of letters.
        std::filesystem::create_directories(Directory / "maps" / "inner");
        Write(Directory / "maps" / "DM-Second.unr", "second");
        Write(Directory / "maps" / "DM-B.unr", "other map");
        Write(Directory / "maps" / "inner" / "Deep.u", "deep");
        Expect(Files.FileSize(*(Base + TEXT("Maps/dm-second.unr"))) == 6, "a file in a directory with other letter case is not found");
        Expect(Files.FileSize(*(Base + TEXT("MAPS/INNER/deep.u"))) == 4, "a file two directories with other letter case below is not found");
        Expect(Files.FileSize(*(Base + TEXT("Maps/DM-b.unr"))) == 3, "the name as it is written does not come first");
        Expect(Names(Files, Base + TEXT("Maps/DM-*.unr")) == "dm-A.unr DM-b.unr DM-Second.unr", "directories with other letter case are not listed together");
        Expect(Files.ResolvePath(*(Base + TEXT("Maps/New.unr"))) == Base + TEXT("Maps/New.unr"), "a new file does not go where it is written");
        std::filesystem::remove_all(Directory / "maps");

        // The names of a directory that has not changed for a while are remembered, and a change is noticed.
        std::filesystem::create_directories(Directory / "Quiet");
        std::filesystem::last_write_time(Directory / "Quiet", std::filesystem::file_time_type::clock::now() - std::chrono::hours(1));
        for (int Round = 0; Round < 3; ++Round)
            Expect(Files.FileSize(*(Base + TEXT("Quiet/new.u"))) == -1, "a missing file is found");
        Write(Directory / "Quiet" / "New.u", "new");
        Expect(Files.FileSize(*(Base + TEXT("Quiet/new.u"))) == 3, "a new file with other letter case is not found");
        std::filesystem::remove(Directory / "Quiet" / "New.u");
        Expect(Files.FileSize(*(Base + TEXT("Quiet/new.u"))) == -1, "a deleted file is found");
        std::filesystem::remove_all(Directory / "Quiet");
#endif
    }

    void TestArchives(FFileManager& Files, const std::filesystem::path& Directory, const FString& Base)
    {
        const FString Name = Base + TEXT("Archive.bin");
        std::string Bytes;
        for (int i = 0; i < 50000; ++i)
            Bytes += static_cast<char>(i * 7 + i / 256);
        FArchive* Writer = Files.CreateFileWriter(*Name);
        // Parts smaller and larger than any buffer.
        for (size_t At = 0, Length = 1; At < Bytes.size(); At += Length, Length = Length * 3 + 1)
            Writer->Serialize(&Bytes[At], static_cast<INT>(std::min(Length, Bytes.size() - At)));
        Expect(Writer->Tell() == 50000, "the position after writing is wrong");
        Writer->Seek(100);
        char Patch[] = "patched";
        Writer->Serialize(Patch, 7);
        Expect(Writer->Tell() == 107 && Writer->Close(), "writing over older bytes failed");
        delete Writer;
        Bytes.replace(100, 7, "patched");

        Writer = Files.CreateFileWriter(*Name, FILEWRITE_Append);
        Expect(Writer->Tell() == 50000, "appending does not begin at the end");
        char Tail[] = "tail";
        Writer->Serialize(Tail, 4);
        delete Writer;
        Bytes += "tail";

        // Two that append at the same time do not overwrite each other.
        FArchive* Logs[2] = {Files.CreateFileWriter(*(Base + TEXT("Log")), FILEWRITE_Append), Files.CreateFileWriter(*(Base + TEXT("Log")), FILEWRITE_Append)};
        for (FArchive* Log : Logs)
        {
            char Text[] = "text";
            Log->Serialize(Text, 4);
            Log->Flush();
        }
        delete Logs[0];
        delete Logs[1];
        Expect(Files.FileSize(*(Base + TEXT("Log"))) == 8, "one of two logs was overwritten");

        FArchive* Reader = Files.CreateFileReader(*Name);
        Expect(Reader->TotalSize() == 50004 && Files.FileSize(*Name) == 50004, "the size is wrong");
        unsigned Seed = 5;
        bool Same = true;
        for (int i = 0; i < 2000; ++i)
        {
            Seed = Seed * 1103515245 + 12345;
            const INT At = (Seed >> 8) % 50004, Length = (Seed >> 4) % std::min(50004 - At, i % 3 ? 300 : 20000);
            std::string Part(Length, 'x');
            Reader->Seek(At);
            Reader->Serialize(Part.data(), Length);
            Same = Same && Part == Bytes.substr(At, Length) && Reader->Tell() == At + Length;
        }
        Expect(Same && !Reader->IsError(), "reading from places all over the file gives other bytes");
        char Last[16];
        std::memset(Last, 'x', sizeof(Last));
        Reader->Seek(50000);
        Reader->Serialize(Last, sizeof(Last));
        Expect(Reader->IsError() && !std::memcmp(Last, "tail\0\0\0\0\0\0\0\0\0\0\0", 16), "reading past the end is not an error or gives other than the rest and zeros");
        delete Reader;

        Expect(!Files.CreateFileWriter(*Name, FILEWRITE_NoReplaceExisting) && Files.FileSize(*Name) == 50004, "replaced a file that had to stay");
        std::filesystem::permissions(Directory / "Archive.bin", std::filesystem::perms::owner_read);
        if (geteuid() != 0)
        {
            Expect(Files.IsReadOnly(*Name) && !Files.CreateFileWriter(*Name), "wrote to a read-only file");
            Writer = Files.CreateFileWriter(*Name, FILEWRITE_EvenIfReadOnly);
            Expect(Writer && !Files.IsReadOnly(*Name), "could not write to a read-only file when asked to");
            delete Writer;
        }
    }

    void TestMoves(FFileManager& Files, const std::filesystem::path& Directory, const FString& Base)
    {
        Write(Directory / "From", "from");
        Write(Directory / "To", "to");
        const FString From = Base + TEXT("From"), To = Base + TEXT("To");
        Expect(!Files.Move(*To, *From, 0) && Read(Directory / "To") == "to", "moved over a file that had to stay");
        Expect(!Files.Move(*To, *(Base + TEXT("Missing"))) && Read(Directory / "To") == "to", "moving a missing file deleted the other one");
        Expect(Files.Copy(*To, *From, 0) == COPY_WriteFail && Read(Directory / "To") == "to", "copied over a file that had to stay");
        Expect(Files.Copy(*To, *(Base + TEXT("Missing"))) == COPY_ReadFail && Read(Directory / "To") == "to", "copying a missing file changed the other one");
        Expect(Files.Move(*To, *From) && Read(Directory / "To") == "from" && !std::filesystem::exists(Directory / "From"), "a file was not moved");
        Expect(Files.Delete(*To) && !Files.Exists(*To) && Files.Delete(*To) && !Files.Delete(*To, 1), "deleting a file gives a wrong result");
    }

    void TestDirectories(FFileManager& Files, const std::filesystem::path& Directory, const FString& Base)
    {
        Expect(!Files.MakeDirectory(*(Base + TEXT("Tree/A/B"))) && Files.MakeDirectory(*(Base + TEXT("Tree/A/B/")), 1)
            && std::filesystem::is_directory(Directory / "Tree/A/B"), "a tree of directories was not made");
        Expect(Files.MakeDirectory(*(Base + TEXT("Tree"))), "a directory that exists is an error");
        Expect(!Files.DeleteDirectory(*(Base + TEXT("Tree"))) && Files.Exists(*(Base + TEXT("Tree/A/B"))), "deleted a directory that is not empty");
        // What a link leads to is not a part of the directory.
        std::filesystem::create_directory(Directory / "Outside");
        Write(Directory / "Outside" / "precious", "keep");
        std::filesystem::create_directory_symlink(Directory / "Outside", Directory / "Tree/A/Link");
        std::filesystem::create_symlink(Directory / "Nowhere", Directory / "Tree/Broken");
        Expect(Files.DeleteDirectory(*(Base + TEXT("Tree")), 1, 1) && !std::filesystem::exists(Directory / "Tree"), "a tree with links was not deleted");
        Expect(Read(Directory / "Outside" / "precious") == "keep", "deleting a directory deleted what a link in it leads to");
        Expect(Files.DeleteDirectory(*(Base + TEXT("Tree"))) && !Files.DeleteDirectory(*(Base + TEXT("Tree")), 1), "deleting a missing directory gives a wrong result");
    }

    // From one file system to another. The old file stays when there is no room for the new one.
    void TestOtherDisk(FFileManager& Files, const std::filesystem::path& Directory, const FString& Base)
    {
        char Name[] = "/dev/shm/avaris-files-XXXXXX";
        if (!mkdtemp(Name))
            return;
        const std::filesystem::path Other = Name;
        Write(Directory / "Here", "here");
        Write(Other / "There", "there");
        const FString Here = Base + TEXT("Here"), There = FString(Name) + TEXT("/There");
        signal(SIGXFSZ, SIG_IGN);
        rlimit Old, Full;
        getrlimit(RLIMIT_FSIZE, &Old);
        Full = Old;
        Full.rlim_cur = 1;
        setrlimit(RLIMIT_FSIZE, &Full);
        const UBOOL Moved = Files.Move(*There, *Here);
        setrlimit(RLIMIT_FSIZE, &Old);
        Expect(!Moved && Read(Other / "There") == "there" && Read(Directory / "Here") == "here"
            && std::distance(std::filesystem::directory_iterator(Other), {}) == 1, "a failed move lost a file or left a part of one");
        Expect(Files.Move(*There, *Here) && Read(Other / "There") == "here" && !std::filesystem::exists(Directory / "Here"), "a file was not moved to another file system");
        std::filesystem::remove_all(Other);
    }

    // Without -nohomedir the game writes below the home directory and finds its own files there first.
    void TestHome(const std::filesystem::path& Directory)
    {
        const std::filesystem::path Before = std::filesystem::current_path(), Game = Directory / "Game/System", Home = Directory / "Home";
        std::filesystem::create_directories(Game);
        std::filesystem::create_directories(Home);
        Write(Game / "Avaris.ini", "supplied");
        Write(Game / "Other.ini", "other");
        std::filesystem::current_path(Game);
        const char* const Old = getenv("HOME");
        const std::string OldHome = Old ? Old : "";
        setenv("HOME", Home.c_str(), 1);
        {
            FSystemFileManager Files;
            Files.Init(1);
            FArchive* const Writer = Files.CreateFileWriter(TEXT("Avaris.ini"));
            char Text[] = "changed!!";
            Writer->Serialize(Text, 9);
            delete Writer;
            Expect(Read(Game / "Avaris.ini") == "supplied" && Read(Home / ".uc2-avaris/System/Avaris.ini") == "changed!!", "a file was not written below the home directory");
            Expect(Files.FileSize(TEXT("Avaris.ini")) == 9 && Files.FileSize(TEXT("Other.ini")) == 5, "files of the player and of the game are not told apart");
            Expect(Names(Files, TEXT("*.ini")) == "Avaris.ini Other.ini", "a file in both places is listed twice or not at all");
            // Profiles have full names.
            const FString Profile = Files.GetDefaultDirectory() + TEXT("/Profiles/Player/");
            FArchive* const Save = Files.MakeDirectory(*Profile, 1) ? Files.CreateFileWriter(*(Profile + TEXT("Save"))) : NULL;
            delete Save;
            Expect(Save && !std::filesystem::exists(Game / "Profiles") && Files.FileSize(*(Profile + TEXT("Save"))) == 0
                && Names(Files, Profile + TEXT("../*"), 0, 1) == "Player", "a profile was not written below the home directory");
            Expect(std::filesystem::exists(Home / ".uc2-avaris/System/Profiles/Player/Save") && Files.GetUserDirectory() == (Home / ".uc2-avaris/System").c_str(),
                "a profile is not where the files of the player are");
            const FString Elsewhere = (Directory / "Elsewhere.txt").c_str();
            delete Files.CreateFileWriter(*Elsewhere);
            Expect(std::filesystem::exists(Directory / "Elsewhere.txt"), "a full name outside of the game was changed");
            Expect(Files.Delete(TEXT("Avaris.ini")) && Files.FileSize(TEXT("Avaris.ini")) == 8, "deleting took the file of the game");
        }
        setenv("HOME", OldHome.c_str(), 1);
        std::filesystem::current_path(Before);
    }
}

// Runtime directories link to the supplied packages. Saving a package moves Save.tmp over the
// link, which must replace the link and leave the supplied file alone.
int main()
{
    GLog = GNull;
    // Not in /tmp: what a directory looks like when opened as a file depends on the file system.
    std::string Name = (std::filesystem::current_path() / "avaris-files-XXXXXX").string();
    if (!mkdtemp(Name.data()))
        return 1;
    const std::filesystem::path Directory = Name;
    Write(Directory / "supplied.u", "supplied");
    Write(Directory / "Save.tmp", "saved");
    std::filesystem::create_symlink(Directory / "supplied.u", Directory / "Package.u");

    FSystemFileManager Files;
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
    TestNames(Files, Directory, Base);
    TestArchives(Files, Directory, Base);
    TestMoves(Files, Directory, Base);
    TestDirectories(Files, Directory, Base);
    TestOtherDisk(Files, Directory, Base);
    TestHome(Directory);
    std::filesystem::remove_all(Directory);
    if (Failures)
        return 1;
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
    std::puts("FileManagerTests: a move replaces the link and keeps the file behind it, files and directories are told apart and found, a directory is deleted with its files, compressed files unpack to the same bytes, names, places in a file, links and the home directory work");
    return 0;
}
