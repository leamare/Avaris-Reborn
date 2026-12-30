// The vertices with which the walls are drawn.
#include "Engine.h"

namespace
{

// The place of a piece in the vertices that a map of the disc has. NULL if there is none.
const FBspVertex* FindOldVertices(const FBspNode& Node, const TArray<FBspSection>& Sections)
{
	if (!Sections.IsValidIndex(Node.iSection))
		return NULL;
	const TArray<FBspVertex>& Vertices = Sections(Node.iSection).Vertices.Vertices;
	const UBOOL Fits = Node.iFirstVertex >= 0 && Node.iFirstVertex + Node.NumVertices <= Vertices.Num();
	return Fits ? &Vertices(Node.iFirstVertex) : NULL;
}

FBspSection& NeedSection(TArray<FBspSection>& Sections, UMaterial* Material, DWORD PolyFlags, INT iLightMapTexture, INT Room)
{
	for (FBspSection& Section : Sections)
		if (Section.Material == Material && Section.PolyFlags == PolyFlags && Section.iLightMapTexture == iLightMapTexture
			&& Section.Vertices.Vertices.Num() + Room < MAXWORD)
			return Section;

	FBspSection& Section = *new(Sections) FBspSection;
	Section.Material = Material;
	Section.PolyFlags = PolyFlags;
	Section.iLightMapTexture = iLightMapTexture;
	return Section;
}

}

void UModel::BuildRenderData()
{
	guard(UModel::BuildRenderData);

	// Maps of the disc come with the vertices, and without the light maps that are needed to make them.
	if (!bSectionsChanged)
		for (const FBspSection& Section : Sections)
			if (Section.Vertices.bInXPR)
				return;

	// If the editor changes such a map, only the old vertices know the place in the light maps.
	TArray<FBspSection> OldSections;
	if (HasOnlyFinishedLight())
		ExchangeArray(Sections, OldSections);
	else
		ClearRenderData(NULL);
	bSectionsChanged = 0;

	UMaterial* const DefaultMaterial = CastChecked<UMaterial>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;
	for (INT Index = 0; Index < Nodes.Num(); ++Index)
	{
		FBspNode& Node = Nodes(Index);
		const INT Count = Node.NumVertices;
		if (!Count)
			continue;

		const FBspSurf& Surf = Surfs(Node.iSurf);
		const FLightMap* LightMap = LightMaps.IsValidIndex(Node.iLightMap) ? &LightMaps(Node.iLightMap) : NULL;
		const FBspVertex* Old = FindOldVertices(Node, OldSections);
		const INT iLightMapTexture = LightMap ? LightMap->iTexture : Old ? OldSections(Node.iSection).iLightMapTexture : INDEX_NONE;
		UMaterial* Material = Surf.Material ? Surf.Material : DefaultMaterial;

		FBspSection& Section = NeedSection(Sections, Material, Surf.PolyFlags & (PF_Unlit | PF_Selected | PF_TwoSided), iLightMapTexture, Count);
		Section.NumNodes++;
		Section.Vertices.Revision++;
		Node.iSection = &Section - &Sections(0);
		Node.iFirstVertex = Section.Vertices.Vertices.Add(Count);
		FBspVertex* const Vertices = &Section.Vertices.Vertices(Node.iFirstVertex);

		const FVector Base = Points(Surf.pBase);
		const FVector AxisU = Vectors(Surf.vTextureU) / Max(Material->MaterialUSize(), 1);
		const FVector AxisV = Vectors(Surf.vTextureV) / Max(Material->MaterialVSize(), 1);
		FLOAT SumU = 0.f, SumV = 0.f;
		for (INT Corner = 0; Corner < Count; ++Corner)
		{
			FBspVertex& Vertex = Vertices[Corner];
			Vertex.Position = Points(Verts(Node.iVertPool + Corner).pVertex);
			Vertex.Normal = Node.Plane;
			SumU += Vertex.U = (Vertex.Position - Base) | AxisU;
			SumV += Vertex.V = (Vertex.Position - Base) | AxisV;

			Vertex.U2 = Vertex.V2 = 0.f;
			if (LightMap)
			{
				const FVector Texel = LightMap->WorldToLightMap.TransformFVector(Vertex.Position);
				Vertex.U2 = (LightMap->OffsetX + Texel.X) / LIGHTMAP_TEXTURE_WIDTH;
				Vertex.V2 = (LightMap->OffsetY + Texel.Y) / LIGHTMAP_TEXTURE_HEIGHT;
			}
			else if (Old)
			{
				Vertex.U2 = Old[Corner].U2;
				Vertex.V2 = Old[Corner].V2;
			}
		}

		// The material repeats, so small numbers do as well. They are more exact in the graphics card.
		const FLOAT WholeU = appRound(SumU / Count), WholeV = appRound(SumV / Count);
		for (INT Corner = 0; Corner < Count; ++Corner)
		{
			Vertices[Corner].U -= WholeU;
			Vertices[Corner].V -= WholeV;
		}
	}

	unguard;
}

void UModel::ClearRenderData(URenderDevice* RenDev)
{
	guard(UModel::ClearRenderData);

	if (!Sections.Num())
		return;

	if (RenDev)
		for (FBspSection& Section : Sections)
			if (Section.Vertices.GetCacheId() != INVALID_CACHEID)
				RenDev->FlushResource(Section.Vertices.GetCacheId(), CH_VertexBuffer);

	// BuildRenderData still needs the light in them.
	if (HasOnlyFinishedLight())
	{
		bSectionsChanged = 1;
		return;
	}

	for (INT Index = 0; Index < Nodes.Num(); ++Index)
		Nodes(Index).iSection = Nodes(Index).iFirstVertex = INDEX_NONE;
	Sections.Empty();

	unguard;
}
