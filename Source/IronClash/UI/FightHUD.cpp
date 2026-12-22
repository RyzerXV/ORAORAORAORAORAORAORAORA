#include "UI/FightHUD.h"

#include "CanvasItem.h"
#include "Core/FightData.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/FightAssets.h"
#include "Game/FightAudio.h"
#include "Game/FightingGameMode.h"
#include "Game/FightPlayerController.h"
#include "GameFramework/GameUserSettings.h"
#include "GlobalRenderResources.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const FLinearColor Ink(0.012f, 0.012f, 0.02f, 1.f);
const FLinearColor UiGold(1.f, 0.62f, 0.12f);
const FLinearColor UiRed(0.85f, 0.03f, 0.06f);
const FLinearColor UiNeon(0.05f, 0.75f, 1.f);
const FLinearColor UiWhite(0.95f, 0.95f, 0.97f);
const FLinearColor UiGrey(0.42f, 0.43f, 0.5f);

FLinearColor Fade(FLinearColor Color, float Alpha) { Color.A *= Alpha; return Color; }
FString Str(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
bool Has(uint32 Edges, EFightAction Action) { return (Edges & (1u << static_cast<uint32>(Action))) != 0; }
int32 Wrap(int32 Value, int32 Count) { return Count > 0 ? ((Value % Count) + Count) % Count : 0; }

const TCHAR* MainItems[] = { TEXT("ARCADE MODE"), TEXT("VERSUS MODE"), TEXT("VERSUS CPU"), TEXT("TRAINING MODE"), TEXT("SURVIVAL MODE"), TEXT("CHARACTERS"), TEXT("SETTINGS"), TEXT("EXIT GAME") };
const TCHAR* MainHints[] = { TEXT("Fight through the roster and face the Null Warden."), TEXT("Two players on one machine."), TEXT("A single match against the computer."), TEXT("Practice combos against a configurable dummy."),
	TEXT("One health bar. How many can you beat?"), TEXT("Study every fighter and move list."), TEXT("Difficulty, audio, video and controls."), TEXT("Return to desktop.") };
const TCHAR* Difficulties[] = { TEXT("BEGINNER"), TEXT("EASY"), TEXT("NORMAL"), TEXT("HARD"), TEXT("NIGHTMARE") };
const TCHAR* Dummies[] = { TEXT("STAND"), TEXT("CROUCH"), TEXT("JUMP"), TEXT("BLOCK ALL"), TEXT("CPU") };
const TCHAR* ModeNames[] = { TEXT("ARCADE"), TEXT("VERSUS"), TEXT("VERSUS CPU"), TEXT("TRAINING"), TEXT("SURVIVAL") };
const TCHAR* Qualities[] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC"), TEXT("CINEMATIC") };
}

AFightHUD::AFightHUD()
{
	static ConstructorHelpers::FObjectFinder<UFont> Roboto(TEXT("/Engine/EngineFonts/Roboto"));
	Font = Roboto.Object;
}

AFightingGameMode* AFightHUD::Game() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<AFightingGameMode>() : nullptr;
}

void AFightHUD::Sound(fc::Sfx Sfx) const
{
	Game()->GetAudio()->PlaySfx(Sfx);
}

// ------------------------------------------------------------------ Input

AFightHUD::FMenuInput AFightHUD::ReadInput(int32 Player) const
{
	const uint32 Edges = Game()->ConsumeMenu(Player);
	FMenuInput In;
	In.X = (Has(Edges, EFightAction::Right) ? 1 : 0) - (Has(Edges, EFightAction::Left) ? 1 : 0);
	In.Y = (Has(Edges, EFightAction::Down) ? 1 : 0) - (Has(Edges, EFightAction::Up) ? 1 : 0);
	In.bAccept = Has(Edges, EFightAction::LightKick) || Has(Edges, EFightAction::LightPunch);
	In.bBack = Has(Edges, EFightAction::HeavyKick);
	In.bPause = Has(Edges, EFightAction::Pause);
	if (Player == 0 && PlayerOwner)
	{
		// Fixed keys, so menus stay usable whatever the bindings are.
		In.bAccept |= PlayerOwner->WasInputKeyJustPressed(EKeys::Enter);
		In.bBack |= PlayerOwner->WasInputKeyJustPressed(EKeys::Escape) || PlayerOwner->WasInputKeyJustPressed(EKeys::BackSpace);
	}
	return In;
}

void AFightHUD::TickMenus(float DeltaSeconds)
{
	AFightingGameMode* G = Game();
	Clock += DeltaSeconds;
	if (!G->GetLoadError().IsEmpty()) return;

	if (G->GetScreen() == EFightScreen::Controls && bRebinding)
	{
		TickControls(FMenuInput());
		return;
	}
	FMenuInput In0 = ReadInput(0);
	const FMenuInput In1 = ReadInput(1);
	const EFightScreen Screen = G->GetScreen();
	if (Screen == EFightScreen::CharacterSelect && G->GetMode() == EFightMode::Versus && !bGallery)
	{
		TickCharacterSelect(In0, In1);
		return;
	}
	if (Screen == EFightScreen::Fight && !G->IsMatchPaused())
	{
		if (In0.bPause || In1.bPause)
		{
			PauseIndex = 0;
			G->SetPaused(true);
			Sound(fc::Sfx::UiAccept);
		}
		return;
	}
	// Outside of versus selection either player may navigate.
	if (In0.X == 0) In0.X = In1.X;
	if (In0.Y == 0) In0.Y = In1.Y;
	In0.bAccept |= In1.bAccept;
	In0.bBack |= In1.bBack;
	if (In0.X || In0.Y) Sound(fc::Sfx::UiMove);
	if (In0.bAccept) Sound(fc::Sfx::UiAccept);
	else if (In0.bBack) Sound(fc::Sfx::UiBack);

	switch (Screen)
	{
	case EFightScreen::MainMenu: TickMainMenu(In0); break;
	case EFightScreen::CharacterSelect: TickCharacterSelect(In0, FMenuInput()); break;
	case EFightScreen::StageSelect: TickStageSelect(In0); break;
	case EFightScreen::Fight: TickPause(In0); break;
	case EFightScreen::Results: TickResults(In0); break;
	case EFightScreen::Settings: TickSettings(In0); break;
	case EFightScreen::Controls: TickControls(In0); break;
	case EFightScreen::MoveList:
		MoveListScroll = FMath::Max(0, MoveListScroll + In0.Y);
		if (In0.bBack || In0.bAccept) G->OpenScreen(static_cast<EFightScreen>(MoveListReturn));
		break;
	default: break;
	}
}

void AFightHUD::OpenSelection(int32 InMode)
{
	bGallery = InMode == INDEX_NONE;
	bLocked[0] = bLocked[1] = false;
	LockTime = 0.f;
	Game()->BeginSelection(bGallery ? EFightMode::Training : static_cast<EFightMode>(InMode));
}

