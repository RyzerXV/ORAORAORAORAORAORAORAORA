#include "FightSim.h"

namespace fc
{
namespace
{
constexpr int kBufferFrames = 6;
constexpr int kNoPress = 1000;
constexpr int kGravity = 47;              // units per frame^2 (about 1700 cm/s^2)
constexpr int kCrouchHeight = 115;        // cm
constexpr int kMaxJuggle = 6;
constexpr int kPerfectBlockWindow = 6;
constexpr int kRageDuration = 600;
constexpr int kThrowImpactFrame = 30;
constexpr int kThrowImpactGap = 20;
constexpr int kComboScale[] = { 100, 100, 90, 80, 70, 60, 50, 42, 35, 30 };

constexpr InputBits kFwdBit = kRight;
constexpr InputBits kBackBit = kLeft;

int32_t Vel(int cmPerSecond) { return cmPerSecond * kUnit / kFps; }
int32_t Abs(int32_t v) { return v < 0 ? -v : v; }
int32_t Min(int32_t a, int32_t b) { return a < b ? a : b; }
int32_t Max(int32_t a, int32_t b) { return a > b ? a : b; }
int32_t Clamp(int32_t v, int32_t lo, int32_t hi) { return Max(lo, Min(v, hi)); }
uint16_t MotionBit(Motion m) { return static_cast<uint16_t>(1u << static_cast<unsigned>(m)); }

int ButtonIndex(InputBits b)
{
	int i = 0;
	while (b > 1) { b = static_cast<InputBits>(b >> 1); ++i; }
	return i;
}

struct Ctx
{
	const Roster& roster;
	const MatchRules& rules;
	MatchState& s;
	const FighterDef& Def(int i) const { return roster.fighters[static_cast<size_t>(s.def[i])]; }
	const MoveDef* CurMove(int i) const { return s.f[i].state == St::Attack || s.f[i].state == St::Throwing ? Def(i).Move(s.f[i].move) : nullptr; }
};

void Emit(MatchState& s, Ev type, int who, int32_t value, int32_t x, int32_t y, int32_t z, int move = kNoMove)
{
	if (s.numEvents >= kMaxEvents) return;
	Event& e = s.events[s.numEvents++];
	e.type = type;
	e.who = static_cast<int8_t>(who);
	e.value = value;
	e.move = static_cast<int16_t>(move);
	e.x = x; e.y = y; e.z = z;
}

void EmitAt(MatchState& s, Ev type, int who, int32_t value = 0)
{
	const FighterState& f = s.f[who];
	Emit(s, type, who, value, f.x, f.y, f.z, f.move);
}

int Roll100(MatchState& s)
{
	s.rng ^= s.rng << 13;
	s.rng ^= s.rng >> 17;
	s.rng ^= s.rng << 5;
	return static_cast<int>(s.rng % 100u);
}

void SetState(FighterState& f, St st)
{
	f.state = st;
	f.stateFrame = 0;
	if (st != St::Attack && st != St::Throwing) { f.move = kNoMove; f.moveFrame = 0; }
}

bool Grounded(const FighterState& f) { return f.z <= 0 && f.vz <= 0; }

// ------------------------------------------------------------ Input
uint16_t EvaluateMotions(const FighterState& f)
{
	const auto at = [&](int age) { return f.history[(f.histPos + kInputHistory - age) % kInputHistory]; };
	uint16_t mask = MotionBit(Motion::None);
	const uint16_t now = at(0);
	if (now & kFwdBit) mask |= MotionBit(Motion::Fwd);
	if (now & kBackBit) mask |= MotionBit(Motion::Back);
	if (now & kDown) mask |= MotionBit(Motion::Down);
	if (now & kUp) mask |= MotionBit(Motion::Up);

	int fwdTaps = 0, backTaps = 0;
	for (int a = 18; a >= 0; --a)
	{
		if ((at(a) & kFwdBit) && !(at(a + 1) & kFwdBit)) ++fwdTaps;
		if ((at(a) & kBackBit) && !(at(a + 1) & kBackBit)) ++backTaps;
	}
	if (fwdTaps >= 2) mask |= MotionBit(Motion::FF);
	if (backTaps >= 2) mask |= MotionBit(Motion::BB);

	int downAge = -1;
	for (int a = 20; a >= 0; --a)
	{
		const uint16_t h = at(a);
		if (h & kDown) downAge = a;
		else if (downAge >= 0 && a <= 10 && downAge - a <= 10)
		{
			if (h & kFwdBit) mask |= MotionBit(Motion::QCF);
			if (h & kBackBit) mask |= MotionBit(Motion::QCB);
		}
	}
	return mask;
}

void RecordInput(FighterState& f, InputBits raw, bool frozen)
{
	const uint16_t prev = f.history[f.histPos];
	const uint16_t rel = ToRelative(raw, f.onLeft);
	f.histPos = static_cast<uint8_t>((f.histPos + 1) % kInputHistory);
	f.history[f.histPos] = rel;
	const uint16_t pressed = static_cast<uint16_t>(rel & ~prev);
	uint16_t motions = 0;
	if (pressed) motions = EvaluateMotions(f);
	for (int b = 0; b < kNumButtons; ++b)
	{
		if (pressed & (1 << b)) { f.pressAge[b] = 0; f.pressMotions[b] = motions; }
		else if (!frozen && f.pressAge[b] < kNoPress) ++f.pressAge[b];
	}
	// SPECIAL + HP together is the ultimate shortcut.
	const int sp = ButtonIndex(kSpecial), hp = ButtonIndex(kHP);
	if ((pressed & (kSpecial | kHP)) && f.pressAge[sp] <= 4 && f.pressAge[hp] <= 4)
	{
		f.pressAge[ButtonIndex(kUlt)] = 0;
		f.pressMotions[ButtonIndex(kUlt)] = motions;
	}
	f.blockHeld = (rel & kBlock) ? f.blockHeld + (frozen ? 0 : 1) : 0;
}

bool Buffered(const FighterState& f, InputBits b) { return f.pressAge[ButtonIndex(b)] <= kBufferFrames; }
void Consume(FighterState& f, InputBits b) { f.pressAge[ButtonIndex(b)] = kNoPress; }
void ConsumeAttacks(FighterState& f)
{
	for (InputBits b : { kLP, kHP, kLK, kHK, kSpecial, kUlt, kGrab }) Consume(f, static_cast<InputBits>(b));
}
uint16_t Held(const FighterState& f) { return f.history[f.histPos]; }

// ------------------------------------------------------------ Moves
void StartMove(Ctx& c, int i, int moveIndex)
{
	FighterState& f = c.s.f[i];
	const MoveDef* m = c.Def(i).Move(moveIndex);
	if (!m) return;
	if (!c.rules.training) f.energy -= m->cost;
	if (m->kind == MoveKind::Ultimate) f.ult = c.rules.training ? kMeterMax : 0;
	SetState(f, St::Attack);
	f.move = static_cast<int16_t>(moveIndex);
	f.moveFrame = 0;
	f.hitMask = 0;
	f.contact = f.contactHit = false;
	f.armorUsed = false;
	f.blocking = false;
	f.crouching = m->stance == Stance::Crouch;
	++f.moveStamp;
	if (Grounded(f)) { f.vx = f.vy = 0; }
	else f.airUsed = true;
	ConsumeAttacks(f);
	EmitAt(c.s, Ev::MoveStart, i);
	if (m->cinematic > 0)
	{
		c.s.freeze = m->cinematic;
		c.s.freezeOwner = i;
		EmitAt(c.s, Ev::UltStart, i);
	}
}

int MotionWeight(Motion m)
{
	switch (m)
	{
	case Motion::None: return 0;
	case Motion::FF: case Motion::BB: return 40;
	case Motion::QCF: case Motion::QCB: return 50;
	default: return 20;
	}
}

// Picks the most specific move whose command is sitting in the input buffer.
int FindBufferedMove(const Ctx& c, int i, bool specialsOnly)
{
	const FighterState& f = c.s.f[i];
	const FighterDef& d = c.Def(i);
	const bool air = !Grounded(f);
	const bool crouch = !air && (Held(f) & kDown);
	int best = kNoMove, bestScore = -1;
	for (size_t mi = 0; mi < d.moves.size(); ++mi)
	{
		const MoveDef& m = d.moves[mi];
		if (m.commands.empty() || (f.energy < m.cost && !c.rules.training)) continue;
		if (m.kind == MoveKind::Ultimate && f.ult < kMeterMax && !c.rules.training) continue;
		const bool isSpecial = m.kind == MoveKind::Special || m.kind == MoveKind::Ultimate;
		if (specialsOnly && !isSpecial) continue;
		if (m.stance == Stance::None) continue;
		if ((m.stance == Stance::GuardCancel) != (f.state == St::BlockStun)) continue;
		if ((m.stance == Stance::Air) != air) continue;
		if (m.stance == Stance::Crouch && !crouch) continue;
		if (m.stance == Stance::Stand && crouch && m.kind == MoveKind::Normal) continue;
		for (const MoveCommand& cmd : m.commands)
		{
			if (!Buffered(f, cmd.button)) continue;
			const bool dashing = f.state == St::Dash && cmd.motion == Motion::FF;
			if (!dashing && !(f.pressMotions[ButtonIndex(cmd.button)] & MotionBit(cmd.motion))) continue;
			const int score = MotionWeight(cmd.motion) + (m.kind == MoveKind::Ultimate ? 200 : 0) + (m.stance == Stance::Crouch ? 5 : 0);
			if (score > bestScore) { best = static_cast<int>(mi); bestScore = score; }
		}
	}
	return best;
}

bool TryAttack(Ctx& c, int i, bool specialsOnly)
{
	FighterState& f = c.s.f[i];
	const int m = FindBufferedMove(c, i, specialsOnly);
	if (m == kNoMove)
	{
		// Give feedback when a special was requested but is unaffordable.
		if (!specialsOnly && f.pressAge[ButtonIndex(kSpecial)] == 0) EmitAt(c.s, Ev::NoEnergy, i);
		return false;
	}
	StartMove(c, i, m);
	return true;
}

void Neutral(Ctx& c, int i)
{
	FighterState& f = c.s.f[i];
	const FighterDef& d = c.Def(i);
	const uint16_t held = Held(f);
	f.blocking = f.crouching = false;

	if (TryAttack(c, i, false)) return;

	const int fwdTap = ButtonIndex(kFwdBit), backTap = ButtonIndex(kBackBit);
	const bool tapDash = f.pressAge[fwdTap] == 0 && (f.pressMotions[fwdTap] & MotionBit(Motion::FF));
	const bool tapBack = f.pressAge[backTap] == 0 && (f.pressMotions[backTap] & MotionBit(Motion::BB));
	if (Buffered(f, kDash) || tapDash || tapBack)
	{
		const bool back = tapBack || (!tapDash && (held & kBackBit));
		Consume(f, kDash);
		SetState(f, back ? St::Backdash : St::Dash);
		EmitAt(c.s, Ev::Dash, i);
		return;
	}
	if (Buffered(f, kSideIn) || Buffered(f, kSideOut))
	{
		f.sideDir = Buffered(f, kSideIn) ? 1 : -1;
		Consume(f, kSideIn);
		Consume(f, kSideOut);
		SetState(f, St::Sidestep);
		EmitAt(c.s, Ev::Dash, i);
		return;
	}
	if (held & kBlock)
	{
		f.blocking = true;
		f.crouching = (held & kDown) != 0;
		f.vx = f.vy = 0;
		const St st = f.crouching ? St::Crouch : St::Idle;
		if (f.state != st) SetState(f, st);
		return;
	}
	if (held & kUp)
	{
		SetState(f, St::JumpSquat);
		f.vx = f.vy = 0;
		return;
	}
	if (held & kDown)
	{
		f.crouching = true;
		f.vx = f.vy = 0;
		if (f.state != St::Crouch) SetState(f, St::Crouch);
		return;
	}
	St st = St::Idle;
	int speed = 0;
	if (held & kFwdBit) { st = St::WalkF; speed = d.walkF; }
	else if (held & kBackBit) { st = St::WalkB; speed = -d.walkB; }
	if (f.state != st) SetState(f, st);
	f.vx = Vel(speed) * f.faceX / kDirOne;
	f.vy = Vel(speed) * f.faceY / kDirOne;
}

void Friction(FighterState& f, int percentKept)
{
	f.vx = f.vx * percentKept / 100;
	f.vy = f.vy * percentKept / 100;
}

void FaceOpponent(MatchState& s, int i)
{
	FighterState& f = s.f[i];
	const FighterState& o = s.f[1 - i];
	const int64_t dx = o.x - f.x, dy = o.y - f.y;
	const int32_t len = ISqrt(dx * dx + dy * dy);
	if (len < kUnit) return;
	f.faceX = static_cast<int32_t>(dx * kDirOne / len);
	f.faceY = static_cast<int32_t>(dy * kDirOne / len);
}

void UpdateViewAxis(MatchState& s)
{
	const int64_t dx = s.f[1].x - s.f[0].x, dy = s.f[1].y - s.f[0].y;
	const int32_t len = ISqrt(dx * dx + dy * dy);
	if (len < 20 * kUnit) return; // jumping directly overhead: keep the last axis
	const int32_t ax = static_cast<int32_t>(dx * kDirOne / len), ay = static_cast<int32_t>(dy * kDirOne / len);
	const bool p0Left = static_cast<int64_t>(ax) * s.viewX + static_cast<int64_t>(ay) * s.viewY >= 0;
	s.viewX = p0Left ? ax : -ax;
	s.viewY = p0Left ? ay : -ay;
	s.f[0].onLeft = p0Left;
	s.f[1].onLeft = !p0Left;
}

void SpawnProjectile(Ctx& c, int i, const MoveDef& m)
{
	const FighterState& f = c.s.f[i];
	ProjectileState& p = c.s.proj[i];
	const HitDef& h = m.hits[0];
	p.alive = true;
	p.life = static_cast<int16_t>(m.projectileLife);
	p.move = f.move;
	p.x = f.x + f.faceX * 60 * kUnit / kDirOne;
	p.y = f.y + f.faceY * 60 * kUnit / kDirOne;
	p.z = f.z + (h.zLo + h.zHi) / 2 * kUnit;
	p.vx = Vel(m.projectileSpeed) * f.faceX / kDirOne;
	p.vy = Vel(m.projectileSpeed) * f.faceY / kDirOne;
	Emit(c.s, Ev::Projectile, i, 0, p.x, p.y, p.z, f.move);
}

void UpdateAttack(Ctx& c, int i, bool allowInput)
{
	FighterState& f = c.s.f[i];
	const MoveDef* mp = c.CurMove(i);
	if (!mp) { SetState(f, St::Idle); return; }
	const MoveDef& m = *mp;

	// Pressing SPECIAL a few frames before HP still gives the ultimate.
	if (allowInput && f.moveFrame <= 4 && m.kind != MoveKind::Ultimate && Buffered(f, kUlt) && Grounded(f))
	{
		const int u = FindBufferedMove(c, i, true);
		const MoveDef* um = c.Def(i).Move(u);
		if (um && um->kind == MoveKind::Ultimate)
		{
			if (!c.rules.training) f.energy = Min(kMeterMax, f.energy + m.cost);
			StartMove(c, i, u);
			return;
		}
	}

	const bool inWindow = f.moveFrame >= m.cancelFrom && f.moveFrame <= m.cancelTo && m.cancelTo > 0;
	if (allowInput && inWindow && (f.contact || m.whiffChain))
	{
		if (f.contact && m.kind == MoveKind::Normal && TryAttack(c, i, true)) return;
		if (f.contactHit && m.kind == MoveKind::Special && Buffered(f, kUlt))
		{
			const int u = FindBufferedMove(c, i, true);
			const MoveDef* um = c.Def(i).Move(u);
			if (um && um->kind == MoveKind::Ultimate) { StartMove(c, i, u); return; }
		}
		for (const ChainDef& ch : m.chains)
		{
			const MoveDef* next = c.Def(i).Move(ch.target);
			if (next && Buffered(f, ch.button) && (c.rules.training || f.energy >= next->cost))
			{
				StartMove(c, i, ch.target);
				return;
			}
		}
	}

	++f.moveFrame;
	if (f.moveFrame <= m.track) FaceOpponent(c.s, i);
	const bool air = !Grounded(f);
	if (f.moveFrame >= m.moveFrom && f.moveFrame <= m.moveTo && m.moveTo > 0)
	{
		f.vx = Vel(m.moveSpeed) * f.faceX / kDirOne;
		f.vy = Vel(m.moveSpeed) * f.faceY / kDirOne;
		if (f.moveFrame == m.moveFrom && m.lift > 0) f.vz = Vel(m.lift);
	}
	else if (!air) Friction(f, 60);

	for (size_t h = 0; h < m.hits.size(); ++h)
	{
		if (f.moveFrame != m.hits[h].startup) continue;
		EmitAt(c.s, Ev::Whoosh, i, m.hits[h].damage);
		if (h == 0 && m.projectileSpeed > 0) SpawnProjectile(c, i, m);
	}
	if (f.moveFrame > m.total)
	{
		SetState(f, Grounded(f) ? St::Idle : St::Air);
		if (f.state == St::Idle && allowInput) Neutral(c, i);
	}
}

// ------------------------------------------------------------ Damage and reactions
void AddUlt(Ctx& c, int i, int amount)
{
	FighterState& f = c.s.f[i];
	const bool was = f.ult >= kMeterMax;
	f.ult = Clamp(f.ult + amount, 0, kMeterMax);
	if (!was && f.ult >= kMeterMax) EmitAt(c.s, Ev::UltReady, i);
}

void AddEnergy(FighterState& f, int amount) { f.energy = Clamp(f.energy + amount, 0, kMeterMax); }

int DealDamage(Ctx& c, int atk, int amount)
{
	FighterState& a = c.s.f[atk];
	FighterState& v = c.s.f[1 - atk];
	if (v.health <= 0) return 0;
	v.health = Max(c.rules.training ? 1 : 0, v.health - amount);
	v.wasDamaged = true;
	++a.comboHits;
	a.comboDamage += amount;
	a.lastComboHits = a.comboHits;
	a.lastComboDamage = a.comboDamage;
	a.comboShow = 90;
	AddEnergy(a, amount / 2);
	AddEnergy(v, amount / 3);
	const MoveDef* m = c.Def(atk).Move(a.move);
	if (!m || m->kind != MoveKind::Ultimate) AddUlt(c, atk, amount * 7 / 10);
	AddUlt(c, 1 - atk, amount * 8 / 10);
	return amount;
}

int ScaledDamage(Ctx& c, int atk, const MoveDef& m, int base, int bonusPercent)
{
	const FighterState& a = c.s.f[atk];
	const int last = static_cast<int>(sizeof(kComboScale) / sizeof(kComboScale[0])) - 1;
	int scale = kComboScale[Min(a.comboHits, last)];
	if (m.kind == MoveKind::Ultimate) scale = Max(scale, 60);
	int dmg = base * scale / 100 * (100 + bonusPercent) / 100;
	if (a.rageFrames > 0) dmg = dmg * 120 / 100;
	return Max(1, dmg);
}

void Knock(FighterState& v, int32_t dirX, int32_t dirY, int push, int launch)
{
	v.vx = Vel(push) * dirX / kDirOne;
	v.vy = Vel(push) * dirY / kDirOne;
	v.vz = Vel(launch);
	if (v.vz > 0 && v.z <= 0) v.z = 1;
	v.crouching = v.blocking = false;
	SetState(v, St::Launched);
}

struct Contact
{
	bool valid = false;
	int move = kNoMove;
	int hit = 0;
	bool projectile = false;
	int32_t x = 0, y = 0, z = 0;
	int32_t dirX = 0, dirY = 0;
};

bool Invulnerable(const Ctx& c, int i)
{
	const FighterState& f = c.s.f[i];
	switch (f.state)
	{
	case St::Knockdown: case St::GetUp: case St::KO: case St::Throwing: case St::Thrown: case St::ThrowBreak: case St::Win: case St::Lose:
		return true;
	case St::Backdash: return f.stateFrame <= c.Def(i).backdashInvuln;
	case St::Launched: return f.juggle >= kMaxJuggle;
	case St::Attack:
	{
		const MoveDef* m = c.CurMove(i);
		return m && f.moveFrame >= m->invulnFrom && f.moveFrame <= m->invulnTo && m->invulnTo > 0;
	}
	default: return false;
	}
}

bool InParry(const Ctx& c, int i)
{
	const FighterState& f = c.s.f[i];
	const MoveDef* m = c.CurMove(i);
	return f.state == St::Attack && m && m->parryTo > 0 && f.moveFrame >= m->parryFrom && f.moveFrame <= m->parryTo;
}

Contact FindMeleeContact(const Ctx& c, int atk)
{
	Contact r;
	const FighterState& a = c.s.f[atk];
	const FighterState& v = c.s.f[1 - atk];
	const MoveDef* m = a.state == St::Attack ? c.CurMove(atk) : nullptr;
	if (!m || Invulnerable(c, 1 - atk)) return r;
	HurtVolume hurt[2];
	const int numHurt = GetHurtVolumes(c.Def(1 - atk), v, hurt);
	for (size_t h = 0; h < m->hits.size(); ++h)
	{
		const HitDef& hd = m->hits[h];
		if (h == 0 && m->projectileSpeed > 0) continue;
		if (a.hitMask & (1u << h)) continue;
		if (a.moveFrame < hd.startup || a.moveFrame >= hd.startup + hd.active) continue;
		if (hd.level == HitLevel::Throw && (!Grounded(v) || IsInHitReaction(v) || v.state == St::BlockStun || v.state == St::JumpSquat)) continue;
		const HitVolume hv = { a.x, a.y, a.faceX, a.faceY, hd.reach * kUnit, hd.halfWidth * kUnit, a.z + hd.zLo * kUnit, a.z + hd.zHi * kUnit };
		// Grabs need the body, strikes may also clip an extended limb.
		const int count = hd.level == HitLevel::Throw ? 1 : numHurt;
		for (int k = 0; k < count; ++k)
		{
			if (!Overlaps(hv, hurt[k])) continue;
			r.valid = true;
			r.move = a.move;
			r.hit = static_cast<int>(h);
			r.dirX = a.faceX; r.dirY = a.faceY;
			const int32_t dx = hurt[k].x - a.x, dy = hurt[k].y - a.y;
			const int32_t dist = Max(0, ISqrt(static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dy) * dy) - hurt[k].radius / 2);
			const int32_t reach = Min(dist, hv.reach);
			r.x = a.x + static_cast<int32_t>(static_cast<int64_t>(a.faceX) * reach / kDirOne);
			r.y = a.y + static_cast<int32_t>(static_cast<int64_t>(a.faceY) * reach / kDirOne);
			r.z = Clamp((hv.zLo + hv.zHi) / 2, hurt[k].zLo, hurt[k].zHi);
			return r;
		}
	}
	return r;
}

Contact FindProjectileContact(const Ctx& c, int atk)
{
	Contact r;
	const ProjectileState& p = c.s.proj[atk];
	if (!p.alive || Invulnerable(c, 1 - atk)) return r;
	HurtVolume hurt[2];
	GetHurtVolumes(c.Def(1 - atk), c.s.f[1 - atk], hurt);
	const int64_t dx = hurt[0].x - p.x, dy = hurt[0].y - p.y, rr = hurt[0].radius + 22 * kUnit;
	if (dx * dx + dy * dy > rr * rr || p.z + 18 * kUnit < hurt[0].zLo || p.z - 18 * kUnit > hurt[0].zHi) return r;
	r.valid = true;
	r.projectile = true;
	r.move = p.move;
	r.x = p.x; r.y = p.y; r.z = p.z;
	const int32_t len = Max(1, ISqrt(static_cast<int64_t>(p.vx) * p.vx + static_cast<int64_t>(p.vy) * p.vy));
	r.dirX = p.vx * kDirOne / len;
	r.dirY = p.vy * kDirOne / len;
	return r;
}

void ApplyContact(Ctx& c, int atk, const Contact& ct, bool trade)
{
	MatchState& s = c.s;
	FighterState& a = s.f[atk];
	FighterState& v = s.f[1 - atk];
	const MoveDef* mp = c.Def(atk).Move(ct.move);
	if (!mp) return;
	const MoveDef& m = *mp;
	const HitDef& h = m.hits[static_cast<size_t>(ct.hit)];
	const int vi = 1 - atk;

	if (ct.projectile)
	{
		s.proj[atk].alive = false;
		Emit(s, Ev::ProjectileEnd, atk, 0, ct.x, ct.y, ct.z, ct.move);
	}
	else a.hitMask = static_cast<uint8_t>(a.hitMask | (1u << ct.hit));

	// Throws and command grabs
	if (h.level == HitLevel::Throw)
	{
		if (trade) return;
		SetState(v, St::Thrown);
		v.blocking = v.crouching = false;
		v.vx = v.vy = a.vx = a.vy = 0;
		a.state = St::Throwing; // keeps a.move, so the throw data stays reachable
		a.stateFrame = 0;
		a.contact = a.contactHit = true;
		s.hitstop = 4;
		Emit(s, Ev::ThrowConnect, atk, 0, ct.x, ct.y, ct.z, ct.move);
		return;
	}

	if (InParry(c, vi))
	{
		const MoveDef* pm = c.CurMove(vi);
		Emit(s, Ev::Parry, vi, 0, ct.x, ct.y, ct.z, v.move);
		AddEnergy(v, 100);
		if (!ct.projectile)
		{
			SetState(a, St::HitStun);
			a.stun = 34;
			a.vx = a.vy = 0;
			a.crouching = false;
			s.hitstop = 10;
			const int target = pm->parryTarget;
			SetState(v, St::Idle);
			FaceOpponent(s, vi);
			StartMove(c, vi, target);
		}
		return;
	}

	if (!ct.projectile) a.contact = true;
	const bool heavy = h.damage >= 70 || h.react != React::Stagger;

	// Block
	const bool canBlock = v.blocking && Grounded(v)
		&& (v.state == St::Idle || v.state == St::Crouch || v.state == St::BlockStun)
		&& (h.level == HitLevel::High || (h.level == HitLevel::Low) == v.crouching);
	if (canBlock)
	{
		const bool perfect = v.blockHeld <= kPerfectBlockWindow && v.state != St::BlockStun;
		const bool keepCrouch = v.crouching;
		SetState(v, St::BlockStun);
		v.blocking = true;
		v.crouching = keepCrouch;
		v.stun = perfect ? Max(4, h.blockstun / 3) : h.blockstun;
		const int push = perfect ? h.push / 3 : h.push;
		v.vx = Vel(push) * ct.dirX / kDirOne;
		v.vy = Vel(push) * ct.dirY / kDirOne;
		AddEnergy(v, perfect ? 90 : 35);
		AddEnergy(a, 15);
		if (!perfect && m.kind != MoveKind::Normal) v.health = Max(1, v.health - h.damage * 12 / 100);
		s.hitstop = heavy ? 7 : 5;
		Emit(s, perfect ? Ev::PerfectBlock : Ev::Block, vi, h.damage, ct.x, ct.y, ct.z, ct.move);
		return;
	}

	int bonus = 0, extraStun = 0;
	Ev label = Ev::None;
	const MoveDef* vm = v.state == St::Attack ? c.CurMove(vi) : nullptr;
	if (vm && a.comboHits == 0)
	{
		int lastActive = 0;
		for (const HitDef& vh : vm->hits) lastActive = Max(lastActive, vh.startup + vh.active - 1);
		if (vm->armorTo > 0 && v.moveFrame >= vm->armorFrom && v.moveFrame <= vm->armorTo && !v.armorUsed)
		{
			v.armorUsed = true;
			v.health = Max(1, v.health - h.damage / 2);
			v.wasDamaged = true;
			s.hitstop = 8;
			Emit(s, Ev::Armor, vi, h.damage / 2, ct.x, ct.y, ct.z, ct.move);
			return;
		}
		if (v.moveFrame <= lastActive) { bonus += 20; extraStun = 6; label = Ev::Counter; }
		else { bonus += 10; label = Ev::Punish; }
	}
	const bool crit = heavy && Roll100(s) < c.Def(atk).critPercent;
	if (crit) bonus += 30;

	if (!IsInHitReaction(v)) { a.comboHits = 0; a.comboDamage = 0; v.juggle = 0; v.wallUsed = false; }
	if (!ct.projectile) a.contactHit = true;
	const int dmg = DealDamage(c, atk, ScaledDamage(c, atk, m, h.damage, bonus));
	v.attackDirX = ct.dirX;
	v.attackDirY = ct.dirY;

	const bool ko = v.health <= 0;
	const bool airborne = !Grounded(v) || v.state == St::Launched;
	if (ko) Knock(v, ct.dirX, ct.dirY, Max(h.push, 260), 380);
	else if (airborne)
	{
		++v.juggle;
		Knock(v, ct.dirX, ct.dirY, Min(h.push, 260), h.react == React::Knockdown ? 160 : Max(h.launch * 2 / 3, 280));
	}
	else if (h.react == React::Launch) Knock(v, ct.dirX, ct.dirY, h.push, h.launch);
	else if (h.react == React::Knockdown) Knock(v, ct.dirX, ct.dirY, h.push, Max(h.launch, 220));
	else
	{
		const bool keepCrouch = v.crouching;
		SetState(v, St::HitStun);
		v.crouching = keepCrouch;
		v.blocking = false;
		const int decay = Max(0, a.comboHits - 4) * 2;
		v.stun = Max(6, h.hitstun + extraStun - decay);
		const int push = h.react == React::Freeze ? h.push / 3 : h.push;
		v.vx = Vel(push) * ct.dirX / kDirOne;
		v.vy = Vel(push) * ct.dirY / kDirOne;
	}

	s.hitstop = Max(s.hitstop, ko ? 16 : heavy ? 10 : 6);
	Emit(s, heavy ? Ev::HeavyHit : Ev::Hit, atk, dmg, ct.x, ct.y, ct.z, ct.move);
	if (label != Ev::None) Emit(s, label, atk, dmg, ct.x, ct.y, ct.z, ct.move);
	if (crit) Emit(s, Ev::Critical, atk, dmg, ct.x, ct.y, ct.z, ct.move);
}

// ------------------------------------------------------------ Throws
void UpdateThrow(Ctx& c, int atk)
{
	MatchState& s = c.s;
	FighterState& a = s.f[atk];
	FighterState& v = s.f[1 - atk];
	const MoveDef* m = c.Def(atk).Move(a.move);
	if (!m || v.state != St::Thrown) { SetState(a, St::Idle); return; }

	const int hold = c.Def(atk).radius + c.Def(1 - atk).radius + 4;
	v.x = a.x + a.faceX * hold * kUnit / kDirOne;
	v.y = a.y + a.faceY * hold * kUnit / kDirOne;
	v.faceX = -a.faceX;
	v.faceY = -a.faceY;

	if (a.stateFrame <= m->escape && Buffered(v, kGrab))
	{
		Consume(v, kGrab);
		for (int i = 0; i < 2; ++i)
		{
			FighterState& f = s.f[i];
			SetState(f, St::ThrowBreak);
			f.stun = 20;
			f.vx = -Vel(420) * f.faceX / kDirOne;
			f.vy = -Vel(420) * f.faceY / kDirOne;
		}
		EmitAt(s, Ev::ThrowEscape, 1 - atk);
		return;
	}
	for (size_t h = 0; h < m->hits.size(); ++h)
	{
		if (a.stateFrame != kThrowImpactFrame + kThrowImpactGap * static_cast<int>(h)) continue;
		if (h == 0) { a.comboHits = 0; a.comboDamage = 0; v.juggle = 0; v.wallUsed = false; }
		const HitDef& hd = m->hits[h];
		const int dmg = DealDamage(c, atk, ScaledDamage(c, atk, *m, hd.damage, 0));
		s.hitstop = 10;
		Emit(s, Ev::HeavyHit, atk, dmg, v.x, v.y, v.z + 60 * kUnit, a.move);
		if (h + 1 == m->hits.size() || v.health <= 0)
		{
			v.attackDirX = a.faceX;
			v.attackDirY = a.faceY;
			v.juggle = kMaxJuggle; // no pick-ups after a throw
			Knock(v, a.faceX, a.faceY, hd.push, Max(200, hd.launch));
			a.state = St::Attack;  // finish with the recovery frames of the move
			a.moveFrame = Max(a.moveFrame, m->total - 18);
			return;
		}
	}
}

// ------------------------------------------------------------ Per-fighter update
void UpdateFighter(Ctx& c, int i, bool allowInput)
{
	MatchState& s = c.s;
	FighterState& f = s.f[i];
	const FighterDef& d = c.Def(i);
	++f.stateFrame;

	switch (f.state)
	{
	case St::Idle: case St::WalkF: case St::WalkB: case St::Crouch:
		FaceOpponent(s, i);
		if (allowInput) Neutral(c, i);
		else
		{
			f.vx = f.vy = 0;
			f.blocking = f.crouching = false;
			if (f.state != St::Idle) SetState(f, St::Idle);
		}
		break;
	case St::JumpSquat:
		FaceOpponent(s, i);
		if (f.stateFrame > 4)
		{
			const uint16_t held = Held(f);
			const int fwd = (held & kFwdBit) ? d.jumpFwd : (held & kBackBit) ? -d.jumpFwd * 85 / 100 : 0;
			f.vx = Vel(fwd) * f.faceX / kDirOne;
			f.vy = Vel(fwd) * f.faceY / kDirOne;
			f.vz = Vel(d.jumpVel);
			f.z = 1;
			f.airUsed = false;
			SetState(f, St::Air);
			EmitAt(s, Ev::Jump, i);
		}
		break;
	case St::Air:
		if (allowInput && !f.airUsed) TryAttack(c, i, false);
		break;
	case St::Dash:
		FaceOpponent(s, i);
		f.vx = Vel(d.dashSpeed) * f.faceX / kDirOne;
		f.vy = Vel(d.dashSpeed) * f.faceY / kDirOne;
		if (allowInput && f.stateFrame >= 4 && TryAttack(c, i, false)) break;
		if (f.stateFrame >= d.dashFrames || (f.stateFrame >= 6 && (Held(f) & kBlock)))
		{
			f.vx = f.vy = 0;
			SetState(f, St::Idle);
		}
		break;
	case St::Backdash:
	{
		const int speed = d.backdashSpeed * Max(0, d.backdashFrames - f.stateFrame) / Max(1, d.backdashFrames);
		f.vx = -Vel(speed) * f.faceX / kDirOne;
		f.vy = -Vel(speed) * f.faceY / kDirOne;
		if (f.stateFrame >= d.backdashFrames) SetState(f, St::Idle);
		break;
	}
	case St::Sidestep:
	{
		FaceOpponent(s, i);
		// "Into the background" is the camera's forward direction: (viewY, -viewX).
		const int32_t speed = f.stateFrame <= d.sideFrames * 2 / 3 ? Vel(d.sideSpeed) : Vel(d.sideSpeed) / 4;
		f.vx = speed * f.sideDir * s.viewY / kDirOne;
		f.vy = -speed * f.sideDir * s.viewX / kDirOne;
		if (f.stateFrame >= d.sideFrames) { f.vx = f.vy = 0; SetState(f, St::Idle); }
		else if (allowInput && f.stateFrame >= d.sideFrames * 2 / 3) TryAttack(c, i, false);
		break;
	}
	case St::Attack:
		UpdateAttack(c, i, allowInput);
		break;
	case St::Throwing:
		UpdateThrow(c, i);
		break;
	case St::Thrown:
		if (s.f[1 - i].state != St::Throwing) SetState(f, St::Idle);
		break;
	case St::BlockStun:
		Friction(f, 86);
		f.blocking = true;
		f.crouching = (Held(f) & kDown) != 0;
		if (allowInput && TryAttack(c, i, false)) break;
		if (f.stateFrame >= f.stun)
		{
			f.blocking = (Held(f) & kBlock) != 0;
			SetState(f, f.crouching ? St::Crouch : St::Idle);
		}
		break;
	case St::HitStun: case St::ThrowBreak:
		Friction(f, 88);
		if (f.stateFrame >= f.stun) { f.crouching = false; SetState(f, St::Idle); }
		break;
	case St::Knockdown:
		Friction(f, 80);
		if (f.health <= 0) { SetState(f, St::KO); break; }
		if (f.stateFrame >= 38 || (f.stateFrame >= 20 && allowInput && (Held(f) & (kUp | kFwdBit | kBackBit | kDown)))) SetState(f, St::GetUp);
		break;
	case St::GetUp:
		f.vx = f.vy = 0;
		FaceOpponent(s, i);
		if (f.stateFrame >= 22) SetState(f, St::Idle);
		break;
	case St::KO: case St::Win: case St::Lose:
		Friction(f, 80);
		break;
	case St::Launched:
		break;
	}
}

void Integrate(Ctx& c, int i)
{
	MatchState& s = c.s;
	FighterState& f = s.f[i];
	f.x += f.vx;
	f.y += f.vy;
	if (f.z > 0 || f.vz > 0)
	{
		f.z += f.vz;
		f.vz -= kGravity + (f.state == St::Launched ? f.juggle * 5 : 0);
		if (f.z <= 0)
		{
			f.z = 0;
			f.vz = 0;
			f.airUsed = false;
			if (f.state == St::Launched)
			{
				SetState(f, St::Knockdown);
				Friction(f, 40);
				EmitAt(s, Ev::Knockdown, i);
			}
			else if (f.state == St::Air || (f.state == St::Attack && c.CurMove(i) && c.CurMove(i)->stance == Stance::Air))
			{
				f.vx = f.vy = 0;
				SetState(f, St::Idle);
				EmitAt(s, Ev::Land, i);
			}
		}
	}
}

bool ClampToStage(Ctx& c, int i)
{
	FighterState& f = c.s.f[i];
	const int32_t lx = c.rules.stageHalfLength * kUnit, ly = c.rules.stageHalfWidth * kUnit;
	const int32_t ox = f.x, oy = f.y;
	f.x = Clamp(f.x, -lx, lx);
	f.y = Clamp(f.y, -ly, ly);
	return ox != f.x || oy != f.y;
}

void ResolveBodies(Ctx& c)
{
	MatchState& s = c.s;
	for (int i = 0; i < 2; ++i)
	{
		FighterState& f = s.f[i];
		const int32_t speed = Abs(f.vx) + Abs(f.vy);
		if (ClampToStage(c, i) && !f.wallUsed && speed > Vel(200) && (f.state == St::HitStun || f.state == St::Launched) && f.health > 0)
		{
			f.wallUsed = true;
			DealDamage(c, 1 - i, 20);
			if (f.state == St::HitStun) f.stun += 14;
			else f.vz = Max(f.vz, Vel(240));
			f.vx = -f.vx / 4;
			f.vy = -f.vy / 4;
			s.hitstop = 6;
			EmitAt(s, Ev::WallHit, i, 20);
			if (f.health <= 0) Knock(f, -f.attackDirX, -f.attackDirY, 100, 300);
		}
	}
	FighterState& a = s.f[0];
	FighterState& b = s.f[1];
	if (a.state == St::Throwing || b.state == St::Throwing || a.state == St::KO || b.state == St::KO) return;
	// Let jumpers pass over a standing opponent.
	if (Abs(a.z - b.z) > 110 * kUnit) return;
	const int32_t want = (c.Def(0).radius + c.Def(1).radius) * kUnit;
	for (int pass = 0; pass < 2; ++pass)
	{
		const int64_t dx = b.x - a.x, dy = b.y - a.y;
		const int32_t dist = ISqrt(dx * dx + dy * dy);
		if (dist >= want) return;
		int32_t nx = s.viewX, ny = s.viewY;
		if (dist > kUnit)
		{
			nx = static_cast<int32_t>(dx * kDirOne / dist);
			ny = static_cast<int32_t>(dy * kDirOne / dist);
		}
		const int32_t half = (want - dist) / 2 + 1;
		a.x -= half * nx / kDirOne; a.y -= half * ny / kDirOne;
		b.x += half * nx / kDirOne; b.y += half * ny / kDirOne;
		ClampToStage(c, 0);
		ClampToStage(c, 1);
	}
}

void UpdateProjectiles(Ctx& c)
{
	MatchState& s = c.s;
	for (int i = 0; i < 2; ++i)
	{
		ProjectileState& p = s.proj[i];
		if (!p.alive) continue;
		p.x += p.vx;
		p.y += p.vy;
		const bool outside = Abs(p.x) > (c.rules.stageHalfLength + 60) * kUnit || Abs(p.y) > (c.rules.stageHalfWidth + 60) * kUnit;
		if (--p.life <= 0 || outside)
		{
			p.alive = false;
			Emit(s, Ev::ProjectileEnd, i, 0, p.x, p.y, p.z, p.move);
		}
	}
	if (s.proj[0].alive && s.proj[1].alive)
	{
		const int64_t dx = s.proj[0].x - s.proj[1].x, dy = s.proj[0].y - s.proj[1].y;
		const int64_t r = 50 * kUnit;
		if (dx * dx + dy * dy < r * r)
		{
			for (int i = 0; i < 2; ++i)
			{
				s.proj[i].alive = false;
				Emit(s, Ev::ProjectileEnd, i, 0, s.proj[i].x, s.proj[i].y, s.proj[i].z, s.proj[i].move);
			}
		}
	}
}

void SimulateFight(Ctx& c, bool allowInput)
{
	MatchState& s = c.s;
	if (s.freeze > 0) { --s.freeze; return; }
	if (s.hitstop > 0) { --s.hitstop; return; }

	UpdateViewAxis(s);
	// Alternate the update order so neither side has a systematic advantage.
	const int first = s.frame & 1;
	UpdateFighter(c, first, allowInput);
	UpdateFighter(c, 1 - first, allowInput);
	Integrate(c, 0);
	Integrate(c, 1);
	ResolveBodies(c);
	UpdateProjectiles(c);

	// Detect both contacts before applying either, so trades are fair.
	const Contact melee[2] = { FindMeleeContact(c, 0), FindMeleeContact(c, 1) };
	const Contact shots[2] = { FindProjectileContact(c, 0), FindProjectileContact(c, 1) };
	const bool trade = melee[0].valid && melee[1].valid;
	if (trade)
	{
		const auto isThrow = [&](int i) { return c.Def(i).Move(melee[i].move)->hits[static_cast<size_t>(melee[i].hit)].level == HitLevel::Throw; };
		if (isThrow(0) && isThrow(1))
		{
			// Simultaneous grabs cancel out into a throw escape.
			for (int i = 0; i < 2; ++i)
			{
				SetState(s.f[i], St::ThrowBreak);
				s.f[i].stun = 20;
				s.f[i].vx = -Vel(420) * s.f[i].faceX / kDirOne;
				s.f[i].vy = -Vel(420) * s.f[i].faceY / kDirOne;
			}
			EmitAt(s, Ev::ThrowEscape, 0);
			return;
		}
	}
	// If a parry or a strike already interrupted the other side, its melee contact is void unless it was a true trade.
	for (int n = 0; n < 2; ++n)
	{
		const int i = n == 0 ? first : 1 - first;
		if (melee[i].valid && (trade || s.f[i].state == St::Attack)) ApplyContact(c, i, melee[i], trade);
	}
	for (int i = 0; i < 2; ++i)
	{
		if (shots[i].valid && s.proj[i].alive && !Invulnerable(c, 1 - i)) ApplyContact(c, i, shots[i], false);
	}

	for (int i = 0; i < 2; ++i)
	{
		FighterState& f = s.f[i];
		FighterState& o = s.f[1 - i];
		if (f.comboShow > 0) --f.comboShow;
		if (f.comboHits > 0 && !IsInHitReaction(o) && o.state != St::Knockdown && o.state != St::KO) { f.comboHits = 0; f.comboDamage = 0; o.juggle = 0; }
		if (f.rageFrames > 0) --f.rageFrames;
		if (!f.rageUsed && f.health > 0 && f.health * 5 < c.Def(i).health)
		{
			f.rageUsed = true;
			f.rageFrames = kRageDuration;
			EmitAt(s, Ev::RageStart, i);
		}
		if (c.rules.training)
		{
			f.energy = f.ult = kMeterMax;
			if (IsActionable(f) && o.comboHits == 0 && f.health < c.Def(i).health)
			{
				f.health = Min(c.Def(i).health, f.health + 20);
				f.rageUsed = f.rageFrames > 0;
			}
		}
	}
}

void SetPhase(MatchState& s, Phase p) { s.phase = p; s.phaseFrame = 0; }

void FinishRound(Ctx& c, int winner)
{
	MatchState& s = c.s;
	s.roundWinner = static_cast<int8_t>(winner);
	for (int i = 0; i < 2; ++i)
	{
		if (winner == i || winner == 2) ++s.f[i].roundsWon;
	}
	if (winner == 2) EmitAt(s, Ev::Draw, 0);
	else if (!s.f[winner].wasDamaged) EmitAt(s, Ev::Perfect, winner);
	SetPhase(s, Phase::RoundOver);
}

void CheckRoundEnd(Ctx& c)
{
	MatchState& s = c.s;
	const bool dead0 = s.f[0].health <= 0, dead1 = s.f[1].health <= 0;
	if (dead0 || dead1)
	{
		EmitAt(s, Ev::KO, dead0 ? 1 : 0);
		FinishRound(c, dead0 && dead1 ? 2 : dead0 ? 1 : 0);
		return;
	}
	if (c.rules.roundSeconds <= 0 || s.freeze > 0 || s.hitstop > 0) return;
	if (--s.timer > 0) return;
	EmitAt(s, Ev::TimeUp, 0);
	const int64_t a = static_cast<int64_t>(s.f[0].health) * c.Def(1).health;
	const int64_t b = static_cast<int64_t>(s.f[1].health) * c.Def(0).health;
	FinishRound(c, a == b ? 2 : a > b ? 0 : 1);
}
}

