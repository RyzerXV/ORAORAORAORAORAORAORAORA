#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/FightTypes.h"
#include "Presentation/FightPose.h"
#include "FighterActor.generated.h"

class UPointLightComponent;

/**
 * Visual representation of one fighter. It never influences the simulation.
 * The body is assembled from primitives; subclass in Blueprint and implement the
 * On... events to drive a skeletal mesh, montages or Niagara instead.
 */
UCLASS(Blueprintable)
class IRONCLASH_API AFighterActor : public AActor
{
	GENERATED_BODY()

public:
	AFighterActor();

	void Build(const fc::FighterDef& InDef, bool bAlternateColors);
	/** Interpolates between two simulation states and advances the animation. */
	void ApplyState(const fc::FighterState& Previous, const fc::FighterState& Current, float Alpha, float DeltaSeconds, bool bIntro, int32 HitStop);
	/** Menu display: idle loop, or the victory pose shortly after bCelebrate turns true. */
	void ApplyShowcase(const FVector& Location, float Yaw, float DeltaSeconds, bool bCelebrate);

	const fc::FighterDef& GetDef() const { return Def; }
	/** World position of the limb that is reaching out furthest. Used for trails. */
	FVector GetStrikePoint() const;
	FVector GetChest() const;

	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") bool bBuildPrimitiveBody = true;

	/** AnimId is the "anim" key from the fighter file: use it to pick an Animation Montage. PlaySeconds is the full move duration. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Iron Clash") void OnMoveStarted(FName MoveId, FName AnimId, float PlaySeconds);
	UFUNCTION(BlueprintImplementableEvent, Category = "Iron Clash") void OnStateChanged(uint8 NewState);
	UFUNCTION(BlueprintImplementableEvent, Category = "Iron Clash") void OnBuilt(FName FighterId);

private:
	void ShowPose(const fc::Pose& Target, float Sharpness, float DeltaSeconds);

	UPROPERTY() TObjectPtr<USceneComponent> Rig;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Joints;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Parts;
	UPROPERTY() TObjectPtr<UPointLightComponent> RageLight;

	fc::FighterDef Def;
	fc::Pose Shown;
	fc::Skeleton Solved;
	float Clock = 0.f;
	float CelebrateTime = 0.f;
	float ShownYaw = 0.f;
	int32 LastMoveStamp = 0;
	uint8 LastState = 255;
	bool bFirstPose = true;
};
