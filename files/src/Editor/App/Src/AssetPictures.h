// Small pictures of meshes for lists, and a large one that can be turned.
#pragma once

#include <map>
#include <memory>
#include <vector>

#include "Engine.h"
#include "SDLDrv.h"
#include "imgui.h"

// How a mesh is looked at.
struct FMeshLook
{
	UObject*	Mesh = NULL;					// A UStaticMesh or a UMesh. Without one the skin fills the picture.
	UMaterial*	Skin = NULL;					// Instead of its own ones.
	UMaterial*	Backdrop = NULL;
	FRotator	Turn = FRotator(-3000, 24000, 0);	// Of the camera around it.
	FLOAT		Distance = 1.f;					// 1 shows all of it.
	FVector		Aside = FVector(0, 0, 0);		// The middle of the picture from the middle of the mesh, in parts of its size.
	UBOOL		bWire = 0, bCollision = 0, bBones = 0;
	UBOOL		bBoneNames = 0, bBounds = 0, bInfluences = 0, bRefPose = 0, bRawPlace = 0, bHideSkin = 0;	// With a skeleton.
	INT			Lod = 0;						// Of the models for distances, from 1. 0 takes the one that fits.
	UMeshAnimation*	Set = NULL;					// That the animation is from. NULL is the one of the mesh.
	FName		Animation = NAME_None;
	FLOAT		Time = 0.f;						// From 0 to 1.
};

// The name of a bone, from 0 to 1 in the picture.
struct FBoneLabel
{
	FName		Name;
	ImVec2		Place;
};

class FAssetPictures
{
public:
	enum { SmallSize = 128 };

	// 0 until it is drawn. Ask for it in every frame.
	ImTextureID GetSmall(UObject* Mesh);
	// It is there in the same frame, with this many dots on each side. Only one for each frame.
	ImTextureID GetLarge(const FMeshLook& Look, FLOAT Size);

	const std::vector<FBoneLabel>& GetLabels() const	{ return Labels; }	// Of the last large picture.

	INT GetPasses() const					{ return NumPasses; }	// That the skin of the last large picture takes.

	void Forget(UObject* Mesh);				// It has changed.
	UBOOL IsBusy() const					{ return bWaiting; }

	// Before anything of the window is drawn.
	void Draw(USDLViewport* Window);

private:
	struct FSmall
	{
		std::unique_ptr<FAuxRenderTarget>	Target;
		UObject*	Mesh = NULL;
		FName		Name = NAME_None;		// Another object can be at the same address later.
		INT			LastUse = 0;
		UBOOL		bReady = 0;
	};
	std::vector<std::unique_ptr<FSmall>>	Small;
	std::map<UObject*, FSmall*>				ByMesh;
	std::unique_ptr<FAuxRenderTarget>		Large;
	FMeshLook								LargeLook;
	std::vector<FBoneLabel>					Labels;
	UBOOL									bLarge = 0, bWaiting = 0;
	INT										Frame = 0, NumFlushes = 0, NumPasses = 0;
};
