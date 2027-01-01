// Command lines, texts, checksums, and the random numbers that must be the same everywhere.
#include "CorePrivate.h"
#include "SystemFiles.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

namespace
{
    int Failures = 0;
    void Expect(bool Condition, const char* What)
    {
        if (!Condition)
        {
            std::fprintf(stderr, "TextParsingTests: %s\n", What);
            ++Failures;
        }
    }
    std::string Value(const char* Stream, const char* Match, int Size = 64)
    {
        TCHAR Text[256];
        std::memset(Text, '#', sizeof(Text));
        if (!Parse(Stream, Match, Text, Size))
            return "none";
        Expect(Text[Size] == '#', "a value was written past its end");
        return Text;
    }

    void Values()
    {
        Expect(Value("A=1 NAME=Leah,B=2", "name=") == "Leah", "a value was not found without regard to case");
        Expect(Value("A=1 NAME=Leah", "B=") == "none", "a value that is not there was found");
        Expect(Value("FULLNAME=x NAME=y", "NAME=") == "y", "a key was found within a word");
        Expect(Value("9NAME=x _NAME=y", "NAME=") == "y", "a key was found behind a digit");
        Expect(Value("A=one\ttwo", "A=") == "one" && Value("A=one\rtwo", "A=") == "one" && Value("A=one\ntwo", "A=") == "one", "white space did not end a value");
        Expect(Value("A=", "A=") == "", "an empty value is wrong");
        Expect(Value("A=\"two words, both\" B=1", "A=") == "two words, both", "a value in quotes is wrong");
        Expect(Value("A=\"open", "A=") == "open", "a value without its second quote is wrong");
        Expect(Value("A=\"a \\\"b\\\" c\\\\d\" B=1", "A=") == "a \"b\" c\\d", "marks in a value are wrong");
        Expect(Value("A=\"..\\System\\\\x\" B=1", "A=") == "..\\System\\\\x", "a path in quotes was changed");
        Expect(Value("A=\"say \\\"hi\\\"\" B=\"1\"", "A=") == "say \"hi\"", "a value that ends with a marked quote is wrong");
        Expect(Value("A=\"..\\\\\" B=\"1\"", "A=") == "..\\", "a value that ends with a marked slash is wrong");
        Expect(Value("A=123456789", "A=", 5) == "1234" && Value("A=\"123456789\"", "A=", 5) == "1234", "a long value was not cut");

        FString Text("before");
        Expect(!Parse(TEXT("A=1"), TEXT("B="), Text) && Text == TEXT("before"), "a text without a value was changed");
        Expect(Parse(TEXT("A=\"b c\""), TEXT("A="), Text) && Text == TEXT("b c"), "a text is wrong");
        FName Name;
        Expect(Parse(TEXT("A=Core x"), TEXT("A="), Name) && Name == FName(TEXT("Core")), "a name is wrong");
    }

    template <class T> bool Number(const char* Stream, T Wanted)
    {
        T Result = 77;
        return Parse(Stream, TEXT("N="), Result) && Result == Wanted;
    }
    template <class T> bool NoNumber(const char* Stream)
    {
        T Result = 77;
        return !Parse(Stream, TEXT("N="), Result);
    }
    void Numbers()
    {
        Expect(Number<INT>("N=-12 ", -12) && Number<INT>("N=x", 0) && NoNumber<INT>("M=1"), "INT is wrong");
        Expect(Number<DWORD>("N=4294967295", 4294967295u) && Number<DWORD>("N=-1", 4294967295u) && NoNumber<DWORD>(""), "DWORD is wrong");
        Expect(Number<BYTE>("N=200", 200) && Number<BYTE>("N=0", 0) && NoNumber<BYTE>("N=x"), "BYTE is wrong");
        Expect(Number<SBYTE>("N=-5", -5) && NoNumber<SBYTE>("N=x"), "SBYTE is wrong");
        Expect(Number<_WORD>("N=65535", 65535) && NoNumber<_WORD>("N="), "_WORD is wrong");
        Expect(Number<SWORD>("N=-300", -300) && NoNumber<SWORD>("N=-"), "SWORD is wrong");
        Expect(Number<FLOAT>("N=-1.5,", -1.5f) && Number<FLOAT>("N=x", 0.f) && NoNumber<FLOAT>("M=1"), "FLOAT is wrong");
        Expect(Number<SQWORD>("N=-9000000000", -9000000000LL) && Number<SQWORD>("N=12x", 12), "SQWORD is wrong");
        Expect(Number<QWORD>("N=9000000000", 9000000000ULL) && NoNumber<QWORD>("M=1"), "QWORD is wrong");

        UBOOL Flag = 7;
        Expect(!ParseUBOOL(TEXT("A=1"), TEXT("B="), Flag) && Flag == 7, "a flag that is not there was read");
        for (const char* Yes : {"B=On", "B=true", "B=TRUE", "B=1"})
            Expect(ParseUBOOL(Yes, TEXT("B="), Flag) && Flag == 1, "a flag that is on is wrong");
        for (const char* No : {"B=Off", "B=false", "B=2", "B="})
            Expect(ParseUBOOL(No, TEXT("B="), Flag) && Flag == 0, "a flag that is off is wrong");

        FGuid Guid(1, 2, 3, 4);
        Expect(Parse(TEXT("GUID=0123456789abcdefFEDCBA9876543210 x"), TEXT("GUID="), Guid) && Guid == FGuid(0x01234567, 0x89abcdef, 0xfedcba98, 0x76543210), "a guid is wrong");
        Expect(Parse(TEXT("GUID=0123"), TEXT("GUID="), Guid) && Guid == FGuid(0, 0, 0, 0), "a short guid is wrong");
        Expect(!Parse(TEXT("x"), TEXT("GUID="), Guid), "a guid that is not there was read");
    }

