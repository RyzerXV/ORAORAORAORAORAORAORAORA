#include "Game/FightingGameMode.h"

#include "Core/FightData.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/FightAssets.h"
#include "Game/FightAudio.h"
#include "Game/FighterActor.h"
#include "Game/FightFx.h"
#include "Game/FightingCamera.h"
#include "Game/FightPlayerController.h"
#include "Game/FightSave.h"
#include "Game/StageActor.h"
#include "GameMapsSettings.h"
#include "IronClash.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UI/FightHUD.h"

namespace
{
const FLinearColor Gold(1.f, 0.72f, 0.18f), Red(1.f, 0.12f, 0.14f), Cyan(0.2f, 0.85f, 1.f), White(1.f, 1.f, 1.f);

const TCHAR* EventName(fc::Ev Type)
{
	static const TCHAR* Names[] = { TEXT("None"), TEXT("MoveStart"), TEXT("Whoosh"), TEXT("Hit"), TEXT("HeavyHit"), TEXT("Counter"), TEXT("Critical"), TEXT("Punish"), TEXT("Block"), TEXT("PerfectBlock"),
		TEXT("ThrowConnect"), TEXT("ThrowEscape"), TEXT("Parry"), TEXT("Armor"), TEXT("Knockdown"), TEXT("Land"), TEXT("Jump"), TEXT("Dash"), TEXT("WallHit"), TEXT("Projectile"), TEXT("ProjectileEnd"),
		TEXT("UltStart"), TEXT("RageStart"), TEXT("UltReady"), TEXT("RoundCall"), TEXT("Fight"), TEXT("KO"), TEXT("Perfect"), TEXT("TimeUp"), TEXT("Draw"), TEXT("RoundWon"), TEXT("MatchWon"), TEXT("NoEnergy") };
	static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(fc::Ev::NoEnergy) + 1, "Keep in sync with fc::Ev");
	return Names[static_cast<int32>(Type)];
}

FVector ToWorld(int32 X, int32 Y, int32 Z) { return FVector(X, Y, Z) / fc::kUnit; }
}

AFightingGameMode::AFightingGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
	PlayerControllerClass = AFightPlayerController::StaticClass();
	HUDClass = AFightHUD::StaticClass();
	FighterClass = AFighterActor::StaticClass();
	StageClass = AStageActor::StaticClass();
	FxClass = AFightFx::StaticClass();
	CameraClass = AFightingCamera::StaticClass();
	Audio = CreateDefaultSubobject<UFightAudio>(TEXT("Audio"));
	if (RootComponent) Audio->SetupAttachment(RootComponent); // editor builds give AInfo actors a sprite root
	else SetRootComponent(Audio);
}

// ------------------------------------------------------------------ Setup

bool AFightingGameMode::LoadRoster()
{
	const FString Dir = FPaths::ProjectContentDir() / TEXT("Data/Fighters");
	const auto Read = [&](const FString& Id, std::string& Out)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(Dir / Id + TEXT(".ini"))))
		{
			LoadError = FString::Printf(TEXT("Missing Content/Data/Fighters/%s.ini"), *Id);
			return false;
		}
		Out = TCHAR_TO_UTF8(*Text);
		return true;
	};
	FString List;
	std::string Base, Error;
	if (!FFileHelper::LoadFileToString(List, *(Dir / TEXT("roster.ini"))))
	{
		LoadError = TEXT("Missing Content/Data/Fighters/roster.ini");
		return false;
	}
	if (!Read(TEXT("base"), Base)) return false;

	TArray<FString> Lines;
	List.ParseIntoArrayLines(Lines);
	for (FString Id : Lines)
	{
		Id.TrimStartAndEndInline();
		if (Id.IsEmpty() || Id.StartsWith(TEXT(";"))) continue;
		std::string Text;
		if (!Read(Id, Text)) return false;
		fc::FighterDef Def;
		if (!fc::ParseFighter(Base, Def, Error)) { LoadError = TEXT("base.ini ") + FString(UTF8_TO_TCHAR(Error.c_str())); return false; }
		if (!fc::ParseFighter(Text, Def, Error) || !fc::FinalizeFighter(Def, Error)) { LoadError = Id + TEXT(".ini ") + UTF8_TO_TCHAR(Error.c_str()); return false; }
		if (!Def.boss) Selectable.Add(Roster.Count());
		Roster.fighters.push_back(MoveTemp(Def));
	}
	if (Selectable.Num() < 2) { LoadError = TEXT("roster.ini needs at least two fighters"); return false; }
	return true;
}

