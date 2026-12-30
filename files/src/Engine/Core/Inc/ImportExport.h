// Objects from files of other programs, and back. Each kind of file has a class of its own that does the work.
#pragma once

class ULevel;

// Makes objects from a file, or new ones without a file.
class CORE_API UFactory : public UObject
{
	DECLARE_ABSTRACT_CLASS(UFactory, UObject, 0, Core)

	UClass* SupportedClass;			// Makes objects of this class.
	UClass* ContextClass;
	FString Description;			// For the menus of the editor.
	FString InContextCommand;
	FString OutOfContextCommand;
	TArray<FString> Formats;		// The files it reads: "bmp;Texture".
	BITFIELD bCreateNew : 1;		// Needs no file.
	BITFIELD bShowPropertySheet : 1;
	BITFIELD bShowCategories : 1;
	BITFIELD bText : 1;				// The file is a text.
	BITFIELD bMulti : 1;
	INT AutoPriority;				// Lower ones are asked first, those below 0 only by name.

	UFactory();
	void StaticConstructor();
	void Serialize(FArchive& Ar);

	// NULL if the file is not one of its own. The buffer ends with a zero that is not counted.
	virtual UObject* FactoryCreateText(ULevel* InLevel, UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context,
		const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn) { return NULL; }
	virtual UObject* FactoryCreateBinary(UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context,
		const TCHAR* Type, const BYTE*& Buffer, const BYTE* BufferEnd, FFeedbackContext* Warn) { return NULL; }
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context,
		FFeedbackContext* Warn) { return NULL; }

	// Asks the given factory, or all that can make this class. NULL with a warning if none of them can.
	static UObject* StaticImportObject(ULevel* InLevel, UClass* Class, UObject* InOuter, FName Name, DWORD Flags,
		const TCHAR* Filename = TEXT(""), UObject* Context = NULL, UFactory* Factory = NULL, const TCHAR* Parms = NULL,
		FFeedbackContext* Warn = GWarn);
};

template <class T> T* ImportObject(ULevel* InLevel, UObject* Outer, FName Name, DWORD Flags, const TCHAR* Filename = TEXT(""),
	UObject* Context = NULL, UFactory* Factory = NULL, const TCHAR* Parms = NULL, FFeedbackContext* Warn = GWarn)
{
	return (T*)UFactory::StaticImportObject(InLevel, T::StaticClass(), Outer, Name, Flags, Filename, Context, Factory, Parms, Warn);
}

// Reads a text file.
class CORE_API UTextBufferFactory : public UFactory
{
	DECLARE_CLASS(UTextBufferFactory, UFactory, 0, Core)

	UTextBufferFactory() {}
	void StaticConstructor();
	UObject* FactoryCreateText(ULevel* InLevel, UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context,
		const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn);
};

// Writes objects of a class, and of the classes that extend it.
class CORE_API UExporter : public UObject
{
	DECLARE_ABSTRACT_CLASS(UExporter, UObject, 0, Core)

	UClass* SupportedClass;
	TArray<FString> Formats;		// The files it writes: "bmp", or "*" for every kind.
	INT TextIndent;					// So many spaces before each line.
	BITFIELD bText : 1;				// The file is a text.
	BITFIELD bMulti : 1;

	UExporter();
	void StaticConstructor();
	void Serialize(FArchive& Ar);

	virtual UBOOL ExportText(UObject* Object, const TCHAR* Type, FOutputDevice& Ar, FFeedbackContext* Warn)		{ return 0; }
	virtual UBOOL ExportBinary(UObject* Object, const TCHAR* Type, FArchive& Ar, FFeedbackContext* Warn)		{ return 0; }

	// A new one for the object, that of the nearest class. NULL if nobody can write it like that.
	static UExporter* FindExporter(UObject* Object, const TCHAR* FileType);

	// These find an exporter when there is none given.
	static INT ExportToFile(UObject* Object, UExporter* Exporter, const TCHAR* Filename, UBOOL NoReplaceIdentical = 0,
		UBOOL Prompt = 0, UBOOL bForce = 0);
	static void ExportToArchive(UObject* Object, UExporter* Exporter, FArchive& Ar, const TCHAR* FileType);
	static void ExportToOutputDevice(UObject* Object, UExporter* Exporter, FOutputDevice& Out, const TCHAR* FileType, INT Indent);
};

// Any object, with what differs from the defaults of its class.
class CORE_API UObjectExporterT3D : public UExporter
{
	DECLARE_CLASS(UObjectExporterT3D, UExporter, 0, Editor)

	void StaticConstructor();
	UBOOL ExportText(UObject* Object, const TCHAR* Type, FOutputDevice& Ar, FFeedbackContext* Warn);
};

// An object as defaultproperties of a script. The objects it owns come first: they cannot stand between its properties.
class CORE_API UObjectExporterDefProps : public UExporter
{
	DECLARE_CLASS(UObjectExporterDefProps, UExporter, 0, Editor)

	UBOOL ExportText(UObject* Object, const TCHAR* Type, FOutputDevice& Ar, FFeedbackContext* Warn);

private:
	void ExportOwned(UObject* Object, FOutputDevice& Ar);
};