int32_t ISqrt(int64_t v)
{
	if (v <= 0) return 0;
	uint64_t n = static_cast<uint64_t>(v), result = 0, bit = 1ull << 62;
	while (bit > n) bit >>= 2;
	while (bit)
	{
		if (n >= result + bit) { n -= result + bit; result = (result >> 1) + bit; }
		else result >>= 1;
		bit >>= 2;
	}
	return static_cast<int32_t>(result);
}

InputBits ToRelative(InputBits raw, bool onLeft)
{
	// Opposite directions cancel out.
	if ((raw & (kLeft | kRight)) == (kLeft | kRight)) raw = static_cast<InputBits>(raw & ~(kLeft | kRight));
	if ((raw & (kUp | kDown)) == (kUp | kDown)) raw = static_cast<InputBits>(raw & ~(kUp | kDown));
	if (onLeft) return raw;
	InputBits r = static_cast<InputBits>(raw & ~(kLeft | kRight));
	if (raw & kLeft) r |= kRight;
	if (raw & kRight) r |= kLeft;
	return r;
}

bool IsInHitReaction(const FighterState& f)
{
	return f.state == St::HitStun || f.state == St::Launched || f.state == St::Thrown;
}

bool IsActionable(const FighterState& f)
{
	return f.state == St::Idle || f.state == St::WalkF || f.state == St::WalkB || f.state == St::Crouch;
}

