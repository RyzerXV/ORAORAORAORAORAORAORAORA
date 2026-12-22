#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/FightAI.h"
#include "Core/FightSim.h"
#include "FightingGameMode.generated.h"

class AFightFx;
class AFightHUD;
class AFightPlayerController;
class AFighterActor;
class AFightingCamera;
class AStageActor;
class UFightAudio;
class UFightSave;

UENUM(BlueprintType)
enum class EFightMode : uint8 { Arcade, Versus, VersusCpu, Training, Survival };

UENUM(BlueprintType)
enum class EFightScreen : uint8 { MainMenu, CharacterSelect, StageSelect, Loading, Fight, Results, Settings, Controls, MoveList };

UENUM(BlueprintType)
enum class EDummyMode : uint8 { Stand, Crouch, Jump, Block, Cpu, Count UMETA(Hidden) };

/** Mirrors fc::Ev for Blueprint listeners. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FFightEventSignature, FName, EventName, int32, Player, int32, Value);

struct FFightBanner
{
	FString Text;
	FLinearColor Color = FLinearColor::White;
	float Age = 0.f;
	float Life = 1.f;
	float Size = 1.f;
	int32 Side = -1; // -1 centre, 0/1 under that player's health bar
};

/**
 * Owns the match: feeds input or AI into the deterministic core at 60 Hz and
 * forwards the resulting state and events to actors, camera, audio and HUD.
 */
UCLASS(Blueprintable)
class IRONCLASH_API AFightingGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFightingGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	/** Players have no pawn: the simulation owns the fighters. */
	virtual void RestartPlayer(AController* NewPlayer) override {}

	// ---- Flow, called by the HUD menus
	void BeginSelection(EFightMode InMode);
	void ConfirmSelection(int32 Fighter0, int32 Fighter1, int32 Stage);
	void NextFight();      // arcade / survival
	void Rematch();
	void GoToMainMenu();
	void OpenScreen(EFightScreen InScreen);
	void SetPaused(bool bInPaused);
	void ResetTraining();
	void CycleDummy(int32 Direction);
	void ShowcaseFighters(int32 Fighter0, int32 Fighter1, bool bCelebrate0, bool bCelebrate1);
	void ShowStage(int32 Index);
	void ApplySettings();

	// ---- Read access for the HUD
	const fc::Roster& GetRoster() const { return Roster; }
	const fc::MatchState& GetMatch() const { return Current; }
	const fc::MatchRules& GetRules() const { return Rules; }
	const fc::FighterDef& GetFighter(int32 Player) const { return Roster.fighters[Current.def[Player]]; }
	const TArray<FFightBanner>& GetBanners() const { return Banners; }
	UFightSave* GetSave() const { return Save; }
	UFightAudio* GetAudio() const { return Audio; }
	AFightPlayerController* GetController(int32 Index) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") EFightMode GetMode() const { return Mode; }
	UFUNCTION(BlueprintPure, Category = "Iron Clash") EFightScreen GetScreen() const { return Screen; }
	EDummyMode GetDummy() const { return Dummy; }
	bool IsMatchPaused() const { return bPaused; }
	bool IsCpu(int32 Player) const;
	int32 GetArcadeStage() const { return ArcadeIndex; }
	int32 GetArcadeLength() const { return ArcadeOrder.Num(); }
	int32 GetSurvivalWins() const { return SurvivalWins; }
	int32 GetStageIndex() const { return StageIndex; }
	float GetScreenTime() const { return ScreenTime; }
	const FString& GetLoadError() const { return LoadError; }
	/** Selectable fighters: everyone in the roster except bosses. */
	const TArray<int32>& GetSelectable() const { return Selectable; }
	int32 GetLastAdvantage() const { return LastAdvantage; }
	uint32 ConsumeMenu(int32 Player) const;
	bool bShowBoxes = false;

	// ---- Blueprint / UMG binding surface (see Docs/BLUEPRINTS.md)
	UPROPERTY(BlueprintAssignable, Category = "Iron Clash") FFightEventSignature OnFightEvent;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") float GetHealthPercent(int32 Player) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") float GetEnergyPercent(int32 Player) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") float GetUltimatePercent(int32 Player) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") int32 GetComboHits(int32 Player) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") int32 GetComboDamage(int32 Player) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") int32 GetRoundsWon(int32 Player) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") int32 GetSecondsLeft() const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") bool IsRaging(int32 Player) const;
	UFUNCTION(BlueprintPure, Category = "Iron Clash") FText GetFighterName(int32 Player) const;

	/** Swap in Blueprint subclasses here. */
	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") TSubclassOf<AFighterActor> FighterClass;
	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") TSubclassOf<AStageActor> StageClass;
	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") TSubclassOf<AFightFx> FxClass;
	UPROPERTY(EditDefaultsOnly, Category = "Iron Clash") TSubclassOf<AFightingCamera> CameraClass;

private:
	bool LoadRoster();
	void StartMatch(int32 Fighter0, int32 Fighter1);
	void StepSimulation();
	fc::InputBits GatherInput(int32 Player);
	void HandleEvents();
	void UpdateActors(float DeltaSeconds);
	void DrawBoxes() const;
	void FinishMatch();
	void Banner(const FString& Text, const FLinearColor& Color, float Life, float Size, int32 Side = -1);
	void EnsureSecondPlayer();
	fc::AiLevel GetAiLevel() const;

	UPROPERTY() TObjectPtr<AFighterActor> Fighters[2];
	UPROPERTY() TObjectPtr<AStageActor> Stage;
	UPROPERTY() TObjectPtr<AFightingCamera> Camera;
	UPROPERTY() TObjectPtr<AFightFx> Fx;
	UPROPERTY() TObjectPtr<UFightAudio> Audio;
	UPROPERTY() TObjectPtr<UFightSave> Save;

	fc::Roster Roster;
	fc::MatchRules Rules;
	fc::MatchState Current, Previous;
	fc::AiState Ai[2];
	TArray<int32> Selectable;
	TArray<int32> ArcadeOrder;
	TArray<FFightBanner> Banners;
	FString LoadError;

	EFightMode Mode = EFightMode::Arcade;
	EFightScreen Screen = EFightScreen::MainMenu;
	EDummyMode Dummy = EDummyMode::Stand;
	int32 Chosen[2] = { 0, 1 };
	int32 Shown[2] = { INDEX_NONE, INDEX_NONE };
	int32 StageIndex = 0;
	int32 ArcadeIndex = 0;
	int32 SurvivalWins = 0;
	int32 SurvivalHealth = 100;
	int32 FreeFrame[2] = { 0, 0 };   // training: first frame each fighter could act again
	int32 LastAdvantage = 0;
	bool bCelebrate[2] = { false, false };
	bool bMeasuring = false;
	bool bPaused = false;
	bool bMatchActive = false;
	double Accumulator = 0.0;
	float ScreenTime = 0.f;
};
