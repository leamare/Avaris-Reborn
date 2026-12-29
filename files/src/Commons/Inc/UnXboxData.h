/*=============================================================================
	UnXboxData.h: Reading of the content packages of the original Xbox disc.

	The packages on the disc have the same layout as those of the PC, but they
	are marked with the licensee version XBOX_PACKAGE_FORMAT. Vertices are
	packed, and most vertices, indices, animation tracks and texture mips are
	kept outside of the package, in the resource files of ../XboxTextures:

		<Group>.xpr			textures, in the format of the graphics chip
		<Group>_uma.xpr		vertices, vertex colors and animation tracks
		<Group>_pb.xpr		indices, as command lists of the graphics chip

	A group belongs to a map, a character or a weapon. Everything is converted
	to the formats of the PC while the object is loaded, so the rest of the
	engine does not know the difference.
=============================================================================*/

#ifndef _UNXBOXDATA_H
#define _UNXBOXDATA_H

struct FStaticMeshVertex;
struct FStaticMeshUV;
struct FBspVertex;
struct FSkinGPUVertex;
class UTexture;

// Whether an archive reads a package of the disc.
inline UBOOL IsXboxPackage( FArchive& Ar )
{
	return Ar.IsLoading() && Ar.LicenseeVer()==XBOX_PACKAGE_FORMAT;
}

// Read an array which is packed in the package, or whose items are in a
// resource file. Returns true in the second case; the array is empty then
// and has to be filled with LoadXboxItems by the object which owns it.
ENGINE_API UBOOL SerializeXboxItems( FArchive& Ar, TArray<FStaticMeshVertex>& Items );
ENGINE_API UBOOL SerializeXboxItems( FArchive& Ar, TArray<FStaticMeshUV>& Items );
ENGINE_API UBOOL SerializeXboxItems( FArchive& Ar, TArray<FColor>& Items );
ENGINE_API UBOOL SerializeXboxItems( FArchive& Ar, TArray<FBspVertex>& Items );
ENGINE_API UBOOL SerializeXboxItems( FArchive& Ar, TArray<FSkinGPUVertex>& Items );

// Fill an array from the resource files. Packed positions need the
// compression vectors of FPackedPosition.
void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<FStaticMeshVertex>& Items );
void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<FStaticMeshUV>& Items );
void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<FColor>& Items );
void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<FBspVertex>& Items );
void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<FSkinGPUVertex>& Items );
void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<BYTE>& Items );

// Fill Count indices from a command list.
UBOOL LoadXboxIndices( UObject* Owner, const TCHAR* Name, _WORD* Indices, INT Count );

// Fill the mips of a texture. Those without data on the disc get their average color.
UBOOL LoadXboxTexture( UTexture* Texture );

#endif
/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
