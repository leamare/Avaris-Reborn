// The movements of a mesh, by name.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

#pragma pack(push, 4)

// Something happens at a moment of a movement: a sound, an effect, a script function.
struct FMeshAnimNotify
{
	FLOAT				Time = 0;				// 0 at the start of the movement, 1 at the end.
	FName				Function = NAME_None;	// Old packages have only the name of a script function.
	class UAnimNotify*	NotifyObject = NULL;

	friend FArchive& operator<<(FArchive& Ar, FMeshAnimNotify& N);
};

struct FMeshAnimSeq
{
	FName					Name = NAME_None;
	TArray<FName>			Groups;
	INT						StartFrame = 0;
	INT						NumFrames = 0;
	FLOAT					Rate = 30;			// Frames in a second.
	TArray<FMeshAnimNotify>	Notifys;
	FLOAT					Bookmark = 0;		// Where the browser of the editor was.

	void AddGroup(FName Group)
	{
		if (Group != NAME_None)
			Groups.AddUniqueItem(Group);
	}
	void Erase()									{ *this = FMeshAnimSeq(); }

	// Names of functions become objects.
	void UpdateOldNotifies(UObject* Outer);

	friend FArchive& operator<<(FArchive& Ar, FMeshAnimSeq& S);
};

#pragma pack(pop)
