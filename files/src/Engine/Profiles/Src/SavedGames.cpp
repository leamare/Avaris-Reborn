// Profiles in files.
//
// A file begins with the position of a list of names. Up to there it has the variables of the object one behind the other,
// without their names, so that it depends on the class. A name is the number of its place in the list.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "SavedGames.h"

IMPLEMENT_CLASS(ULoadSaveManager);

// What both directions have in common. Automated variables are those that have a value from the settings.
class FSaveArchive : public FArchive
{
public:
	FSaveArchive()
	{
		ArIsPersistent = ArIsRawUData = 1;
	}
	UBOOL ShouldSerializeProperty(const UProperty* Property)
	{
		return !(Property->PropertyFlags & CPF_Automated) && !Property->IsA(UDelegateProperty::StaticClass());
	}
	using FArchive::operator<<;

protected:
	TArray<FName>	Names;
};

class FSaveWriter : public FSaveArchive
{
public:
	FSaveWriter(TArray<BYTE>& InBytes, UObject* Object) : Bytes(InBytes)
	{
		ArIsSaving = 1;
		INT NamesAt = 0;
		(FArchive&)*this << NamesAt;
		Object->Serialize(*this);
		NamesAt = Bytes.Num();
		appMemcpy(&Bytes(0), &NamesAt, sizeof(NamesAt));

		INT Count = Names.Num();
		(FArchive&)*this << Count;
		for (INT i = 0; i < Count; ++i)
			(FArchive&)*this << *FName::GetEntry(Names(i).GetIndex());
	}
	void Serialize(void* Data, INT Length)
	{
		if (Length > 0)
			appMemcpy(&Bytes(Bytes.Add(Length)), Data, Length);
	}
	INT Tell()						{ return Bytes.Num(); }
	INT TotalSize()					{ return Bytes.Num(); }
	FArchive& operator<<(FName& Name)
	{
		INT Number = Names.AddUniqueItem(Name);
		return (FArchive&)*this << Number;
	}
	FArchive& operator<<(UObject*& Object)
	{
		UObject* None = NULL;
		Serialize(&None, sizeof(None));
		return *this;
	}

private:
	TArray<BYTE>&	Bytes;
};

// Throws a text if the file is damaged.
class FSaveReader : public FSaveArchive
{
public:
	FSaveReader(const TArray<BYTE>& InBytes, UObject* Object) : Bytes(InBytes), At(0), End(InBytes.Num())
	{
		ArIsLoading = 1;
		INT NamesAt = 0, Count = 0;
		(FArchive&)*this << NamesAt;
		const INT Start = At;
		if (NamesAt < Start || NamesAt > End)
			appThrowf(TEXT("it has no list of names"));
		At = NamesAt;
		(FArchive&)*this << Count;
		for (INT i = 0; i < Count; ++i)
		{
			FNameEntry Entry;
			(FArchive&)*this << Entry;
			Names.AddItem(FName(Entry.GetName()));
		}
		At = Start;
		End = NamesAt;
		Object->Serialize(*this);
		if (At != End)
			appThrowf(TEXT("it is not from this version of the game"));
	}
	void Serialize(void* Data, INT Length)
	{
		if (Length < 0 || Length > End - At)
			appThrowf(TEXT("it is too short"));
		if (Length)
			appMemcpy(Data, &Bytes(At), Length);
		At += Length;
	}
	INT Tell()						{ return At; }
	INT TotalSize()					{ return Bytes.Num(); }
	UBOOL AtEnd()					{ return At >= End; }
	FArchive& operator<<(FName& Name)
	{
		INT Number = 0;
		(FArchive&)*this << Number;
		if (!Names.IsValidIndex(Number))
			appThrowf(TEXT("it has a name that is not in its list"));
		Name = Names(Number);
		return *this;
	}
	FArchive& operator<<(UObject*& Object)
	{
		Serialize(&Object, sizeof(Object));
		Object = NULL;
		return *this;
	}

private:
	const TArray<BYTE>&	Bytes;
	INT					At;
	INT					End;
};

/*-----------------------------------------------------------------------------
	Files.
-----------------------------------------------------------------------------*/

static FString ProfilesFolder()
{
	return GFileManager->GetUserDirectory() + PATH_SEPARATOR + TEXT("Profiles") + PATH_SEPARATOR;
}