void AFightHUD::TickMainMenu(const FMenuInput& In)
{
	MenuIndex = Wrap(MenuIndex + In.Y, UE_ARRAY_COUNT(MainItems));
	if (!In.bAccept) return;
	switch (MenuIndex)
	{
	case 0: OpenSelection(static_cast<int32>(EFightMode::Arcade)); break;
	case 1: OpenSelection(static_cast<int32>(EFightMode::Versus)); break;
	case 2: OpenSelection(static_cast<int32>(EFightMode::VersusCpu)); break;
	case 3: OpenSelection(static_cast<int32>(EFightMode::Training)); break;
	case 4: OpenSelection(static_cast<int32>(EFightMode::Survival)); break;
	case 5: OpenSelection(INDEX_NONE); break;
	case 6: SettingsIndex = 0; SettingsReturn = static_cast<uint8>(EFightScreen::MainMenu); Game()->OpenScreen(EFightScreen::Settings); break;
	default: UKismetSystemLibrary::QuitGame(this, PlayerOwner, EQuitPreference::Quit, false); break;
	}
}

void AFightHUD::TickCharacterSelect(const FMenuInput& In0, const FMenuInput& In1)
{
	AFightingGameMode* G = Game();
	const TArray<int32>& List = G->GetSelectable();
	const bool bVersus = G->GetMode() == EFightMode::Versus && !bGallery;
	// In versus-CPU and training the same player also picks the opponent.
	const bool bPickBoth = !bGallery && (G->GetMode() == EFightMode::VersusCpu || G->GetMode() == EFightMode::Training);
	const int32 Columns = FMath::DivideAndRoundUp(List.Num(), 2);

	const auto Move = [&](int32 Player, const FMenuInput& In)
	{
		if (bLocked[Player] || (!In.X && !In.Y)) return;
		Cursor[Player] = Wrap(Cursor[Player] + In.X + In.Y * Columns, List.Num());
		if (bVersus) Sound(fc::Sfx::UiMove);
	};
	const auto Lock = [&](int32 Player)
	{
		bLocked[Player] = true;
		LockTime = 0.f;
		if (bVersus) Sound(fc::Sfx::UiAccept);
		G->GetAudio()->PlayVoice(TEXT("name_") + Str(G->GetRoster().fighters[List[Cursor[Player]]].id));
	};

	const bool bBoth = bVersus || bPickBoth;
	if (bVersus)
	{
		Move(0, In0);
		Move(1, In1);
		if (In0.bAccept && !bLocked[0]) Lock(0);
		if (In1.bAccept && !bLocked[1]) Lock(1);
		if (In0.bBack && !bLocked[0]) { G->GoToMainMenu(); return; }
		if (In0.bBack) bLocked[0] = false;
		if (In1.bBack) bLocked[1] = false;
	}
	else
	{
		const int32 Active = bPickBoth && bLocked[0] ? 1 : 0;
		Move(Active, In0);
		if (In0.bBack)
		{
			if (!bLocked[0]) { bGallery = false; G->GoToMainMenu(); return; }
			if (bLocked[1]) bLocked[1] = false;
			else bLocked[0] = false;
		}
		else if (In0.bAccept)
		{
			if (bGallery)
			{
				MoveListFighter = List[Cursor[0]];
				MoveListScroll = 0;
				MoveListReturn = static_cast<uint8>(EFightScreen::CharacterSelect);
				G->OpenScreen(EFightScreen::MoveList);
				return;
			}
			if (!bLocked[Active]) Lock(Active);
		}
	}

	const bool bShowSecond = bVersus || (bPickBoth && bLocked[0]);
	G->ShowcaseFighters(List[Cursor[0]], bShowSecond ? List[Cursor[1]] : INDEX_NONE, bLocked[0], bLocked[1]);
	if (bLocked[0] && (!bBoth || bLocked[1]))
	{
		LockTime += GetWorld()->GetDeltaSeconds();
		if (LockTime < 1.1f) return; // let the victory pose play
		if (bBoth)
		{
			StageCursor = G->GetStageIndex();
			G->OpenScreen(EFightScreen::StageSelect);
		}
		else G->ConfirmSelection(List[Cursor[0]], List[Cursor[1]], 0);
	}
}

void AFightHUD::TickStageSelect(const FMenuInput& In)
{
	AFightingGameMode* G = Game();
	if (In.X || In.Y)
	{
		StageCursor = Wrap(StageCursor + (In.X ? In.X : In.Y), fc::kNumStages);
		G->ShowStage(StageCursor);
	}
	if (In.bAccept) G->ConfirmSelection(G->GetSelectable()[Cursor[0]], G->GetSelectable()[Cursor[1]], StageCursor);
	else if (In.bBack)
	{
		bLocked[0] = bLocked[1] = false;
		G->OpenScreen(EFightScreen::CharacterSelect);
	}
}

TArray<FString> AFightHUD::PauseItems() const
{
	const AFightingGameMode* G = Game();
	TArray<FString> Items = { TEXT("RESUME"), TEXT("MOVE LIST"), TEXT("SETTINGS"), G->GetMode() == EFightMode::Training ? TEXT("RESET POSITION") : TEXT("RESTART"), TEXT("CHARACTER SELECT"), TEXT("MAIN MENU") };
	if (G->GetMode() == EFightMode::Training)
	{
		Items.Insert(FString::Printf(TEXT("DUMMY   <  %s  >"), Dummies[static_cast<int32>(G->GetDummy())]), 1);
		Items.Insert(FString::Printf(TEXT("HITBOXES   <  %s  >"), G->bShowBoxes ? TEXT("ON") : TEXT("OFF")), 2);
	}
	return Items;
}

void AFightHUD::TickPause(const FMenuInput& In)
{
	AFightingGameMode* G = Game();
	const bool bTraining = G->GetMode() == EFightMode::Training;
	PauseIndex = Wrap(PauseIndex + In.Y, PauseItems().Num());
	if (bTraining && (In.X || In.bAccept))
	{
		if (PauseIndex == 1) { G->CycleDummy(In.X ? In.X : 1); return; }
		if (PauseIndex == 2) { G->bShowBoxes = !G->bShowBoxes; return; }
	}
	if (In.bBack || In.bPause) { G->SetPaused(false); return; }
	if (!In.bAccept) return;
	const int32 Item = bTraining && PauseIndex > 2 ? PauseIndex - 2 : PauseIndex;
	switch (Item)
	{
	case 0: G->SetPaused(false); break;
	case 1:
		MoveListFighter = G->GetMatch().def[0];
		MoveListScroll = 0;
		MoveListReturn = static_cast<uint8>(EFightScreen::Fight);
		G->OpenScreen(EFightScreen::MoveList);
		break;
	case 2: SettingsIndex = 0; SettingsReturn = static_cast<uint8>(EFightScreen::Fight); G->OpenScreen(EFightScreen::Settings); break;
	case 3: if (bTraining) G->ResetTraining(); else G->Rematch(); break;
	case 4: OpenSelection(static_cast<int32>(G->GetMode())); break;
	default: G->GoToMainMenu(); break;
	}
}