    void Commands()
    {
        Expect(ParseParam(TEXT("Game -log /server"), TEXT("LOG")) && ParseParam(TEXT("Game -log /server"), TEXT("SERVER")), "a switch was not found");
        Expect(!ParseParam(TEXT("Game log"), TEXT("LOG")) && !ParseParam(TEXT(""), TEXT("LOG")), "a word was taken for a switch");
        Expect(ParseParam(TEXT("log -log"), TEXT("LOG")), "a switch behind the same word was not found");
        Expect(ParseParam(TEXT("-log"), TEXT("LOG")), "a switch at the start was not found");
        Expect(ParseParam(TEXT("x -logfile"), TEXT("LOG")), "a switch with a longer name is wrong");

        const TCHAR* Stream = TEXT(" \tSet  Pawn Health");
        Expect(!ParseCommand(&Stream, TEXT("SE")) && !ParseCommand(&Stream, TEXT("GET")), "a wrong command was found");
        Expect(ParseCommand(&Stream, TEXT("SET")) && !std::strcmp(Stream, "Pawn Health"), "a command was not skipped");
        Stream = TEXT("quit;x");
        Expect(ParseCommand(&Stream, TEXT("QUIT")) && *Stream == ';', "a command before a sign was not found");

        Stream = TEXT(" \t\r\n; a comment\r\n ;another\nnext");
        ParseNext(&Stream);
        Expect(!std::strcmp(Stream, "next"), "comments were not skipped");
        Stream = TEXT("; the last");
        ParseNext(&Stream);
        Expect(!*Stream, "the last comment was not skipped");
    }

    void Tokens()
    {
        const TCHAR* Stream = TEXT("  one\ttwo \"three \\\"four\" five");
        TCHAR Text[8];
        Expect(ParseToken(Stream, Text, 8, 0) && !std::strcmp(Text, "one"), "a word is wrong");
        FString Word;
        Expect(ParseToken(Stream, Word, 0) && Word == TEXT("two"), "a word behind a tab is wrong");
        Expect(ParseToken(Stream, 1) == TEXT("three \"four"), "words in quotes are wrong");
        Expect(ParseToken(Stream, 1) == TEXT("five") && ParseToken(Stream, 1) == TEXT(""), "the last word is wrong");
        Expect(!ParseToken(Stream, Word, 0) && Word == TEXT("two"), "a word was found at the end");
        Stream = TEXT("\"a\\\" b");
        Expect(ParseToken(Stream, Word, 0) && Word == TEXT("a\\") && !std::strcmp(Stream, " b"), "marks were not left alone");
        Stream = TEXT("\"\" x");
        Expect(!ParseToken(Stream, Word, 0) && !std::strcmp(Stream, " x"), "empty quotes are wrong");
        Stream = TEXT("abcdefghijk l");
        Expect(ParseToken(Stream, Text, 8, 0) && !std::strcmp(Text, "abcdefg") && !std::strcmp(Stream, " l"), "a long word is wrong");
        Stream = TEXT("\"abcdefghijk\" l");
        Expect(ParseToken(Stream, Text, 8, 0) && !std::strcmp(Text, "abcdefg") && !std::strcmp(Stream, "hijk\" l"), "long words in quotes are wrong");
    }

