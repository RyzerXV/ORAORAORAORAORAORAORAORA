// Headless tests of the combat rules. Build and run with Tests/run_tests.sh
#include "TestUtil.h"
#include "../Source/IronClash/Presentation/FightPose.h"
#include "../Source/IronClash/Presentation/FightSynth.h"
#include <cmath>
#include <cstring>
#include <deque>
#include <functional>
#include <set>

using namespace fc;

static int gFailed = 0, gChecks = 0;
#define EXPECT(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("  FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

static Roster R;
static MatchRules Rules;

struct Sim
{
	MatchState s;
	MatchRules rules = Rules;
	std::set<int> seen[2];
	int hits = 0;
	Sim(const char* a = "kaizen", const char* b = "reina", int gapCm = 90)
	{
		StartMatch(R, rules, s, R.Find(a), R.Find(b), 99);
		s.phase = Phase::Fight;
		SetGap(gapCm);
	}
	void SetGap(int cm) { s.f[0].x = -cm * kUnit / 2; s.f[1].x = cm * kUnit / 2; }
	void Run(int frames, int p0 = 0, int p1 = 0)
	{
		for (int i = 0; i < frames; ++i)
		{
			Step(R, rules, s, static_cast<InputBits>(p0), static_cast<InputBits>(p1));
			for (int e = 0; e < s.numEvents; ++e)
			{
				seen[s.events[e].who & 1].insert(static_cast<int>(s.events[e].type));
				if (s.events[e].type == Ev::Hit || s.events[e].type == Ev::HeavyHit) ++hits;
			}
		}
	}
	bool Saw(int who, Ev e) const { return seen[who].count(static_cast<int>(e)) > 0; }
	std::string Move(int i) const { const MoveDef* m = R.fighters[static_cast<size_t>(s.def[i])].Move(s.f[i].move); return m ? m->id : ""; }
	int Lost(int i) const { return R.fighters[static_cast<size_t>(s.def[i])].health - s.f[i].health; }
};

static void Data()
{
	EXPECT(R.Count() == 9);
	for (const FighterDef& d : R.fighters)
	{
		for (const char* id : { "lp", "lp2", "lp3", "hp", "lk", "hk", "clp", "chp", "clk", "chk", "jhp", "jhk", "throw", "sp1", "sp2", "sp3", "ult" })
			EXPECT(d.FindMove(id) != kNoMove);
	}
	FighterDef bad;
	std::string error;
	EXPECT(!ParseFighter("[fighter]\nhealth=abc\n", bad, error) && error.find("line 2") == 0);
	EXPECT(!ParseFighter("[move x]\nhit=1,2,3\n", bad, error));
	EXPECT(ParseFighter("[fighter]\r\nid=x\r\n[move a]\r\nchain=lp>nope\r\n", bad, error) && !FinalizeFighter(bad, error));
}

static void Movement()
{
	Sim t("kaizen", "reina", 300);
	int32_t x = t.s.f[0].x;
	t.Run(20, kRight); EXPECT(t.s.f[0].x > x && t.s.f[0].state == St::WalkF);
	x = t.s.f[0].x; t.Run(20, kLeft); EXPECT(t.s.f[0].x < x && t.s.f[0].state == St::WalkB);
	t.Run(3, kDown); EXPECT(t.s.f[0].state == St::Crouch && t.s.f[0].crouching);
	t.Run(3); t.Run(12, kUp); EXPECT(t.s.f[0].z > 0);
	t.Run(60); EXPECT(t.s.f[0].z == 0 && t.s.f[0].state == St::Idle);
	x = t.s.f[0].x; t.Run(2, kDash); EXPECT(t.s.f[0].state == St::Dash); t.Run(20); EXPECT(t.s.f[0].x > x + 80 * kUnit);
	t.Run(2, kDash | kLeft); EXPECT(t.s.f[0].state == St::Backdash); t.Run(30);
	t.Run(3, kRight); t.Run(3); t.Run(2, kRight); EXPECT(t.s.f[0].state == St::Dash); t.Run(30);
	const int32_t y = t.s.f[0].y; t.Run(1, kSideIn); t.Run(20); EXPECT(t.s.f[0].y < y - 50 * kUnit); // camera looks towards -Y at the start
	t.Run(1, kSideOut); t.Run(20); EXPECT(std::abs(t.s.f[0].y - y) < 40 * kUnit);
	// Right-hand player walks forward with "left"
	x = t.s.f[1].x; t.Run(10, 0, kLeft); EXPECT(t.s.f[1].state == St::WalkF);
}

