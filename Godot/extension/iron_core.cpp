#include "iron_core.h"

#include <cmath>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>

#include "Core/FightData.h"

using namespace godot;

namespace
{
String Str(const std::string& s) { return String::utf8(s.c_str()); }
std::string Std(const String& s) { return std::string(s.utf8().get_data()); }
Color ToColor(uint32_t rgb) { return Color::hex((rgb << 8) | 0xFFu); }
Vector3 Metres(float x, float y, float z) { return Vector3(x, z, y) * 0.01f; }
Vector3 Metres(const fc::V3& v) { return Metres(v.x, v.y, v.z); }
Vector3 Units(int32_t x, int32_t y, int32_t z) { return Vector3(float(x), float(z), float(y)) * (0.01f / fc::kUnit); }

// The core uses pitch/yaw/roll in a left-handed, Z-up frame; swapping Y and Z yields Godot's frame.
Basis ToBasis(const fc::Rot& r)
{
	const float d = 0.01745329252f;
	const float sp = std::sin(r.pitch * d), cp = std::cos(r.pitch * d), sy = std::sin(r.yaw * d), cy = std::cos(r.yaw * d), sr = std::sin(r.roll * d), cr = std::cos(r.roll * d);
	const Vector3 x(cp * cy, sp, cp * sy);
	const Vector3 y(sr * sp * cy - cr * sy, -sr * cp, sr * sp * sy + cr * cy);
	const Vector3 z(-(cr * sp * cy + sr * sy), cr * cp, cy * sr - cr * sp * sy);
	return Basis(x, z, y); // columns
}

Dictionary ToDict(const fc::Part& p)
{
	Dictionary d;
	d["joint"] = p.joint;
	d["shape"] = int(p.shape);
	d["transform"] = Transform3D(ToBasis(p.rot) * Basis::from_scale(Metres(p.size)), Metres(p.pos));
	d["color"] = ToColor(p.color);
	d["glow"] = p.glow;
	return d;
}
bool Valid(int slot) { return slot == 0 || slot == 1; }
}

String IronCore::load_roster(const String& base, const PackedStringArray& ids, const PackedStringArray& texts)
{
	roster.fighters.clear();
	std::string error;
	for (int i = 0; i < ids.size(); ++i)
	{
		fc::FighterDef def;
		if (!fc::ParseFighter(Std(base), def, error)) return "base.ini " + Str(error);
		if (!fc::ParseFighter(Std(texts[i]), def, error) || !fc::FinalizeFighter(def, error)) return ids[i] + String(".ini ") + Str(error);
		roster.fighters.push_back(def);
	}
	return String();
}

Dictionary IronCore::fighter_info(int index) const
{
	Dictionary d;
	ERR_FAIL_INDEX_V(index, roster.Count(), d);
	const fc::FighterDef& f = roster.fighters[size_t(index)];
	d["id"] = Str(f.id);
	d["name"] = Str(f.name);
	d["style"] = Str(f.style);
	d["difficulty"] = Str(f.difficulty);
	d["strength"] = Str(f.strength);
	d["weakness"] = Str(f.weakness);
	d["bio"] = Str(f.bio);
	d["boss"] = f.boss;
	d["health"] = f.health;
	d["primary"] = ToColor(f.primary);
	d["glow"] = ToColor(f.glow);
	float power = 0, reach = 0;
	int normals = 0;
	for (const fc::MoveDef& m : f.moves)
	{
		if (m.kind != fc::MoveKind::Normal || m.hits.empty()) continue;
		power += float(m.hits[0].damage);
		reach += float(m.hits[0].reach);
		++normals;
	}
	normals = normals ? normals : 1;
	d["rate_health"] = (f.health - 850) / 300.f;
	d["rate_power"] = (power / normals - 45.f) / 25.f;
	d["rate_speed"] = (f.walkF - 170) / 130.f;
	d["rate_reach"] = (reach / normals - 82.f) / 20.f;
	const int sp = f.FindMove("sp1"), ult = f.FindMove("ult");
	d["special"] = sp == fc::kNoMove ? String() : Str(f.moves[size_t(sp)].name);
	d["ultimate"] = ult == fc::kNoMove ? String() : Str(f.moves[size_t(ult)].name);
	return d;
}