int32_t Distance(const MatchState& s)
{
	const int64_t dx = s.f[1].x - s.f[0].x, dy = s.f[1].y - s.f[0].y;
	return ISqrt(dx * dx + dy * dy) / kUnit;
}

int GetHurtVolumes(const FighterDef& def, const FighterState& f, HurtVolume out[2])
{
	HurtVolume& body = out[0];
	body.x = f.x;
	body.y = f.y;
	body.radius = def.radius * kUnit;
	body.zLo = f.z;
	body.zHi = f.z + def.height * kUnit;
	if (f.state == St::Launched) body.zHi = f.z + 110 * kUnit;
	else if (f.z > 0) body.zLo = f.z + 30 * kUnit;
	else if (f.crouching) body.zHi = f.z + kCrouchHeight * kUnit;

	const MoveDef* m = f.state == St::Attack ? def.Move(f.move) : nullptr;
	if (!m) return 1;
	for (const HitDef& h : m->hits)
	{
		// An attacking limb stays vulnerable while active and shortly after: this is what whiff punishes.
		if (h.level == HitLevel::Throw || m->projectileSpeed > 0) continue;
		if (f.moveFrame < h.startup || f.moveFrame > h.startup + h.active + 6) continue;
		const int32_t len = h.reach * 65 / 100 * kUnit;
		HurtVolume& limb = out[1];
		limb.x = f.x + static_cast<int32_t>(static_cast<int64_t>(f.faceX) * len / kDirOne);
		limb.y = f.y + static_cast<int32_t>(static_cast<int64_t>(f.faceY) * len / kDirOne);
		limb.radius = 14 * kUnit;
		limb.zLo = f.z + h.zLo * kUnit;
		limb.zHi = f.z + h.zHi * kUnit;
		return 2;
	}
	return 1;
}