TArray<FString> AFightHUD::ResultItems() const
{
	const AFightingGameMode* G = Game();
	const bool bWon = G->GetMatch().matchWinner == 0;
	const bool bCleared = G->GetMode() == EFightMode::Arcade && bWon && G->GetArcadeStage() >= G->GetArcadeLength() - 1;
	const bool bNext = bWon && !bCleared && (G->GetMode() == EFightMode::Arcade || G->GetMode() == EFightMode::Survival);
	TArray<FString> Items;
	if (!bCleared) Items.Add(bNext ? TEXT("NEXT FIGHT") : G->GetMode() == EFightMode::Survival ? TEXT("TRY AGAIN") : TEXT("REMATCH"));
	Items.Add(TEXT("CHARACTER SELECT"));
	Items.Add(TEXT("MAIN MENU"));
	return Items;
}

void AFightHUD::TickResults(const FMenuInput& In)
{
	AFightingGameMode* G = Game();
	if (G->GetScreenTime() < 1.2f) { ResultIndex = 0; return; } // ignore mashing from the match
	const TArray<FString> Items = ResultItems();
	ResultIndex = Wrap(ResultIndex + In.Y, Items.Num());
	if (!In.bAccept) return;
	const int32 FromEnd = Items.Num() - ResultIndex;
	if (FromEnd == 1) G->GoToMainMenu();
	else if (FromEnd == 2) OpenSelection(static_cast<int32>(G->GetMode()));
	else if (Items[0] == TEXT("NEXT FIGHT")) G->NextFight();
	else G->Rematch();
}

TArray<FString> AFightHUD::SettingsItems() const
{
	const UFightSave* Save = Game()->GetSave();
	UGameUserSettings* Video = GEngine->GetGameUserSettings();
	const int32 Quality = FMath::Clamp(Video->GetOverallScalabilityLevel(), 0, 4);
	return {
		FString::Printf(TEXT("DIFFICULTY   <  %s  >"), Difficulties[Save->Difficulty]),
		FString::Printf(TEXT("MUSIC   <  %d%%  >"), FMath::RoundToInt(Save->MusicVolume * 100)),
		FString::Printf(TEXT("SOUND   <  %d%%  >"), FMath::RoundToInt(Save->SfxVolume * 100)),
		FString::Printf(TEXT("CAMERA SHAKE   <  %s  >"), Save->bScreenShake ? TEXT("ON") : TEXT("OFF")),
		FString::Printf(TEXT("QUALITY   <  %s  >"), Qualities[Quality]),
		FString::Printf(TEXT("DISPLAY   <  %s  >"), Video->GetFullscreenMode() == EWindowMode::Windowed ? TEXT("WINDOWED") : TEXT("FULLSCREEN")),
		FString::Printf(TEXT("FIRST GAMEPAD   <  PLAYER %d  >"), Save->bFirstPadIsPlayer2 ? 2 : 1),
		TEXT("CONTROLS"),
		TEXT("BACK") };
}

void AFightHUD::TickSettings(const FMenuInput& In)
{
	AFightingGameMode* G = Game();
	UFightSave* Save = G->GetSave();
	UGameUserSettings* Video = GEngine->GetGameUserSettings();
	SettingsIndex = Wrap(SettingsIndex + In.Y, SettingsItems().Num());
	if (In.bBack || (In.bAccept && SettingsIndex == 8)) { G->OpenScreen(static_cast<EFightScreen>(SettingsReturn)); return; }
	if (In.bAccept && SettingsIndex == 7) { ControlRow = ControlColumn = 0; G->OpenScreen(EFightScreen::Controls); return; }
	const int32 Direction = In.X ? In.X : In.bAccept ? 1 : 0;
	if (!Direction) return;
	switch (SettingsIndex)
	{
	case 0: Save->Difficulty = Wrap(Save->Difficulty + Direction, 5); break;
	case 1: Save->MusicVolume = FMath::Clamp(Save->MusicVolume + 0.1f * Direction, 0.f, 1.f); break;
	case 2: Save->SfxVolume = FMath::Clamp(Save->SfxVolume + 0.1f * Direction, 0.f, 1.f); break;
	case 3: Save->bScreenShake = !Save->bScreenShake; break;
	case 4: Video->SetOverallScalabilityLevel(Wrap(FMath::Clamp(Video->GetOverallScalabilityLevel(), 0, 4) + Direction, 5)); Video->ApplySettings(false); break;
	case 5: Video->SetFullscreenMode(Video->GetFullscreenMode() == EWindowMode::Windowed ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed); Video->ApplySettings(false); break;
	case 6: Save->bFirstPadIsPlayer2 = !Save->bFirstPadIsPlayer2; break;
	default: return;
	}
	G->ApplySettings();
}

void AFightHUD::TickControls(const FMenuInput& In)
{
	AFightingGameMode* G = Game();
	UFightSave* Save = G->GetSave();
	const int32 Rows = NumFightActions + 2; // + reset, back
	if (bRebinding)
	{
		// Skip the frame of the key press that opened the prompt.
		if (!bRebindArmed) { bRebindArmed = true; return; }
		AFightPlayerController* Player = Cast<AFightPlayerController>(PlayerOwner);
		const FKey Key = Player ? Player->PollPressedKey(ControlColumn == 1) : EKeys::Invalid;
		// The gamepad column can be cancelled from the keyboard.
		const bool bCancel = ControlColumn == 1 && Player && Player->WasInputKeyJustPressed(EKeys::Escape);
		if (!Key.IsValid() && !bCancel) return;
		if (Key.IsValid())
		{
			TArray<FKey>& Keys = ControlColumn == 0 ? Save->Keyboard1 : ControlColumn == 1 ? Save->Gamepad : Save->Keyboard2;
			TArray<FKey>* Boards[2] = { &Save->Keyboard1, &Save->Keyboard2 };
			const FKey Old = Keys[ControlRow];
			// Swap with whatever used the key before, across both keyboard layouts.
			if (ControlColumn == 1) { for (FKey& Other : Save->Gamepad) if (Other == Key) Other = Old; }
			else { for (TArray<FKey>* Board : Boards) for (FKey& Other : *Board) if (Other == Key) Other = Old; }
			Keys[ControlRow] = Key;
			G->ApplySettings();
		}
		bRebinding = false;
		if (Player) Player->ClearInput();
		Sound(fc::Sfx::UiAccept);
		return;
	}
	ControlRow = Wrap(ControlRow + In.Y, Rows);
	ControlColumn = Wrap(ControlColumn + In.X, 3);
	if (In.bBack || (In.bAccept && ControlRow == Rows - 1)) { G->OpenScreen(EFightScreen::Settings); return; }
	if (!In.bAccept) return;
	if (ControlRow == Rows - 2)
	{
		Save->ResetBindings();
		G->ApplySettings();
		return;
	}
	bRebinding = true;
	bRebindArmed = false;
}

// ------------------------------------------------------------------ Drawing helpers