Array IronCore::fighter_moves(int index) const
{
	Array out;
	ERR_FAIL_INDEX_V(index, roster.Count(), out);
	const fc::FighterDef& f = roster.fighters[size_t(index)];
	for (const fc::MoveDef& m : f.moves)
	{
		String command = Str(fc::DescribeCommand(m));
		if (m.commands.empty())
		{
			// Show how the follow-up is reached, e.g. "Jab > LP".
			for (const fc::MoveDef& from : f.moves)
			{
				for (const fc::ChainDef& c : from.chains)
				{
					if (c.targetId != m.id) continue;
					command = Str(from.name) + String("  >  ") + String(c.button == fc::kLP ? "LP" : c.button == fc::kHP ? "HP" : c.button == fc::kLK ? "LK" : "HK");
				}
				if (from.parryTargetId == m.id) command = String("After ") + Str(from.name);
			}
		}
		Dictionary d;
		d["name"] = Str(m.name);
		d["command"] = command;
		d["kind"] = int(m.kind);
		d["cost"] = m.cost;
		d["hits"] = int(m.hits.size());
		if (!m.hits.empty())
		{
			int damage = 0;
			for (const fc::HitDef& h : m.hits) damage += h.damage;
			const fc::HitDef& last = m.hits.back();
			d["damage"] = damage;
			d["startup"] = m.hits.front().startup;
			d["level"] = int(last.level);
			d["on_block"] = last.blockstun - (m.total - last.startup);
			d["has_advantage"] = last.level != fc::HitLevel::Throw && m.projectileSpeed == 0 && m.stance != fc::Stance::Air;
		}
		out.push_back(d);
	}
	return out;
}

Array IronCore::fighter_portrait(int index) const
{
	Array out;
	ERR_FAIL_INDEX_V(index, roster.Count(), out);
	for (const fc::Poly& p : fc::BuildPortrait(roster.fighters[size_t(index)]))
	{
		PackedVector2Array points;
		for (const fc::V3& v : p.points) points.push_back(Vector2(v.x, v.y).clamp(Vector2(), Vector2(1, 1)));
		Array item;
		item.push_back(points);
		item.push_back(ToColor(p.color));
		out.push_back(item);
	}
	return out;
}

Dictionary IronCore::stage(int index) const
{
	Dictionary d;
	ERR_FAIL_INDEX_V(index, fc::kNumStages, d);
	const fc::StageDef s = fc::BuildStage(index);
	d["name"] = Str(s.name);
	d["tagline"] = Str(s.tagline);
	d["sky"] = ToColor(s.sky);
	d["fog"] = ToColor(s.fog);
	d["sun"] = ToColor(s.sun);
	d["ambient"] = ToColor(s.ambient);
	d["sun_energy"] = s.sunIntensity;
	fc::Rot sun;
	sun.pitch = s.sunPitch;
	sun.yaw = s.sunYaw;
	d["sun_direction"] = ToBasis(sun).get_column(0);
	d["fog_density"] = s.fogDensity;
	d["weather"] = int(s.weather);
	Array parts, props, lights;
	for (const fc::StagePart& p : s.parts)
	{
		Dictionary item = ToDict(p.part);
		item["anim"] = int(p.anim);
		item["phase"] = p.phase;
		item["perimeter"] = p.perimeter;
		parts.push_back(item);
	}
	for (const fc::StageProp& p : s.props)
	{
		Array pieces;
		for (const fc::Part& piece : p.parts) pieces.push_back(ToDict(piece));
		Dictionary item;
		item["position"] = Metres(p.pos);
		item["parts"] = pieces;
		props.push_back(item);
	}
	for (const fc::StageLight& l : s.lights)
	{
		Dictionary item;
		item["position"] = Metres(l.pos);
		item["color"] = ToColor(l.color);
		item["energy"] = l.intensity;
		item["radius"] = l.radius * 0.01f;
		item["flicker"] = l.flicker;
		lights.push_back(item);
	}
	d["parts"] = parts;
	d["props"] = props;
	d["lights"] = lights;
	return d;
}

// ---------------------------------------------------------------- Simulation