int GetHitVolumes(const FighterDef& def, const FighterState& f, HitVolume out[8])
{
	int n = 0;
	const MoveDef* m = f.state == St::Attack ? def.Move(f.move) : nullptr;
	if (!m) return 0;
	for (size_t i = m->projectileSpeed > 0 ? 1 : 0; i < m->hits.size() && n < 8; ++i)
	{
		const HitDef& h = m->hits[i];
		if (f.moveFrame < h.startup || f.moveFrame >= h.startup + h.active) continue;
		out[n++] = { f.x, f.y, f.faceX, f.faceY, h.reach * kUnit, h.halfWidth * kUnit, f.z + h.zLo * kUnit, f.z + h.zHi * kUnit };
	}
	return n;
}

bool Overlaps(const HitVolume& hit, const HurtVolume& hurt)
{
	if (hit.zHi < hurt.zLo || hit.zLo > hurt.zHi) return false;
	const int64_t dx = hurt.x - hit.x, dy = hurt.y - hit.y;
	const int64_t fwd = (dx * hit.faceX + dy * hit.faceY) / kDirOne;
	int64_t side = (dx * hit.faceY - dy * hit.faceX) / kDirOne;
	if (side < 0) side = -side;
	return fwd >= -10 * kUnit && fwd - hurt.radius <= hit.reach && side <= hit.halfWidth + hurt.radius;
}

