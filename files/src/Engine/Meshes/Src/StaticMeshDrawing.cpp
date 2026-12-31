// Draws a static mesh, its light and what is thrown onto it.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "UnRenderPrivate.h"
#include "ProjectorBatches.h"

namespace
{

// Farther away the order of what can be seen through does not matter.
const FLOAT SortingDistance = 8192.f;

class FStaticMeshPicture
{
public:
	FStaticMeshPicture(FDynamicActor* InShown, FLevelSceneNode* InSceneNode, TList<FDynamicLight*>* InLights,
		TList<FProjectorRenderInfo*>* InProjectors, FRenderInterface* InRI)
	:	Shown(InShown), Actor(InShown->Actor), Mesh(InShown->Actor->StaticMesh)
	,	SceneNode(InSceneNode), Viewport(InSceneNode->Viewport), Engine(InSceneNode->Viewport->GetOuterUClient()->Engine)
	,	Lights(InLights), Projectors(InProjectors), RI(InRI), Instance(NULL)
	{}

	void Draw();

private:
	FDynamicActor* const				Shown;
	AActor* const						Actor;
	UStaticMesh* const					Mesh;
	FLevelSceneNode* const				SceneNode;
	UViewport* const					Viewport;
	UEngine* const						Engine;
	TList<FDynamicLight*>* const		Lights;
	TList<FProjectorRenderInfo*>* const	Projectors;
	FRenderInterface* const				RI;
	UStaticMeshInstance*				Instance;	// The light that was computed before, if it fits.

	UBOOL IsHighlighted() const			{ return Actor->bSelected && (Viewport->Actor->ShowFlags & SHOW_SelectionHighlight); }
	UBOOL ShowsWires() const;
	void FindInstance();
	void SetLights();
	void SetPlainLight(FColor Color);
	void SetStreams();
	void DrawSection(INT Index, UMaterial* Material);
	void DrawSections();
	void Project(FProjectorRenderInfo* Projection);
	void DrawProjectors();
	void DrawWires(UStaticMesh* Wires, FColor Color);
	void DrawNormals();
	void DrawCollision();
};

// Also marks what is slow to collide with, if the engine is told so.
UBOOL FStaticMeshPicture::ShowsWires() const
{
	return Viewport->IsWire() || (Engine->bShowSlowCollisionMeshes && Actor->bCollideActors && !Mesh->CollisionModel
		&& (Actor->bBlockNonZeroExtentTraces || Actor->bBlockActors));
}

void FStaticMeshPicture::FindInstance()
{
	UStaticMeshInstance* const Own = Actor->StaticMeshInstance;
	const INT NumVertices = Mesh->VertexStream.Vertices.Num();
	if (!Own || Own->ColorStream.Colors.Num() != NumVertices)
		return;
	UBOOL bOutdated = 0;
	for (INT Index = Own->Lights.Num() - 1; Index >= 0; --Index)
	{
		const FStaticMeshLightInfo& Info = Own->Lights(Index);
		if (Info.VisibilityBits.Num() != (NumVertices + 7) / 8)
			return;
		if (!Info.LightActor)
		{
			bOutdated |= Info.Applied;
			Own->Lights.Remove(Index);
			continue;
		}
		const FDynamicLight* const Light = Info.LightActor->GetLightRenderData();
		const UBOOL bSteady = Light && !Light->Dynamic && !Light->Changed;
		bOutdated |= !bSteady != !Info.Applied;
	}
	Instance = Own;
	if (bOutdated)
		CalculateStaticMeshLighting(Mesh, Instance, Shown);
}

void FStaticMeshPicture::SetPlainLight(FColor Color)
{
	RI->EnableLighting(1, 1, 0, NULL, Viewport->Actor->RendMap == REN_LightingOnly, Shown->BoundingSphere);
	RI->SetAmbientLight(Color);
}

void FStaticMeshPicture::SetLights()
{
	if (IsHighlighted())
	{
		SetPlainLight(FColor(102, 255, 102));
		return;
	}
	if (Actor->GetAmbientLightingActor()->bUnlit || !Viewport->IsLit())
	{
		SetPlainLight(FColor(255, 255, 255));
		return;
	}

	FindInstance();
	FSphere Sphere = Shown->BoundingSphere;
	if (Actor->bSpecialLit && !Actor->bStaticLighting)
		Sphere.W = -1.f;		// Its lights reach everywhere.
	RI->EnableLighting(1, GIsEditor || Instance, 1, NULL, Viewport->Actor->RendMap == REN_LightingOnly, Sphere);
	RI->SetAmbientLight(FColor(Shown->AmbientColor.Plane() * 0.5f));
	INT NumSet = 0;
	for (const TList<FDynamicLight*>* Item = Lights; Item; Item = Item->Next)
		if (!Instance || Item->Element->Dynamic || Item->Element->Changed)
			RI->SetLight(NumSet++, Item->Element);
}

void FStaticMeshPicture::SetStreams()
{
	BYTE Required = 0;
	for (INT Index = 0; Index < Mesh->Materials.Num(); ++Index)
		Required |= Mesh->GetSkin(Actor, Index)->RequiredUVStreams();

	FVertexStream* Streams[3 + FStaticMeshTriangle::MaxUVs];
	INT NumStreams = 0;
	Streams[NumStreams++] = &Mesh->VertexStream;
	Streams[NumStreams++] = Mesh->UseVertexColor ? &Mesh->ColorStream : &Mesh->AlphaStream;
	if (Instance)
		Streams[NumStreams++] = &Instance->ColorStream;
	// The renderer counts them, so those before the last one needed must be there too.
	for (INT Index = 0; Index < Mesh->UVStreams.Num() && Index < FStaticMeshTriangle::MaxUVs && Required >> Index; ++Index)
		Streams[NumStreams++] = &Mesh->UVStreams(Index);

	const INT NumSent = RI->SetVertexStreams(VS_FixedFunction, Streams, NumStreams);
	if (NumSent && !Viewport->Precaching && Viewport->GetOuterUClient()->ReportDynamicUploads)
		debugf(TEXT("%i bytes sent to the renderer for %s of %s"), NumSent, Mesh->GetPathName(), Actor->GetPathName());
	RI->SetIndexBuffer(&Mesh->IndexBuffer, 0);
}

void FStaticMeshPicture::DrawSection(INT Index, UMaterial* Material)
{
	const FStaticMeshSection& Section = Mesh->Sections(Index);
	if (!Section.NumPrimitives)
		return;
	const INT NumPasses = RI->SetMaterial(Material);
	RI->DrawPrimitive(Section.IsStrip ? PT_TriangleStrip : PT_TriangleList, Section.FirstIndex, Section.NumPrimitives,
		Section.MinVertexIndex, Section.MaxVertexIndex);
	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_StaticMesh_Sections));
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_StaticMesh_Triangles), Section.NumTriangles * NumPasses);
}

