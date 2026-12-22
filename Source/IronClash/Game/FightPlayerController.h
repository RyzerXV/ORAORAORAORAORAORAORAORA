#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Game/FightSave.h"
#include "FightPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Collects Enhanced Input into the bit masks used by the simulation.
 * Slot 0 = keyboard 1 + this player's gamepad, slot 1 = second keyboard layout
 * (only the first controller ever receives keyboard events).
 */
UCLASS()
class IRONCLASH_API AFightPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFightPlayerController();

	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;

	/** Call once per simulation step. Taps shorter than a step are never lost. */
	uint16 ConsumeFightInput(int32 Slot);
	/** Actions pressed since the last call; one bit per EFightAction. */
	uint32 ConsumeMenuEdges(int32 Slot);
	void ClearInput();

	void ApplyBindings(const UFightSave& Save);
	/** Any key pressed this frame, for the rebinding screen. */
	FKey PollPressedKey(bool bGamepad) const;

private:
	void OnActionPressed(int32 Code);
	void OnActionReleased(int32 Code);
	void AddContext();

	UPROPERTY() TObjectPtr<UInputMappingContext> Context;
	UPROPERTY() TArray<TObjectPtr<UInputAction>> Actions; // two slots of NumFightActions

	uint32 Held[2] = { 0, 0 };
	uint32 Latched[2] = { 0, 0 };
	uint32 MenuEdges[2] = { 0, 0 };
};
