#include "Game/FightPlayerController.h"

#include "Core/FightTypes.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"

static_assert(static_cast<int32>(EFightAction::Ultimate) == fc::kNumButtons - 1, "EFightAction must mirror fc::Btn");

AFightPlayerController::AFightPlayerController()
{
	bAutoManageActiveCameraTarget = false; // the fighting camera is the only view
}

void AFightPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!ensureMsgf(Input, TEXT("Enhanced Input must be the default input component (Config/DefaultInput.ini)"))) return;

	if (!Context)
	{
		Context = NewObject<UInputMappingContext>(this, TEXT("IMC_Fight"));
		for (int32 Code = 0; Code < NumFightActions * 2; ++Code)
		{
			UInputAction* Action = NewObject<UInputAction>(this, *FString::Printf(TEXT("IA_Fight_%d"), Code));
			Action->ValueType = EInputActionValueType::Boolean;
			Actions.Add(Action);
		}
	}
	for (int32 Code = 0; Code < Actions.Num(); ++Code)
	{
		Input->BindAction(Actions[Code].Get(), ETriggerEvent::Started, this, &AFightPlayerController::OnActionPressed, Code);
		Input->BindAction(Actions[Code].Get(), ETriggerEvent::Completed, this, &AFightPlayerController::OnActionReleased, Code);
		Input->BindAction(Actions[Code].Get(), ETriggerEvent::Canceled, this, &AFightPlayerController::OnActionReleased, Code);
	}
	ApplyBindings(*UFightSave::LoadOrCreate());
	AddContext();
}

void AFightPlayerController::BeginPlay()
{
	Super::BeginPlay();
	AddContext();
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
}

void AFightPlayerController::AddContext()
{
	const ULocalPlayer* Local = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Subsystem = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (Subsystem && Context && !Subsystem->HasMappingContext(Context)) Subsystem->AddMappingContext(Context, 0);
}

void AFightPlayerController::ApplyBindings(const UFightSave& Save)
{
	if (!Context) return;
	Context->UnmapAll();
	const FKey Stick[4] = { EKeys::Gamepad_LeftStick_Up, EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftStick_Right };
	for (int32 i = 0; i < NumFightActions; ++i)
	{
		for (const FKey& Key : { Save.Keyboard1[i], Save.Gamepad[i] })
		{
			if (Key.IsValid()) Context->MapKey(Actions[i], Key);
		}
		if (i < 4) Context->MapKey(Actions[i], Stick[i]);
		if (Save.Keyboard2[i].IsValid()) Context->MapKey(Actions[NumFightActions + i], Save.Keyboard2[i]);
	}
	const ULocalPlayer* Local = GetLocalPlayer();
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr) Subsystem->RequestRebuildControlMappings();
	ClearInput();
}

void AFightPlayerController::OnActionPressed(int32 Code)
{
	const int32 Slot = Code / NumFightActions;
	const uint32 Bit = 1u << (Code % NumFightActions);
	Held[Slot] |= Bit;
	Latched[Slot] |= Bit;
	MenuEdges[Slot] |= Bit;
}

void AFightPlayerController::OnActionReleased(int32 Code)
{
	Held[Code / NumFightActions] &= ~(1u << (Code % NumFightActions));
}

uint16 AFightPlayerController::ConsumeFightInput(int32 Slot)
{
	uint32 Bits = Held[Slot] | Latched[Slot];
	Latched[Slot] = 0;
	// A single sidestep button goes into the background; with Down it goes towards the camera.
	if ((Bits & fc::kSideIn) && (Bits & fc::kDown)) Bits = (Bits & ~static_cast<uint32>(fc::kSideIn | fc::kDown)) | fc::kSideOut;
	return static_cast<uint16>(Bits & ((1u << fc::kNumButtons) - 1u));
}

uint32 AFightPlayerController::ConsumeMenuEdges(int32 Slot)
{
	const uint32 Edges = MenuEdges[Slot];
	MenuEdges[Slot] = 0;
	return Edges;
}

void AFightPlayerController::ClearInput()
{
	for (int32 i = 0; i < 2; ++i) Held[i] = Latched[i] = MenuEdges[i] = 0;
}

FKey AFightPlayerController::PollPressedKey(bool bGamepad) const
{
	TArray<FKey> Keys;
	EKeys::GetAllKeys(Keys);
	for (const FKey& Key : Keys)
	{
		if (Key.IsGamepadKey() == bGamepad && Key.IsDigital() && !Key.IsMouseButton() && !Key.IsTouch() && WasInputKeyJustPressed(Key)) return Key;
	}
	return EKeys::Invalid;
}