void AFightHUD::Quad(float X, float Y, float W, float H, float Slant, const FLinearColor& Color)
{
	if (W <= 0.f || H <= 0.f) return;
	const auto P = [&](float Px, float Py) { return FVector2D(Origin.X + Px * Scale, Origin.Y + Py * Scale); };
	const FVector2D A = P(X + Slant, Y), B = P(X + W + Slant, Y), C = P(X + W, Y + H), D = P(X, Y + H);
	for (int32 i = 0; i < 2; ++i)
	{
		FCanvasTriangleItem Triangle(A, i == 0 ? B : C, i == 0 ? C : D, GWhiteTexture);
		Triangle.SetColor(Color);
		Triangle.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Triangle);
	}
}

void AFightHUD::Text(const FString& String, float X, float Y, int32 Size, const FLinearColor& Color, EAlign Align, bool bBold, bool bShadow)
{
	if (String.IsEmpty() || Color.A <= 0.01f) return;
	const FSlateFontInfo Info(Font.Get(), static_cast<float>(FMath::Max(6, FMath::RoundToInt(Size * Scale * 0.75f))), FName(bBold ? TEXT("Bold") : TEXT("Regular")));
	float Offset = 0.f;
	if (Align != EAlign::Left)
	{
		const double Width = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(String, Info).X;
		Offset = static_cast<float>(Align == EAlign::Center ? -Width * 0.5 : -Width);
	}
	const FVector2D At(Origin.X + X * Scale + Offset, Origin.Y + Y * Scale);
	const FText Content = FText::FromString(String);
	if (bShadow)
	{
		const float Drop = FMath::Max(1.f, Size * Scale * 0.06f);
		FCanvasTextItem Shadow(At + FVector2D(Drop, Drop), Content, Info, FLinearColor(0, 0, 0, Color.A * 0.8f));
		Canvas->DrawItem(Shadow);
	}
	FCanvasTextItem Item(At, Content, Info, Color);
	Canvas->DrawItem(Item);
}

void AFightHUD::Portrait(const fc::FighterDef& Def, float X, float Y, float Size, bool bFlip)
{
	for (const fc::Poly& Poly : fc::BuildPortrait(Def))
	{
		const FLinearColor Color = UFightAssets::ToLinear(Poly.color);
		const auto P = [&](const fc::V3& V)
		{
			const float U = FMath::Clamp(bFlip ? 1.f - V.x : V.x, 0.f, 1.f), W = FMath::Clamp(V.y, 0.f, 1.f);
			return FVector2D(Origin.X + (X + U * Size) * Scale, Origin.Y + (Y + W * Size) * Scale);
		};
		for (size_t i = 1; i + 1 < Poly.points.size(); ++i)
		{
			FCanvasTriangleItem Triangle(P(Poly.points[0]), P(Poly.points[i]), P(Poly.points[i + 1]), GWhiteTexture);
			Triangle.SetColor(Color);
			Canvas->DrawItem(Triangle);
		}
	}
}

void AFightHUD::Panel(float X, float Y, float W, float H, float Opacity)
{
	Quad(X, Y, W, H, 0, Fade(Ink, Opacity));
	Quad(X, Y, W, 4, 0, UiRed);
	Quad(X, Y + H - 2, W, 2, 0, Fade(UiGold, 0.6f));
}

void AFightHUD::MenuList(const TArray<FString>& Items, int32 Selected, float X, float Y, float Spacing, int32 Size)
{
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const float Row = Y + i * Spacing;
		if (i == Selected)
		{
			const float Pulse = 0.85f + 0.15f * FMath::Sin(Clock * 6.f);
			Quad(X - 26, Row - 6, 620, Spacing - 8, 22, Fade(UiRed, 0.85f * Pulse));
			Quad(X - 40, Row - 6, 8, Spacing - 8, 22, UiGold);
		}
		Text(Items[i], X + (i == Selected ? 18 : 0), Row, Size, i == Selected ? UiWhite : UiGrey);
	}
}

void AFightHUD::Footer(const FString& Hint)
{
	Quad(-400, 1030, 2720, 60, 0, Fade(Ink, 0.85f));
	Text(Hint, 960, 1040, 24, UiGrey, EAlign::Center, false);
}

// ------------------------------------------------------------------ Screens

void AFightHUD::DrawHUD()
{
	Super::DrawHUD();
	const AFightingGameMode* G = Game();
	if (!G || !Canvas || !Font || PlayerOwner.Get() != G->GetController(0)) return;
	Scale = FMath::Min(Canvas->SizeX / 1920.f, Canvas->SizeY / 1080.f);
	Origin = FVector2D((Canvas->SizeX - 1920.f * Scale) * 0.5f, (Canvas->SizeY - 1080.f * Scale) * 0.5f);

	if (!G->GetLoadError().IsEmpty())
	{
		Quad(-400, 0, 2720, 1080, 0, Ink);
		Text(TEXT("FIGHTER DATA ERROR"), 960, 440, 60, UiRed, EAlign::Center);
		Text(G->GetLoadError(), 960, 540, 32, UiWhite, EAlign::Center, false);
		return;
	}
	switch (G->GetScreen())
	{
	case EFightScreen::MainMenu: DrawMainMenu(); break;
	case EFightScreen::CharacterSelect: DrawCharacterSelect(); break;
	case EFightScreen::StageSelect: DrawStageSelect(); break;
	case EFightScreen::Loading: DrawLoading(); break;
	case EFightScreen::Fight: if (bDrawCombat) DrawCombat(); if (G->IsMatchPaused()) DrawPause(); break;
	case EFightScreen::Results: DrawResults(); break;
	case EFightScreen::Settings: DrawSettings(); break;
	case EFightScreen::Controls: DrawControls(); break;
	case EFightScreen::MoveList: DrawMoveList(); break;
	}
	// Every screen change wipes in from a red-edged black shutter.
	const float T = G->GetScreenTime() / 0.32f;
	if (T < 1.f && G->GetScreen() != EFightScreen::Results)
	{
		const float Edge = 2700.f * T * T;
		Quad(-400 + Edge, 0, 2900, 1080, 160, Ink);
		Quad(-420 + Edge, 0, 26, 1080, 160, UiRed);
	}
}

void AFightHUD::DrawMainMenu()
{
	Quad(-400, 0, 1180, 1080, 190, Fade(Ink, 0.86f));
	Quad(780, 0, 10, 1080, 190, UiRed);
	Quad(800, 0, 3, 1080, 190, Fade(UiNeon, 0.8f));
	Text(TEXT("IRON"), 110, 80, 150, UiWhite);
	Text(TEXT("CLASH"), 110, 215, 150, UiRed);
	Quad(116, 390, 500, 6, 6, UiGold);
	TArray<FString> Items;
	for (const TCHAR* Item : MainItems) Items.Add(Item);
	MenuList(Items, MenuIndex, 120, 440, 68, 42);
	const UFightSave* Save = Game()->GetSave();
	Text(FString::Printf(TEXT("SURVIVAL RECORD  %d     ARCADE CLEARS  %d"), Save->SurvivalRecord, Save->ArcadeClears), 1860, 40, 24, UiGrey, EAlign::Right);
	Footer(MainHints[MenuIndex]);
}

