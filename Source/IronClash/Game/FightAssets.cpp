#include "Game/FightAssets.h"

#include "IronClash.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"

namespace
{
const FName ColorParameter(TEXT("Color"));

// Returns the first existing material that exposes a "Color" vector parameter.
UMaterialInterface* FindColorMaterial(std::initializer_list<const TCHAR*> Packages)
{
	for (const TCHAR* Package : Packages)
	{
		if (!FPackageName::DoesPackageExist(Package)) continue;
		const FString Name = FPackageName::GetShortName(Package);
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s.%s"), Package, *Name));
		FLinearColor Unused;
		if (Material && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(ColorParameter), Unused)) return Material;
	}
	return nullptr;
}
}

void UFightAssets::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	for (const TCHAR* Path : { TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Engine/BasicShapes/Cone.Cone") })
	{
		Meshes.Add(LoadObject<UStaticMesh>(nullptr, Path));
	}
	// Drop your own materials at the /Game paths (vector parameter "Color") to upgrade the whole game's look.
	SolidMaterial = FindColorMaterial({ TEXT("/Game/Materials/M_FightSolid"), TEXT("/Engine/BasicShapes/BasicShapeMaterial") });
	GlowMaterial = FindColorMaterial({ TEXT("/Game/Materials/M_FightGlow"), TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial"), TEXT("/Engine/BasicShapes/BasicShapeMaterial") });
	if (!SolidMaterial) UE_LOG(LogIronClash, Warning, TEXT("No material with a 'Color' parameter found; fighters will be grey."));
}

FLinearColor UFightAssets::ToLinear(uint32 Rgb)
{
	return FLinearColor(FColor(static_cast<uint8>(Rgb >> 16), static_cast<uint8>(Rgb >> 8), static_cast<uint8>(Rgb)));
}

UMaterialInterface* UFightAssets::GetMaterial(uint32 Rgb, bool bGlow)
{
	const uint32 Key = (Rgb & 0xFFFFFFu) | (bGlow ? 0x1000000u : 0u);
	if (const TObjectPtr<UMaterialInstanceDynamic>* Found = Cache.Find(Key)) return *Found;
	UMaterialInterface* Base = bGlow ? GlowMaterial : SolidMaterial;
	if (!Base) return nullptr;
	UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Base, this);
	Instance->SetVectorParameterValue(ColorParameter, bGlow ? ToLinear(Rgb) * 3.f : ToLinear(Rgb));
	Cache.Add(Key, Instance);
	return Instance;
}

UStaticMeshComponent* UFightAssets::AddPart(AActor* Owner, USceneComponent* Parent, const fc::Part& Part, bool bCastShadow)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Owner);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetupAttachment(Parent);
	Mesh->SetStaticMesh(GetMesh(Part.shape));
	Mesh->SetMaterial(0, GetMaterial(Part.color, Part.glow));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(bCastShadow && !Part.glow);
	Mesh->SetRelativeTransform(FTransform(ToRotator(Part.rot), ToVector(Part.pos), ToVector(Part.size) / 100.0)); // basic shapes are 100 cm
	Mesh->RegisterComponent();
	Owner->AddInstanceComponent(Mesh);
	return Mesh;
}
