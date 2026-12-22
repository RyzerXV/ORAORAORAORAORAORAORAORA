// Deterministic 60 Hz fight simulation. MatchState is a flat value type: copy it
// to save, assign it to load, call Step() again to resimulate (rollback).
#pragma once
#include "FightTypes.h"

namespace fc
{
void StartMatch(const Roster& roster, const MatchRules& rules, MatchState& s, int def0, int def1, uint32_t seed);
void ResetRound(const Roster& roster, const MatchRules& rules, MatchState& s);
void Step(const Roster& roster, const MatchRules& rules, MatchState& s, InputBits p0, InputBits p1);

// Read-only queries shared by the simulation, the AI, debug drawing and tests.
int GetHurtVolumes(const FighterDef& def, const FighterState& f, HurtVolume out[2]);
int GetHitVolumes(const FighterDef& def, const FighterState& f, HitVolume out[8]);
bool Overlaps(const HitVolume& hit, const HurtVolume& hurt);
int32_t Distance(const MatchState& s);              // cm between the fighters
bool IsActionable(const FighterState& f);
bool IsInHitReaction(const FighterState& f);
InputBits ToRelative(InputBits raw, bool onLeft);   // kRight = forward, kLeft = back
uint32_t Checksum(const MatchState& s);
int32_t ISqrt(int64_t v);
}