static void ComboString()
{
	Sim t;
	t.Run(2, kLP); t.Run(12); EXPECT(t.Move(0) == "lp");
	t.Run(2, kLP); t.Run(4); EXPECT(t.Move(0) == "lp2"); t.Run(12);
	t.Run(2, kHP); t.Run(4); EXPECT(t.Move(0) == "lp3"); t.Run(20);
	EXPECT(t.hits == 3);
	EXPECT(t.s.f[0].lastComboHits == 3);
	EXPECT(t.s.f[0].lastComboDamage == t.Lost(1));
	EXPECT(t.Lost(1) == 30 + 34 + 66 * 90 / 100 || t.Saw(0, Ev::Critical)); // third hit is scaled
	t.Run(60); EXPECT(t.s.f[0].comboHits == 0);

	Sim k; k.Run(2, kLK); k.Run(14); k.Run(2, kHK); k.Run(60);
	EXPECT(k.s.f[0].lastComboHits == 2);
	EXPECT(Distance(k.s) > 150); // knocked back
}

static void CommandInputs()
{
	Sim t;
	t.Run(3, kDown); t.Run(2, kRight); t.Run(1, kRight | kHP); t.Run(1);
	EXPECT(t.Move(0) == "sp1"); EXPECT(t.s.f[0].energy == 200);
	Sim r; // mirrored for the right-hand player
	r.Run(3, 0, kDown); r.Run(2, 0, kLeft); r.Run(1, 0, kLeft | kHK); r.Run(1);
	EXPECT(r.Move(1) == "sp1");
	Sim d("kaizen", "reina", 250);
	d.Run(3, kRight); d.Run(2); d.Run(2, kRight); d.Run(4, kRight); d.Run(1, kRight | kHK); d.Run(3);
	EXPECT(d.Move(0) == "dashkick"); d.Run(20); EXPECT(d.hits == 1);
	Sim c; c.Run(2, kDown); c.Run(1, kDown | kHP); c.Run(1, kDown); EXPECT(c.Move(0) == "chp");
	Sim b; b.Run(1, kSpecial); b.Run(1); EXPECT(b.Move(0) == "sp1");
	Sim n; n.s.f[0].energy = 0; n.Run(1, kSpecial); n.Run(1); EXPECT(n.Move(0).empty() && n.Saw(0, Ev::NoEnergy));
	// Input buffer: a button pressed just before recovery ends comes out on the first free frame
	Sim i("kaizen", "reina", 400); i.Run(1, kHP); int guard = 0;
	while (i.s.f[0].moveFrame < 37 && ++guard < 100) i.Run(1);
	const int stamp = i.s.f[0].moveStamp; i.Run(1, kLK); i.Run(6); EXPECT(i.s.f[0].moveStamp == stamp + 1 && i.Move(0) == "lk");
	// Special cancel
	Sim x; x.Run(1, kHP); x.Run(16); EXPECT(x.hits == 1); x.Run(1, kSpecial); x.Run(12); EXPECT(x.Move(0) == "sp1"); x.Run(30); EXPECT(x.s.f[0].lastComboHits == 2);
}

static void Blocking()
{
	Sim t; t.Run(10, 0, kBlock); t.Run(1, kHP, kBlock); t.Run(30, 0, kBlock);
	EXPECT(t.Lost(1) == 0 && t.Saw(1, Ev::Block)); EXPECT(t.s.f[1].energy > 400);
	Sim low; low.Run(10, 0, kBlock); low.Run(2, kDown, kBlock); low.Run(1, kDown | kLK, kBlock); low.Run(25, 0, kBlock); EXPECT(low.Lost(1) > 0);
	Sim lowOk; lowOk.Run(10, 0, kBlock | kDown); lowOk.Run(2, kDown, kBlock | kDown); lowOk.Run(1, kDown | kLK, kBlock | kDown); lowOk.Run(25, 0, kBlock | kDown); EXPECT(lowOk.Lost(1) == 0);
	Sim mid; mid.Run(10, 0, kBlock | kDown); mid.Run(1, kHP, kBlock | kDown); mid.Run(25, 0, kBlock | kDown); EXPECT(mid.Lost(1) > 0);
	Sim high; high.Run(10, 0, kDown); high.Run(1, kLP, kDown); high.Run(25, 0, kDown); EXPECT(high.Lost(1) == 0 && !high.Saw(1, Ev::Block)); // ducked
	Sim p; p.Run(1, kHP); p.Run(12); p.Run(20, 0, kBlock); EXPECT(p.Saw(1, Ev::PerfectBlock));
	Sim chip; chip.Run(10, 0, kBlock); chip.Run(1, kSpecial, kBlock); chip.Run(30, 0, kBlock); EXPECT(chip.Lost(1) > 0 && chip.Lost(1) < 20);
	Sim gc; gc.Run(10, 0, kBlock); gc.Run(1, kHP, kBlock); while (gc.s.f[1].state != St::BlockStun && gc.s.frame < 90) gc.Run(1, 0, kBlock);
	gc.Run(9, 0, kBlock); gc.Run(1, 0, kBlock | kLeft | kHP); gc.Run(30); EXPECT(gc.Lost(0) > 0);
}