void AFightingGameMode::BeginPlay()
{
	Super::BeginPlay();
	Save = UFightSave::LoadOrCreate();
	if (!LoadRoster()) UE_LOG(LogIronClash, Error, TEXT("%s"), *LoadError);

	UWorld* World = GetWorld();
	Camera = World->SpawnActor<AFightingCamera>(CameraClass);
	Fx = World->SpawnActor<AFightFx>(FxClass);
	for (TObjectPtr<AFighterActor>& Fighter : Fighters) Fighter = World->SpawnActor<AFighterActor>(FighterClass);
	if (APlayerController* Player = GetController(0)) Player->SetViewTarget(Camera);
	Audio->Start();
	ApplySettings();
	GoToMainMenu();
}

AFightPlayerController* AFightingGameMode::GetController(int32 Index) const
{
	return Cast<AFightPlayerController>(UGameplayStatics::GetPlayerController(this, Index));
}

void AFightingGameMode::ApplySettings()
{
	Audio->SetVolumes(Save->MusicVolume, Save->SfxVolume);
	Camera->bShakeEnabled = Save->bScreenShake;
	UGameMapsSettings::GetGameMapsSettings()->SetSkipAssigningGamepadToPlayer1(Save->bFirstPadIsPlayer2);
	for (int32 i = 0; i < 2; ++i)
	{
		if (AFightPlayerController* Player = GetController(i)) Player->ApplyBindings(*Save);
	}
	Save->Store();
}

void AFightingGameMode::EnsureSecondPlayer()
{
	if (GetController(1)) return;
	if (APlayerController* Second = UGameplayStatics::CreatePlayer(this, -1, true)) Second->SetViewTarget(Camera);
}

// ------------------------------------------------------------------ Flow

void AFightingGameMode::OpenScreen(EFightScreen InScreen)
{
	Screen = InScreen;
	ScreenTime = 0.f;
}

void AFightingGameMode::GoToMainMenu()
{
	bMatchActive = bPaused = false;
	Banners.Reset();
	Fx->Clear();
	ShowStage(FMath::RandHelper(fc::kNumStages));
	if (LoadError.IsEmpty())
	{
		const int32 First = FMath::RandHelper(Selectable.Num());
		ShowcaseFighters(Selectable[First], Selectable[(First + 1 + FMath::RandHelper(Selectable.Num() - 1)) % Selectable.Num()], false, false);
	}
	Audio->PlayMusic(fc::Track::Menu);
	Camera->Snap();
	OpenScreen(EFightScreen::MainMenu);
}

void AFightingGameMode::BeginSelection(EFightMode InMode)
{
	Mode = InMode;
	bMatchActive = bPaused = false;
	Banners.Reset();
	Fx->Clear();
	if (Mode == EFightMode::Versus) EnsureSecondPlayer();
	Audio->PlayMusic(fc::Track::Menu);
	Camera->Snap();
	OpenScreen(EFightScreen::CharacterSelect);
}

void AFightingGameMode::ShowStage(int32 Index)
{
	StageIndex = ((Index % fc::kNumStages) + fc::kNumStages) % fc::kNumStages;
	if (Stage && Stage->GetStageIndex() == StageIndex) { Stage->ResetProps(); return; }
	if (Stage) Stage->Destroy();
	Stage = GetWorld()->SpawnActor<AStageActor>(StageClass);
	Stage->Build(StageIndex);
}

void AFightingGameMode::ShowcaseFighters(int32 Fighter0, int32 Fighter1, bool bCelebrate0, bool bCelebrate1)
{
	const int32 Wanted[2] = { Fighter0, Fighter1 };
	for (int32 i = 0; i < 2; ++i)
	{
		Fighters[i]->SetActorHiddenInGame(Wanted[i] == INDEX_NONE);
		if (Wanted[i] == INDEX_NONE) { Shown[i] = INDEX_NONE; continue; }
		const bool bMirror = i == 1 && Fighter0 == Fighter1;
		const int32 Key = Wanted[i] + (bMirror ? 1000 : 0);
		if (Shown[i] == Key) continue;
		Shown[i] = Key;
		Fighters[i]->Build(Roster.fighters[Wanted[i]], bMirror);
	}
	bCelebrate[0] = bCelebrate0;
	bCelebrate[1] = bCelebrate1;
}