// What can be seen through comes last.
void FStaticMeshPicture::DrawSections()
{
	const UBOOL bSorts = Actor->AttachmentBone == NAME_None
		&& (Shown->BoundingSphere - SceneNode->ViewOrigin).SizeSquared() < Square(SortingDistance);
	for (UBOOL bLast : {0, 1})
		for (INT Index = 0; Index < Mesh->Sections.Num(); ++Index)
		{
			UMaterial* const Material = Mesh->GetSkin(Actor, Index);
			if ((bSorts && Material->RequiresSorting()) != bLast)
				continue;
			if (Material->RenderHint & MRH_TeamEvironShader)
				((UPSTeamShader*)Material)->Color = Actor->Region.Zone->TeamColor;
			DrawSection(Index, Material);
		}
}

void FStaticMeshPicture::Project(FProjectorRenderInfo* Projection)
{
	for (INT Index = 0; Index < Mesh->Sections.Num(); ++Index)
	{
		if (!Mesh->Sections(Index).NumPrimitives)
			continue;
		DrawSection(Index, Projection->GetMaterial(SceneNode, Mesh->GetSkin(Actor, Index)));
		STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Projector_Projectors));
		STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Projector_Triangles), Mesh->Sections(Index).NumTriangles);
	}
}

void FStaticMeshPicture::DrawProjectors()
{
	FUNC_CLOCK(Projectors, GStats.DWORDStats(GEngineStats.STATS_StaticMesh_ProjectorRenderCycles));
	const DOUBLE Now = Actor->Level->TimeSeconds;
	auto& Own = Actor->GetProjectorBase()->Projectors;
	if (Own.Num() || Projectors)
	{
		RI->EnableLighting(0, 0);
		RI->SetZBias(1);
		for (INT Index = 0; Index < Own.Num(); ++Index)
			if (Own(Index)->Render(Now))
				Project(Own(Index));
			else
				Own.Remove(Index--);
		for (const TList<FProjectorRenderInfo*>* Item = Projectors; Item; Item = Item->Next)
			if (Item->Element->Render(Now) && Item->Element->Projector->bProjectStaticMesh)
				Project(Item->Element);
		RI->SetZBias(0);
	}

	RemoveExpiredProjections(Actor->StaticMeshProjectors, Now);
	for (INT Index = 0; Index < Actor->StaticMeshProjectors.Num(); ++Index)
		GProjectorBatches.Add(*Actor->StaticMeshProjectors(Index));
}

