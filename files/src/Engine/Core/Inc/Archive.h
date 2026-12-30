// Something that objects are written to or read from: a file, a message, a piece of memory. The same function does both, so
// that they cannot differ, and archives that only look at what goes through find objects or count memory with it.
#pragma once

class CORE_API FArchive
{
public:
	FArchive()									{ Reset(); }
	virtual ~FArchive() {}

	virtual void Serialize(void* Data, INT Length) {}
	virtual void SerializeBits(void* Data, INT Count);
	virtual void SerializeInt(DWORD& Value, DWORD Max)		{ ByteOrderSerialize(&Value, sizeof(Value)); }	// Value is below Max.

	// Names and objects. What becomes of them depends on the archive.
	virtual FArchive& operator<<(FName& Name)				{ return *this; }
	virtual FArchive& operator<<(UObject*& Object)			{ return *this; }
	virtual INT MapName(FName* Name)						{ return 0; }
	virtual INT MapObject(UObject* Object)					{ return 0; }
	virtual void Preload(UObject* Object) {}				// Reads all of it now.
	virtual UBOOL ShouldSerializeProperty(const UProperty* Property) { return 1; }

	// For those that count. The third number is the part that has to be in one piece.
	virtual void CountBytes(SIZE_T Num, SIZE_T Max) {}
	virtual void CountBytes(SIZE_T Num, SIZE_T Max, SIZE_T Contiguous) {}

	// The place in the file, or INDEX_NONE without one.
	virtual INT Tell()										{ return INDEX_NONE; }
	virtual INT TotalSize()									{ return INDEX_NONE; }
	virtual UBOOL AtEnd();
	virtual void Seek(INT Position) {}
	virtual void Precache(INT Count) {}						// So much will be read next.
	virtual void AttachLazyLoader(FLazyLoader* Loader) {}
	virtual void DetachLazyLoader(FLazyLoader* Loader) {}
	virtual void Flush() {}
	virtual UBOOL Close()									{ return !ArIsError; }
	virtual UBOOL GetError()								{ return ArIsError; }

	// For numbers. Files have the byte order of the processor.
	FArchive& ByteOrderSerialize(void* Data, INT Length)
	{
		Serialize(Data, Length);
		return *this;
	}

	INT Ver() const											{ return ArVer; }
	INT LicenseeVer() const									{ return ArLicenseeVer; }
	INT NetVer() const										{ return ArNetVer & 0x7fffffff; }
	UBOOL IsNet() const										{ return ArNetVer < 0; }
	UBOOL IsLoading() const									{ return ArIsLoading; }
	UBOOL IsSaving() const									{ return ArIsSaving; }
	UBOOL IsTrans() const									{ return ArIsTrans; }
	UBOOL IsPersistent() const								{ return ArIsPersistent; }
	UBOOL IsError() const									{ return ArIsError; }
	UBOOL IsCriticalError() const							{ return ArIsCriticalError; }
	UBOOL ForEdit() const									{ return ArForEdit; }
	UBOOL ForClient() const									{ return ArForClient; }
	UBOOL ForServer() const									{ return ArForServer; }
	UBOOL ContainsCode() const								{ return ArContainsCode; }
	UBOOL IsRawUData() const								{ return ArIsRawUData; }

	void SetVer(INT Version)								{ ArVer = Version; }
	void SetLicenseeVer(INT Version)						{ ArLicenseeVer = Version; }
	void SetRawUData(UBOOL Raw)								{ ArIsRawUData = Raw; }
	void SetInError()										{ ArIsError = ArIsCriticalError = 1; }
	void ThisContainsCode()									{ ArContainsCode = 1; }

	CORE_API friend FArchive& operator<<(FArchive& Ar, FString& Text);

protected:
	INT		ArVer;					// Of the package.
	INT		ArLicenseeVer;
	INT		ArNetVer;				// Of the other side. The highest bit is set if there is one.
	UBOOL	ArIsLoading;
	UBOOL	ArIsSaving;
	UBOOL	ArIsTrans;				// To take changes back, not to keep anything.
	UBOOL	ArIsPersistent;			// To or from a package.
	UBOOL	ArIsError;
	UBOOL	ArIsCriticalError;
	UBOOL	ArForEdit;				// Who the data is for.
	UBOOL	ArForClient;
	UBOOL	ArForServer;
	UBOOL	ArContainsCode;
	UBOOL	ArIsRawUData;			// Vectors are written in full in messages.
	INT		ArMaxSerializeSize;		// The longest text that is accepted. 0 means any.

	// As they are in a new archive.
	void Reset();
};

inline FArchive& operator<<(FArchive& Ar, ANSICHAR& Value)	{ Ar.Serialize(&Value, sizeof(Value)); return Ar; }
inline FArchive& operator<<(FArchive& Ar, BYTE& Value)		{ Ar.Serialize(&Value, sizeof(Value)); return Ar; }
inline FArchive& operator<<(FArchive& Ar, SBYTE& Value)		{ Ar.Serialize(&Value, sizeof(Value)); return Ar; }
inline FArchive& operator<<(FArchive& Ar, _WORD& Value)		{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }
inline FArchive& operator<<(FArchive& Ar, SWORD& Value)		{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }
inline FArchive& operator<<(FArchive& Ar, DWORD& Value)		{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }
inline FArchive& operator<<(FArchive& Ar, INT& Value)		{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }
inline FArchive& operator<<(FArchive& Ar, QWORD& Value)		{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }
inline FArchive& operator<<(FArchive& Ar, SQWORD& Value)	{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }
inline FArchive& operator<<(FArchive& Ar, FLOAT& Value)		{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }
inline FArchive& operator<<(FArchive& Ar, DOUBLE& Value)	{ return Ar.ByteOrderSerialize(&Value, sizeof(Value)); }

// A whole number that takes fewer bytes in old packages if it is small: Ar << AR_INDEX(Number).
struct FCompactIndex
{
	INT Value;
	friend CORE_API FArchive& operator<<(FArchive& Ar, FCompactIndex& Index);
};
#define AR_INDEX(Number) (*(FCompactIndex*)&(Number))