void AFightingGameMode::ConfirmSelection(int32 Fighter0, int32 Fighter1, int32 InStage)
{
	Chosen[0] = Fighter0;
	Chosen[1] = Fighter1;
	Dummy = EDummyMode::Stand;
	if (Mode == EFightMode::Arcade || Mode == EFightMode::Survival)
	{
		ArcadeOrder.Reset();
		for (const int32 Id : Selectable)
		{
			if (Id != Fighter0) ArcadeOrder.Add(Id);
		}
		for (int32 i = ArcadeOrder.Num() - 1; i > 0; --i) ArcadeOrder.Swap(i, FMath::RandRange(0, i));
		if (Mode == EFightMode::Arcade)
		{
			for (int32 i = 0; i < Roster.Count(); ++i)
			{
				if (Roster.fighters[i].boss) ArcadeOrder.Add(i);
			}
		}
		ArcadeIndex = SurvivalWins = 0;
		SurvivalHealth = 100;
		Chosen[1] = ArcadeOrder[0];
		InStage = FMath::RandHelper(fc::kNumStages);
	}
	ShowStage(InStage);
	StartMatch(Chosen[0], Chosen[1]);
}

void AFightingGameMode::NextFight()
{
	if (Mode == EFightMode::Arcade) ++ArcadeIndex;
	const int32 Pick = Mode == EFightMode::Arcade ? ArcadeIndex : SurvivalWins;
	Chosen[1] = ArcadeOrder[Pick % ArcadeOrder.Num()];
	ShowStage(StageIndex + 1);
	StartMatch(Chosen[0], Chosen[1]);
}

void AFightingGameMode::Rematch()
{
	if (Mode == EFightMode::Survival)
	{
		ConfirmSelection(Chosen[0], Chosen[1], StageIndex);
		return;
	}
	Stage->ResetProps();
	StartMatch(Chosen[0], Chosen[1]);
}

void AFightingGameMode::ResetTraining()
{
	StartMatch(Chosen[0], Chosen[1]);
}

fc::AiLevel AFightingGameMode::GetAiLevel() const
{
	int32 Level = Save->Difficulty;
	// Arcade and survival ramp up as the player progresses.
	if (Mode == EFightMode::Arcade) Level += ArcadeIndex >= ArcadeOrder.Num() - 1 ? 1 : ArcadeIndex < 2 ? -1 : 0;
	if (Mode == EFightMode::Survival) Level += SurvivalWins / 4 - 1;
	return static_cast<fc::AiLevel>(FMath::Clamp(Level, 0, fc::kNumAiLevels - 1));
}

bool AFightingGameMode::IsCpu(int32 Player) const
{
	return Player == 1 && Mode != EFightMode::Versus && (Mode != EFightMode::Training || Dummy == EDummyMode::Cpu);
}

void AFightingGameMode::StartMatch(int32 Fighter0, int32 Fighter1)
{
	Rules = fc::MatchRules();
	Rules.training = Mode == EFightMode::Training;
	Rules.skipIntro = Rules.training;
	if (Rules.training) Rules.roundSeconds = 0;
	if (Mode == EFightMode::Survival)
	{
		Rules.roundsToWin = 1;
		Rules.startHealthPct0 = SurvivalHealth;
	}
	const uint32 Seed = FPlatformTime::Cycles() | 1u;
	fc::StartMatch(Roster, Rules, Current, Fighter0, Fighter1, Seed);
	Previous = Current;
	fc::ResetAi(Ai[0], Seed ^ 0x9E3779B9u);
	fc::ResetAi(Ai[1], Seed ^ 0x7F4A7C15u);
	ShowcaseFighters(Fighter0, Fighter1, false, false);
	Banners.Reset();
	Fx->Clear();
	Accumulator = 0.0;
	bMatchActive = true;
	bPaused = false;
	for (int32 i = 0; i < 2; ++i)
	{
		if (AFightPlayerController* Player = GetController(i)) Player->ClearInput();
	}
	Camera->Snap();
	Audio->PlayMusic(Roster.fighters[Fighter1].boss ? fc::Track::Boss : fc::Track::Fight);
	if (Rules.training) OpenScreen(EFightScreen::Fight);
	else
	{
		OpenScreen(EFightScreen::Loading); // versus splash; the simulation starts when it ends
		Audio->PlayVoice(TEXT("get_ready"));
	}
}