    void Lines()
    {
        const TCHAR* Stream = TEXT("one // note\r\n\r\ntwo|\"three|// four\"\nfive");
        FString Line;
        Expect(ParseLine(&Stream, Line) && Line == TEXT("one "), "a line with a note is wrong");
        Expect(ParseLine(&Stream, Line) && Line == TEXT("two"), "the first of two commands is wrong");
        Expect(ParseLine(&Stream, Line) && Line == TEXT("\"three|// four\""), "a line with quotes is wrong");
        Expect(ParseLine(&Stream, Line) && Line == TEXT("five"), "the last line is wrong");
        Expect(!ParseLine(&Stream, Line) && Line == TEXT(""), "a line was found at the end");

        Stream = TEXT("one // note\r\n\r\ntwo|x\n");
        Expect(ParseLine(&Stream, Line, 1) && Line == TEXT("one // note"), "an exact line is wrong");
        Expect(ParseLine(&Stream, Line, 1) && Line == TEXT(""), "an exact empty line is wrong");
        Expect(ParseLine(&Stream, Line, 1) && Line == TEXT("two|x"), "an exact line with a sign is wrong");
        Expect(!ParseLine(&Stream, Line, 1), "an exact line was found at the end");

        TCHAR Short[5];
        Stream = TEXT("abcdefg\nh");
        Expect(ParseLine(&Stream, Short, 5) && !std::strcmp(Short, "abcd") && !std::strcmp(Stream, "efg\nh"), "a long line is wrong");
    }

    void Texts()
    {
        const TCHAR* Text = TEXT("xab ab_AB");
        Expect(appStrfind(Text, TEXT("AB")) == Text + 4 && appStrfind(Text + 5, TEXT("ab")) == Text + 7, "a word was not found");
        Expect(!appStrfind(Text, TEXT("abc")) && !appStrfind(TEXT(""), TEXT("a")) && !appStrfind(Text, TEXT("")), "a word was found that is not there");
        Expect(!std::strcmp(appFExt(TEXT("C:\\a.b/file.tar.utx")), "utx") && !std::strcmp(appFExt(TEXT("a.b/file")), "file"), "an extension is wrong");
        Expect(!std::strcmp(appItoa(-2147483647 - 1), "-2147483648"), "a number as text is wrong");
        Expect(!std::strcmp(appSpc(3), "   ") && !std::strcmp(appSpc(1), " ") && !*appSpc(0), "spaces are wrong");
        char Spaces[16] = "a b  ", Only[16] = "   ";
        appTrimSpaces(Spaces);
        appTrimSpaces(Only);
        Expect(!std::strcmp(Spaces, "a b") && !std::strcmp(Only, " "), "spaces were not removed");

        TCHAR* const First = appStaticString1024();
        bool Differ = true;
        for (int i = 1; i < 16; i++)
            Differ = Differ && appStaticString1024() != First;
        Expect(Differ && !*First, "texts for a short time are used too early");

        TCHAR Buffer[8];
        std::memset(Buffer, '#', sizeof(Buffer));
        Expect(!std::strcmp(appStrncpy(Buffer, TEXT("abcdef"), 4), "abc") && Buffer[4] == '#', "a copy was not cut");
        Expect(!std::strcmp(appStrncat(Buffer, TEXT("defgh"), 6), "abcde") && !std::strcmp(appStrncat(Buffer, TEXT("x"), 3), "abcde"), "two texts together are wrong");
        Expect(appSnprintf(Buffer, 5, TEXT("%s"), TEXT("ab")) == 2 && !std::strcmp(Buffer, "ab"), "a short print is wrong");
        appSnprintf(Buffer, 5, TEXT("%i"), 1234567);
        Expect(!std::strcmp(Buffer, "1234"), "a long print is wrong");
        Expect(!appStricmp(TEXT("aBc"), TEXT("AbC")) && appStricmp(TEXT("a"), TEXT("b")) < 0 && !appStrnicmp(TEXT("abX"), TEXT("ABy"), 2), "a comparison is wrong");
        std::strcpy(Buffer, "aB1c");
        Expect(!std::strcmp(appStrupr(Buffer), "AB1C"), "upper case is wrong");
        Expect(!std::strcmp(appStrcpy(Buffer, Buffer + 1), "B1C"), "a copy to itself is wrong");
        TCHAR* End;
        Expect(appStrtoi(TEXT("ff,"), &End, 16) == 255 && *End == ',' && appStrtoi(TEXT("ffffffff"), &End, 16) == -1, "a number of another base is wrong");
        Expect(appAtoi64(TEXT("-9000000000")) == -9000000000LL && appAtoi(TEXT(" 12a")) == 12 && appAtof(TEXT("0.25x")) == 0.25f, "a number from text is wrong");

        Expect(!std::strcmp(appToAnsi(TEXT("abc")), "abc") && !std::strcmp(appFromAnsi("abc"), "abc") && !appFromUnicode(NULL) && !appToUnicode(NULL), "a conversion is wrong");
        const UNICHAR* const Wide = appToUnicode(TEXT("ab"));
        Expect(Wide[0] == 'a' && Wide[1] == 'b' && !Wide[2] && !std::strcmp(appFromUnicode(Wide), "ab"), "wide letters are wrong");

        TMultiMap<FName, FString> Map;
        Map.Add(FName(TEXT("Who")), FString(TEXT("Leah")));
        Expect(appFormat(TEXT("%who% and %other%, 5%"), Map) == TEXT("Leah and %other%, 5%"), "names in a text are wrong");
        Expect(appFormat(TEXT("plain"), Map) == TEXT("plain") && appFormat(TEXT(""), Map) == TEXT(""), "a text without names is wrong");

        const TCHAR* Thrown = TEXT("");
        try { appThrowf(TEXT("bad %i"), 3); }
        catch (TCHAR* Message) { Thrown = Message; }
        Expect(!std::strcmp(Thrown, "bad 3"), "an error was not thrown");
    }