void AFightHUD::DrawFighterCard(const fc::FighterDef& Def, int32 Player, float X)
{
	const FLinearColor Accent = Player == 0 ? UiRed : UiNeon;
	Quad(X, 150, 500, 500, 0, Fade(Ink, 0.72f));
	Quad(X, 150, 6, 500, 0, Accent);
	Text(Str(Def.name), X + 28, 160, 62, UiWhite);
	Text(Str(Def.style).ToUpper(), X + 30, 240, 26, UiGold);
	const auto Bar = [&](const TCHAR* Label, float Value, float Y)
	{
		Text(Label, X + 30, Y, 22, UiGrey);
		for (int32 i = 0; i < 10; ++i) Quad(X + 190 + i * 28, Y + 6, 22, 16, 5, i < FMath::RoundToInt(FMath::Clamp(Value, 0.f, 1.f) * 10) ? Accent : Fade(UiGrey, 0.25f));
	};
	float Power = 0.f;
	int32 Normals = 0, Reach = 0;
	for (const fc::MoveDef& Move : Def.moves)
	{
		if (Move.kind != fc::MoveKind::Normal || Move.hits.empty()) continue;
		Power += Move.hits[0].damage;
		Reach += Move.hits[0].reach;
		++Normals;
	}
	Bar(TEXT("HEALTH"), (Def.health - 850) / 300.f, 292);
	Bar(TEXT("POWER"), (Power / Normals - 45.f) / 25.f, 324);
	Bar(TEXT("SPEED"), (Def.walkF - 170) / 130.f, 356);
	Bar(TEXT("REACH"), (static_cast<float>(Reach) / Normals - 82.f) / 20.f, 388);
	Text(TEXT("+ ") + Str(Def.strength), X + 30, 430, 23, FLinearColor(0.4f, 1.f, 0.5f), EAlign::Left, false);
	Text(TEXT("- ") + Str(Def.weakness), X + 30, 462, 23, FLinearColor(1.f, 0.45f, 0.4f), EAlign::Left, false);
	const int32 Special = Def.FindMove("sp1"), Ultimate = Def.FindMove("ult");
	if (Special != fc::kNoMove) Text(TEXT("SPECIAL   ") + Str(Def.moves[Special].name), X + 30, 508, 25, UiWhite);
	if (Ultimate != fc::kNoMove) Text(TEXT("ULTIMATE   ") + Str(Def.moves[Ultimate].name), X + 30, 542, 25, UiGold);
	Text(TEXT("DIFFICULTY   ") + Str(Def.difficulty).ToUpper(), X + 30, 590, 23, UiGrey);
}

void AFightHUD::DrawCharacterSelect()
{
	const AFightingGameMode* G = Game();
	const TArray<int32>& List = G->GetSelectable();
	const bool bVersus = G->GetMode() == EFightMode::Versus && !bGallery;
	const bool bPickBoth = !bGallery && (G->GetMode() == EFightMode::VersusCpu || G->GetMode() == EFightMode::Training);
	const bool bShowSecond = bVersus || (bPickBoth && bLocked[0]);

	Quad(-400, 0, 2720, 110, 0, Fade(Ink, 0.85f));
	Quad(-400, 108, 2720, 4, 0, UiRed);
	Text(bGallery ? TEXT("CHARACTERS") : TEXT("SELECT YOUR FIGHTER"), 60, 24, 54, UiWhite);
	Text(bGallery ? TEXT("GALLERY") : ModeNames[static_cast<int32>(G->GetMode())], 1860, 36, 36, UiGold, EAlign::Right);
	DrawFighterCard(G->GetRoster().fighters[List[Cursor[0]]], 0, 40);
	if (bShowSecond) DrawFighterCard(G->GetRoster().fighters[List[Cursor[1]]], 1, 1380);

	const int32 Columns = FMath::DivideAndRoundUp(List.Num(), 2);
	constexpr float Cell = 160.f, Gap = 12.f;
	const float Left = 960 - (Columns * (Cell + Gap) - Gap) * 0.5f;
	for (int32 i = 0; i < List.Num(); ++i)
	{
		const float X = Left + (i % Columns) * (Cell + Gap), Y = 672 + (i / Columns) * (Cell + Gap);
		for (int32 Player = 0; Player < 2; ++Player)
		{
			if (Cursor[Player] != i || (Player == 1 && !bShowSecond)) continue;
			const float Pulse = bLocked[Player] ? 1.f : 0.65f + 0.35f * FMath::Sin(Clock * 8.f);
			const float Inset = Player == 1 && Cursor[0] == i ? 3.f : 7.f; // both cursors stay visible on one cell
			Quad(X - Inset, Y - Inset, Cell + Inset * 2, Cell + Inset * 2, 0, Fade(Player == 0 ? UiRed : UiNeon, Pulse));
		}
		Portrait(G->GetRoster().fighters[List[i]], X, Y, Cell, false);
		Quad(X, Y + Cell - 30, Cell, 30, 0, Fade(Ink, 0.75f));
		Text(Str(G->GetRoster().fighters[List[i]].name), X + Cell / 2, Y + Cell - 29, 21, UiWhite, EAlign::Center);
	}
	Footer(bGallery ? FString(TEXT("Accept: move list     Back: main menu")) : FString(TEXT("Move: choose     Light Kick / Enter: confirm     Heavy Kick / Esc: back")));
}

void AFightHUD::DrawStageSelect()
{
	Quad(-400, 0, 2720, 110, 0, Fade(Ink, 0.85f));
	Quad(-400, 108, 2720, 4, 0, UiRed);
	Text(TEXT("SELECT ARENA"), 60, 24, 54, UiWhite);
	Quad(-400, 780, 2720, 250, 0, Fade(Ink, 0.7f));
	Text(Str(fc::StageName(StageCursor)).ToUpper(), 960, 795, 80, UiWhite, EAlign::Center);
	Text(Str(fc::StageTagline(StageCursor)), 960, 893, 30, UiGold, EAlign::Center, false);
	for (int32 i = 0; i < fc::kNumStages; ++i) Quad(960 - fc::kNumStages * 50 + i * 100, 960, 84, 14, 8, i == StageCursor ? UiRed : Fade(UiGrey, 0.4f));
	Footer(TEXT("Left / Right: change arena     Light Kick / Enter: fight     Heavy Kick / Esc: back"));
}

