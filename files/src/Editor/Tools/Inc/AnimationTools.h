// Sequences of animation sets and the parts of skeletal meshes, for the window of assets.
#pragma once

#include <vector>

#include "AssetTools.h"

// Gives the mesh this set for all actors that have no other. NULL takes it away.
UNREALED_API void LinkAnimation(USkeletalMesh* Mesh, UMeshAnimation* Animation);

UNREALED_API void DeleteSequence(UMeshAnimation* Animation, FName Sequence);
UNREALED_API UBOOL RenameSequence(UMeshAnimation* Animation, FName Sequence, FName NewName);		// 0 if the name is taken.
// Moves the sequences of one set into another one, whose skeleton gets the bones that it does not have. Gives how many.
UNREALED_API INT MergeAnimations(UMeshAnimation* Into, UMeshAnimation* From, USkeletalMesh* Mesh, UBOOL bReplace);
// Leaves out keys that are close to what is between the others. INDEX_NONE means all. Gives the bytes it has now.
UNREALED_API INT CompressSequences(UMeshAnimation* Animation, INT Index, FLOAT KeysToKeep, UBOOL bShortNumbers);

// Groups and events go from one set to another by the names of the sequences. Both give how many sequences changed.
UNREALED_API void CopySequenceMarks(UMeshAnimation* Animation);
UNREALED_API INT PasteSequenceGroups(UMeshAnimation* Animation);
UNREALED_API INT PasteSequenceEvents(UMeshAnimation* Animation);
UNREALED_API UBOOL HasSequenceMarks();

// How one of the models for a distance is made.
struct FLodPlan
{
	FLOAT	Size = 1.f;					// On the screen, from which on it is drawn.
	FLOAT	Part = 1.f;					// Of the vertices that it keeps.
	FLOAT	Hysteresis = 0.01f;
	INT		MaxInfluences = 4;
	UBOOL	bMake = 1;					// Else it stays as it is, as an artist made it.
	INT		Method = MSM_SmoothOnly;	// How parts of it go with one bone.
	INT		MinFaces = 32, MaxParts = 24;
	UBOOL	bGraphicsChip = 1;			// The graphics chip moves it.
};
UNREALED_API std::vector<FLodPlan> ReadLodPlans(USkeletalMesh* Mesh);
UNREALED_API void MakeLodModels(USkeletalMesh* Mesh, const std::vector<FLodPlan>& Plans);
// Puts a file of another program in the place of one model.
UNREALED_API UBOOL ImportLodModel(USkeletalMesh* Mesh, INT Level, const TCHAR* Path);

// A place on a bone where other things are fastened.
struct FMeshSocket
{
	FName		Alias = NAME_None, Bone = NAME_None;
	FVector		Place = FVector(0, 0, 0);
	FRotator	Turn = FRotator(0, 0, 0);
};
UNREALED_API std::vector<FMeshSocket> ReadSockets(const USkeletalMesh* Mesh);
UNREALED_API void WriteSockets(USkeletalMesh* Mesh, const std::vector<FMeshSocket>& Sockets);

// After the boxes of its bones have changed, or its scale.
UNREALED_API void UpdateBoneBoxes(USkeletalMesh* Mesh);

// Scale, place, bounds, detail and sockets of a mesh, to give them to another one.
UNREALED_API void CopyMeshSettings(USkeletalMesh* Mesh);
UNREALED_API void PasteMeshSettings(USkeletalMesh* Mesh);
UNREALED_API UBOOL HasMeshSettings();
