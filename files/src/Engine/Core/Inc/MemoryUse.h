// How much memory objects take, for the lists of the console and the editor.
#pragma once

// Num is what is in use, Max what is taken, and Contiguous the part of it that has to be in one piece.
struct FMemoryUse
{
	SIZE_T Num, Max, Contiguous;

	FMemoryUse(SIZE_T InNum = 0, SIZE_T InMax = 0, SIZE_T InContiguous = 0) : Num(InNum), Max(InMax), Contiguous(InContiguous) {}
	void Add(const FMemoryUse& Other)
	{
		Num += Other.Num;
		Max += Other.Max;
		Contiguous += Other.Contiguous;
	}
};

// Asks one object.
class CORE_API FArchiveCountMem : public FArchive
{
public:
	FArchiveCountMem(UObject* Object)								{ Object->Serialize(*this); }

	SIZE_T GetNum() const											{ return Use.Num; }
	SIZE_T GetMax() const											{ return Use.Max; }
	SIZE_T GetContiguous() const									{ return Use.Contiguous; }
	const FMemoryUse& GetUse() const								{ return Use; }

	virtual void CountBytes(SIZE_T Num, SIZE_T Max)					{ Use.Add(FMemoryUse(Num, Max)); }
	virtual void CountBytes(SIZE_T Num, SIZE_T Max, SIZE_T Whole)	{ Use.Add(FMemoryUse(Num, Max, Whole)); }

private:
	FMemoryUse Use;
};

// All objects of a class, and one object.
struct FItem : FMemoryUse
{
	UClass*	Class;
	INT		Count;

	FItem(UClass* InClass = NULL) : Class(InClass), Count(0) {}
	void Add(const FArchiveCountMem& Ar)
	{
		++Count;
		FMemoryUse::Add(Ar.GetUse());
	}
};
struct FSubItem : FMemoryUse
{
	UObject* Object;

	FSubItem(UObject* InObject, SIZE_T InNum, SIZE_T InMax, SIZE_T InContiguous = 0)
		: FMemoryUse(InNum, InMax, InContiguous), Object(InObject) {}
};