static void Throws()
{
	Sim t("kaizen", "reina", 80); t.Run(1, kGrab); t.Run(70); EXPECT(t.Lost(1) == 105 && t.Saw(0, Ev::ThrowConnect));
	Sim b("kaizen", "reina", 80); b.Run(5, 0, kBlock); b.Run(1, kGrab, kBlock); b.Run(70, 0, kBlock); EXPECT(b.Lost(1) == 105); // beats block
	Sim e("kaizen", "reina", 80); e.Run(1, kGrab); while (e.s.f[1].state != St::Thrown && e.s.frame < 60) e.Run(1);
	e.Run(8); e.Run(1, 0, kGrab); e.Run(20); EXPECT(e.Saw(1, Ev::ThrowEscape) && e.Lost(1) == 0);
	Sim both; both.Run(1, kGrab, kGrab); both.Run(40); EXPECT(both.Lost(0) == 0 && both.Lost(1) == 0);
	Sim j; j.Run(8, 0, kUp); j.Run(1, kGrab); j.Run(40); EXPECT(j.Lost(1) == 0); // cannot grab a jumper
}

static void SidestepAndWhiff()
{
	int evaded = 0;
	for (int start = 0; start < 14; ++start)
	{
		Sim t("kaizen", "reina", 100);
		t.Run(1, kHP); t.Run(start); t.Run(1, 0, kSideIn); t.Run(30);
		if (t.Lost(1) == 0) ++evaded;
	}
	EXPECT(evaded >= 3 && evaded <= 11); // works, but needs timing
}

static void CounterPunishCritParry()
{
	Sim c; c.Run(1, 0, kHK); c.Run(5); c.Run(1, kLP); c.Run(20); EXPECT(c.Saw(0, Ev::Counter)); EXPECT(c.Lost(1) == 36);
	Sim p("kaizen", "reina", 230); p.Run(1, 0, kHK); p.Run(26); p.SetGap(90); p.Run(1, kLP); p.Run(16); EXPECT(p.Saw(0, Ev::Punish));
	Sim q("ronin", "reina"); q.Run(1, 0, kLP); q.Run(1, kLeft | kSpecial); q.Run(60); EXPECT(q.Saw(0, Ev::Parry) && q.Lost(1) >= 110 && q.Lost(0) == 0);
	int crits = 0;
	for (uint32_t seed = 1; seed < 1500; ++seed)
	{
		Sim t("ronin", "titan"); t.s.rng = seed * 2654435761u; t.Run(1, kHP); t.Run(25); crits += t.Saw(0, Ev::Critical);
	}
	EXPECT(crits > 130 && crits < 290); // 14 %
	Sim a("titan", "reina"); a.Run(1, kSpecial); a.Run(5); a.Run(1, 0, kLP); a.Run(40); EXPECT(a.Saw(0, Ev::Armor) && a.Lost(1) > 0);
}

