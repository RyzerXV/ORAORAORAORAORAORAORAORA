#include "Game/FightSave.h"

#include "Kismet/GameplayStatics.h"

namespace
{
const TCHAR* SlotName = TEXT("IronClash");
}

UFightSave::UFightSave()
{
	ResetBindings();
}

void UFightSave::ResetBindings()
{
	// Up, Down, Left, Right, LP, HP, LK, HK, Block, Grab, SideIn, SideOut, Dash, Special, Ultimate, Pause
	Keyboard1 = { EKeys::W, EKeys::S, EKeys::A, EKeys::D, EKeys::J, EKeys::K, EKeys::U, EKeys::I, EKeys::L, EKeys::O, EKeys::Q, EKeys::E, EKeys::SpaceBar, EKeys::P, EKeys::H, EKeys::Escape };
	// D-pad; the left stick is always mapped as well. LT + Down sidesteps towards the camera.
	Gamepad = { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top,
		EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_LeftTrigger, EKeys::Invalid,
		EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightTrigger, EKeys::Gamepad_RightThumbstick, EKeys::Gamepad_Special_Right };
	Keyboard2 = { EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadSix, EKeys::NumPadThree,
		EKeys::NumPadSeven, EKeys::NumPadNine, EKeys::NumPadZero, EKeys::NumPadEight, EKeys::Add, EKeys::Invalid };
}

UFightSave* UFightSave::LoadOrCreate()
{
	UFightSave* Save = Cast<UFightSave>(UGameplayStatics::LoadGameFromSlot(SlotName, 0));
	if (!Save) Save = Cast<UFightSave>(UGameplayStatics::CreateSaveGameObject(UFightSave::StaticClass()));
	if (Save->Keyboard1.Num() != NumFightActions || Save->Gamepad.Num() != NumFightActions || Save->Keyboard2.Num() != NumFightActions) Save->ResetBindings();
	Save->Difficulty = FMath::Clamp(Save->Difficulty, 0, 4);
	return Save;
}

void UFightSave::Store()
{
	UGameplayStatics::SaveGameToSlot(this, SlotName, 0);
}

FText UFightSave::ActionName(EFightAction Action)
{
	static const TCHAR* Names[NumFightActions] = { TEXT("Jump / Up"), TEXT("Crouch / Down"), TEXT("Left"), TEXT("Right"), TEXT("Light Punch"), TEXT("Heavy Punch"), TEXT("Light Kick"), TEXT("Heavy Kick"),
		TEXT("Block"), TEXT("Grab"), TEXT("Sidestep"), TEXT("Sidestep (camera)"), TEXT("Dash"), TEXT("Special"), TEXT("Ultimate"), TEXT("Pause") };
	return FText::FromString(Names[static_cast<int32>(Action)]);
}