void AFightHUD::DrawLoading()
{
	const AFightingGameMode* G = Game();
	const float T = FMath::Clamp(G->GetScreenTime() / 0.35f, 0.f, 1.f), Slide = (1.f - T * T) * 1100.f;
	const fc::FighterDef& A = G->GetFighter(0);
	const fc::FighterDef& B = G->GetFighter(1);
	Quad(-400, 0, 2720, 1080, 0, Ink);
	Quad(-400 - Slide, 150, 1290, 640, 120, UFightAssets::ToLinear(A.primary) * 0.45f);
	Quad(1010 + Slide, 150, 1290, 640, 120, UFightAssets::ToLinear(B.primary) * 0.45f);
	Portrait(A, 260 - Slide, 170, 600, false);
	Portrait(B, 1060 + Slide, 170, 600, true);
	Text(Str(A.name), 560 - Slide, 800, 90, UiWhite, EAlign::Center);
	Text(Str(B.name), 1360 + Slide, 800, 90, UiWhite, EAlign::Center);
	Text(TEXT("VS"), 960, 370, 190, UiGold, EAlign::Center);
	FString Info = Str(fc::StageName(G->GetStageIndex())).ToUpper();
	if (G->GetMode() == EFightMode::Arcade) Info += FString::Printf(TEXT("     FIGHT %d / %d"), G->GetArcadeStage() + 1, G->GetArcadeLength());
	if (G->GetMode() == EFightMode::Survival) Info += FString::Printf(TEXT("     OPPONENT %d"), G->GetSurvivalWins() + 1);
	Text(Info, 960, 60, 40, UiGold, EAlign::Center);
	Quad(460, 960, 1000, 10, 0, Fade(UiGrey, 0.3f));
	Quad(460, 960, 1000 * FMath::Clamp(G->GetScreenTime() / 2.4f, 0.f, 1.f), 10, 0, UiRed);
}

void AFightHUD::DrawSide(int32 Player)
{
	const AFightingGameMode* G = Game();
	const fc::FighterState& S = G->GetMatch().f[Player];
	const fc::FighterDef& Def = G->GetFighter(Player);
	const bool bLeft = Player == 0;
	// Bars are described from the screen edge inwards and mirrored for player 2.
	const auto Bar = [&](float From, float Width, float Y, float H, const FLinearColor& Color)
	{
		const float X = bLeft ? From : 1920 - From - Width;
		Quad(X, Y, Width, H, bLeft ? 8 : -8, Color);
	};
	const float Health = static_cast<float>(S.health) / Def.health;
	float& Trail = TrailHealth[Player];
	if (Trail < Health) Trail = Health;
	else if (G->GetMatch().f[1 - Player].comboHits == 0) Trail = FMath::Max(Health, Trail - RenderDelta * 0.6f);

	constexpr float Edge = 170.f, Full = 660.f;
	Bar(Edge - 6, Full + 12, 50, 48, Fade(Ink, 0.9f));
	Bar(Edge, Full, 56, 36, FLinearColor(0.09f, 0.02f, 0.03f));
	// The bar empties towards the outside, like the fighter is being pushed back.
	Bar(Edge, Full * Trail, 56, 36, FLinearColor(0.9f, 0.85f, 0.8f, 0.9f));
	const bool bLow = Health < 0.2f;
	const FLinearColor HealthColor = bLow ? FMath::Lerp(UiRed, FLinearColor(1.f, 0.35f, 0.1f), 0.5f + 0.5f * FMath::Sin(Clock * 10.f)) : FMath::Lerp(FLinearColor(1.f, 0.36f, 0.05f), FLinearColor(0.95f, 0.75f, 0.1f), Health);
	Bar(Edge, Full * Health, 56, 36, HealthColor);
	Bar(Edge, Full * Health, 56, 10, FLinearColor(1, 1, 1, 0.22f));

	Quad(bLeft ? 26.f : 1920.f - 156, 34, 130, 130, 0, S.rageFrames > 0 ? UiRed : UiGold);
	Portrait(Def, bLeft ? 30.f : 1920.f - 152, 38, 122, !bLeft);
	const EAlign Align = bLeft ? EAlign::Left : EAlign::Right;
	const auto At = [bLeft](float X) { return bLeft ? X : 1920 - X; };
	Text(Str(Def.name), At(Edge + 8), 12, 32, UiWhite, Align);
	Text(G->IsCpu(Player) ? TEXT("CPU") : Player == 0 ? TEXT("P1") : TEXT("P2"), At(Edge + Full - 4), 16, 24, bLeft ? UiRed : UiNeon, bLeft ? EAlign::Right : EAlign::Left);
	if (S.rageFrames > 0) Text(TEXT("RAGE"), At(Edge + 330), 14, 28, Fade(UiRed, 0.7f + 0.3f * FMath::Sin(Clock * 14.f)), EAlign::Center);

	for (int32 i = 0; i < G->GetRules().roundsToWin; ++i)
		Bar(Edge + Full - 40 - i * 44, 34, 106, 14, i < S.roundsWon ? UiGold : Fade(UiGrey, 0.35f));

	// Energy pips and ultimate meter
	const float Energy = static_cast<float>(S.energy) / fc::kMeterMax, Ult = static_cast<float>(S.ult) / fc::kMeterMax;
	Bar(Edge, 300, 106, 14, Fade(Ink, 0.85f));
	Bar(Edge, 300 * Energy, 106, 14, UiNeon);
	for (int32 i = 1; i < 5; ++i) Bar(Edge + 60 * i - 1, 2, 106, 14, Ink);
	Bar(40, 420, 1006, 30, Fade(Ink, 0.9f));
	const bool bFull = S.ult >= fc::kMeterMax;
	Bar(44, 412 * Ult, 1010, 22, bFull ? FMath::Lerp(UiGold, UiWhite, 0.5f + 0.5f * FMath::Sin(Clock * 9.f)) : FLinearColor(0.55f, 0.2f, 0.95f));
	Text(bFull ? TEXT("ULTIMATE READY") : TEXT("ULTIMATE"), At(48), 972, 24, bFull ? UiGold : UiGrey, Align);

	if (S.comboShow > 0 && S.lastComboHits >= 2)
	{
		const float Alpha = FMath::Min(1.f, S.comboShow / 20.f);
		Text(FString::Printf(TEXT("%d"), S.lastComboHits), At(60), 300, 120, Fade(UiGold, Alpha), Align);
		Text(TEXT("HITS"), At(66), 432, 44, Fade(UiWhite, Alpha), Align);
		Text(FString::Printf(TEXT("%d DAMAGE"), S.lastComboDamage), At(66), 484, 32, Fade(UiRed, Alpha), Align);
	}
}

void AFightHUD::DrawBanners()
{
	for (const FFightBanner& Item : Game()->GetBanners())
	{
		const float Alpha = FMath::Clamp((Item.Life - Item.Age) / 0.25f, 0.f, 1.f);
		const float Punch = 1.f + 0.6f * FMath::Square(FMath::Max(0.f, 1.f - Item.Age / 0.14f)); // slams in oversized
		const int32 Size = FMath::RoundToInt(60 * Item.Size * Punch);
		if (Item.Side < 0)
		{
			if (Item.Size > 1.4f) Quad(-400, 455 - Size * 0.30f, 2720, Size * 1.75f, 0, Fade(Ink, 0.45f * Alpha));
			Text(Item.Text, 960, 455 - Size * 0.1f, Size, Fade(Item.Color, Alpha), EAlign::Center);
		}
		else Text(Item.Text, Item.Side == 0 ? 170.f : 1750.f, 170, Size * 3 / 4, Fade(Item.Color, Alpha), Item.Side == 0 ? EAlign::Left : EAlign::Right);
	}
}