void IronCore::start_match(int fighter0, int fighter1, const Dictionary& options, int64_t seed)
{
	ERR_FAIL_INDEX(fighter0, roster.Count());
	ERR_FAIL_INDEX(fighter1, roster.Count());
	rules = fc::MatchRules();
	rules.training = options.get("training", false);
	rules.skipIntro = options.get("skip_intro", rules.training);
	rules.roundsToWin = options.get("rounds_to_win", 2);
	rules.roundSeconds = rules.training ? 0 : int(options.get("round_seconds", 99));
	rules.startHealthPct0 = options.get("start_health", 100);
	const uint32_t s = uint32_t(seed) | 1u;
	fc::StartMatch(roster, rules, current, fighter0, fighter1, s);
	previous = current;
	fc::ResetAi(ai[0], s ^ 0x9E3779B9u);
	fc::ResetAi(ai[1], s ^ 0x7F4A7C15u);
	advantage = 0;
	measuring = false;
}

void IronCore::step(int input0, int input1)
{
	previous = current;
	fc::Step(roster, rules, current, fc::InputBits(input0), fc::InputBits(input1));
	// Frame advantage for the training display: who can act first after contact.
	for (int i = 0; i < current.numEvents; ++i)
	{
		const fc::Ev type = current.events[i].type;
		if (type == fc::Ev::Hit || type == fc::Ev::HeavyHit || type == fc::Ev::Block) measuring = true;
	}
	for (int i = 0; i < 2; ++i)
		if (!fc::IsActionable(previous.f[i]) && fc::IsActionable(current.f[i])) freeFrame[i] = current.frame;
	if (measuring && fc::IsActionable(current.f[0]) && fc::IsActionable(current.f[1]))
	{
		advantage = freeFrame[1] - freeFrame[0];
		measuring = false;
	}
}

int IronCore::ai_input(int player, int level)
{
	ERR_FAIL_COND_V(!Valid(player), 0);
	return fc::ThinkAi(roster, current, player, fc::AiLevel(CLAMP(level, 0, fc::kNumAiLevels - 1)), ai[player]);
}

int IronCore::block_input(int player) const
{
	ERR_FAIL_COND_V(!Valid(player), 0);
	const fc::FighterState& attacker = current.f[1 - player];
	const fc::MoveDef* move = attacker.state == fc::St::Attack ? roster.fighters[size_t(current.def[1 - player])].Move(attacker.move) : nullptr;
	const bool low = move && !move->hits.empty() && move->hits[0].level == fc::HitLevel::Low;
	return fc::kBlock | (low ? fc::kDown : 0);
}

Dictionary IronCore::snapshot() const
{
	Dictionary d;
	Array players;
	for (int i = 0; i < 2; ++i)
	{
		const fc::FighterState& f = current.f[i];
		const fc::FighterDef& def = roster.fighters[size_t(current.def[i])];
		Dictionary p;
		p["fighter"] = current.def[i];
		p["health"] = float(f.health) / def.health;
		p["energy"] = float(f.energy) / fc::kMeterMax;
		p["ult"] = float(f.ult) / fc::kMeterMax;
		p["rage"] = f.rageFrames > 0;
		p["rounds"] = f.roundsWon;
		p["state"] = int(f.state);
		p["combo"] = f.comboHits;
		p["last_hits"] = f.lastComboHits;
		p["last_damage"] = f.lastComboDamage;
		p["combo_show"] = f.comboShow;
		p["flawless"] = !f.wasDamaged;
		p["face"] = Vector3(float(f.faceX), 0, float(f.faceY)) / float(fc::kDirOne);
		// Limb trail while a strike is out
		const fc::MoveDef* move = f.state == fc::St::Attack ? def.Move(f.move) : nullptr;
		const bool striking = move && !move->hits.empty() && move->projectileSpeed == 0 && f.moveFrame >= move->hits.front().startup - 4
			&& f.moveFrame <= move->hits.back().startup + move->hits.back().active;
		p["striking"] = striking;
		p["strike_fx"] = move ? int(move->fx) : 0;
		p["strike_kind"] = move ? int(move->kind) : 0;
		const fc::ProjectileState& shot = current.proj[i];
		p["shot"] = shot.alive;
		p["shot_position"] = Units(shot.x, shot.y, shot.z);
		const fc::MoveDef* shotMove = def.Move(shot.move);
		p["shot_fx"] = shotMove ? int(shotMove->fx) : 0;
		players.push_back(p);
	}
	d["players"] = players;
	d["phase"] = int(current.phase);
	d["phase_frame"] = current.phaseFrame;
	d["seconds"] = (MAX(0, current.timer) + fc::kFps - 1) / fc::kFps;
	d["infinite"] = rules.roundSeconds <= 0;
	d["rounds_to_win"] = rules.roundsToWin;
	d["freeze"] = current.freeze;
	d["freeze_owner"] = current.freezeOwner;
	d["round_winner"] = int(current.roundWinner);
	d["match_winner"] = int(current.matchWinner);
	d["right"] = Vector3(float(current.viewX), 0, float(current.viewY)).normalized();
	d["advantage"] = advantage;
	d["distance"] = fc::Distance(current);
	return d;
}