void AFightingGameMode::SetPaused(bool bInPaused)
{
	bPaused = bInPaused;
	for (int32 i = 0; i < 2; ++i)
	{
		if (AFightPlayerController* Player = GetController(i)) Player->ClearInput();
	}
}

void AFightingGameMode::CycleDummy(int32 Direction)
{
	const int32 Count = static_cast<int32>(EDummyMode::Count);
	Dummy = static_cast<EDummyMode>((static_cast<int32>(Dummy) + Direction + Count) % Count);
}

void AFightingGameMode::FinishMatch()
{
	const bool bWon = Current.matchWinner == 0;
	if (Mode == EFightMode::Survival && bWon)
	{
		++SurvivalWins;
		// Limited recovery between fights: a quarter of the bar.
		SurvivalHealth = FMath::Clamp(Current.f[0].health * 100 / Roster.fighters[Chosen[0]].health + 25, 1, 100);
		if (SurvivalWins > Save->SurvivalRecord) Save->SurvivalRecord = SurvivalWins;
		Save->Store();
	}
	if (Mode == EFightMode::Arcade && bWon && ArcadeIndex >= ArcadeOrder.Num() - 1)
	{
		++Save->ArcadeClears;
		Save->Store();
	}
	Audio->PlayVoice(Current.matchWinner == 2 ? TEXT("draw") : bWon || Mode == EFightMode::Versus ? TEXT("victory") : TEXT("defeat"));
	Audio->PlayMusic(fc::Track::Menu);
	OpenScreen(EFightScreen::Results);
}

// ------------------------------------------------------------------ Simulation

uint32 AFightingGameMode::ConsumeMenu(int32 Player) const
{
	const AFightPlayerController* First = GetController(0);
	const AFightPlayerController* Second = GetController(1);
	const auto Take = [](const AFightPlayerController* From, int32 Slot) { return From ? const_cast<AFightPlayerController*>(From)->ConsumeMenuEdges(Slot) : 0u; };
	return Player == 0 ? Take(First, 0) : Take(First, 1) | Take(Second, 0);
}

fc::InputBits AFightingGameMode::GatherInput(int32 Player)
{
	if (IsCpu(Player)) return fc::ThinkAi(Roster, Current, Player, GetAiLevel(), Ai[Player]);
	AFightPlayerController* First = GetController(0);
	if (Player == 0) return First ? First->ConsumeFightInput(0) : 0;
	if (Mode == EFightMode::Versus)
	{
		AFightPlayerController* Second = GetController(1);
		return static_cast<fc::InputBits>((First ? First->ConsumeFightInput(1) : 0) | (Second ? Second->ConsumeFightInput(0) : 0));
	}
	switch (Dummy)
	{
	case EDummyMode::Crouch: return fc::kDown;
	case EDummyMode::Jump: return fc::kUp;
	case EDummyMode::Block:
	{
		// Blocks at the correct height for the attack on screen.
		const fc::FighterState& Attacker = Current.f[1 - Player];
		const fc::MoveDef* Move = Attacker.state == fc::St::Attack ? GetFighter(1 - Player).Move(Attacker.move) : nullptr;
		const bool bLow = Move && !Move->hits.empty() && Move->hits[0].level == fc::HitLevel::Low;
		return static_cast<fc::InputBits>(fc::kBlock | (bLow ? fc::kDown : 0));
	}
	default: return 0;
	}
}

void AFightingGameMode::StepSimulation()
{
	Previous = Current;
	const fc::InputBits Input0 = GatherInput(0), Input1 = GatherInput(1);
	fc::Step(Roster, Rules, Current, Input0, Input1);
	HandleEvents();

	if (Mode == EFightMode::Training)
	{
		// Frame advantage: who recovers first after contact.
		for (int32 i = 0; i < 2; ++i)
		{
			const bool bWasFree = fc::IsActionable(Previous.f[i]), bFree = fc::IsActionable(Current.f[i]);
			if (!bWasFree && bFree) FreeFrame[i] = Current.frame;
		}
		if (bMeasuring && fc::IsActionable(Current.f[0]) && fc::IsActionable(Current.f[1]))
		{
			LastAdvantage = FreeFrame[1] - FreeFrame[0];
			bMeasuring = false;
		}
	}
	if (Current.phase == fc::Phase::MatchOver && Previous.phase != fc::Phase::MatchOver) FinishMatch();
}

