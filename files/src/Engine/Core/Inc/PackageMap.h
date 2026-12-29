// The numbers under which both sides of a network game know the objects, names and fields of their common packages.
#pragma once

// A variable or function of a class that goes over the network.
struct FFieldNetCache
{
	UField*	Field;
	INT		FieldNetIndex;
	INT		ConditionIndex;		// Variables of one replication condition share it. INDEX_NONE for functions.
};

// Such fields of one class. They are numbered after the ones of its parent class.
class CORE_API FClassNetCache
{
public:
	FClassNetCache(class UPackageMap& Map, UClass* InClass, FClassNetCache* InSuper);

	INT GetMaxIndex() const					{ return FieldsBase + Fields.Num(); }
	INT GetRepConditionCount() const		{ return RepConditionCount; }
	FFieldNetCache* GetFromField(UObject* Field);
	FFieldNetCache* GetFromIndex(INT Index);

	TArray<FFieldNetCache*> RepProperties;	// To compare one by one, with the ones of the parent classes.

private:
	friend class UPackageMap;

	UClass*							Class;
	FClassNetCache*					Super;
	INT								FieldsBase;
	INT								RepConditionCount;
	TArray<FFieldNetCache>			Fields;
	TMap<UObject*, FFieldNetCache*>	ByField;
};

// A package that both sides need.
class CORE_API FPackageInfo
{
public:
	FString			URL;				// Name of the file to ask for. Empty if it may not be downloaded.
	ULinkerLoad*	Linker;				// NULL while it is not loaded.
	UObject*		Parent;				// The package itself.
	FGuid			Guid;
	INT				FileSize;
	INT				DownloadSize;
	INT				ObjectBase;			// Number of its first object and how many both sides know,
	INT				ObjectCount;
	INT				NameBase;			// the same for its names.
	INT				NameCount;
	INT				LocalGeneration;	// How often the package was extended, here
	INT				RemoteGeneration;	// and on the other side. 0 if it did not say.
	DWORD			PackageFlags;

	FPackageInfo(ULinkerLoad* InLinker = NULL);
};

class CORE_API UPackageMap : public UObject
{
	DECLARE_CLASS(UPackageMap, UObject, CLASS_Transient, Core);

	UPackageMap();
	void Serialize(FArchive& Ar);
	void Destroy();

	// The packages. Both sides must have them in the same order.
	virtual INT AddLinker(ULinkerLoad* Linker);		// With the packages it needs. INDEX_NONE if only the server uses it.
	virtual UBOOL SupportsPackage(UObject* Package);
	void Copy(UPackageMap* Other);					// Shares the lists until one of the two changes them.
	void CopyLinkers(UPackageMap* Other);
	void SetRemoteGeneration(FGuid Guid, INT Generation);
	void RemovePackage(FGuid Guid);
	virtual void Compute();							// Gives out the numbers.

	// The numbers.
	virtual INT ObjectToIndex(UObject* Object);		// INDEX_NONE if the other side does not know it.
	virtual UObject* IndexToObject(INT Index, UBOOL Load);
	virtual INT GetMaxObjectIndex()					{ return MaxObjectIndex; }
	virtual FClassNetCache* GetClassNetCache(UClass* Class);	// NULL if the other side does not know the class.

	// These return whether the other side will know what is meant.
	virtual UBOOL SerializeName(FArchive& Ar, FName& Name);
	virtual UBOOL CanSerializeObject(UObject* Object);
	virtual UBOOL SerializeObject(FArchive& Ar, UClass* Class, UObject*& Object);

	TArray<FPackageInfo>* List;

protected:
	DWORD MaxObjectIndex;
	DWORD MaxNameIndex;

private:
	struct FTables* Tables;

	void Use(FTables* NewTables);
	void Unshare();
	INT FindPackage(const FGuid& Guid) const;
};

// When a variable last went over the network, to send it again if the packet was lost.
struct FPropertyRetirement
{
	INT		InPacketId;		// INDEX_NONE if it did not yet.
	INT		OutPacketId;
	BYTE	Reliable;

	FPropertyRetirement() : InPacketId(INDEX_NONE), OutPacketId(INDEX_NONE), Reliable(0) {}
};