// Profiles used to be beside the game. The first start with a directory of the player takes them along.
static void CopyOldProfiles()
{
	const FString Old = GFileManager->GetDefaultDirectory() + PATH_SEPARATOR + TEXT("Profiles") + PATH_SEPARATOR, New = ProfilesFolder();
	if (Old == New || GFileManager->Exists(*New))
		return;
	GFileManager->MakeDirectory(*New, 1);
	const TArray<FString> Names = GFileManager->FindFiles(*(Old + TEXT("*")), 0, 1);
	for (INT i = 0; i < Names.Num(); i++)
	{
		const FString File = Names(i) + PATH_SEPARATOR + TEXT("AVARIS_PROFILE.PRO");
		if (GFileManager->FileSize(*(Old + File)) > 0 && GFileManager->Copy(*(New + File), *(Old + File)) == COPY_OK)
			debugf(NAME_Init, TEXT("Copied the profile %s to %s"), *Names(i), *New);
	}
}

// Players type these names, and the folder is deleted with everything in it. So it has to be one below ours.
static UBOOL IsFolderName(const FString& Name)
{
	if (Name == TEXT("") || Name == TEXT(".") || Name == TEXT(".."))
		return 0;
	for (const TCHAR* Letter = *Name; *Letter; ++Letter)
		if (*Letter == '/' || *Letter == '\\' || *Letter == ':')
			return 0;
	return 1;
}

static FString FolderOf(const FString& Name)
{
	return ProfilesFolder() + Name + PATH_SEPARATOR;
}

void ULoadSaveManager::Init(UClient* Client)
{
	guard(ULoadSaveManager::Init);
	FString ClassName;
	if (!GConfig->GetString(TEXT("Engine.Engine"), TEXT("GameProfileClass"), ClassName))
		ClassName = TEXT("Engine.PlayerProfile");
	ProfileClass = StaticLoadClass(UPlayerProfile::StaticClass(), NULL, *ClassName, NULL, 0, NULL);
	GLoadSaveManager = this;
	CopyOldProfiles();
	unguard;
}

void ULoadSaveManager::Destroy()
{
	if (GLoadSaveManager == this)
		GLoadSaveManager = NULL;
	Super::Destroy();
}

UBOOL ULoadSaveManager::LoadGameObject(const FString& Name, UObject* Object)
{
	guard(ULoadSaveManager::LoadGameObject);
	TArray<BYTE> Bytes, Before;
	if (!Object || !IsFolderName(Name) || !appLoadFileToArray(Bytes, *(FolderOf(Name) + TEXT("AVARIS_PROFILE.PRO"))))
		return 0;
	FSaveWriter(Before, Object);
	try
	{
		FSaveReader(Bytes, Object);
		return 1;
	}
	catch (const TCHAR* Reason)
	{
		debugf(NAME_Warning, TEXT("The file of the profile \"%s\" is damaged: %s"), *Name, Reason);
		FSaveReader(Before, Object);
		return 0;
	}
	unguard;
}

// The old file stays until the new one is complete.
UBOOL ULoadSaveManager::SaveGameObject(const FString& Name, UObject* Object)
{
	guard(ULoadSaveManager::SaveGameObject);
	const FString Folder = FolderOf(Name), New = Folder + TEXT("AVARIS_PROFILE.NEW");
	if (!Object || !IsFolderName(Name) || !GFileManager->MakeDirectory(*Folder, 1))
		return 0;
	TArray<BYTE> Bytes;
	FSaveWriter(Bytes, Object);
	if (appSaveArrayToFile(Bytes, *New) && GFileManager->Move(*(Folder + TEXT("AVARIS_PROFILE.PRO")), *New, 1, 1))
		return 1;
	GFileManager->Delete(*New);
	return 0;
	unguard;
}

UBOOL ULoadSaveManager::DeleteGameObject(const FString& Name)
{
	return IsFolderName(Name) && GFileManager->DeleteDirectory(*FolderOf(Name), 1, 1);
}

UBOOL ULoadSaveManager::ListGameObjects(TArray<FString>& Names)
{
	guard(ULoadSaveManager::ListGameObjects);
	Names.Empty();
	if (!GFileManager->MakeDirectory(*ProfilesFolder(), 1))
	{
		debugf(NAME_Warning, TEXT("There is no folder %s and it cannot be made"), *ProfilesFolder());
		return 0;
	}
	Names = GFileManager->FindFiles(*(ProfilesFolder() + TEXT("*")), 0, 1);
	return 1;
	unguard;
}