void AFightingGameMode::Banner(const FString& Text, const FLinearColor& Color, float Life, float Size, int32 Side)
{
	Banners.RemoveAll([Side](const FFightBanner& Other) { return Other.Side == Side; });
	FFightBanner& Item = Banners.AddDefaulted_GetRef();
	Item.Text = Text;
	Item.Color = Color;
	Item.Life = Life;
	Item.Size = Size;
	Item.Side = Side;
}

void AFightingGameMode::HandleEvents()
{
	using fc::Ev;
	using fc::Sfx;
	for (int32 i = 0; i < Current.numEvents; ++i)
	{
		const fc::Event& E = Current.events[i];
		const int32 Who = E.who;
		const FVector At = ToWorld(E.x, E.y, E.z);
		const fc::FighterState& Self = Current.f[Who];
		const FVector Direction(static_cast<double>(Self.faceX) / fc::kDirOne, static_cast<double>(Self.faceY) / fc::kDirOne, 0);
		// For Block-type events "who" is the defender, so the move belongs to the other fighter.
		const bool bDefenderEvent = E.type == Ev::Block || E.type == Ev::PerfectBlock || E.type == Ev::Armor;
		const fc::MoveDef* Move = GetFighter(bDefenderEvent ? 1 - Who : Who).Move(E.move);
		const fc::Fx Element = Move ? Move->fx : fc::Fx::None;
		const uint32 Color = AFightFx::ElementColor(Element);

		switch (E.type)
		{
		case Ev::MoveStart:
			if (Move && Move->kind == fc::MoveKind::Special) { Audio->PlaySfx(Sfx::Special); Fx->Burst(At + FVector(0, 0, 90), Color, 10, 160.f, 5.f, 0.4f, -200.f, true); }
			break;
		case Ev::Whoosh: Audio->PlaySfx(Sfx::Whoosh, E.value >= 60 ? 1.f : 0.6f); break;
		case Ev::Hit:
			Audio->PlaySfx(Sfx::HitLight);
			Fx->Impact(At, Direction, Element, false, false);
			Camera->Shake(0.14f);
			bMeasuring = true;
			break;
		case Ev::HeavyHit:
			Audio->PlaySfx(Sfx::HitHeavy);
			Fx->Impact(At, Direction, Element, true, false);
			Camera->Shake(0.5f);
			Stage->Cheer(0.35f);
			bMeasuring = true;
			break;
		case Ev::Block:
			Audio->PlaySfx(Sfx::Block);
			Fx->Impact(At, -Direction, Element, false, true);
			bMeasuring = true;
			break;
		case Ev::PerfectBlock:
			Audio->PlaySfx(Sfx::PerfectBlock);
			Fx->Impact(At, -Direction, Element, true, true);
			Banner(TEXT("PERFECT BLOCK"), Cyan, 0.8f, 0.8f, Who);
			break;
		case Ev::Counter: Audio->PlayVoice(TEXT("counter")); Banner(TEXT("COUNTER!"), Red, 0.9f, 1.f, Who); break;
		case Ev::Critical: Banner(TEXT("CRITICAL!"), Gold, 0.9f, 1.1f, Who); Fx->Burst(At, 0xFFC21A, 18, 700.f, 6.f, 0.5f, 500.f, true); Camera->Shake(0.2f); break;
		case Ev::Punish: Banner(TEXT("PUNISH"), Gold, 0.8f, 0.8f, Who); break;
		case Ev::Parry: Audio->PlaySfx(Sfx::Parry); Fx->Impact(At, Direction, Element, true, true); Banner(TEXT("PARRY!"), Cyan, 0.9f, 1.f, Who); break;
		case Ev::Armor: Audio->PlaySfx(Sfx::Block); Fx->Burst(At, 0xFFB02E, 12, 300.f, 6.f, 0.3f, 300.f, true); break;
		case Ev::ThrowConnect: Audio->PlaySfx(Sfx::Throw); break;
		case Ev::ThrowEscape: Audio->PlaySfx(Sfx::Block); Banner(TEXT("ESCAPE"), Cyan, 0.8f, 0.8f, Who); break;
		case Ev::Knockdown:
			Audio->PlaySfx(Sfx::Land);
			Fx->Burst(At + FVector(0, 0, 5), 0xB8AC98, 10, 190.f, 9.f, 0.5f, 60.f, false);
			Camera->Shake(0.22f);
			break;
		case Ev::Land: Audio->PlaySfx(Sfx::Land, 0.4f); break;
		case Ev::Dash: Audio->PlaySfx(Sfx::Whoosh, 0.5f); break;
		case Ev::WallHit:
			Audio->PlaySfx(Sfx::HitHeavy);
			Camera->Shake(0.6f);
			Banner(TEXT("WALL HIT"), Gold, 0.8f, 0.8f, 1 - Who);
			if (Stage->BreakPropsNear(At, FVector(At.X, At.Y, 0))) Audio->PlaySfx(Sfx::Smash);
			break;
		case Ev::Projectile: Audio->PlaySfx(Sfx::Projectile); Fx->Burst(At, Color, 10, 220.f, 5.f, 0.25f, 0.f, true); break;
		case Ev::ProjectileEnd: Fx->Burst(At, Color, 14, 320.f, 6.f, 0.3f, 0.f, true); break;
		case Ev::UltStart:
			Audio->PlaySfx(Sfx::UltStart);
			Audio->PlayVoice(TEXT("ultimate"));
			if (Move) Banner(FString(UTF8_TO_TCHAR(Move->name.c_str())).ToUpper(), UFightAssets::ToLinear(GetFighter(Who).glow), 1.3f, 1.5f);
			Fx->Burst(At + FVector(0, 0, 100), Color, 50, 420.f, 8.f, 0.9f, -150.f, true);
			Fx->Flash(At + FVector(0, 0, 110), Color, 40000.f, 0.8f);
			break;
		case Ev::RageStart: Audio->PlaySfx(Sfx::Rage); Banner(TEXT("RAGE MODE"), Red, 1.4f, 1.f, Who); Fx->Burst(At + FVector(0, 0, 90), 0xFF2020, 36, 380.f, 8.f, 0.7f, -200.f, true); break;
		case Ev::UltReady: Audio->PlaySfx(Sfx::PerfectBlock, 0.6f); Banner(TEXT("ULTIMATE READY"), Gold, 1.f, 0.8f, Who); break;
		case Ev::RoundCall:
			if (Mode == EFightMode::Training) break;
			if (E.value > 1) Stage->ResetProps();
			Audio->PlaySfx(Sfx::Gong);
			{
				const bool bFinal = Self.roundsWon == Rules.roundsToWin - 1 && Current.f[1 - Who].roundsWon == Rules.roundsToWin - 1 && Rules.roundsToWin > 1;
				Audio->PlayVoice(bFinal ? FString(TEXT("round_final")) : FString::Printf(TEXT("round_%d"), FMath::Clamp(E.value, 1, 3)));
				Banner(bFinal ? FString(TEXT("FINAL ROUND")) : FString::Printf(TEXT("ROUND %d"), E.value), White, 1.6f, 1.8f);
			}
			break;
		case Ev::Fight:
			if (Mode != EFightMode::Training) { Audio->PlayVoice(TEXT("fight")); Banner(TEXT("FIGHT!"), Red, 0.8f, 2.4f); }
			break;
		case Ev::KO: Audio->PlaySfx(Sfx::Ko); Audio->PlayVoice(TEXT("ko")); Banner(TEXT("K.O."), Red, 1.8f, 3.f); Camera->Shake(0.8f); Stage->Cheer(1.5f); break;
		case Ev::TimeUp: Audio->PlayVoice(TEXT("time_up")); Banner(TEXT("TIME UP"), Gold, 1.8f, 2.f); break;
		case Ev::Draw: Audio->PlayVoice(TEXT("draw")); Banner(TEXT("DRAW"), White, 1.8f, 2.4f); break;
		case Ev::Perfect: Banner(TEXT("PERFECT!"), Gold, 2.4f, 1.f, Who); break;
		case Ev::RoundWon:
			if (!Self.wasDamaged) Audio->PlayVoice(TEXT("perfect"));
			Banner(FString(UTF8_TO_TCHAR(GetFighter(Who).name.c_str())) + TEXT(" WINS"), Gold, 2.2f, 1.5f);
			Stage->Cheer(1.f);
			break;
		case Ev::NoEnergy: Banner(TEXT("NO ENERGY"), White, 0.5f, 0.6f, Who); break;
		default: break;
		}
		OnFightEvent.Broadcast(FName(EventName(E.type)), Who, E.value);
	}
}

