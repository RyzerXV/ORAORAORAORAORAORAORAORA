#include "FightAI.h"

namespace fc
{
namespace
{
constexpr InputBits kF = kRight;
constexpr InputBits kB = kLeft;

//                                 react blk read pun cmb air tec spc evd agg adp think
constexpr AiTuning kTuning[kNumAiLevels] = {
	{ 36, 15, 50, 8, 10, 5, 5, 8, 5, 30, 0, 34 },
	{ 27, 35, 65, 25, 35, 20, 20, 15, 8, 45, 20, 26 },
	{ 19, 58, 80, 50, 60, 45, 45, 22, 14, 58, 50, 18 },
	{ 13, 78, 90, 78, 85, 72, 70, 28, 20, 68, 80, 12 },
	{ 8, 92, 97, 95, 97, 92, 88, 32, 25, 76, 100, 8 } };

int Rand(AiState& ai, int n)
{
	ai.rng ^= ai.rng << 13;
	ai.rng ^= ai.rng >> 17;
	ai.rng ^= ai.rng << 5;
	return n > 0 ? static_cast<int>(ai.rng % static_cast<uint32_t>(n)) : 0;
}
bool Chance(AiState& ai, int percent) { return Rand(ai, 100) < percent; }

void ClearPlan(AiState& ai) { ai.planLen = ai.planPos = ai.planFrame = 0; }
void Push(AiState& ai, int input, int frames)
{
	if (ai.planLen >= AiState::kPlanMax || frames <= 0) return;
	ai.plan[ai.planLen].input = static_cast<InputBits>(input);
	ai.plan[ai.planLen].frames = static_cast<int16_t>(frames);
	++ai.planLen;
}

bool HasThrow(const MoveDef& m) { return !m.hits.empty() && m.hits[0].level == HitLevel::Throw; }

int LastActive(const MoveDef& m)
{
	int last = 0;
	for (const HitDef& h : m.hits) last = h.startup + h.active - 1 > last ? h.startup + h.active - 1 : last;
	return last;
}

// Distance (cm between centres) at which the move connects, including its forward travel.
int EffectiveReach(const MoveDef& m, const FighterDef& opponent)
{
	if (m.hits.empty()) return 0;
	if (m.projectileSpeed > 0) return m.projectileSpeed * m.projectileLife / kFps;
	const HitDef& h = m.hits[0];
	int travel = 0;
	if (m.moveTo > 0 && m.moveFrom <= h.startup)
	{
		const int until = m.moveTo < h.startup ? m.moveTo : h.startup;
		travel = m.moveSpeed * (until - m.moveFrom + 1) / kFps;
	}
	return h.reach + opponent.radius + travel;
}

// Turns a move's command into the controller input a player would perform.
void PlanMove(AiState& ai, const MoveDef& m)
{
	ClearPlan(ai);
	const MoveCommand& c = m.commands.front();
	const int crouch = m.stance == Stance::Crouch ? kDown : 0;
	Push(ai, crouch, 1); // guarantees a fresh button edge
	switch (c.motion)
	{
	case Motion::None: Push(ai, crouch | c.button, 2); break;
	case Motion::Fwd: Push(ai, kF | c.button, 2); break;
	case Motion::Back: Push(ai, kB | c.button, 2); break;
	case Motion::Down: Push(ai, kDown | c.button, 2); break;
	case Motion::Up: Push(ai, kUp | c.button, 2); break;
	case Motion::FF: Push(ai, kF | kDash, 2); Push(ai, kF, 4); Push(ai, kF | c.button, 2); break;
	case Motion::BB: Push(ai, kB, 2); Push(ai, 0, 2); Push(ai, kB | c.button, 2); break;
	case Motion::QCF: Push(ai, kDown, 2); Push(ai, kF, 1); Push(ai, kF | c.button, 2); break;
	case Motion::QCB: Push(ai, kDown, 2); Push(ai, kB, 1); Push(ai, kB | c.button, 2); break;
	}
}

struct Situation
{
	const FighterDef& def;
	const FighterDef& oppDef;
	const FighterState& self;
	const AiSnapshot& seen;
	const AiTuning& tune;
	int dist;
};

bool Usable(const MoveDef& m, const FighterState& f)
{
	return !m.commands.empty() && !m.hits.empty() && f.energy >= m.cost && (m.kind != MoveKind::Ultimate || f.ult >= kMeterMax)
		&& (m.stance == Stance::Stand || m.stance == Stance::Crouch);
}

// Weighted random choice of an attack that reaches, biased by what the opponent tends to do.
int ChooseAttack(AiState& ai, const Situation& q, bool punish, int punishFrames)
{
	int weights[96] = {};
	int total = 0;
	const int highBias = q.tune.adapt * ai.seenBlockHigh / 100;  // blocks standing: go low or throw
	const int lowBias = q.tune.adapt * ai.seenBlockLow / 100;    // blocks crouching: go mid
	const int n = static_cast<int>(q.def.moves.size()) < 96 ? static_cast<int>(q.def.moves.size()) : 96;
	for (int i = 0; i < n; ++i)
	{
		const MoveDef& m = q.def.moves[static_cast<size_t>(i)];
		if (!Usable(m, q.self)) continue;
		const HitDef& h = m.hits[0];
		if (q.dist > EffectiveReach(m, q.oppDef) - 6) continue;
		if (m.projectileSpeed > 0 && q.dist < 180 && !punish) continue;
		int w;
		if (punish)
		{
			if (h.level == HitLevel::High && q.seen.crouching) continue;
			int dash = m.commands.front().motion == Motion::FF ? 7 : 3;
			if (h.startup + dash > punishFrames) continue;
			w = h.damage + (m.cancelTo > 0 ? 60 : 0) + (m.kind == MoveKind::Ultimate ? 600 : 0);
		}
		else
		{
			w = 300 / (h.startup + 4);
			if (m.kind == MoveKind::Special) w = w * q.tune.special / 12;
			if (m.kind == MoveKind::Ultimate) w = q.tune.punish > 60 ? 1 : 12; // strong AIs save it for confirms
			if (h.level == HitLevel::Low) w = w * (10 + highBias) / 10;
			if (h.level == HitLevel::Throw) w = w * (8 + highBias + lowBias) / 10;
			if (h.level == HitLevel::Mid) w = w * (10 + lowBias) / 10;
			if (h.level == HitLevel::High && lowBias > 8) w /= 2;
		}
		weights[i] = w > 1 ? w : 1;
		total += weights[i];
	}
	if (total <= 0) return kNoMove;
	int r = Rand(ai, total);
	for (int i = 0; i < n; ++i)
	{
		r -= weights[i];
		if (r < 0) return i;
	}
	return kNoMove;
}

void Observe(AiState& ai, const MatchState& s, int me, const FighterDef& oppDef)
{
	const FighterState& o = s.f[1 - me];
	AiSnapshot& snap = ai.memory[ai.memoryPos];
	snap.state = o.state;
	snap.move = o.move;
	snap.moveFrame = o.moveFrame;
	snap.moveStamp = o.moveStamp;
	snap.stateFrame = o.stateFrame;
	snap.dist = Distance(s);
	snap.blocking = o.blocking;
	snap.crouching = o.crouching;
	snap.projectile = s.proj[1 - me].alive;

	const auto bump = [&](int32_t& counter)
	{
		for (int32_t* c : { &ai.seenLow, &ai.seenMid, &ai.seenThrow, &ai.seenJump, &ai.seenBlockHigh, &ai.seenBlockLow }) *c = *c * 9 / 10;
		counter += 4;
	};
	if (o.state == St::Attack && o.moveStamp != ai.lastCountedStamp)
	{
		ai.lastCountedStamp = o.moveStamp;
		const MoveDef* m = oppDef.Move(o.move);
		if (m && !m->hits.empty())
		{
			if (m->hits[0].level == HitLevel::Low) bump(ai.seenLow);
			else if (m->hits[0].level == HitLevel::Throw) bump(ai.seenThrow);
			else bump(ai.seenMid);
		}
	}
	if (o.state == St::JumpSquat && o.stateFrame == 1) bump(ai.seenJump);
	if (o.state == St::BlockStun && o.stateFrame == 1) bump(o.crouching ? ai.seenBlockLow : ai.seenBlockHigh);
}

InputBits Relative(AiState& ai, const Roster& roster, const MatchState& s, int me, const AiTuning& t)
{
	const FighterDef& def = roster.fighters[static_cast<size_t>(s.def[me])];
	const FighterDef& oppDef = roster.fighters[static_cast<size_t>(s.def[1 - me])];
	const FighterState& f = s.f[me];

	Observe(ai, s, me, oppDef);
	const AiSnapshot& seen = ai.memory[(ai.memoryPos + AiState::kMemory - t.reaction) % AiState::kMemory];
	ai.memoryPos = (ai.memoryPos + 1) % AiState::kMemory;
	if (s.phase != Phase::Fight || s.freeze > 0 || s.hitstop > 0) return 0;

	const Situation q{ def, oppDef, f, seen, t, Distance(s) };
	if (ai.guardFrames > 0) --ai.guardFrames;

	// --- Being thrown
	if (f.state == St::Thrown)
	{
		if (ai.techDecision < 0) ai.techDecision = Chance(ai, t.techThrow) ? 1 : 0;
		const int when = 2 + t.reaction / 2;
		return ai.techDecision == 1 && f.stateFrame == when ? static_cast<InputBits>(kGrab) : static_cast<InputBits>(0);
	}
	ai.techDecision = -1;

	if (f.state == St::HitStun || f.state == St::Launched || f.state == St::Knockdown || f.state == St::GetUp)
	{
		ClearPlan(ai);
		// Block on wake-up / after hitstun if the opponent is close.
		if (ai.guardFrames <= 0 && Chance(ai, t.block / 6)) { ai.guardFrames = 14; ai.guardLow = Chance(ai, 30 + t.adapt * ai.seenLow / 100); }
		return static_cast<InputBits>(ai.guardFrames > 0 ? kBlock | (ai.guardLow ? kDown : 0) : 0);
	}

	// --- Combo continuation: decide once per own move
	if (f.state == St::Attack)
	{
		const MoveDef* m = def.Move(f.move);
		if (m && f.contactHit && ai.comboStamp != f.moveStamp)
		{
			ai.comboStamp = f.moveStamp;
			ai.comboPress = 0;
			ClearPlan(ai);
			if (m->cancelTo > 0 && Chance(ai, t.combo))
			{
				const bool fullUlt = f.ult >= kMeterMax && f.comboHits >= 2;
				if (fullUlt && Chance(ai, 70)) ai.comboPress = kUlt;
				else if (!m->chains.empty() && Chance(ai, m->kind == MoveKind::Normal && f.energy >= 200 ? 65 : 100))
					ai.comboPress = m->chains[static_cast<size_t>(Rand(ai, static_cast<int>(m->chains.size())))].button;
				else if (m->kind == MoveKind::Normal) ai.comboPress = kSpecial;
			}
		}
		if (m && ai.comboStamp == f.moveStamp && ai.comboPress && f.moveFrame >= m->cancelFrom && f.moveFrame <= m->cancelTo && (f.moveFrame & 1))
			return ai.comboPress;
		if (ai.planPos >= ai.planLen) return 0;
	}

	// --- Running plan (motions, dashes, walking)
	if (ai.planPos < ai.planLen)
	{
		const AiPlanStep& st = ai.plan[ai.planPos];
		if (++ai.planFrame >= st.frames) { ai.planFrame = 0; ++ai.planPos; }
		return st.input;
	}
	if (f.state == St::Attack) return 0;

	// --- React to a seen attack
	const MoveDef* seenMove = seen.state == St::Attack ? oppDef.Move(seen.move) : nullptr;
	if (seenMove && !seenMove->hits.empty() && ai.judgedStamp != seen.moveStamp && seen.moveFrame <= LastActive(*seenMove)
		&& (q.dist < EffectiveReach(*seenMove, def) + 50))
	{
		ai.judgedStamp = seen.moveStamp;
		if (Chance(ai, t.block))
		{
			const int remaining = LastActive(*seenMove) - seen.moveFrame + 4;
			const HitDef& h = seenMove->hits[0];
			if (HasThrow(*seenMove))
			{
				ClearPlan(ai);
				if (Chance(ai, 50)) Push(ai, kUp, 3);
				else { Push(ai, kB | kDash, 2); Push(ai, 0, 8); }
				return 0;
			}
			if (Chance(ai, t.evade))
			{
				// Prefer a real parry if this fighter has one.
				for (const MoveDef& pm : def.moves)
				{
					if (pm.parryTo > 0 && !pm.commands.empty() && f.energy >= pm.cost && Chance(ai, 60)) { PlanMove(ai, pm); return 0; }
				}
				if (h.startup - seen.moveFrame > 6)
				{
					ClearPlan(ai);
					Push(ai, Chance(ai, 50) ? kSideIn : kSideOut, 2);
					Push(ai, 0, 8);
					return 0;
				}
			}
			ai.guardLow = h.level == HitLevel::Low;
			if (!Chance(ai, t.guardRead)) ai.guardLow = !ai.guardLow;
			ai.guardFrames = remaining + (seenMove->projectileSpeed > 0 ? 30 : 0);
		}
	}
	else if (seen.projectile && ai.guardFrames <= 0 && Chance(ai, t.block / 8)) { ai.guardFrames = 16; ai.guardLow = false; }

	// --- Punish recovery
	if (seenMove && !seenMove->hits.empty() && ai.punishedStamp != seen.moveStamp)
	{
		const int now = seen.moveFrame + t.reaction; // the AI knows frame data, like an experienced player
		const int left = seenMove->total - now;
		if (now > LastActive(*seenMove) && left > 6 && IsActionable(f))
		{
			ai.punishedStamp = seen.moveStamp;
			if (Chance(ai, t.punish))
			{
				const int m = ChooseAttack(ai, q, true, left);
				if (m != kNoMove) { ai.guardFrames = 0; PlanMove(ai, def.moves[static_cast<size_t>(m)]); return 0; }
			}
		}
	}

	// --- Guard counter while blocking
	if (f.state == St::BlockStun)
	{
		if (f.stateFrame == 3 && Chance(ai, t.punish / 6))
		{
			for (const MoveDef& m : def.moves)
			{
				if (m.stance == Stance::GuardCancel && f.energy >= m.cost) { PlanMove(ai, m); return 0; }
			}
		}
		return static_cast<InputBits>(kBlock | (ai.guardLow ? kDown : 0));
	}
	if (ai.guardFrames > 0) return static_cast<InputBits>(kBlock | (ai.guardLow ? kDown : 0));

	// --- Anti-air
	if (seen.state == St::Air && s.f[1 - me].z > 0)
	{
		if (!ai.airJudged && q.dist < 170)
		{
			ai.airJudged = true;
			if (Chance(ai, t.antiAir + t.adapt * ai.seenJump / 100))
			{
				const int up = def.FindMove("chp");
				if (up != kNoMove && Chance(ai, 65)) { PlanMove(ai, def.moves[static_cast<size_t>(up)]); return 0; }
				ai.guardFrames = 20;
				ai.guardLow = false;
			}
		}
	}
	else ai.airJudged = false;

	// Air attack while jumping in
	if (f.state == St::Air)
	{
		if (!f.airUsed && f.vz < 0 && q.dist < 130 && Chance(ai, 15 + t.combo / 4)) return Chance(ai, 50) ? kHP : kHK;
		return 0;
	}
	if (!IsActionable(f)) return 0;

	// --- Neutral game
	if (--ai.cooldown > 0) return 0;
	ai.cooldown = t.thinkInterval / 2 + Rand(ai, t.thinkInterval);
	ClearPlan(ai);

	const bool oppDown = seen.state == St::Knockdown || seen.state == St::GetUp;
	const int behind = f.health * 100 / def.health - s.f[1 - me].health * 100 / oppDef.health;
	int aggression = t.aggression + (f.rageFrames > 0 ? 15 : 0) + (behind < -20 ? 8 : 0);
	if (oppDown) aggression /= 2;

	if (Chance(ai, aggression) && !oppDown)
	{
		const int m = ChooseAttack(ai, q, false, 0);
		if (m != kNoMove && (q.dist < 230 || Chance(ai, 40)))
		{
			PlanMove(ai, def.moves[static_cast<size_t>(m)]);
			return 0;
		}
	}
	if (q.dist > 260)
	{
		if (Chance(ai, 45)) { Push(ai, kF | kDash, 2); Push(ai, kF, 12); }
		else if (Chance(ai, 12)) { Push(ai, kUp | kF, 6); }
		else Push(ai, kF, 12 + Rand(ai, 16));
	}
	else if (q.dist > 130)
	{
		const int r = Rand(ai, 100);
		if (r < 50) Push(ai, kF, 6 + Rand(ai, 12));
		else if (r < 62) Push(ai, kB, 8 + Rand(ai, 10));
		else if (r < 72) Push(ai, Chance(ai, 50) ? kSideIn : kSideOut, 2);
		else if (r < 78) Push(ai, kUp | kF, 6);
		else if (Chance(ai, t.block)) { ai.guardFrames = 8 + Rand(ai, 10); ai.guardLow = Chance(ai, 25 + t.adapt * ai.seenLow / 60); }
	}
	else
	{
		if (Chance(ai, t.block / 2)) { ai.guardFrames = 10 + Rand(ai, 12); ai.guardLow = Chance(ai, 25 + t.adapt * ai.seenLow / 60); }
		else if (Chance(ai, 25)) { Push(ai, kB | kDash, 2); }
	}
	return 0;
}
}

const AiTuning& GetAiTuning(AiLevel level) { return kTuning[static_cast<int>(level) % kNumAiLevels]; }

void ResetAi(AiState& ai, uint32_t seed)
{
	ai = AiState();
	ai.rng = seed ? seed : 7u;
}

InputBits ThinkAi(const Roster& roster, const MatchState& s, int me, AiLevel level, AiState& ai)
{
	return ToRelative(Relative(ai, roster, s, me, GetAiTuning(level)), s.f[me].onLeft);
}
}