Array IronCore::events() const
{
	Array out;
	for (int i = 0; i < current.numEvents; ++i)
	{
		const fc::Event& e = current.events[i];
		// For block-type events "who" is the defender, so the move belongs to the other fighter.
		const bool defender = e.type == fc::Ev::Block || e.type == fc::Ev::PerfectBlock || e.type == fc::Ev::Armor;
		const fc::MoveDef* move = roster.fighters[size_t(current.def[defender ? 1 - e.who : e.who])].Move(e.move);
		Dictionary d;
		d["type"] = int(e.type);
		d["who"] = int(e.who);
		d["value"] = e.value;
		d["position"] = Units(e.x, e.y, e.z);
		d["fx"] = move ? int(move->fx) : 0;
		d["kind"] = move ? int(move->kind) : -1;
		d["move"] = move ? Str(move->name) : String();
		out.push_back(d);
	}
	return out;
}

Array IronCore::debug_boxes() const
{
	Array out;
	const auto add = [&out](int kind, const Vector3& centre, const Vector3& size, const Vector3& forward)
	{
		const Vector3 side = Vector3(0, 1, 0).cross(forward);
		Dictionary d;
		d["kind"] = kind; // 0 body, 1 limb, 2 attack
		d["transform"] = Transform3D(Basis(forward * size.x, Vector3(0, size.y, 0), -side * size.z), centre);
		out.push_back(d);
	};
	for (int i = 0; i < 2; ++i)
	{
		const fc::FighterDef& def = roster.fighters[size_t(current.def[i])];
		fc::HurtVolume hurt[2];
		const int numHurt = fc::GetHurtVolumes(def, current.f[i], hurt);
		for (int k = 0; k < numHurt; ++k)
			add(k ? 1 : 0, Units(hurt[k].x, hurt[k].y, (hurt[k].zLo + hurt[k].zHi) / 2), Units(hurt[k].radius * 2, hurt[k].radius * 2, hurt[k].zHi - hurt[k].zLo), Vector3(1, 0, 0));
		fc::HitVolume hit[8];
		const int numHit = fc::GetHitVolumes(def, current.f[i], hit);
		for (int k = 0; k < numHit; ++k)
		{
			const Vector3 face = Vector3(float(hit[k].faceX), 0, float(hit[k].faceY)).normalized();
			const Vector3 size = Units(hit[k].reach, hit[k].halfWidth * 2, hit[k].zHi - hit[k].zLo);
			add(2, Units(hit[k].x, hit[k].y, (hit[k].zLo + hit[k].zHi) / 2) + face * size.x * 0.5f, size, face);
		}
	}
	return out;
}

PackedInt32Array IronCore::input_history(int player) const
{
	PackedInt32Array out;
	ERR_FAIL_COND_V(!Valid(player), out);
	const fc::FighterState& f = current.f[player];
	for (int age = 0; age < fc::kInputHistory; ++age) out.push_back(f.history[(f.histPos + fc::kInputHistory - age) % fc::kInputHistory]);
	return out;
}

// ---------------------------------------------------------------- Bodies

