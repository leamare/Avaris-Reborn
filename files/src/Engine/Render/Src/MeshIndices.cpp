// Order of the triangles in index buffers, by meshoptimizer (src/ThirdParty/meshoptimizer).

#include "EnginePrivate.h"
#include <meshoptimizer.h>

// Orders the triangles so that they need fewer vertices or fewer indices and makes them one strip if asked.
// Returns the number of primitives that the buffer has now.
INT FRawIndexBuffer::Stripify( UBOOL bCacheOptimize, UBOOL bTriStrip )
{
	guard(FRawIndexBuffer::Stripify);
	TArray<_WORD> Triangles;
	INT VertexCount = 0;
	for( INT i=0; i+2<Indices.Num(); i+=3 )
	{
		const _WORD A = Indices(i), B = Indices(i+1), C = Indices(i+2);
		// Triangles without an area draw nothing.
		if( A==B || B==C || A==C )
			continue;
		Triangles.AddItem( A );
		Triangles.AddItem( B );
		Triangles.AddItem( C );
		VertexCount = Max( VertexCount, Max(Max<INT>(A,B),(INT)C) + 1 );
	}
	Revision++;
	Indices = Triangles;
	if( !Triangles.Num() )
		return 0;

	if( bTriStrip && !bCacheOptimize )
		meshopt_optimizeVertexCacheStrip( &Indices(0), &Triangles(0), Triangles.Num(), VertexCount );
	else
		meshopt_optimizeVertexCache( &Indices(0), &Triangles(0), Triangles.Num(), VertexCount );
	if( !bTriStrip )
		return Indices.Num() / 3;

	Triangles = Indices;
	Indices.Empty();
	Indices.Add( meshopt_stripifyBound(Triangles.Num()) );
	const INT Count = meshopt_stripify<_WORD>( &Indices(0), &Triangles(0), Triangles.Num(), VertexCount, 0 );
	Indices.Remove( Count, Indices.Num() - Count );
	return Count - 2;
	unguard;
}

// Statistics for the editor: vertices that have to be transformed again, triangles without an area and jumps in memory.
void ENGINE_API CalculateVertexCacheHits( UBOOL bIsTriStrip, DWORD dwVertexSize, _WORD* pIndices, DWORD dwNumIndices,
	DWORD* pdwNumDegenTris, DWORD* pdwNumCacheMisses, DWORD* pdwNumPagesCrossed )
{
	guard(CalculateVertexCacheHits);
	const INT CacheSize = 18, PageSize = 4096;
	*pdwNumDegenTris = *pdwNumCacheMisses = 0;
	*pdwNumPagesCrossed = 1;

	TArray<_WORD> Triangles;
	INT VertexCount = 0, Page = 0;
	for( INT i=0; i<(INT)dwNumIndices; i++ )
	{
		VertexCount = Max<INT>( VertexCount, pIndices[i] + 1 );
		const INT NewPage = pIndices[i] * dwVertexSize / PageSize;
		if( NewPage>Page || NewPage<Page-1 )
		{
			Page = NewPage;
			(*pdwNumPagesCrossed)++;
		}
		const INT Step = bIsTriStrip ? 1 : 3;
		if( i<2 || (i-2) % Step )
			continue;
		const _WORD* Corner = pIndices + i - 2;
		if( Corner[0]==Corner[1] || Corner[1]==Corner[2] || Corner[0]==Corner[2] )
		{
			*pdwNumDegenTris += bIsTriStrip ? 1 : 0;
			continue;
		}
		for( INT j=0; j<3; j++ )
			Triangles.AddItem( Corner[j] );
	}
	if( Triangles.Num() )
		*pdwNumCacheMisses = meshopt_analyzeVertexCache( &Triangles(0), Triangles.Num(), VertexCount, CacheSize, 0, 0 ).vertices_transformed;
	unguard;
}
