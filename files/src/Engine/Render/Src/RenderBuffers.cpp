// Simple contents for the video card.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

IMPLEMENT_CLASS(UVertexBuffer);
IMPLEMENT_CLASS(UIndexBuffer);

INT FRawColorStream::GetComponents(FVertexComponent* Components)
{
	Components[0] = {CT_Color, FVF_Diffuse};
	return 1;
}

FArchive& operator<<(FArchive& Ar, FRawColorStream& Stream)
{
	if (IsXboxPackage(Ar))
		Stream.bInXPR = SerializeXboxItems(Ar, Stream.Colors);
	else
		Ar << Stream.Colors;
	return Ar << Stream.Revision;
}

void FSolidColorTexture::GetTextureData(INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL ColoredMips)
{
	check(MipIndex == 0);
	check(DestFormat == TEXF_RGBA8);
	*(FColor*)Dest = Color;
}

/*-----------------------------------------------------------------------------
	Vertices for one frame.
-----------------------------------------------------------------------------*/

namespace
{
	// An unused place is kept for that many frames.
	enum { POOL_LIFE_TIME = 500 };

	class FVertexPool : public FVertexStream
	{
	public:
		FVertexPool*	Next;
		FVertexStream*	Client;
		INT				FramesLeft;

		FVertexPool(INT InSize, FVertexPool* InNext) : Next(InNext), Client(NULL), FramesLeft(0), Size(InSize), BaseRevision(0), Revision(0) {}

		// Its content is new, whatever the revision of the client is.
		void SetClient(FVertexStream* NewClient)
		{
			Client = NewClient;
			BaseRevision = Revision + 1;
		}

		virtual INT GetRevision()								{ return Revision = BaseRevision + Client->GetRevision(); }
		virtual INT GetStride()									{ return Client->GetStride(); }
		virtual INT GetSize()									{ return Size; }
		virtual INT GetComponents(FVertexComponent* Components)	{ return Client->GetComponents(Components); }
		virtual void GetStreamData(void* Dest)					{ Client->GetStreamData(Dest); }
		virtual void GetRawStreamData(void** Dest, INT FirstVertex)	{ Client->GetRawStreamData(Dest, FirstVertex); }

	private:
		INT				Size, BaseRevision, Revision;
	};

	FVertexPool* FirstPool;
}

// The one that it has already, else the smallest free one that is large enough.
FVertexStream* GetVertexPool(FVertexStream* Client)
{
	guard(GetVertexPool);

	const INT Size = Client->GetSize();
	FVertexPool* Best = NULL;
	for (FVertexPool* Pool = FirstPool; Pool; Pool = Pool->Next)
	{
		if (Pool->GetSize() < Size)
			continue;
		if (Pool->Client == Client)
		{
			Best = Pool;
			break;
		}
		if (!Pool->Client && (!Best || Pool->GetSize() < Best->GetSize()))
			Best = Pool;
	}
	if (!Best)
		Best = FirstPool = new FVertexPool(Size, FirstPool);

	if (Best->Client != Client)
		Best->SetClient(Client);
	Best->FramesLeft = POOL_LIFE_TIME;
	return Best;

	unguard;
}

// After each frame.
void UpdateVertexPools()
{
	guard(UpdateVertexPools);

	for (FVertexPool** Link = &FirstPool; *Link;)
	{
		FVertexPool* const Pool = *Link;
		Pool->Client = NULL;
		if (--Pool->FramesLeft > 0)
			Link = &Pool->Next;
		else
		{
			*Link = Pool->Next;
			delete Pool;
		}
	}

	unguard;
}