static void UltimateAndRage()
{
	for (int i = 0; i < R.Count(); ++i)
	{
		Sim t(R.fighters[static_cast<size_t>(i)].id.c_str(), "kaizen", 100);
		t.Run(1, kUlt); t.Run(2); EXPECT(t.Move(0).empty());
		t.s.f[0].ult = kMeterMax;
		t.Run(20); t.Run(1, kSpecial); t.Run(1, kSpecial | kHP); t.Run(1);
		EXPECT(t.Move(0) == "ult" && t.Saw(0, Ev::UltStart));
		t.Run(280);
		EXPECT(t.Lost(1) >= 220 && t.Lost(1) <= 400);
		if (t.Lost(1) < 220 || t.Lost(1) > 400) std::printf("    %s ult damage %d\n", R.fighters[static_cast<size_t>(i)].id.c_str(), t.Lost(1));
		EXPECT(t.s.f[0].ult < kMeterMax);
	}
	Sim r; r.s.f[1].health = 200; r.Run(1, kLP); r.Run(20); EXPECT(r.Saw(1, Ev::RageStart) && r.s.f[1].rageFrames > 0);
	const int before = r.s.f[0].health; r.Run(60); r.SetGap(90); r.Run(1, 0, kLP); r.Run(20); EXPECT(before - r.s.f[0].health == 28 * 120 / 100);
	r.Run(700); EXPECT(r.s.f[1].rageFrames == 0 && r.s.f[1].rageUsed);
}

static void ProjectilesAndWalls()
{
	Sim t("vortex", "kaizen", 500); t.Run(1, kSpecial); t.Run(70); EXPECT(t.Lost(1) > 0);
	Sim b("vortex", "vortex", 600); b.Run(1, kSpecial, kSpecial); b.Run(90); EXPECT(b.Lost(0) == 0 && b.Lost(1) == 0); // cancel out
	Sim s("vortex", "kaizen", 500); s.Run(1, kSpecial); s.Run(24); s.Run(1, 0, kSideIn); s.Run(60); EXPECT(s.Lost(1) == 0);
	Sim w; w.s.f[0].x = 780 * kUnit; w.s.f[1].x = 870 * kUnit; w.Run(1, kRight | kHP); w.Run(50); EXPECT(w.Saw(1, Ev::WallHit));
	EXPECT(w.s.f[1].x <= w.rules.stageHalfLength * kUnit);
}

static void RoundsAndMatch()
{
	Sim t; t.s.f[1].health = 5; t.Run(1, kLP); t.Run(20);
	EXPECT(t.Saw(0, Ev::KO) && t.Saw(0, Ev::Perfect) && t.s.phase == Phase::RoundOver && t.s.f[0].roundsWon == 1);
	t.Run(400); EXPECT(t.s.round == 2 && t.s.f[1].health == R.fighters[1].health);
	while (t.s.phase != Phase::Fight) t.Run(1);
	t.s.f[1].health = 5; t.SetGap(90); t.Run(1, kLP); t.Run(420); EXPECT(t.s.phase == Phase::MatchOver && t.s.matchWinner == 0);

	Sim time; time.s.timer = 5; time.s.f[0].health -= 100; time.Run(10); EXPECT(time.Saw(0, Ev::TimeUp) && time.s.roundWinner == 1);
	Sim draw("kaizen", "kaizen"); draw.s.timer = 5; draw.Run(10); EXPECT(draw.s.roundWinner == 2 && draw.s.f[0].roundsWon == 1 && draw.s.f[1].roundsWon == 1);
	Sim dbl("kaizen", "kaizen"); dbl.s.f[0].health = dbl.s.f[1].health = 5; dbl.Run(1, kLP, kLP); dbl.Run(30); EXPECT(dbl.s.roundWinner == 2);
	Sim full; EXPECT(Rules.roundSeconds == 99 && full.s.timer == 99 * 60);

	Sim tr; tr.rules.training = true; tr.s.f[1].health = 20; tr.Run(1, kHP); tr.Run(20); EXPECT(tr.s.phase == Phase::Fight && tr.s.f[1].health >= 1);
	tr.Run(300); EXPECT(tr.s.f[1].health == R.fighters[1].health && tr.s.f[0].ult == kMeterMax);
}

