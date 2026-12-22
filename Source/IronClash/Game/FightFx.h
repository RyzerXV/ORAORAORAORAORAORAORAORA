#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/FightTypes.h"
#include "FightFx.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/** Pooled mesh particles and flash lights. Override the On... events in a Blueprint subclass to layer Niagara systems on top. */
UCLASS(Blueprintable)
class IRONCLASH_API AFightFx : public AActor
{
	GENERATED_BODY()

public:
	AFightFx();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Burst(const FVector& Location, uint32 Color, int32 Count, float Speed, float Size, float Life, float Gravity, bool bGlow, const FVector& Bias = FVector::ZeroVector);
	void Flash(const FVector& Location, uint32 Color, float Intensity, float Life);
	void Impact(const FVector& Location, const FVector& Direction, fc::Fx Element, bool bHeavy, bool bBlocked);
	void Trail(const FVector& Location, uint32 Color, float Size);
	void UpdateProjectile(int32 Player, bool bAlive, const FVector& Location, uint32 Color, float DeltaSeconds);
	void Clear();

	static uint32 ElementColor(fc::Fx Element);

	UFUNCTION(BlueprintImplementableEvent, Category = "Iron Clash") void OnImpact(FVector Location, FVector Direction, uint8 Element, bool bHeavy, bool bBlocked);

private:
	struct FParticle { FVector Location, Velocity; float Age = 1.f, Life = 0.f, Size = 1.f, Gravity = 0.f; };
	struct FFlash { float Age = 1.f, Life = 0.f, Intensity = 0.f; };
	static constexpr int32 NumParticles = 260;
	static constexpr int32 NumFlashes = 5;

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Meshes;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Orbs;
	FParticle Particles[NumParticles];
	FFlash Flashes[NumFlashes];
	int32 NextParticle = 0;
	int32 NextFlash = 0;
};