// ------------------------------------------------------------------ Frame

void AFightingGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ScreenTime += DeltaSeconds;
	AFightHUD* Hud = GetController(0) ? Cast<AFightHUD>(GetController(0)->GetHUD()) : nullptr;
	if (Hud) Hud->TickMenus(DeltaSeconds);
	if (!LoadError.IsEmpty()) return;

	if (Screen == EFightScreen::Loading && ScreenTime > 2.4f)
	{
		OpenScreen(EFightScreen::Fight);
		Camera->Snap();
	}
	if (Screen == EFightScreen::Fight && !bPaused)
	{
		constexpr double StepTime = 1.0 / fc::kFps;
		Accumulator = FMath::Min(Accumulator + DeltaSeconds, StepTime * 5); // never spiral after a hitch
		while (Accumulator >= StepTime && Screen == EFightScreen::Fight)
		{
			Accumulator -= StepTime;
			StepSimulation();
		}
		for (FFightBanner& Item : Banners) Item.Age += DeltaSeconds;
		Banners.RemoveAll([](const FFightBanner& Item) { return Item.Age >= Item.Life; });
	}
	UpdateActors(bPaused ? 0.f : DeltaSeconds);
}

void AFightingGameMode::UpdateActors(float DeltaSeconds)
{
	if (bMatchActive)
	{
		const float Alpha = static_cast<float>(FMath::Clamp(Accumulator * fc::kFps, 0.0, 1.0));
		for (int32 i = 0; i < 2; ++i)
		{
			Fighters[i]->ApplyState(Previous.f[i], Current.f[i], Alpha, DeltaSeconds, Current.phase == fc::Phase::Intro, Current.hitstop);
			const fc::FighterState& State = Current.f[i];
			const fc::FighterDef& Def = Fighters[i]->GetDef();
			if (DeltaSeconds > 0.f)
			{
				const fc::MoveDef* Move = State.state == fc::St::Attack ? Def.Move(State.move) : nullptr;
				if (Move && !Move->hits.empty() && Move->projectileSpeed == 0 && State.moveFrame >= Move->hits.front().startup - 4 && State.moveFrame <= Move->hits.back().startup + Move->hits.back().active)
					Fx->Trail(Fighters[i]->GetStrikePoint(), Move->fx == fc::Fx::None ? 0xE8E8F0 : AFightFx::ElementColor(Move->fx), Move->kind == fc::MoveKind::Normal ? 6.f : 13.f);
				if (State.rageFrames > 0 && FMath::FRand() < DeltaSeconds * 40.f)
					Fx->Burst(Fighters[i]->GetActorLocation() + FVector(FMath::FRandRange(-26, 26), FMath::FRandRange(-26, 26), FMath::FRandRange(0, 120)), 0xFF2A1A, 1, 40.f, 7.f, 0.6f, -260.f, true);
			}
			const fc::ProjectileState& Shot = Current.proj[i];
			const fc::MoveDef* ShotMove = Def.Move(Shot.move);
			Fx->UpdateProjectile(i, Shot.alive, ToWorld(Shot.x, Shot.y, Shot.z), AFightFx::ElementColor(ShotMove ? ShotMove->fx : fc::Fx::None), FMath::Max(DeltaSeconds, 0.01f));
		}
		Camera->UpdateMatch(Current, Fighters[0]->GetActorLocation(), Fighters[1]->GetActorLocation(), DeltaSeconds);
		if (bShowBoxes) DrawBoxes();
	}
	else
	{
		const float Drift = FMath::Sin(GetWorld()->GetTimeSeconds() * 0.35f);
		const FVector Center(0, 0, 100);
		if (Screen == EFightScreen::CharacterSelect || Screen == EFightScreen::MoveList)
		{
			Fighters[0]->ApplyShowcase(FVector(-190, 0, 0), 60.f, DeltaSeconds, bCelebrate[0]);
			Fighters[1]->ApplyShowcase(FVector(190, 0, 0), 120.f, DeltaSeconds, bCelebrate[1]);
			Camera->UpdateMenu(Center + FVector(0, 0, -18), 620.f, 20.f, 90.f + 2.f * Drift, DeltaSeconds);
		}
		else if (Screen == EFightScreen::StageSelect)
		{
			Fighters[0]->ApplyShowcase(FVector(-110, 0, 0), 20.f, DeltaSeconds, false);
			Fighters[1]->ApplyShowcase(FVector(110, 0, 0), 160.f, DeltaSeconds, false);
			Camera->UpdateMenu(Center + FVector(0, 0, 60), 900.f, 90.f, 90.f + 14.f * Drift, DeltaSeconds);
		}
		else
		{
			// Main menu: both fighters square up on the right-hand side of the screen.
			Fighters[0]->ApplyShowcase(FVector(75, 40, 0), 25.f, DeltaSeconds, false);
			Fighters[1]->ApplyShowcase(FVector(270, -30, 0), 150.f, DeltaSeconds, false);
			Camera->UpdateMenu(FVector(20, 0, 112), 500.f, 14.f, 84.f + 5.f * Drift, DeltaSeconds);
		}
	}
	if (Stage) Stage->UpdateOcclusion(Camera->GetActorLocation(), Camera->GetFocus());
}