    void Memory()
    {
        BYTE A[5] = {1, 2, 3, 4, 5}, B[5] = {6, 7, 8, 9, 10};
        appMemswap(A, B, 4);
        Expect(A[0] == 6 && A[3] == 9 && A[4] == 5 && B[0] == 1 && B[3] == 4 && B[4] == 10, "two parts of memory were not swapped");
        BYTE Large[2][5000];
        std::memset(Large[0], 1, 5000);
        std::memset(Large[1], 2, 5000);
        appMemswap(Large[0], Large[1], 5000);
        Expect(Large[0][0] == 2 && Large[0][4999] == 2 && Large[1][0] == 1 && Large[1][4999] == 1, "two large parts of memory were not swapped");
        const BYTE Zero[3] = {0, 0, 1};
        Expect(appMemIsZero(Zero, 2) && !appMemIsZero(Zero, 3) && appMemIsZero(Zero, 0), "zeros are not seen");
        Expect(appCeilLogTwo(0) == 0 && appCeilLogTwo(1) == 0 && appCeilLogTwo(5) == 3 && appCeilLogTwo(8) == 3 && appCeilLogTwo(0x80000001u) == 32, "bits of a number are wrong");
    }

    void Checksums()
    {
        // The CRC-32 of the network and of the packages: polynomial 04C11DB7, the highest bit first.
        Expect(appMemCrc("123456789", 9) == 0xFC891918u, "the checksum of memory is wrong");
        Expect(appMemCrc("6789", 4, appMemCrc("12345", 5)) == 0xFC891918u, "a checksum in two parts is wrong");
        Expect(appStrCrc(TEXT("abc")) == appMemCrc("abc", 3), "the checksum of a text is wrong");
        Expect(appStrCrcCaps(TEXT("aBc")) == appMemCrc("ABC", 3), "the checksum without regard to case is wrong");
        Expect(appStrihash(TEXT("Core")) == appStrihash(TEXT("CORE")) && appStrihash(TEXT("Core")) != appStrihash(TEXT("Bore")), "the place of a text in a table is wrong");
    }