void AFightHUD::DrawTraining()
{
	const AFightingGameMode* G = Game();
	const fc::FighterState& S = G->GetMatch().f[0];
	Panel(1500, 560, 380, 270, 0.7f);
	const auto Row = [&](int32 Index, const TCHAR* Label, const FString& Value)
	{
		Text(Label, 1524, 580 + Index * 40, 24, UiGrey);
		Text(Value, 1856, 580 + Index * 40, 24, UiWhite, EAlign::Right);
	};
	Row(0, TEXT("LAST COMBO"), FString::Printf(TEXT("%d hits"), S.lastComboHits));
	Row(1, TEXT("DAMAGE"), FString::FromInt(S.lastComboDamage));
	Row(2, TEXT("ADVANTAGE"), FString::Printf(TEXT("%+d f"), G->GetLastAdvantage()));
	Row(3, TEXT("DISTANCE"), FString::Printf(TEXT("%.0f cm"), FVector2D(G->GetMatch().f[1].x - S.x, G->GetMatch().f[1].y - S.y).Size() / fc::kUnit));
	Row(4, TEXT("DUMMY"), Dummies[static_cast<int32>(G->GetDummy())]);

	// Input display: newest at the bottom, one line per change.
	static const TCHAR* Labels[fc::kNumButtons] = { TEXT("U"), TEXT("D"), TEXT("B"), TEXT("F"), TEXT("LP"), TEXT("HP"), TEXT("LK"), TEXT("HK"), TEXT("BLOCK"), TEXT("GRAB"), TEXT("SS-IN"), TEXT("SS-OUT"), TEXT("DASH"), TEXT("SP"), TEXT("ULT") };
	uint16 LastBits = 0xFFFF;
	int32 Line = 0;
	for (int32 Age = 0; Age < fc::kInputHistory && Line < 9; ++Age)
	{
		const uint16 Bits = S.history[(S.histPos + fc::kInputHistory - Age) % fc::kInputHistory];
		if (Bits == LastBits) continue;
		LastBits = Bits;
		FString Parts;
		for (int32 b = 0; b < fc::kNumButtons; ++b)
		{
			if (Bits & (1 << b)) Parts += (Parts.IsEmpty() ? FString() : FString(TEXT(" + "))) + Labels[b];
		}
		if (Parts.IsEmpty()) continue;
		Text(Parts, 40, 900 - Line * 36, 26, Fade(UiWhite, 1.f - Line * 0.09f));
		++Line;
	}
}

void AFightHUD::DrawCombat()
{
	const AFightingGameMode* G = Game();
	const fc::MatchState& M = G->GetMatch();
	const bool bCinematic = M.phase == fc::Phase::Intro || M.phase == fc::Phase::WinPose || M.freeze > 0;
	if (bCinematic)
	{
		Quad(-400, 0, 2720, 100, 0, Ink);
		Quad(-400, 980, 2720, 100, 0, Ink);
		if (M.phase == fc::Phase::Intro)
		{
			TrailHealth[0] = TrailHealth[1] = 1.f;
			const fc::FighterDef& Def = G->GetFighter(M.phaseFrame < 85 ? 0 : 1);
			Text(Str(Def.name), 120, 740, 120, UiWhite);
			Text(Str(Def.style).ToUpper(), 126, 875, 40, UiGold);
			Text(Str(Def.bio), 126, 925, 28, UiWhite, EAlign::Left, false);
		}
		DrawBanners();
		return;
	}
	DrawSide(0);
	DrawSide(1);
	Quad(890, 30, 140, 96, 0, Fade(Ink, 0.9f));
	Quad(890, 30, 140, 4, 0, UiRed);
	const bool bInfinite = G->GetRules().roundSeconds <= 0;
	const int32 Seconds = G->GetSecondsLeft();
	Text(bInfinite ? FString(TEXT("--")) : FString::Printf(TEXT("%02d"), Seconds), 960, 32, 76, !bInfinite && Seconds <= 10 ? UiRed : UiWhite, EAlign::Center);
	if (G->GetMode() == EFightMode::Survival) Text(FString::Printf(TEXT("WINS %d"), G->GetSurvivalWins()), 960, 132, 30, UiGold, EAlign::Center);
	if (G->GetMode() == EFightMode::Training) DrawTraining();
	DrawBanners();
}

void AFightHUD::DrawPause()
{
	Quad(-400, 0, 2720, 1080, 0, Fade(Ink, 0.6f));
	const TArray<FString> Items = PauseItems();
	const float Height = 190 + Items.Num() * 66;
	Panel(600, 160, 720, Height, 0.92f);
	Text(TEXT("PAUSED"), 960, 180, 70, UiWhite, EAlign::Center);
	MenuList(Items, PauseIndex, 670, 300, 66, 38);
	Footer(TEXT("Light Kick / Enter: select     Left / Right: change     Pause: resume"));
}

void AFightHUD::DrawResults()
{
	const AFightingGameMode* G = Game();
	const fc::MatchState& M = G->GetMatch();
	const bool bDraw = M.matchWinner == 2, bWon = M.matchWinner == 0;
	const bool bCleared = G->GetMode() == EFightMode::Arcade && bWon && G->GetArcadeStage() >= G->GetArcadeLength() - 1;
	Quad(-400, 0, 1180, 1080, 190, Fade(Ink, 0.86f));
	Quad(780, 0, 10, 1080, 190, bWon ? UiGold : UiRed);
	const bool bLocal = G->GetMode() == EFightMode::Versus;
	const FString Title = bDraw ? TEXT("DRAW") : bCleared ? TEXT("CHAMPION") : bWon || bLocal ? TEXT("VICTORY") : TEXT("DEFEAT");
	Text(Title, 100, 90, 130, bDraw ? UiWhite : bWon || bLocal ? UiGold : UiRed);
	if (!bDraw)
	{
		const fc::FighterDef& Winner = G->GetFighter(M.matchWinner);
		Portrait(Winner, 110, 270, 220, false);
		Text(Str(Winner.name), 360, 280, 60, UiWhite);
		Text(bLocal ? FString::Printf(TEXT("PLAYER %d WINS"), M.matchWinner + 1) : Str(Winner.style).ToUpper(), 362, 356, 28, UiGold);
		Text(FString::Printf(TEXT("ROUNDS  %d - %d"), static_cast<int32>(M.f[0].roundsWon), static_cast<int32>(M.f[1].roundsWon)), 362, 400, 28, UiGrey);
	}
	if (G->GetMode() == EFightMode::Survival) Text(FString::Printf(TEXT("WINS  %d     RECORD  %d"), G->GetSurvivalWins(), G->GetSave()->SurvivalRecord), 112, 520, 36, UiWhite);
	if (G->GetMode() == EFightMode::Arcade) Text(bCleared ? FString(TEXT("The Null Warden has fallen.")) : FString::Printf(TEXT("FIGHT  %d / %d"), G->GetArcadeStage() + 1, G->GetArcadeLength()), 112, 520, 36, UiWhite);
	if (G->GetScreenTime() > 1.2f) MenuList(ResultItems(), ResultIndex, 120, 640, 72, 44);
}