void AFightingGameMode::DrawBoxes() const
{
	const UWorld* World = GetWorld();
	const double Unit = fc::kUnit;
	for (int32 i = 0; i < 2; ++i)
	{
		const fc::FighterDef& Def = GetFighter(i);
		fc::HurtVolume Hurt[2];
		const int32 NumHurt = fc::GetHurtVolumes(Def, Current.f[i], Hurt);
		for (int32 k = 0; k < NumHurt; ++k)
			DrawDebugCylinder(World, FVector(Hurt[k].x, Hurt[k].y, Hurt[k].zLo) / Unit, FVector(Hurt[k].x, Hurt[k].y, Hurt[k].zHi) / Unit, static_cast<float>(Hurt[k].radius / Unit), 16, k == 0 ? FColor::Green : FColor::Yellow, false, 0.f, 0, 1.2f);
		fc::HitVolume Hit[8];
		const int32 NumHit = fc::GetHitVolumes(Def, Current.f[i], Hit);
		for (int32 k = 0; k < NumHit; ++k)
		{
			const FVector Face(Hit[k].faceX / static_cast<double>(fc::kDirOne), Hit[k].faceY / static_cast<double>(fc::kDirOne), 0);
			const FVector Middle = FVector(Hit[k].x, Hit[k].y, (Hit[k].zLo + Hit[k].zHi) * 0.5) / Unit + Face * (Hit[k].reach / Unit * 0.5);
			DrawDebugBox(World, Middle, FVector(Hit[k].reach, Hit[k].halfWidth * 2.0, Hit[k].zHi - Hit[k].zLo) / (2.0 * Unit), Face.ToOrientationQuat(), FColor::Red, false, 0.f, 0, 2.f);
		}
	}
}