Array IronCore::build_body(int slot, int fighter, bool alternate_colors)
{
	Array out;
	ERR_FAIL_COND_V(!Valid(slot), out);
	ERR_FAIL_INDEX_V(fighter, roster.Count(), out);
	Body& b = bodies[slot];
	b = Body();
	b.def = roster.fighters[size_t(fighter)];
	if (alternate_colors)
	{
		const auto swap = [](uint32_t c) { return ((c & 0xFFu) << 16) | ((c >> 8) & 0xFFFFu); }; // RGB -> BRG
		b.def.primary = swap(b.def.primary);
		b.def.secondary = swap(b.def.secondary);
		b.def.glow = swap(b.def.glow);
	}
	for (const fc::Part& p : fc::BuildFighter(b.def)) out.push_back(ToDict(p));
	return out;
}

void IronCore::Show(Body& b, const fc::Pose& target, float sharpness, float delta)
{
	if (b.first) b.shown = target;
	else
	{
		// Spinning attacks start a full turn away: treat equivalent hip angles as equal before blending.
		float& yaw = b.shown.r[fc::JPelvis].yaw;
		while (target.r[fc::JPelvis].yaw - yaw > 180.f) yaw += 360.f;
		while (target.r[fc::JPelvis].yaw - yaw < -180.f) yaw -= 360.f;
		b.shown = fc::Blend(b.shown, target, 1.f - std::exp(-sharpness * delta));
	}
	b.first = false;
	b.solved = fc::SolveSkeleton(b.shown, 1.f);
}

void IronCore::animate_match(int slot, double alpha, double delta)
{
	ERR_FAIL_COND(!Valid(slot));
	Body& b = bodies[slot];
	const fc::FighterState& f = current.f[slot];
	const fc::FighterState& old = previous.f[slot];
	const float dt = float(delta);
	b.clock += dt;
	const Vector3 from = Units(old.x, old.y, old.z), to = Units(f.x, f.y, f.z);
	b.position = from.distance_to(to) > 1.5f ? to : from.lerp(to, float(alpha)); // a round reset teleports
	const bool reacting = f.state == fc::St::HitStun || f.state == fc::St::Launched;
	if (current.hitstop > 0 && reacting) b.position.x += (current.hitstop & 1 ? 0.01f : -0.01f) * float(MIN(current.hitstop, 5));
	const float target = std::atan2(float(f.faceY), float(f.faceX)) * 57.29577951f;
	float turn = std::fmod(target - b.yaw + 540.f, 360.f);
	turn = (turn < 0 ? turn + 360.f : turn) - 180.f;
	b.yaw += turn * (b.first ? 1.f : 1.f - std::exp(-22.f * dt));
	const bool sharp = f.state == fc::St::Attack || reacting || f.state == fc::St::BlockStun;
	Show(b, fc::SamplePose(b.def, f, b.clock, current.phase == fc::Phase::Intro), sharp ? 48.f : 16.f, dt);
}

void IronCore::animate_showcase(int slot, double delta, bool celebrate)
{
	ERR_FAIL_COND(!Valid(slot));
	Body& b = bodies[slot];
	const float dt = float(delta);
	b.clock += dt;
	b.celebrate = celebrate ? b.celebrate + dt : 0.f;
	fc::FighterState f;
	if (celebrate)
	{
		f.state = fc::St::Win;
		f.stateFrame = int32_t(b.celebrate * fc::kFps);
	}
	Show(b, fc::SamplePose(b.def, f, b.clock, false), 12.f, dt);
}

Dictionary IronCore::body(int slot) const
{
	Dictionary d;
	ERR_FAIL_COND_V(!Valid(slot), d);
	const Body& b = bodies[slot];
	TypedArray<Transform3D> joints;
	for (int j = 0; j < fc::JCount; ++j)
	{
		fc::V3 offset = fc::JointOffset(j);
		if (j == fc::JPelvis) offset = { b.shown.fwd, 0, b.solved.pelvisZ };
		joints.push_back(Transform3D(ToBasis(b.shown.r[j]), Metres(offset)));
	}
	fc::Rot facing;
	facing.yaw = b.yaw;
	fc::V3 strike = b.solved.handR;
	for (const fc::V3& p : { b.solved.handL, b.solved.footL, b.solved.footR })
		if (p.x > strike.x) strike = p;
	d["joints"] = joints;
	d["position"] = b.position;
	d["facing"] = ToBasis(facing);
	d["scale"] = b.def.height / 180.f;
	d["strike"] = Metres(strike);
	return d;
}