void AFightHUD::DrawSettings()
{
	Quad(-400, 0, 2720, 1080, 0, Fade(Ink, 0.72f));
	Text(TEXT("SETTINGS"), 120, 80, 90, UiWhite);
	Quad(124, 200, 460, 6, 6, UiRed);
	MenuList(SettingsItems(), SettingsIndex, 140, 260, 76, 42);
	Footer(TEXT("Up / Down: choose     Left / Right: change     Heavy Kick / Esc: back"));
}

void AFightHUD::DrawControls()
{
	const UFightSave* Save = Game()->GetSave();
	Quad(-400, 0, 2720, 1080, 0, Fade(Ink, 0.88f));
	Text(TEXT("CONTROLS"), 120, 30, 64, UiWhite);
	const TCHAR* Heads[] = { TEXT("PLAYER 1 KEYBOARD"), TEXT("GAMEPAD"), TEXT("PLAYER 2 KEYBOARD") };
	for (int32 c = 0; c < 3; ++c) Text(Heads[c], 740.f + c * 400, 70, 26, UiGold, EAlign::Center);
	const TArray<FKey>* Columns[] = { &Save->Keyboard1, &Save->Gamepad, &Save->Keyboard2 };
	for (int32 r = 0; r < NumFightActions + 2; ++r)
	{
		const float Y = 118.f + r * 49;
		const bool bRow = r == ControlRow;
		if (bRow) Quad(100, Y - 3, 1640, 44, 10, Fade(UiRed, 0.4f));
		if (r >= NumFightActions) { Text(r == NumFightActions ? TEXT("RESET TO DEFAULTS") : TEXT("BACK"), 130, Y, 28, bRow ? UiWhite : UiGrey); continue; }
		Text(UFightSave::ActionName(static_cast<EFightAction>(r)).ToString(), 130, Y, 28, bRow ? UiWhite : UiGrey);
		for (int32 c = 0; c < 3; ++c)
		{
			const bool bCell = bRow && c == ControlColumn;
			const FKey Key = (*Columns[c])[r];
			if (bCell) Quad(740.f + c * 400 - 180, Y - 3, 360, 44, 10, bRebinding ? UiGold : UiRed);
			const FString Label = bCell && bRebinding ? FString(TEXT("PRESS A KEY...")) : Key.IsValid() ? Key.GetDisplayName().ToString() : FString(TEXT("-"));
			Text(Label, 740.f + c * 400, Y, 26, bCell && bRebinding ? Ink : UiWhite, EAlign::Center, true, false);
		}
	}
	Footer(TEXT("Light Kick / Enter: rebind     The left stick always moves     Sidestep + Down: step towards the camera"));
}

void AFightHUD::DrawMoveList()
{
	const fc::FighterDef& Def = Game()->GetRoster().fighters[MoveListFighter];
	Quad(-400, 0, 2720, 1080, 0, Fade(Ink, 0.88f));
	Portrait(Def, 60, 30, 130, false);
	Text(Str(Def.name), 215, 34, 70, UiWhite);
	Text(Str(Def.style).ToUpper(), 220, 120, 30, UiGold);
	const TCHAR* Heads[] = { TEXT("COMMAND"), TEXT("DAMAGE"), TEXT("STARTUP"), TEXT("ON BLOCK"), TEXT("HEIGHT"), TEXT("ENERGY") };
	const float HeadX[] = { 640, 1240, 1380, 1530, 1690, 1840 };
	for (int32 i = 0; i < 6; ++i) Text(Heads[i], HeadX[i], 186, 22, UiGold, i == 0 ? EAlign::Left : EAlign::Center);

	constexpr int32 Visible = 17;
	const int32 Total = static_cast<int32>(Def.moves.size());
	MoveListScroll = FMath::Clamp(MoveListScroll, 0, FMath::Max(0, Total - Visible));
	for (int32 Row = 0; Row < Visible && Row + MoveListScroll < Total; ++Row)
	{
		const fc::MoveDef& Move = Def.moves[Row + MoveListScroll];
		const float Y = 220.f + Row * 46;
		if (Row & 1) Quad(50, Y - 2, 1840, 44, 0, FLinearColor(1, 1, 1, 0.035f));
		const FLinearColor Color = Move.kind == fc::MoveKind::Ultimate ? UiGold : Move.kind == fc::MoveKind::Special ? UiNeon : UiWhite;
		Text(Str(Move.name), 70, Y, 28, Color);
		FString Command = Str(fc::DescribeCommand(Move));
		if (Move.commands.empty())
		{
			// Show how the follow-up is reached, e.g. "Jab > LP".
			for (const fc::MoveDef& From : Def.moves)
			{
				for (const fc::ChainDef& Chain : From.chains)
				{
					if (Chain.targetId != Move.id) continue;
					const TCHAR* Button = Chain.button == fc::kLP ? TEXT("LP") : Chain.button == fc::kHP ? TEXT("HP") : Chain.button == fc::kLK ? TEXT("LK") : TEXT("HK");
					Command = Str(From.name) + TEXT("  >  ") + Button;
				}
				if (!Move.id.empty() && From.parryTargetId == Move.id) Command = TEXT("After ") + Str(From.name);
			}
		}
		Text(Command, 640, Y, 26, UiWhite, EAlign::Left, false);
		if (Move.hits.empty()) { Text(TEXT("PARRY"), 1240, Y, 26, UiNeon, EAlign::Center); }
		else
		{
			int32 Damage = 0;
			for (const fc::HitDef& Hit : Move.hits) Damage += Hit.damage;
			const fc::HitDef& Last = Move.hits.back();
			const bool bThrow = Last.level == fc::HitLevel::Throw;
			const int32 OnBlock = Last.blockstun - (Move.total - Last.startup);
			static const TCHAR* Levels[] = { TEXT("HIGH"), TEXT("MID"), TEXT("LOW"), TEXT("THROW") };
			Text(FString::FromInt(Damage), 1240, Y, 26, UiWhite, EAlign::Center);
			Text(FString::FromInt(Move.hits.front().startup), 1380, Y, 26, UiWhite, EAlign::Center);
			Text(bThrow || Move.projectileSpeed > 0 || Move.stance == fc::Stance::Air ? FString(TEXT("-")) : FString::Printf(TEXT("%+d"), OnBlock), 1530, Y, 26, OnBlock < -12 ? UiRed : UiWhite, EAlign::Center);
			Text(Levels[static_cast<int32>(Last.level)], 1690, Y, 26, UiWhite, EAlign::Center);
		}
		Text(Move.kind == fc::MoveKind::Ultimate ? FString(TEXT("FULL")) : Move.cost > 0 ? FString::FromInt(Move.cost) : FString(TEXT("-")), 1840, Y, 26, UiNeon, EAlign::Center);
	}
	Footer(TEXT("Up / Down: scroll     Back: return     Special moves can be cancelled from normal hits"));
}