    void Alphabets()
    {
        UObject::SetLanguage(TEXT("rus"));
        Expect(appLetterToUnicode('\xc0') == 0x410 && appLetterToUnicode('\xff') == 0x44f && appLetterToUnicode('\xa8') == 0x401, "a letter of 1251 is wrong");
        Expect(FString("\xef\xf0\xe8\xb8").Caps() == "\xcf\xd0\xc8\xa8", "small Cyrillic letters did not become large");
        Expect(FString("\xcf\xd0\xc8\xa8").Locs() == "\xef\xf0\xe8\xb8", "large Cyrillic letters did not become small");
        UObject::SetLanguage(TEXT("deu"));
        Expect(appLetterToUnicode('\xfc') == 0xfc && appLetterToUnicode('\x80') == 0x20ac && appLetterFromUnicode(0x410) == 0, "a letter of 1252 is wrong");
        Expect(FString("\xfc\xdf").Caps() == "\xdc\xdf" && FString("\xdc").Locs() == "\xfc", "an umlaut did not change its size");
        for (const TCHAR* Language : {TEXT("rus"), TEXT("int")})
        {
            UObject::SetLanguage(Language);
            for (INT Letter = 1; Letter < 256; ++Letter)
                if (const INT Code = appLetterToUnicode((TCHAR)Letter))
                    Expect(appLetterFromUnicode(Code) == (TCHAR)Letter, "a letter does not come back from Unicode");
        }
        // A Russian writes to an English player, and the other way round.
        UObject::SetLanguage(TEXT("rus"));
        const FString Sent = appMarkLetters("\xcf\xf0\xe8\xe2\xe5\xf2, GG \xab");
        Expect(appUnmarkLetters(*Sent) == "\xcf\xf0\xe8\xe2\xe5\xf2, GG \xab", "an own text did not come back");
        UObject::SetLanguage(TEXT("int"));
        const FString Read = appUnmarkLetters(*Sent);
        Expect(Read == "\x0e\xcf\x0e\xf0\x0e\xe8\x0e\xe2\x0e\xe5\x0e\xf2, GG \xab", "a foreign text is wrong");
        Expect(appMarkLetters(*Read) == "\x0e\xcf\x0e\xf0\x0e\xe8\x0e\xe2\x0e\xe5\x0e\xf2, GG \x0f\xab", "marks were not kept");
        Expect(Read.Caps() == "\x0e\xcf\x0e\xd0\x0e\xc8\x0e\xc2\x0e\xc5\x0e\xd2, GG \xab", "foreign letters did not become large");
        {
            const TCHAR* Letter = *Read;
            const FLetterPage Page(Letter);
            Expect(appLetterToUnicode(*Letter) == 0x41f && appCodePage() == 1252 && appLetterPage() == 1251, "a marked letter is wrong");
        }
        Expect(appLetterPage() == 1252 && appMarkedLetter(0x436) == "\x0e\xe6" && appMarkedLetter(0xe9) == "\x0f\xe9" && appMarkedLetter(0x4e00) == "", "a mark is wrong");
        Expect(appUnmarkLetters("\x0e") == "\x0e" && appMarkLetters("") == "" && appUnmarkLetters("a\x0e" "b") == "a\x0e" "b", "what is no mark was changed");
        const BYTE Text[] = {0xd0, 0x96, 'a', 0xe2, 0x82, 0xac, 0xc3}, *Position = Text, *End = Text + sizeof(Text);
        Expect(appDecodeUtf8(Position, End) == 0x416 && appDecodeUtf8(Position, End) == 'a' && appDecodeUtf8(Position, End) == 0x20ac, "UTF-8 was read wrongly");
        appDecodeUtf8(Position, End);
        Expect(Position == End, "a cut letter was read behind the end");
    }

    void Mathematics()
    {
        Expect(appRound(2.5f) == 3 || appRound(2.5f) == 2, "a number was not rounded");
        Expect(appFloor(-1.5f) == -2 && appCeil(-1.5f) == -1 && appFractional(-1.25f) == 0.75f, "whole numbers are wrong");
        Expect(appIsNan(std::numeric_limits<double>::quiet_NaN()) && !appIsNan(1.0), "a number that is none was not seen");
        Expect(appCopySign(2.0, -1.0) == -2.0 && appFmod(5.5, 2.0) == 1.5 && appPow(2.0, 10.0) == 1024.0, "a function is wrong");
        Expect(std::fabs(appAtan2(1.f, 1.f) - 0.785398f) < 1e-5f && appSqrt(9.0) == 3.0 && appLoge(1.0) == 0.0 && appExp(0.f) == 1.f, "an angle is wrong");
        for (int i = 0; i < 1000; i++)
        {
            const FLOAT Number = appFrand();
            if (Number < 0.f || Number > 1.f)
                Expect(false, "a random number is out of its range");
        }
        // Plants of a landscape stand where these numbers put them.
        appSRandInit(1234);
        const FLOAT Wanted[4] = {0.848965287f, 0.670679569f, 0.817117572f, 0.0191276073f};
        for (FLOAT Number : Wanted)
        {
            const FLOAT Got = appSRand();
            if (Got != Number)
                std::fprintf(stderr, "%.9g ", Got);
            Expect(Got == Number, "the random numbers of a seed are wrong");
        }
    }
}

int main()
{
    static FSystemFileManager Files;
    GLog = GNull;
    GFileManager = &Files;
    FName::StaticInit();

    Values();
    Numbers();
    Commands();
    Tokens();
    Lines();
    Texts();
    Memory();
    Checksums();
    Alphabets();
    Mathematics();
    if (!Failures)
        std::puts("TextParsingTests: passed");
    std::fflush(NULL);
    std::_Exit(Failures != 0);
}
