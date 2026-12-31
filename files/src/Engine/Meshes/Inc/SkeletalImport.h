// Skeletons, skins and movements as modelling programs write them. The structures with binary names lie like this in the files.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

#pragma pack(push, 4)

// Before each part of a file.
struct VChunkHeader
{
	ANSICHAR	ChunkID[20];
	INT			TypeFlag;
	INT			DataSize;		// Bytes of one structure.
	INT			DataCount;
};

struct VMaterial
{
	ANSICHAR	MaterialName[64];
	INT			TextureIndex;
	DWORD		PolyFlags;
	INT			AuxMaterial;
	DWORD		AuxFlags;
	INT			LodBias;
	INT			LodStyle;
};

struct VBone
{
	ANSICHAR	Name[64];
	DWORD		Flags;
	INT			NumChildren;
	INT			ParentIndex;	// 0 for the root.
	VJointPos	BonePos;
};

// The same for files with movements.
typedef VBone FNamedBoneBinary;

struct VRawBoneInfluence
{
	FLOAT		Weight;
	INT			PointIndex;
	INT			BoneIndex;
};

struct VVertex
{
	_WORD		PointIndex;
	FLOAT		U, V;
	BYTE		MatIndex;
	BYTE		Reserved;
};

struct VPoint
{
	FVector		Point;
};

struct VQuatAnimKey
{
	FVector		Position;		// Both as the parent sees it.
	FQuat		Orientation;
	FLOAT		Time;			// Until the next key.

	friend FArchive& operator<<(FArchive& Ar, VQuatAnimKey& K)	{ return Ar << K.Position << K.Orientation << K.Time; }
};

struct AnimInfoBinary
{
	ANSICHAR	Name[64];
	ANSICHAR	Group[64];
	INT			TotalBones;
	INT			RootInclude;
	INT			KeyCompressionStyle;
	INT			KeyQuotum;
	FLOAT		KeyReduction;
	FLOAT		TrackTime;
	FLOAT		AnimRate;
	INT			StartBone;
	INT			FirstRawFrame;
	INT			NumRawFrames;
};

#pragma pack(pop)

// All of a file with a skin.
struct USkelImport
{
	TArray<VMaterial>			Materials;
	TArray<FVector>				Points;
	TArray<VVertex>				Wedges;
	TArray<VTriangle>			Faces;
	TArray<VBone>				RefBonesBinary;
	TArray<VRawBoneInfluence>	Influences;
};

// How a movement shall be made of raw keys.
struct MotionChunkDigestInfo
{
	FName	Name;
	FName	Group;
	INT		RootInclude;
	INT		KeyCompressionStyle;
	INT		KeyQuotum;
	FLOAT	KeyReduction;
	FLOAT	TrackTime;
	FLOAT	AnimRate;
	INT		StartBone;
	INT		FirstRawFrame;
	INT		NumRawFrames;
};

// What an animation set keeps while it is made.
struct AnimImportHelpObject
{
	TArray<MotionChunkDigestInfo>	MovesInfo;
	INT								RawNumFrames = 0;
	TArray<VQuatAnimKey>			RawAnimKeys;		// All bones of the first frame, then those of the next one.
	TArray<AnimInfoBinary>			RawAnimSeqInfo;
	FLOAT							CompFactor = 1.f;	// How many keys may stay.
};

// How wrong a track would be without a key.
struct TrackDiffs
{
	FLOAT			BoneBias;
	TArray<FLOAT>	QuatErr;
	TArray<FLOAT>	PosErr;
};
