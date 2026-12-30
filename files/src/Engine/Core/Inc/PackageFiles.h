// Files with packages: what their tables say, the reader and the writer.
//
// Objects in a file refer to each other by numbers: N above 0 is the object N - 1 of the file itself, N below 0 the import
// -N - 1, and 0 is no object.
#ifndef AVARIS_PACKAGE_FILES_H
#define AVARIS_PACKAGE_FILES_H

// An object in the file.
struct CORE_API FObjectExport
{
	INT			ClassIndex;			// 0 for classes.
	INT			SuperIndex;			// What a structure, a function or a class extends.
	INT			PackageIndex;		// The object around it, or 0 at the top.
	FName		ObjectName;
	DWORD		ObjectFlags;
	INT			SerialSize;			// Its data.
	INT			SerialOffset;

	UObject*	_Object;			// NULL while it is not there.
	INT			_iHashNext;			// The next one with the same checksum.

	FObjectExport(UObject* Object = NULL);

	friend CORE_API FArchive& operator<<(FArchive& Ar, FObjectExport& Export);
};

// An object of another file that this one needs.
struct CORE_API FObjectImport
{
	FName			ClassPackage;
	FName			ClassName;
	INT				PackageIndex;	// The object around it, which is an import too. 0 for the package itself.
	FName			ObjectName;

	ULinkerLoad*	SourceLinker;	// Where it was found.
	INT				SourceIndex;
	UObject*		XObject;		// NULL while it is not there.

	FObjectImport(UObject* Object = NULL);

	friend CORE_API FArchive& operator<<(FArchive& Ar, FObjectImport& Import);
};

// How much an earlier version of the package had. Later ones only add behind that, so that both can play together.
struct CORE_API FGenerationInfo
{
	INT ExportCount, NameCount;

	FGenerationInfo(INT InExportCount, INT InNameCount) : ExportCount(InExportCount), NameCount(InNameCount) {}

	friend CORE_API FArchive& operator<<(FArchive& Ar, FGenerationInfo& Info);
};

// The beginning of the file.
struct CORE_API FPackageFileSummary
{
	DWORD	Tag;
	DWORD	PackageFlags;
	INT		NameCount,		NameOffset;
	INT		ExportCount,	ExportOffset;
	INT		ImportCount,	ImportOffset;
	FGuid	Guid;
	TArray<FGenerationInfo> Generations;

	FPackageFileSummary();

	INT GetFileVersion() const							{ return FileVersion; }
	INT GetFileVersionLicensee() const					{ return LicenseeVersion; }
	void SetFileVersions(INT Version, INT Licensee)		{ FileVersion = Version; LicenseeVersion = Licensee; }

	friend CORE_API FArchive& operator<<(FArchive& Ar, FPackageFileSummary& Summary);

private:
	_WORD	FileVersion, LicenseeVersion;
};

// The tables of a file, which the reader and the writer have in common.
class CORE_API ULinker : public UObject
{
	DECLARE_CLASS(ULinker, UObject, CLASS_Transient, Core)
	NO_DEFAULT_CONSTRUCTOR(ULinker)

	UObject*				LinkerRoot;			// The package.
	FPackageFileSummary		Summary;
	TArray<FName>			NameMap;
	TArray<FObjectImport>	ImportMap;
	TArray<FObjectExport>	ExportMap;
	INT						Success;			// The file could be opened.
	FString					Filename;
	DWORD					_ContextFlags;		// Whom objects are read for: the editor, a client, a server.

	ULinker(UObject* InRoot, const TCHAR* InFilename);
	void Serialize(FArchive& Ar);

	// With the class, like GetFullName of an object. The package can be given another name.
	FString GetImportFullName(INT Index);
	FString GetExportFullName(INT Index, const TCHAR* FakeRoot = NULL);

	// What a number in the data means. A wrong one ends the program.
	virtual FName IndexToName(INT Index);
	virtual UObject* IndexToObject(INT Index);

protected:
	void CheckReference(INT Index);
};

