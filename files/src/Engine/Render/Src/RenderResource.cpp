// What a renderer keeps on the video card.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

// Asks first: the renderer may have started again since then, with other content under the same number.
void FRenderResource::Flush()
{
	guard(FRenderResource::Flush);

	if (CacheDevice && CacheId != INVALID_CACHEID && CacheDevice->ResourceCached(CacheId, Kind))
		CacheDevice->FlushResource(CacheId, Kind);
	SetCacheId(INVALID_CACHEID, NULL);

	unguard;
}
