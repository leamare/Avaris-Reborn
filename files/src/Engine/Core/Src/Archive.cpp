// The parts that archives have in common.
//
// The numbers of old packages: PackageStream of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"

enum { VERSION_PlainIndices = 145 };	// From this version of packages on, these numbers are written in full.

void FArchive::Reset()
{
	ArVer = PACKAGE_FILE_VERSION;
	ArLicenseeVer = PACKAGE_FILE_VERSION_LICENSEE;
	ArNetVer = ENGINE_NEGOTIATION_VERSION;
	ArIsLoading = ArIsSaving = ArIsTrans = ArIsPersistent = 0;
	ArIsError = ArIsCriticalError = 0;
	ArForEdit = ArForClient = ArForServer = 1;
	ArContainsCode = ArIsRawUData = 0;
	ArMaxSerializeSize = 0;
}

UBOOL FArchive::AtEnd()
{
	const INT Position = Tell();
	return Position != INDEX_NONE && Position >= TotalSize();
}

// Whole bytes, unless the archive can do better. The bits that were not asked for are zero.
void FArchive::SerializeBits(void* Data, INT Count)
{
	Serialize(Data, (Count + 7) / 8);
	if (IsLoading() && Count % 8)
		((BYTE*)Data)[Count / 8] &= (1 << Count % 8) - 1;
}

// Old packages have 6 bits in the first byte, 7 in each of the next three and the rest in a fifth, the lowest first. The
// highest bit of the first byte is the sign. The bit below it, and the highest one of the others, say that more follow.
FArchive& operator<<(FArchive& Ar, FCompactIndex& Index)
{
	if (Ar.Ver() >= VERSION_PlainIndices || (!Ar.IsLoading() && !Ar.IsSaving()))
		return Ar << Index.Value;

	DWORD Rest = Index.Value < 0 ? 0 - (DWORD)Index.Value : Index.Value;
	BYTE Part = (Index.Value < 0 ? 0x80 : 0) | (Rest & 0x3f) | (Rest > 0x3f ? 0x40 : 0);
	Ar << Part;
	const UBOOL Negative = Part & 0x80;
	UBOOL More = Part & 0x40;
	DWORD Value = Part & 0x3f;
	Rest >>= 6;
	for (INT Shift = 6; More; Shift += 7)
	{
		const UBOOL Last = Shift == 27;
		Part = Last ? Rest : (Rest & 0x7f) | (Rest > 0x7f ? 0x80 : 0);
		Ar << Part;
		Rest >>= 7;
		More = !Last && Part & 0x80;
		Value |= (DWORD)(Last ? Part : Part & 0x7f) << Shift;
	}
	Index.Value = Negative ? 0 - Value : Value;
	return Ar;
}
