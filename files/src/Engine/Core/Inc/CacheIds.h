// Numbers of things in the cache: the kind in the lowest byte, and what it belongs to above it.
#pragma once

enum ECacheIDBase
{
	CID_StaticMap			= 0x18,
	CID_InputMap			= 0x1f,
	CID_ActorLightCache		= 0x30,
	CID_RenderTexture		= 0xe0,
};

inline QWORD MakeCacheID(ECacheIDBase Kind, UObject* Owner)
{
	return Kind | (QWORD)(Owner ? Owner->GetIndex() : 0) << 8;
}
inline QWORD MakeCacheID(ECacheIDBase Kind, DWORD Number, BYTE SmallNumber, UObject* Owner)
{
	return Kind | (DWORD)SmallNumber << 8 | Number << 16 | (QWORD)(Owner ? Owner->GetIndex() : 0) << 32;
}
// One that was not there before.
CORE_API QWORD MakeCacheID(ECacheIDBase Kind);