void ResetRound(const Roster& roster, const MatchRules& rules, MatchState& s)
{
	for (int i = 0; i < 2; ++i)
	{
		const FighterState old = s.f[i];
		const FighterDef& d = roster.fighters[static_cast<size_t>(s.def[i])];
		FighterState f;
		f.x = (i == 0 ? -150 : 150) * kUnit;
		f.faceX = i == 0 ? kDirOne : -kDirOne;
		f.onLeft = i == 0;
		f.health = Max(1, d.health * (i == 0 ? rules.startHealthPct0 : rules.startHealthPct1) / 100);
		f.roundsWon = old.roundsWon;
		f.energy = Max(400, old.energy);
		f.ult = old.ult;
		f.moveStamp = old.moveStamp;
		for (int b = 0; b < kNumButtons; ++b) f.pressAge[b] = kNoPress;
		s.f[i] = f;
		s.proj[i] = ProjectileState();
	}
	s.viewX = kDirOne;
	s.viewY = 0;
	s.hitstop = s.freeze = 0;
	s.timer = rules.roundSeconds * kFps;
	s.roundWinner = -1;
	SetPhase(s, Phase::RoundCall);
}

void StartMatch(const Roster& roster, const MatchRules& rules, MatchState& s, int def0, int def1, uint32_t seed)
{
	s = MatchState();
	s.def[0] = def0;
	s.def[1] = def1;
	s.rng = seed ? seed : 1u;
	ResetRound(roster, rules, s);
	SetPhase(s, rules.skipIntro ? Phase::RoundCall : Phase::Intro);
}