// ---------------------------------------------------------------- Audio

void IronCore::synth_start(int rate) { synth = std::make_unique<fc::Synth>(rate); }
void IronCore::synth_play(int sfx, double volume)
{
	ERR_FAIL_INDEX(sfx, fc::kNumSfx);
	if (synth) synth->Play(fc::Sfx(sfx), float(volume));
}
void IronCore::synth_music(int track)
{
	ERR_FAIL_INDEX(track, fc::kNumTracks);
	if (synth) synth->SetMusic(fc::Track(track));
}
void IronCore::synth_volumes(double music, double sfx)
{
	if (synth) synth->SetVolumes(float(music), float(sfx));
}
PackedVector2Array IronCore::synth_render(int frames)
{
	PackedVector2Array out;
	if (!synth || frames <= 0) return out;
	std::vector<float> mono(static_cast<size_t>(frames));
	synth->Render(mono.data(), frames);
	out.resize(frames);
	Vector2* w = out.ptrw();
	for (int i = 0; i < frames; ++i) w[i] = Vector2(mono[size_t(i)], mono[size_t(i)]);
	return out;
}

void IronCore::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("load_roster", "base", "ids", "texts"), &IronCore::load_roster);
	ClassDB::bind_method(D_METHOD("fighter_count"), &IronCore::fighter_count);
	ClassDB::bind_method(D_METHOD("fighter_info", "index"), &IronCore::fighter_info);
	ClassDB::bind_method(D_METHOD("fighter_moves", "index"), &IronCore::fighter_moves);
	ClassDB::bind_method(D_METHOD("fighter_portrait", "index"), &IronCore::fighter_portrait);
	ClassDB::bind_method(D_METHOD("stage", "index"), &IronCore::stage);
	ClassDB::bind_method(D_METHOD("start_match", "fighter0", "fighter1", "options", "seed"), &IronCore::start_match);
	ClassDB::bind_method(D_METHOD("step", "input0", "input1"), &IronCore::step);
	ClassDB::bind_method(D_METHOD("ai_input", "player", "level"), &IronCore::ai_input);
	ClassDB::bind_method(D_METHOD("block_input", "player"), &IronCore::block_input);
	ClassDB::bind_method(D_METHOD("snapshot"), &IronCore::snapshot);
	ClassDB::bind_method(D_METHOD("events"), &IronCore::events);
	ClassDB::bind_method(D_METHOD("debug_boxes"), &IronCore::debug_boxes);
	ClassDB::bind_method(D_METHOD("input_history", "player"), &IronCore::input_history);
	ClassDB::bind_method(D_METHOD("checksum"), &IronCore::checksum);
	ClassDB::bind_method(D_METHOD("build_body", "slot", "fighter", "alternate_colors"), &IronCore::build_body);
	ClassDB::bind_method(D_METHOD("animate_match", "slot", "alpha", "delta"), &IronCore::animate_match);
	ClassDB::bind_method(D_METHOD("animate_showcase", "slot", "delta", "celebrate"), &IronCore::animate_showcase);
	ClassDB::bind_method(D_METHOD("body", "slot"), &IronCore::body);
	ClassDB::bind_method(D_METHOD("synth_start", "rate"), &IronCore::synth_start);
	ClassDB::bind_method(D_METHOD("synth_play", "sfx", "volume"), &IronCore::synth_play);
	ClassDB::bind_method(D_METHOD("synth_music", "track"), &IronCore::synth_music);
	ClassDB::bind_method(D_METHOD("synth_volumes", "music", "sfx"), &IronCore::synth_volumes);
	ClassDB::bind_method(D_METHOD("synth_render", "frames"), &IronCore::synth_render);
}

static void Initialize(ModuleInitializationLevel level)
{
	if (level == MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(IronCore);
}
static void Uninitialize(ModuleInitializationLevel) {}

extern "C" GDExtensionBool GDE_EXPORT iron_core_init(GDExtensionInterfaceGetProcAddress get_proc_address, GDExtensionClassLibraryPtr library, GDExtensionInitialization* initialization)
{
	GDExtensionBinding::InitObject init(get_proc_address, library, initialization);
	init.register_initializer(Initialize);
	init.register_terminator(Uninitialize);
	init.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init.init();
}