// What you see must be what hits: on its first active frame every strike has a limb near the end of the hitbox.
static void AnimationsMatchHitboxes()
{
	for (const FighterDef& d : R.fighters)
	{
		for (size_t mi = 0; mi < d.moves.size(); ++mi)
		{
			const MoveDef& m = d.moves[mi];
			EXPECT(HasAnim(m.anim) || m.hits.empty());
			if (m.hits.empty() || m.projectileSpeed > 0) continue;
			for (const HitDef& h : m.hits)
			{
				FighterState f;
				f.state = St::Attack;
				f.move = static_cast<int16_t>(mi);
				f.moveFrame = h.startup;
				f.z = m.stance == Stance::Air ? 1 : 0;
				const Skeleton s = SolveSkeleton(SamplePose(d, f, 0, false), static_cast<float>(d.height) / 180.f);
				float best = -1000;
				for (const V3& p : { s.handL, s.handR, s.footL, s.footR, s.joint[JForeL], s.joint[JForeR], s.joint[JShinL], s.joint[JShinR], s.joint[JArmR] })
				{
					if (p.z > static_cast<float>(h.zLo - 15) && p.z < static_cast<float>(h.zHi + 15) && std::fabs(p.y) < 50) best = std::fmax(best, p.x);
				}
				// Ultimates and blades may reach further than the body: effects and the katana cover the rest.
				const float need = m.kind == MoveKind::Ultimate || m.fx == Fx::Slash ? 0.5f : 0.7f;
				const bool ok = best >= need * static_cast<float>(h.reach) && best <= static_cast<float>(h.reach + 48);
				EXPECT(ok);
				if (!ok) std::printf("    %s/%s reach %d, limb at %.0f\n", d.id.c_str(), m.id.c_str(), h.reach, static_cast<double>(best));
			}
		}
	}
}

static void SynthProducesSaneAudio()
{
	Synth synth(48000);
	std::vector<float> buffer(4800);
	for (int m = 0; m < kNumTracks; ++m)
	{
		synth.SetMusic(static_cast<Track>(m));
		for (int i = 0; i < kNumSfx; ++i) synth.Play(static_cast<Sfx>(i), 1.f);
		double energy = 0;
		bool ok = true;
		for (int b = 0; b < 40; ++b)
		{
			synth.Render(buffer.data(), static_cast<int>(buffer.size()));
			for (float v : buffer) { ok = ok && std::isfinite(v) && std::fabs(v) <= 1.f; energy += static_cast<double>(v) * v; }
		}
		EXPECT(ok);
		EXPECT(energy > 1.0);
	}
}

static void RunAi(MatchState& s, AiState ai[2], AiLevel a, AiLevel b)
{
	const InputBits p0 = ThinkAi(R, s, 0, a, ai[0]);
	const InputBits p1 = ThinkAi(R, s, 1, b, ai[1]);
	Step(R, Rules, s, p0, p1);
}

static void InvariantsUnderRandomInput()
{
	uint32_t rng = 12345;
	const auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
	bool ok = true;
	int infinite = 0;
	for (int g = 0; g < 81; ++g)
	{
		MatchState s;
		StartMatch(R, Rules, s, g % 9, g / 9, rnd());
		InputBits in[2] = { 0, 0 };
		for (int f = 0; f < 5000 && s.phase != Phase::MatchOver; ++f)
		{
			for (InputBits& i : in) if (rnd() % 5 == 0) i = static_cast<InputBits>(rnd() & rnd() & 0x7FFF);
			Step(R, Rules, s, in[0], in[1]);
			for (const FighterState& x : s.f)
			{
				ok = ok && std::abs(x.x) <= 900 * kUnit && std::abs(x.y) <= 600 * kUnit && x.z >= 0 && x.z < 600 * kUnit;
				ok = ok && x.health >= 0 && x.energy >= 0 && x.energy <= kMeterMax && x.ult >= 0 && x.ult <= kMeterMax;
				if (x.comboHits > 20) ++infinite;
			}
			ok = ok && s.numEvents < kMaxEvents;
		}
	}
	EXPECT(ok);
	EXPECT(infinite == 0);
}

