// Static meshes: settings and streams.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UStaticMesh)
IMPLEMENT_CLASS(UStaticMeshInstance)
IMPLEMENT_CLASS(AStaticMeshActor)

// =====================================================================================================================
//  Streams
// =====================================================================================================================

static void SetComponent(FVertexComponent& Component, EComponentType Type, INT Function)
{
	Component.Type = Type;
	Component.Function = (EFixedVertexFunction)Function;
}

INT FStaticMeshVertexStream::GetComponents(FVertexComponent* Components)
{
	SetComponent(Components[0], CT_Float3, FVF_Position);
	SetComponent(Components[1], CT_Float3, FVF_Normal);
	return 2;
}

INT FStaticMeshColorStream::GetComponents(FVertexComponent* Components)
{
	SetComponent(Components[0], CT_Color, FVF_Specular);
	return 1;
}

INT FStaticMeshUVStream::GetComponents(FVertexComponent* Components)
{
	SetComponent(Components[0], CT_Float2, FVF_TexCoord0 + CoordinateIndex);
	return 1;
}

// =====================================================================================================================
//  Settings
// =====================================================================================================================

void UStaticMesh::StaticConstructor()
{
	guard(UStaticMesh::StaticConstructor);
	UClass* const Class = GetClass();
	new(Class->HideCategories) FName(NAME_Object);

	new(Class, TEXT("UseSimpleLineCollision"), RF_Public)	UBoolProperty(CPP_PROPERTY(UseSimpleLineCollision), TEXT(""), CPF_Edit);
	new(Class, TEXT("UseSimpleBoxCollision"), RF_Public)	UBoolProperty(CPP_PROPERTY(UseSimpleBoxCollision), TEXT(""), CPF_Edit);
	new(Class, TEXT("UseSimpleKarmaCollision"), RF_Public)	UBoolProperty(CPP_PROPERTY(UseSimpleKarmaCollision), TEXT(""), CPF_Edit);
	new(Class, TEXT("UseVertexColor"), RF_Public)			UBoolProperty(CPP_PROPERTY(UseVertexColor), TEXT(""), CPF_Edit);
	new(Class, TEXT("UseTriStrips"), RF_Public)				UBoolProperty(CPP_PROPERTY(UseTriStrips), TEXT(""), CPF_Edit);
	new(Class, TEXT("bCacheOptimize"), RF_Public)			UBoolProperty(CPP_PROPERTY(bCacheOptimize), TEXT(""), CPF_Edit);
	new(Class, TEXT("CollisionStaticMesh"), RF_Public)		UObjectProperty(CPP_PROPERTY(CollisionStaticMesh), TEXT(""), CPF_Edit, UStaticMesh::StaticClass());

	UStruct* const Entry = new(Class, TEXT("StaticMeshMaterial")) UStruct(NULL);
	new(Entry, TEXT("Material"), RF_Public)			UObjectProperty(EC_CppProperty, STRUCT_OFFSET(FStaticMeshMaterial, Material), TEXT(""), CPF_Edit, UMaterial::StaticClass());
	new(Entry, TEXT("EnableCollision"), RF_Public)	UBoolProperty(EC_CppProperty, STRUCT_OFFSET(FStaticMeshMaterial, EnableCollision), TEXT(""), CPF_Edit);
	Entry->SetPropertiesSize(sizeof(FStaticMeshMaterial));
	FArchive Nothing;
	Entry->Link(Nothing, NULL);
	UArrayProperty* const List = new(Class, TEXT("Materials"), RF_Public) UArrayProperty(CPP_PROPERTY(Materials), TEXT(""), CPF_Edit | CPF_EditConstArray);
	List->Inner = new(List, TEXT("StructProperty0"), RF_Public) UStructProperty(EC_CppProperty, 0, TEXT(""), CPF_Edit, Entry);

	UseSimpleLineCollision = UseVertexColor = 0;
	UseSimpleBoxCollision = UseSimpleKarmaCollision = 1;
	UseTriStrips = BuiltAsStrips = 1;
	bCacheOptimize = bBuiltForCache = 0;
	CollisionStaticMesh = NULL;
	unguard;
}

// Some settings change the triangles.
void UStaticMesh::PostEditChange()
{
	guard(UStaticMesh::PostEditChange);
	Super::PostEditChange();
	UBOOL bChanged = UseTriStrips != BuiltAsStrips || bCacheOptimize != bBuiltForCache;
	BuiltAsStrips = UseTriStrips;
	bBuiltForCache = bCacheOptimize;
	for (INT Index = 0; Index < Materials.Num(); ++Index)
	{
		FStaticMeshMaterial& Material = Materials(Index);
		bChanged |= Material.EnableCollision != Material.BuiltWithCollision;
		Material.BuiltWithCollision = Material.EnableCollision;
	}
	if (bChanged)
		Build();
	unguard;
}

// The solids to collide with move to another package together with the mesh.
void UStaticMesh::Rename(const TCHAR* NewName, UObject* NewOuter)
{
	guard(UStaticMesh::Rename);
	if (NewOuter && CollisionModel && CollisionModel->GetOuter() == GetOuter())
		CollisionModel->Rename(CollisionModel->GetName(), NewOuter);
	Super::Rename(NewName, NewOuter);
	unguard;
}

UMaterial* UStaticMesh::GetSkin(AActor* Owner, INT Index)
{
	if (UMaterial* const Skin = Owner->GetSkin(Index))
		return Skin;
	if (UMaterial* const Own = Materials(Index).Material)
		return Own;
	return UMaterial::StaticClass()->GetDefaultObject<UMaterial>()->DefaultMaterial;
}