// ------------------------------------------------------------------ Blueprint surface

float AFightingGameMode::GetHealthPercent(int32 Player) const { return bMatchActive ? static_cast<float>(Current.f[Player & 1].health) / GetFighter(Player & 1).health : 1.f; }
float AFightingGameMode::GetEnergyPercent(int32 Player) const { return static_cast<float>(Current.f[Player & 1].energy) / fc::kMeterMax; }
float AFightingGameMode::GetUltimatePercent(int32 Player) const { return static_cast<float>(Current.f[Player & 1].ult) / fc::kMeterMax; }
int32 AFightingGameMode::GetComboHits(int32 Player) const { return Current.f[Player & 1].comboShow > 0 ? Current.f[Player & 1].lastComboHits : 0; }
int32 AFightingGameMode::GetComboDamage(int32 Player) const { return Current.f[Player & 1].comboShow > 0 ? Current.f[Player & 1].lastComboDamage : 0; }
int32 AFightingGameMode::GetRoundsWon(int32 Player) const { return Current.f[Player & 1].roundsWon; }
int32 AFightingGameMode::GetSecondsLeft() const { return FMath::DivideAndRoundUp(FMath::Max(0, Current.timer), fc::kFps); }
bool AFightingGameMode::IsRaging(int32 Player) const { return Current.f[Player & 1].rageFrames > 0; }
FText AFightingGameMode::GetFighterName(int32 Player) const { return bMatchActive ? FText::FromString(UTF8_TO_TCHAR(GetFighter(Player & 1).name.c_str())) : FText::GetEmpty(); }