void FStaticMeshPicture::DrawWires(UStaticMesh* Wires, FColor Color)
{
	if (!Wires->WireframeIndexBuffer.Indices.Num())
		return;
	static FSolidColorTexture White(FColor(255, 255, 255));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, {});
	DECLARE_STATIC_UOBJECT(UFinalBlend, LineMaterial, {});
	Picture->SetTextureInterface(&White);
	LineMaterial->Material = Picture;

	RI->EnableLighting(1, 0, 0, NULL, 0, Shown->BoundingSphere);
	RI->SetAmbientLight(Color);
	RI->SetMaterial(LineMaterial);
	FVertexStream* Stream = &Wires->VertexStream;
	RI->SetVertexStreams(VS_FixedFunction, &Stream, 1);
	RI->SetIndexBuffer(&Wires->WireframeIndexBuffer, 0);
	RI->DrawPrimitive(PT_LineList, 0, Wires->WireframeIndexBuffer.Indices.Num() / 2, 0, Wires->VertexStream.Vertices.Num() - 1);
}

void FStaticMeshPicture::DrawNormals()
{
	FLineBatcher Lines(RI);
	for (INT Index = 0; Index < Mesh->VertexStream.Vertices.Num(); ++Index)
	{
		const FStaticMeshVertex& Vertex = Mesh->VertexStream.Vertices(Index);
		Lines.DrawLine(Vertex.Position, Vertex.Position + Vertex.Normal * 8.f, FColor(255, 255, 0));
	}
}

void FStaticMeshPicture::DrawCollision()
{
	UModel* const Solids = Mesh->CollisionModel;
	if (Solids && (Mesh->UseSimpleBoxCollision || Mesh->UseSimpleLineCollision || Mesh->UseSimpleKarmaCollision))
	{
		FLineBatcher Lines(RI);
		for (INT Index = 0; Index < Solids->Nodes.Num(); ++Index)
		{
			const FBspNode& Node = Solids->Nodes(Index);
			for (INT Corner = 0; Corner < Node.NumVertices; ++Corner)
				Lines.DrawLine(Solids->Points(Solids->Verts(Node.iVertPool + Corner).pVertex),
					Solids->Points(Solids->Verts(Node.iVertPool + (Corner + 1) % Node.NumVertices).pVertex), Engine->C_ScaleBoxHi);
		}
	}
	else if (Mesh->CollisionStaticMesh)
		DrawWires(Mesh->CollisionStaticMesh, FColor(Engine->C_StaticMesh.Plane() * 0.5f));
}

void FStaticMeshPicture::Draw()
{
	RI->SetTransform(TT_LocalToWorld, Shown->LocalToWorld);
	if (ShowsWires())
	{
		const FColor Color = Actor->IsA(AMover::StaticClass()) ? Engine->C_Mover : Engine->C_StaticMesh;
		DrawWires(Mesh, IsHighlighted() ? Color : FColor(Color.Plane() * 0.5f));
		for (INT Index = 0; Index < Mesh->Sections.Num(); ++Index)
			STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_StaticMesh_Triangles), Mesh->Sections(Index).NumTriangles);
	}
	else
	{
		SetLights();
		// Two mirrors, or a mirrored mesh in a mirror, show the front again.
		RI->SetCullMode(Shown->Determinant * SceneNode->Determinant < 0.f ? CM_CCW : CM_CW);
		SetStreams();
		DrawSections();
		if (Viewport->Actor->ShowFlags & SHOW_Projectors)
			DrawProjectors();
	}
	if (Viewport->bShowNormals)
		DrawNormals();
	if (Viewport->Actor->ShowFlags & SHOW_Collision)
		DrawCollision();
}

}

void RenderStaticMesh(FDynamicActor* Shown, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, TList<FProjectorRenderInfo*>* Projectors,
	FRenderInterface* RI)
{
	guard(RenderStaticMesh);
	FUNC_CLOCK(Meshes, GStats.DWORDStats(GEngineStats.STATS_StaticMesh_RenderCycles));
	if (Shown->Actor->StaticMesh->VertexStream.Vertices.Num())
		FStaticMeshPicture(Shown, SceneNode, Lights, Projectors, RI).Draw();
	unguard;
}
