#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/FightTypes.h"
#include "FightingCamera.generated.h"

class UCameraComponent;

/** Side-on camera that frames both fighters, orbits with sidesteps and plays the cinematic cuts. */
UCLASS(Blueprintable)
class IRONCLASH_API AFightingCamera : public AActor
{
	GENERATED_BODY()

public:
	AFightingCamera();

	void UpdateMatch(const fc::MatchState& State, const FVector& P0, const FVector& P1, float DeltaSeconds);
	void UpdateMenu(const FVector& Focus, float Distance, float Height, float YawDegrees, float DeltaSeconds);
	void Shake(float Amount) { Trauma = FMath::Min(1.f, Trauma + Amount); }
	void Snap() { bSnap = true; }
	bool bShakeEnabled = true;

	const FVector& GetFocus() const { return Focus; }

	/** Half of the horizontal area kept free around the fighters, cm. */
	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") float Margin = 150.f;
	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") float MinHalfWidth = 235.f;

private:
	void Apply(const FVector& Location, const FVector& Target, float Fov, float Speed, float DeltaSeconds);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	FVector Focus = FVector::ZeroVector;
	FVector ShownLocation = FVector::ZeroVector;
	FVector ShownTarget = FVector::ZeroVector;
	float ShownFov = 50.f;
	float Trauma = 0.f;
	float Clock = 0.f;
	fc::Phase LastPhase = fc::Phase::Intro;
	bool bWasFrozen = false;
	bool bSnap = true;
};
