// AI opponent. Produces controller input only: it plays by exactly the same rules
// as a human. Difficulty changes perception delay and decision quality, never
// health or damage.
#pragma once
#include "FightSim.h"

namespace fc
{
enum class AiLevel : uint8_t { Beginner, Easy, Normal, Hard, Nightmare };
constexpr int kNumAiLevels = 5;

struct AiTuning
{
	int reaction;     // frames between something happening and the AI seeing it
	int block;        // % chance to answer a seen attack defensively
	int guardRead;    // % chance to pick the right block height
	int punish;       // % chance to punish a whiffed / blocked move
	int combo;        // % chance to continue after each confirmed hit
	int antiAir;
	int techThrow;
	int special;      // % share of specials in neutral
	int evade;        // % of defensive answers that are sidesteps / parries
	int aggression;   // % chance to act per decision
	int adapt;        // how strongly player habits shift decisions, 0-100
	int thinkInterval;
};
const AiTuning& GetAiTuning(AiLevel level);

struct AiSnapshot
{
	St state = St::Idle;
	int16_t move = kNoMove;
	int32_t moveFrame = 0, moveStamp = 0, stateFrame = 0;
	int32_t dist = 300;
	bool blocking = false, crouching = false, projectile = false;
};

struct AiPlanStep { InputBits input = 0; int16_t frames = 0; };

struct AiState
{
	static constexpr int kMemory = 48;
	static constexpr int kPlanMax = 8;
	uint32_t rng = 1;
	AiSnapshot memory[kMemory];
	int32_t memoryPos = 0;
	AiPlanStep plan[kPlanMax];
	int32_t planLen = 0, planPos = 0, planFrame = 0;
	int32_t cooldown = 0;
	int32_t judgedStamp = -1;       // opponent move already reacted to
	int32_t punishedStamp = -1;
	int32_t comboStamp = -1;        // own move for which the follow-up was decided
	InputBits comboPress = 0;
	int32_t guardFrames = 0;
	bool guardLow = false;
	int32_t techDecision = -1;      // -1 undecided, 0 no, 1 yes
	bool airJudged = false;
	// Habits of the opponent; exponentially decayed counters.
	int32_t seenLow = 0, seenMid = 0, seenThrow = 0, seenJump = 0, seenBlockHigh = 0, seenBlockLow = 0;
	int32_t lastCountedStamp = -1;
};

void ResetAi(AiState& ai, uint32_t seed);
InputBits ThinkAi(const Roster& roster, const MatchState& s, int me, AiLevel level, AiState& ai);
}
