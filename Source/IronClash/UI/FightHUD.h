#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Core/FightTypes.h"
#include "Game/FightSave.h"
#include "Presentation/FightSynth.h"
#include "FightHUD.generated.h"

class AFightingGameMode;
class UFont;

/**
 * All menus and the combat HUD, drawn with resolution-independent canvas primitives.
 * Layout uses a virtual 1920x1080 screen.
 */
UCLASS()
class IRONCLASH_API AFightHUD : public AHUD
{
	GENERATED_BODY()

public:
	AFightHUD();

	virtual void DrawHUD() override;
	/** Menu navigation; called once per frame by the game mode. */
	void TickMenus(float DeltaSeconds);

	/** Turn off in a Blueprint subclass when a UMG widget shows the in-match HUD instead. */
	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") bool bDrawCombat = true;

private:
	enum class EAlign : uint8 { Left, Center, Right };
	struct FMenuInput { int32 X = 0, Y = 0; bool bAccept = false, bBack = false, bPause = false; };

	AFightingGameMode* Game() const;
	FMenuInput ReadInput(int32 Player) const;
	void Sound(fc::Sfx Sfx) const;

	// Navigation per screen
	void TickMainMenu(const FMenuInput& In);
	void TickCharacterSelect(const FMenuInput& In0, const FMenuInput& In1);
	void TickStageSelect(const FMenuInput& In);
	void TickPause(const FMenuInput& In);
	void TickResults(const FMenuInput& In);
	void TickSettings(const FMenuInput& In);
	void TickControls(const FMenuInput& In);
	void OpenSelection(int32 InMode);

	// Drawing helpers (virtual 1920x1080 coordinates)
	void Quad(float X, float Y, float W, float H, float Slant, const FLinearColor& Color);
	void Text(const FString& String, float X, float Y, int32 Size, const FLinearColor& Color, EAlign Align = EAlign::Left, bool bBold = true, bool bShadow = true);
	void Portrait(const fc::FighterDef& Def, float X, float Y, float Size, bool bFlip);
	void MenuList(const TArray<FString>& Items, int32 Selected, float X, float Y, float Spacing, int32 Size);
	void Panel(float X, float Y, float W, float H, float Opacity = 0.78f);
	void Footer(const FString& Hint);

	void DrawMainMenu();
	void DrawCharacterSelect();
	void DrawFighterCard(const fc::FighterDef& Def, int32 Player, float X);
	void DrawStageSelect();
	void DrawLoading();
	void DrawCombat();
	void DrawSide(int32 Player);
	void DrawBanners();
	void DrawTraining();
	void DrawPause();
	void DrawResults();
	void DrawSettings();
	void DrawControls();
	void DrawMoveList();

	TArray<FString> PauseItems() const;
	TArray<FString> ResultItems() const;
	TArray<FString> SettingsItems() const;

	UPROPERTY() TObjectPtr<UFont> Font;

	float Scale = 1.f;
	FVector2D Origin = FVector2D::ZeroVector;
	float Clock = 0.f;

	int32 MenuIndex = 0;
	int32 PauseIndex = 0;
	int32 ResultIndex = 0;
	int32 SettingsIndex = 0;
	int32 ControlRow = 0, ControlColumn = 0;
	bool bRebinding = false;
	bool bRebindArmed = false;
	int32 Cursor[2] = { 0, 1 };
	bool bLocked[2] = { false, false };
	bool bGallery = false;
	float LockTime = 0.f;
	int32 StageCursor = 0;
	int32 MoveListFighter = 0;
	int32 MoveListScroll = 0;
	uint8 MoveListReturn = 0;
	uint8 SettingsReturn = 0;
	float TrailHealth[2] = { 1.f, 1.f };
};
