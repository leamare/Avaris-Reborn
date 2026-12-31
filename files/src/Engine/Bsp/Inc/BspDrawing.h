// The walls that are seen from a place, sorted by what they are drawn with.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_BSPDRAWING_H
#define AVARIS_BSPDRAWING_H

// Some nodes of one section. All of these lists live in GSceneMem.
class FBspNodeList
{
public:
	UModel* const	Model;
	const INT		SectionIndex;
	INT				NumNodes, NumTriangles;

	// Without a number there is room for the whole section.
	FBspNodeList(UModel* InModel, INT InSectionIndex, INT InMaxNodes = 0);

	void AddNode(INT iNode);
	FBspSection& Section() const				{ return Model->Sections(SectionIndex); }

protected:
	const INT		MaxNodes;
	INT* const		Nodes;

	FBspNode& Node(INT Index) const				{ return Model->Nodes(Nodes[Index]); }
	// Sends the vertices and the triangles to the renderer.
	struct FPlacing
	{
		INT	FirstIndex, MinVertex, MaxVertex;
	};
	FPlacing Send(FRenderInterface* RI) const;
};

// The nodes under a moving light, which light maps cannot show.
class FBspLightList : public FBspNodeList
{
public:
	FDynamicLight* const	Light;
	FBspLightList* const	Next;

	FBspLightList(UModel* InModel, INT InSectionIndex, INT InMaxNodes, FDynamicLight* InLight, FBspLightList* InNext)
	:	FBspNodeList(InModel, InSectionIndex, InMaxNodes), Light(InLight), Next(InNext) {}

	void Render(FLevelSceneNode* SceneNode, FRenderInterface* RI) const;
};

class FBspDrawList : public FBspNodeList
{
public:
	FBspDrawList(UModel* InModel, INT InSectionIndex, INT InMaxNodes = 0)
	:	FBspNodeList(InModel, InSectionIndex, InMaxNodes), FirstLight(NULL) {}

	// Also finds out which of the lights reach the node, and leaves the projectors to GProjectorBatches.
	void AddNode(INT iNode, FDynamicLight* const* Lights, INT NumLights, FProjectorRenderInfo* const* Projectors, INT NumProjectors, DOUBLE Now);
	void Render(FLevelSceneNode* SceneNode, FRenderInterface* RI) const;

private:
	FBspLightList*	FirstLight;

	void AddLight(INT iNode, FDynamicLight* Light);
	void SetMaterial(FLevelSceneNode* SceneNode, FRenderInterface* RI) const;
	FBaseTexture* FindLightMap(UViewport* Viewport) const;
	void RenderOneByOne(FLevelSceneNode* SceneNode, FRenderInterface* RI, const FPlacing& Placing) const;
};

// Leaves a mask where the nodes are: something else will be drawn there.
class FBspStencilList : public FBspNodeList
{
public:
	const DWORD		StencilMask;

	FBspStencilList(UModel* InModel, INT InSectionIndex, DWORD InStencilMask)
	:	FBspNodeList(InModel, InSectionIndex), StencilMask(InStencilMask) {}

	void Render(FLevelSceneNode* SceneNode, FRenderInterface* RI) const;
};

#endif
