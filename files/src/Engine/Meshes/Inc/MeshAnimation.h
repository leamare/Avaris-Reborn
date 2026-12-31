// A set of movements for skeletons. A mesh finds its bones in it by their names.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

struct AnimImportHelpObject;
class USkeletalMesh;

// Where the data of the disc keeps the keys of a set.
#define ANIM_SET_PF TEXT("%s_anim")

struct FNamedBone
{
	FName	Name;
	DWORD	Flags;
	INT		ParentIndex;		// 0 for the root.
	FVector	Position;			// In the pose that the set was made for.
	BYTE	TranslationMethod;	// Whether the bone takes its place from the movement or from the mesh, for importers.

	friend FArchive& operator<<(FArchive& Ar, FNamedBone& B);
};

class ENGINE_API UMeshAnimation : public UObject
{
	DECLARE_CLASS(UMeshAnimation, UObject, CLASS_SafeReplace, Engine)
public:
	INT						InternalVersion;
	TArray<FNamedBone>		RefBones;
	TArray<MotionChunk>		Moves;			// One for each of the sequences.
	TArray<FMeshAnimSeq>	AnimSeqs;
	AnimImportHelpObject*	DigestHelper;	// What the importer has read, only in the editor.

	UMeshAnimation() {}
	void Serialize(FArchive& Ar) override;
	void PostLoad() override;
	void Destroy() override;

	INT FindSequence(FName Name) const;		// INDEX_NONE if there is none.
	virtual FMeshAnimSeq* GetAnimSeq(FName Name);
	virtual MotionChunk* GetMovement(FName Name);

	// For the editor.
	virtual void InitForDigestion();
	virtual UBOOL AdjustMovement(FName Name, FCoords Adjustment);
	virtual void ConformBones(UMeshAnimation* Target, USkeletalMesh* ReferenceMesh);
	virtual void ConformMoves(UMeshAnimation* Source, USkeletalMesh* ReferenceMesh);
	virtual INT MemFootprint();
	virtual INT SequenceMemFootprint(FName Name);
	virtual INT SortSequencesByName();
	virtual INT MoveSequenceByIndex(INT Source, INT Target);
};

// Old packages may name this class. It holds nothing.
class ENGINE_API UAnimation : public UObject
{
	DECLARE_CLASS(UAnimation, UObject, CLASS_SafeReplace, Engine)
	void Serialize(FArchive& Ar) override {}
};
