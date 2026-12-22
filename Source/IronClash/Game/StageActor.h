#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Presentation/FightLook.h"
#include "StageActor.generated.h"

class UBoxComponent;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UPointLightComponent;
class USkyLightComponent;
class UStaticMeshComponent;

/** Builds an arena from its fc::StageDef: scenery, lighting, weather, animated parts and destructible props. */
UCLASS(Blueprintable)
class IRONCLASH_API AStageActor : public AActor
{
	GENERATED_BODY()

public:
	AStageActor();

	void Build(int32 Index);
	virtual void Tick(float DeltaSeconds) override;

	/** Shatters props near a wall impact using Chaos rigid bodies. Returns true if something broke. */
	bool BreakPropsNear(const FVector& Location, const FVector& Direction);
	void ResetProps();
	/** Hides border pieces standing between the camera and the fighters. */
	void UpdateOcclusion(const FVector& CameraLocation, const FVector& Focus);
	int32 GetStageIndex() const { return StageIndex; }

	/** Excites the crowd for a moment. */
	void Cheer(float Amount) { Excitement = FMath::Min(1.5f, Excitement + Amount); }

private:
	struct FAnimated { UStaticMeshComponent* Mesh = nullptr; FTransform Rest; fc::Anim Anim = fc::Anim::None; float Phase = 0.f; };
	struct FProp { FVector Location; TArray<UStaticMeshComponent*> Meshes; TArray<FTransform> Rest; bool bBroken = false; };
	struct FDrop { UStaticMeshComponent* Mesh = nullptr; FVector Location, Velocity; float Spin = 0.f; };

	void BuildWeather(fc::Weather Weather);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<UBoxComponent> Ground;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lamps;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> AllMeshes; // owns every mesh referenced by the plain structs below

	fc::StageDef Def;
	TArray<FAnimated> Animated;
	TArray<UStaticMeshComponent*> Perimeter;
	TArray<FProp> Props;
	TArray<FDrop> Drops;
	float Clock = 0.f;
	float Excitement = 0.f;
	int32 StageIndex = INDEX_NONE;
	bool bSkyCaptured = false;
};
