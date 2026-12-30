// The files with settings and texts: .ini, .int and their like.
//
// Package/IniFile of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

// The lines "Key=Value" of one section, in the order of the file. A key can be there many times.
class FConfigSection : public TMultiMap<FName, FString>
{
public:
	// The same keys and values in the same order. A value in quotes equals the one without them.
	CORE_API UBOOL operator==(const FConfigSection& Other) const;
	UBOOL operator!=(const FConfigSection& Other) const		{ return !(*this == Other); }
};

// The sections of one file by name.
class FConfigFile : public TMap<FString, FConfigSection>
{
public:
	UBOOL	Dirty;		// There are changes to write.
	UBOOL	NoSave;		// The file is never written.
	UBOOL	Quotes;		// All values are written in quotes.

	FConfigFile() : Dirty(0), NoSave(0), Quotes(0) {}

	CORE_API void Read(const TCHAR* Filename);

	// Reads a file of a mod on top of what is here. "+Key" adds a value, "-Key" removes it, and "Key" replaces the values
	// that were there before this file, so that a list can be written as several lines.
	CORE_API void Combine(const TCHAR* Filename);

	// Writes the file if there are changes. False only when it could not be written.
	CORE_API UBOOL Write(const TCHAR* Filename);

	CORE_API FConfigSection& FindOrAdd(const TCHAR* Section);
	CORE_API void Dump(FOutputDevice& Ar);

	CORE_API UBOOL operator==(const FConfigFile& Other) const;
	UBOOL operator!=(const FConfigFile& Other) const		{ return !(*this == Other); }
};

// All files that were asked for so far. They are read once and written when they are flushed.
//
// A name without an extension gets ".ini". "User" and "System" stand for the files that were given at the start, and so
// does no name at all for the second one.
class FConfigCacheIni : public FConfigCache, public TMap<FString, FConfigFile>
{
public:
	CORE_API FConfigCacheIni();
	CORE_API virtual ~FConfigCacheIni();
	CORE_API static FConfigCache* Factory();

	// The file stays where it is until another one is read for the first time.
	CORE_API FConfigFile* Find(const TCHAR* Filename, UBOOL CreateIfNotFound);

	CORE_API virtual UBOOL GetBool(const TCHAR* Section, const TCHAR* Key, UBOOL& Value, const TCHAR* Filename = NULL);
	CORE_API virtual UBOOL GetInt(const TCHAR* Section, const TCHAR* Key, INT& Value, const TCHAR* Filename = NULL);
	CORE_API virtual UBOOL GetFloat(const TCHAR* Section, const TCHAR* Key, FLOAT& Value, const TCHAR* Filename = NULL);
	// These clear the text when there is no such value.
	CORE_API virtual UBOOL GetString(const TCHAR* Section, const TCHAR* Key, TCHAR* Value, INT Size, const TCHAR* Filename = NULL);
	CORE_API virtual UBOOL GetString(const TCHAR* Section, const TCHAR* Key, FString& Value, const TCHAR* Filename = NULL);
	CORE_API virtual const TCHAR* GetStr(const TCHAR* Section, const TCHAR* Key, const TCHAR* Filename = NULL);
	CORE_API virtual INT GetArray(const TCHAR* Section, const TCHAR* Key, TArray<FString>& Values, const TCHAR* Filename = NULL);
	// "Key=Value" one after the other, each with a zero at the end, and one more zero. What does not fit is left out.
	CORE_API virtual UBOOL GetSection(const TCHAR* Section, TCHAR* Result, INT Size, const TCHAR* Filename = NULL);
	// Force adds what is missing. The file counts as changed unless Const says that nothing will be.
	CORE_API virtual TMultiMap<FName, FString>* GetSectionPrivate(const TCHAR* Section, UBOOL Force, UBOOL Const, const TCHAR* Filename = NULL);

	CORE_API virtual void SetBool(const TCHAR* Section, const TCHAR* Key, UBOOL Value, const TCHAR* Filename = NULL);
	CORE_API virtual void SetInt(const TCHAR* Section, const TCHAR* Key, INT Value, const TCHAR* Filename = NULL);
	CORE_API virtual void SetFloat(const TCHAR* Section, const TCHAR* Key, FLOAT Value, const TCHAR* Filename = NULL);
	CORE_API virtual void SetString(const TCHAR* Section, const TCHAR* Key, const TCHAR* Value, const TCHAR* Filename = NULL);
	CORE_API virtual void SetArray(const TCHAR* Section, const TCHAR* Key, const TArray<FString>& Values, const TCHAR* Filename = NULL);
	// Removes a section and writes the file at once, or deletes it when nothing is left.
	CORE_API virtual void EmptySection(const TCHAR* Section, const TCHAR* Filename = NULL);

	// Writes the changes of one file or of all, if wanted to another place. Read forgets them, so that they are read again.
	CORE_API virtual void Flush(UBOOL Read, const TCHAR* InFilename = NULL, const TCHAR* OutFilename = NULL);
	CORE_API virtual void UnloadFile(const TCHAR* Filename);	// Without writing the changes.
	CORE_API virtual void UnloadAll();
	CORE_API virtual void Detach(const TCHAR* Filename);		// The file is not written any more.

	CORE_API virtual void Init(const TCHAR* InSystem, const TCHAR* InUser, UBOOL RequireConfig);
	CORE_API virtual void Exit();
	CORE_API virtual void Dump(FOutputDevice& Ar);

private:
	FString	SystemName;
	FString	UserName;

	FString FullName(const TCHAR* Filename) const;
	FConfigSection* FindSection(const TCHAR* Section, const TCHAR* Filename);
	const FString* FindValue(const TCHAR* Section, const TCHAR* Key, const TCHAR* Filename);
};