static void DeterminismAndRollback()
{
	MatchState a, b;
	StartMatch(R, Rules, a, 0, 6, 77);
	b = a;
	AiState aiA[2], aiB[2];
	for (int i = 0; i < 2; ++i) { ResetAi(aiA[i], 5u + i); ResetAi(aiB[i], 5u + i); }
	bool same = true;
	for (int f = 0; f < 4000; ++f) { RunAi(a, aiA, AiLevel::Hard, AiLevel::Hard); RunAi(b, aiB, AiLevel::Hard, AiLevel::Hard); same = same && Checksum(a) == Checksum(b); }
	EXPECT(same);

	// Two peers with 6 frames of one-way latency must end in the same state as a lockstep run.
	MatchState init;
	StartMatch(R, Rules, init, 2, 7, 31);
	static RollbackSession peer[2];
	for (int i = 0; i < 2; ++i) peer[i].Start(&R, Rules, init, i);
	struct Packet { int due, frame; InputBits input; };
	std::deque<Packet> wire[2];
	std::vector<InputBits> log[2];
	uint32_t rng = 9;
	InputBits cur[2] = { 0, 0 };
	const auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
	for (int tick = 0; tick < 6000; ++tick)
	{
		for (int i = 0; i < 2; ++i)
		{
			while (!wire[i].empty() && wire[i].front().due <= tick) { peer[i].AddRemoteInput(wire[i].front().frame, wire[i].front().input); wire[i].pop_front(); }
			if (rnd() % 8 == 0) cur[i] = static_cast<InputBits>(rnd() & rnd() & 0x7FFF);
			const int f = peer[i].LocalInputFrame();
			if (peer[i].Advance(cur[i])) { wire[1 - i].push_back({ tick + 6, f, cur[i] }); log[i].push_back(cur[i]); }
		}
	}
	for (int i = 0; i < 2; ++i) { while (!wire[i].empty()) { peer[i].AddRemoteInput(wire[i].front().frame, wire[i].front().input); wire[i].pop_front(); } peer[i].Flush(); }
	MatchState ref = init;
	for (int f = 0; f < peer[0].Frame(); ++f)
	{
		const auto in = [&](int p) { return f < 2 ? InputBits(0) : log[p][static_cast<size_t>(f - 2)]; };
		Step(R, Rules, ref, in(0), in(1));
	}
	EXPECT(peer[0].Frame() == peer[1].Frame());
	EXPECT(Checksum(peer[0].State()) == Checksum(peer[1].State()));
	EXPECT(Checksum(peer[0].State()) == Checksum(ref));
	EXPECT(peer[0].ResimulatedFrames() > 0);
	std::printf("    rollback: %d frames, %d resimulated\n", peer[0].Frame(), peer[0].ResimulatedFrames());
}

static void AiDifficultyOrder()
{
	for (int lvl = 0; lvl + 1 < kNumAiLevels; ++lvl)
	{
		int winsHigh = 0, games = 0;
		for (uint32_t g = 0; g < 48; ++g)
		{
			MatchState s;
			const int def = static_cast<int>(g % 8);
			StartMatch(R, Rules, s, def, def, g * 97 + 1);
			AiState ai[2]; ResetAi(ai[0], g * 31 + 1); ResetAi(ai[1], g * 57 + 2);
			const int hi = static_cast<int>(g / 8) & 1;
			for (int f = 0; f < 60000 && s.phase != Phase::MatchOver; ++f) RunAi(s, ai, static_cast<AiLevel>(hi == 0 ? lvl + 1 : lvl), static_cast<AiLevel>(hi == 0 ? lvl : lvl + 1));
			++games;
			winsHigh += s.matchWinner == hi;
		}
		std::printf("    AI level %d beats level %d in %d/%d matches\n", lvl + 1, lvl, winsHigh, games);
		EXPECT(winsHigh * 100 >= games * 65);
	}
}

int main(int argc, char** argv)
{
	R = LoadRoster(argc > 1 ? argv[1] : "Content/Data/Fighters");
	const std::pair<const char*, void (*)()> tests[] = {
		{ "Data", Data }, { "Movement", Movement }, { "ComboString", ComboString }, { "CommandInputs", CommandInputs }, { "Blocking", Blocking },
		{ "Throws", Throws }, { "SidestepAndWhiff", SidestepAndWhiff }, { "CounterPunishCritParry", CounterPunishCritParry },
		{ "UltimateAndRage", UltimateAndRage }, { "ProjectilesAndWalls", ProjectilesAndWalls }, { "RoundsAndMatch", RoundsAndMatch },
		{ "AnimationsMatchHitboxes", AnimationsMatchHitboxes }, { "SynthProducesSaneAudio", SynthProducesSaneAudio },
		{ "InvariantsUnderRandomInput", InvariantsUnderRandomInput }, { "DeterminismAndRollback", DeterminismAndRollback }, { "AiDifficultyOrder", AiDifficultyOrder } };
	for (const auto& t : tests)
	{
		const int before = gFailed;
		t.second();
		std::printf("%s %s\n", gFailed == before ? "[ ok ]" : "[FAIL]", t.first);
	}
	std::printf("%d checks, %d failed\n", gChecks, gFailed);
	return gFailed ? 1 : 0;
}