// Reads a package. Objects are made when somebody asks for them, and get their data after that.
class CORE_API ULinkerLoad : public ULinker, public FArchive
{
	DECLARE_CLASS(ULinkerLoad, ULinker, CLASS_Transient, Core)
	NO_DEFAULT_CONSTRUCTOR(ULinkerLoad)

	friend class UObject;
	friend class UPackageMap;

	DWORD					LoadFlags;
	TArray<FLazyLoader*>	LazyLoaders;		// Data that is read later.
	FArchive*				Loader;				// The file.

	ULinkerLoad(UObject* InParent, const TCHAR* InFilename, DWORD InLoadFlags);
	void Destroy();
	void Serialize(FArchive& Ar);

	// Finds everything that is imported, and reads the tables of those files for it.
	void Verify();
	void VerifyImport(INT Index);

	FName GetExportClassPackage(INT Index);
	FName GetExportClassName(INT Index);

	// An object of the class or of one that extends it, or INDEX_NONE. INDEX_NONE for the package means in any group.
	INT FindExportIndex(FName ClassName, FName ClassPackage, FName ObjectName, INT PackageIndex);

	// Makes the object, or says with (UObject*)-1 that it could be made if only that was asked. The class is the exact one.
	UObject* Create(UClass* ObjectClass, FName ObjectName, DWORD LoadFlags, UBOOL Checked);
	void LoadAllObjects();
	UObject* IndexToObject(INT Index);

	// Adds to the tables, for corrections of scripts. OrigExportCount is the number of exports in the file.
	void AppendName(const FName& NewName);
	void AppendImport(const FObjectImport& Import);
	TArray<UObject*> AppendExports(const TArray<FObjectExport>& Exports, INT OrigExportCount);

	// FArchive.
	void Preload(UObject* Object);
	void AttachLazyLoader(FLazyLoader* LazyLoader);
	void DetachLazyLoader(FLazyLoader* LazyLoader);
	void DetachAllLazyLoaders(UBOOL Load);
	void Seek(INT Position)						{ Loader->Seek(Position); }
	INT Tell()									{ return Loader->Tell(); }
	INT TotalSize()								{ return Loader->TotalSize(); }
	void Serialize(void* Data, INT Length)		{ Loader->Serialize(Data, Length); }
	FArchive& operator<<(FName& Name);
	FArchive& operator<<(UObject*& Object);

private:
	UBOOL			Verified;
	TArray<INT>		ExportHash;		// The last export for each checksum. A power of two.

	void ReadTables();
	void CheckTable(INT Count, INT Offset);
	void HideBlankExports();
	void AddToHash(INT Index);
	INT& HashPlace(FName ObjectName, FName ClassName, FName ClassPackage);
	void GiveUpImport(INT Index, UBOOL Private);
	void MarkBrokenLinks(UBOOL Broken);
	void CloseFile();

	UObject* CreateExport(INT Index);
	UObject* CreateImport(INT Index);
	void DetachExport(INT Index);
};

// Writes a package.
class ULinkerSave : public ULinker, public FArchive
{
	DECLARE_CLASS(ULinkerSave, ULinker, CLASS_Transient, Core)
	NO_DEFAULT_CONSTRUCTOR(ULinkerSave)

	FArchive*		Saver;				// The file.

	// By the number of the object or name in the engine: how often it is used, and later its number in the file.
	TArray<INT>		ObjectIndices;
	TArray<INT>		NameIndices;

	ULinkerSave(UObject* InParent, const TCHAR* InFilename);
	void Destroy();

	// FArchive.
	INT MapName(FName* Name)					{ return NameIndices(Name->GetIndex()); }
	INT MapObject(UObject* Object)				{ return Object ? ObjectIndices(Object->GetIndex()) : 0; }
	void Seek(INT Position)						{ Saver->Seek(Position); }
	INT Tell()									{ return Saver->Tell(); }
	void Serialize(void* Data, INT Length)		{ Saver->Serialize(Data, Length); }
	FArchive& operator<<(FName& Name);
	FArchive& operator<<(UObject*& Object);
};

#endif
