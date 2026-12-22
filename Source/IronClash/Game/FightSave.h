#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "InputCoreTypes.h"
#include "FightSave.generated.h"

/** Order matches fc::Btn, so action N drives input bit N. Pause is UI only. */
UENUM(BlueprintType)
enum class EFightAction : uint8
{
	Up, Down, Left, Right, LightPunch, HeavyPunch, LightKick, HeavyKick, Block, Grab, SidestepIn, SidestepOut, Dash, Special, Ultimate, Pause, Count UMETA(Hidden)
};
constexpr int32 NumFightActions = static_cast<int32>(EFightAction::Count);

/** Settings, key bindings and records. */
UCLASS()
class IRONCLASH_API UFightSave : public USaveGame
{
	GENERATED_BODY()

public:
	UFightSave();

	static UFightSave* LoadOrCreate();
	void Store();
	void ResetBindings();
	static FText ActionName(EFightAction Action);

	UPROPERTY() TArray<FKey> Keyboard1;
	UPROPERTY() TArray<FKey> Gamepad;
	UPROPERTY() TArray<FKey> Keyboard2;

	UPROPERTY() int32 Difficulty = 2;
	UPROPERTY() float MusicVolume = 0.6f;
	UPROPERTY() float SfxVolume = 0.9f;
	UPROPERTY() bool bScreenShake = true;
	/** Versus: the first connected gamepad controls player 2 while player 1 uses the keyboard. */
	UPROPERTY() bool bFirstPadIsPlayer2 = false;
	UPROPERTY() int32 SurvivalRecord = 0;
	UPROPERTY() int32 ArcadeClears = 0;
};