void Step(const Roster& roster, const MatchRules& rules, MatchState& s, InputBits p0, InputBits p1)
{
	Ctx c{ roster, rules, s };
	s.numEvents = 0;
	++s.frame;
	++s.phaseFrame;
	const bool frozen = s.freeze > 0 || s.hitstop > 0;
	const InputBits raw[2] = { p0, p1 };
	for (int i = 0; i < 2; ++i) RecordInput(s.f[i], raw[i], frozen);

	switch (s.phase)
	{
	case Phase::Intro:
		if (s.phaseFrame >= 170) SetPhase(s, Phase::RoundCall);
		break;
	case Phase::RoundCall:
		if (s.phaseFrame == 1) EmitAt(s, Ev::RoundCall, 0, s.round);
		if (s.phaseFrame >= (rules.training ? 30 : 110))
		{
			EmitAt(s, Ev::Fight, 0);
			SetPhase(s, Phase::Fight);
		}
		break;
	case Phase::Fight:
		SimulateFight(c, true);
		CheckRoundEnd(c);
		break;
	case Phase::RoundOver:
		// Slow-motion finish: one simulation step every three frames for the first 1.5 seconds.
		if (s.phaseFrame > 90 || s.phaseFrame % 3 == 0) SimulateFight(c, false);
		if (s.phaseFrame >= 170)
		{
			for (int i = 0; i < 2; ++i)
			{
				if (s.f[i].health > 0) SetState(s.f[i], s.roundWinner == i ? St::Win : St::Lose);
				s.f[i].vx = s.f[i].vy = s.f[i].vz = s.f[i].z = 0;
			}
			if (s.roundWinner < 2) EmitAt(s, Ev::RoundWon, s.roundWinner);
			SetPhase(s, Phase::WinPose);
		}
		break;
	case Phase::WinPose:
		if (s.phaseFrame >= 150)
		{
			const bool w0 = s.f[0].roundsWon >= rules.roundsToWin, w1 = s.f[1].roundsWon >= rules.roundsToWin;
			if (w0 || w1)
			{
				s.matchWinner = w0 && w1 ? 2 : w0 ? 0 : 1;
				if (s.matchWinner < 2) EmitAt(s, Ev::MatchWon, s.matchWinner);
				SetPhase(s, Phase::MatchOver);
			}
			else
			{
				++s.round;
				ResetRound(roster, rules, s);
			}
		}
		break;
	case Phase::MatchOver:
		break;
	}
}

uint32_t Checksum(const MatchState& s)
{
	uint32_t h = 2166136261u;
	const auto add = [&](int32_t v)
	{
		h ^= static_cast<uint32_t>(v);
		h *= 16777619u;
	};
	for (int i = 0; i < 2; ++i)
	{
		const FighterState& f = s.f[i];
		for (int32_t v : { f.x, f.y, f.z, f.vx, f.vy, f.vz, f.faceX, f.faceY, f.health, f.energy, f.ult, f.rageFrames, f.stateFrame, f.stun,
			f.moveFrame, f.comboHits, f.juggle, f.blockHeld, static_cast<int32_t>(f.move), static_cast<int32_t>(f.state), static_cast<int32_t>(f.roundsWon) }) add(v);
		const ProjectileState& p = s.proj[i];
		for (int32_t v : { p.x, p.y, p.z, static_cast<int32_t>(p.life), static_cast<int32_t>(p.alive) }) add(v);
	}
	for (int32_t v : { s.timer, s.hitstop, s.freeze, s.viewX, s.viewY, static_cast<int32_t>(s.rng), static_cast<int32_t>(s.phase), s.phaseFrame }) add(v);
	return h;
}
}
