#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Presentation/FightLook.h"
#include "FightAssets.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/** Turns fc::Part descriptions into mesh components with shared, colour-cached materials. */
UCLASS()
class IRONCLASH_API UFightAssets : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UStaticMesh* GetMesh(fc::Shape Shape) const { return Meshes[static_cast<int32>(Shape)]; }
	UMaterialInterface* GetMaterial(uint32 Rgb, bool bGlow);
	UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, const fc::Part& Part, bool bCastShadow = true);

	static FLinearColor ToLinear(uint32 Rgb);
	static FVector ToVector(const fc::V3& V) { return FVector(V.x, V.y, V.z); }
	static FRotator ToRotator(const fc::Rot& R) { return FRotator(R.pitch, R.yaw, R.roll); }

private:
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY() TObjectPtr<UMaterialInterface> SolidMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> GlowMaterial;
	UPROPERTY() TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> Cache;
};
