#include "FightData.h"

#include <algorithm>
#include <cstdlib>

namespace fc
{
namespace
{
std::string Trim(const std::string& s)
{
	const size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return std::string();
	return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::vector<std::string> Split(const std::string& s, char sep)
{
	std::vector<std::string> parts;
	size_t start = 0;
	for (;;)
	{
		const size_t at = s.find(sep, start);
		const std::string part = Trim(s.substr(start, at == std::string::npos ? std::string::npos : at - start));
		if (!part.empty()) parts.push_back(part);
		if (at == std::string::npos) return parts;
		start = at + 1;
	}
}

bool ToInt(const std::string& s, int& out)
{
	char* end = nullptr;
	const long v = std::strtol(s.c_str(), &end, 10);
	if (s.empty() || *end != 0) return false;
	out = static_cast<int>(v);
	return true;
}

template <typename T, size_t N>
bool Lookup(const std::string& key, const std::pair<const char*, T> (&table)[N], T& out)
{
	for (const auto& row : table)
	{
		if (key == row.first) { out = row.second; return true; }
	}
	return false;
}

const std::pair<const char*, InputBits> kButtonNames[] = {
	{ "lp", kLP }, { "hp", kHP }, { "lk", kLK }, { "hk", kHK }, { "sp", kSpecial }, { "ult", kUlt }, { "grab", kGrab } };
const std::pair<const char*, Motion> kMotionNames[] = {
	{ "f", Motion::Fwd }, { "b", Motion::Back }, { "d", Motion::Down }, { "u", Motion::Up }, { "ff", Motion::FF },
	{ "bb", Motion::BB }, { "qcf", Motion::QCF }, { "qcb", Motion::QCB } };
const std::pair<const char*, HitLevel> kLevelNames[] = {
	{ "H", HitLevel::High }, { "M", HitLevel::Mid }, { "L", HitLevel::Low }, { "T", HitLevel::Throw } };
const std::pair<const char*, React> kReactNames[] = {
	{ "stagger", React::Stagger }, { "knockback", React::Knockback }, { "knockdown", React::Knockdown },
	{ "launch", React::Launch }, { "freeze", React::Freeze } };
const std::pair<const char*, Stance> kStanceNames[] = {
	{ "stand", Stance::Stand }, { "crouch", Stance::Crouch }, { "air", Stance::Air },
	{ "guardcancel", Stance::GuardCancel }, { "none", Stance::None } };
const std::pair<const char*, MoveKind> kKindNames[] = {
	{ "normal", MoveKind::Normal }, { "special", MoveKind::Special }, { "ultimate", MoveKind::Ultimate }, { "throw", MoveKind::Throw } };
const std::pair<const char*, Fx> kFxNames[] = {
	{ "none", Fx::None }, { "lightning", Fx::Lightning }, { "crimson", Fx::Crimson }, { "earth", Fx::Earth },
	{ "shadow", Fx::Shadow }, { "fire", Fx::Fire }, { "ice", Fx::Ice }, { "slash", Fx::Slash }, { "energy", Fx::Energy } };

bool ParseCommand(const std::string& text, MoveCommand& out)
{
	const std::vector<std::string> parts = Split(text, '+');
	if (parts.empty() || parts.size() > 2) return false;
	if (parts.size() == 2 && !Lookup(parts[0], kMotionNames, out.motion)) return false;
	return Lookup(parts.back(), kButtonNames, out.button);
}

bool ParseInts(const std::string& value, std::initializer_list<int*> targets)
{
	const std::vector<std::string> parts = Split(value, ',');
	if (parts.size() != targets.size()) return false;
	size_t i = 0;
	for (int* t : targets)
	{
		if (!ToInt(parts[i++], *t)) return false;
	}
	return true;
}

// startup, active, reach, halfWidth, zLo, zHi, level, damage, hitstun, blockstun, push, launch, reaction
bool ParseHit(const std::string& value, HitDef& h)
{
	const std::vector<std::string> p = Split(value, ',');
	return p.size() == 13 && ToInt(p[0], h.startup) && ToInt(p[1], h.active) && ToInt(p[2], h.reach) && ToInt(p[3], h.halfWidth)
		&& ToInt(p[4], h.zLo) && ToInt(p[5], h.zHi) && Lookup(p[6], kLevelNames, h.level) && ToInt(p[7], h.damage)
		&& ToInt(p[8], h.hitstun) && ToInt(p[9], h.blockstun) && ToInt(p[10], h.push) && ToInt(p[11], h.launch)
		&& Lookup(p[12], kReactNames, h.react);
}

bool SetFighterKey(FighterDef& d, const std::string& key, const std::string& v)
{
	const std::pair<const char*, std::string*> strings[] = {
		{ "id", &d.id }, { "name", &d.name }, { "style", &d.style }, { "difficulty", &d.difficulty }, { "strength", &d.strength },
		{ "weakness", &d.weakness }, { "bio", &d.bio }, { "hairstyle", &d.hairStyle }, { "idle", &d.idleAnim },
		{ "win", &d.winAnim }, { "lose", &d.loseAnim } };
	std::string* s = nullptr;
	if (Lookup(key, strings, s)) { *s = v; return true; }

	const std::pair<const char*, int*> ints[] = {
		{ "health", &d.health }, { "crit", &d.critPercent }, { "radius", &d.radius }, { "height", &d.height },
		{ "sidespeed", &d.sideSpeed }, { "sideframes", &d.sideFrames }, { "bulk", &d.bulk } };
	int* n = nullptr;
	if (Lookup(key, ints, n)) return ToInt(v, *n);

	const std::pair<const char*, uint32_t*> colors[] = {
		{ "primary", &d.primary }, { "secondary", &d.secondary }, { "skin", &d.skin }, { "hair", &d.hair }, { "glow", &d.glow } };
	uint32_t* c = nullptr;
	if (Lookup(key, colors, c))
	{
		char* end = nullptr;
		*c = static_cast<uint32_t>(std::strtoul(v.c_str(), &end, 16));
		return v.size() == 6 && *end == 0;
	}
	if (key == "walk") return ParseInts(v, { &d.walkF, &d.walkB });
	if (key == "dash") return ParseInts(v, { &d.dashSpeed, &d.dashFrames });
	if (key == "backdash") return ParseInts(v, { &d.backdashSpeed, &d.backdashFrames, &d.backdashInvuln });
	if (key == "jump") return ParseInts(v, { &d.jumpVel, &d.jumpFwd });
	if (key == "accessories") { d.accessories = Split(v, ','); return true; }
	if (key == "boss") { d.boss = v == "1"; return true; }
	return false;
}

bool SetMoveKey(MoveDef& m, const std::string& key, const std::string& v, bool& hitsReset)
{
	if (key == "name") { m.name = v; return true; }
	if (key == "anim") { m.anim = v; return true; }
	if (key == "kind") return Lookup(v, kKindNames, m.kind);
	if (key == "stance") return Lookup(v, kStanceNames, m.stance);
	if (key == "fx") return Lookup(v, kFxNames, m.fx);
	if (key == "total") return ToInt(v, m.total);
	if (key == "cost") return ToInt(v, m.cost);
	if (key == "lift") return ToInt(v, m.lift);
	if (key == "track") return ToInt(v, m.track);
	if (key == "escape") return ToInt(v, m.escape);
	if (key == "cinematic") return ToInt(v, m.cinematic);
	if (key == "whiffchain") { m.whiffChain = v == "1"; return true; }
	if (key == "cancel") return ParseInts(v, { &m.cancelFrom, &m.cancelTo });
	if (key == "move") return ParseInts(v, { &m.moveFrom, &m.moveTo, &m.moveSpeed });
	if (key == "invuln") return ParseInts(v, { &m.invulnFrom, &m.invulnTo });
	if (key == "armor") return ParseInts(v, { &m.armorFrom, &m.armorTo });
	if (key == "projectile") return ParseInts(v, { &m.projectileSpeed, &m.projectileLife });
	if (key == "parry")
	{
		const std::vector<std::string> p = Split(v, ',');
		if (p.size() != 3 || !ToInt(p[0], m.parryFrom) || !ToInt(p[1], m.parryTo)) return false;
		m.parryTargetId = p[2];
		return true;
	}
	if (key == "hit")
	{
		if (hitsReset) { m.hits.clear(); hitsReset = false; }
		HitDef h;
		if (!ParseHit(v, h)) return false;
		m.hits.push_back(h);
		return true;
	}
	if (key == "cmd")
	{
		m.commands.clear();
		for (const std::string& part : Split(v, ','))
		{
			MoveCommand c;
			if (!ParseCommand(part, c)) return false;
			m.commands.push_back(c);
		}
		return true;
	}
	if (key == "chain")
	{
		m.chains.clear();
		for (const std::string& part : Split(v, ','))
		{
			const std::vector<std::string> kv = Split(part, '>');
			ChainDef c;
			if (kv.size() != 2 || !Lookup(kv[0], kButtonNames, c.button)) return false;
			c.targetId = kv[1];
			m.chains.push_back(c);
		}
		return true;
	}
	return false;
}
}

int FighterDef::FindMove(const std::string& moveId) const
{
	for (size_t i = 0; i < moves.size(); ++i)
	{
		if (moves[i].id == moveId) return static_cast<int>(i);
	}
	return kNoMove;
}

int Roster::Find(const std::string& id) const
{
	for (size_t i = 0; i < fighters.size(); ++i)
	{
		if (fighters[i].id == id) return static_cast<int>(i);
	}
	return -1;
}

bool ParseFighter(const std::string& text, FighterDef& out, std::string& error)
{
	int moveIndex = kNoMove;
	bool inFighter = false;
	bool hitsReset = false;
	int lineNo = 0;
	size_t pos = 0;
	while (pos <= text.size())
	{
		size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		std::string line = Trim(text.substr(pos, end - pos));
		pos = end + 1;
		++lineNo;
		if (lineNo == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line = Trim(line.substr(3));
		if (line.empty() || line[0] == ';' || line[0] == '#') continue;

		bool ok = false;
		if (line == "[fighter]") { inFighter = true; moveIndex = kNoMove; ok = true; }
		else if (line.compare(0, 6, "[move ") == 0 && line.back() == ']')
		{
			const std::string id = Trim(line.substr(6, line.size() - 7));
			inFighter = false;
			moveIndex = out.FindMove(id);
			if (moveIndex == kNoMove)
			{
				moveIndex = static_cast<int>(out.moves.size());
				out.moves.emplace_back();
				out.moves.back().id = id;
				out.moves.back().name = id;
			}
			hitsReset = true; // the first hit= in an override replaces the inherited hits
			ok = !id.empty();
		}
		else
		{
			const size_t eq = line.find('=');
			if (eq != std::string::npos)
			{
				const std::string key = Trim(line.substr(0, eq));
				const std::string value = Trim(line.substr(eq + 1));
				if (inFighter) ok = SetFighterKey(out, key, value);
				else if (moveIndex != kNoMove) ok = SetMoveKey(out.moves[static_cast<size_t>(moveIndex)], key, value, hitsReset);
			}
		}
		if (!ok)
		{
			error = "line " + std::to_string(lineNo) + ": cannot parse '" + line + "'";
			return false;
		}
	}
	return true;
}

bool FinalizeFighter(FighterDef& def, std::string& error)
{
	const auto fail = [&](const MoveDef& m, const std::string& why)
	{
		error = def.id + "/" + m.id + ": " + why;
		return false;
	};
	if (def.id.empty() || def.health <= 0) { error = "fighter without id or health"; return false; }
	for (MoveDef& m : def.moves)
	{
		for (ChainDef& c : m.chains)
		{
			c.target = def.FindMove(c.targetId);
			if (c.target == kNoMove) return fail(m, "unknown chain target " + c.targetId);
		}
		if (!m.parryTargetId.empty())
		{
			m.parryTarget = def.FindMove(m.parryTargetId);
			if (m.parryTarget == kNoMove) return fail(m, "unknown parry target " + m.parryTargetId);
		}
		if (m.hits.size() > 8) return fail(m, "more than 8 hits");
		for (const HitDef& h : m.hits)
		{
			if (h.startup < 1 || h.active < 1 || h.startup + h.active - 1 > m.total) return fail(m, "active frames outside the move");
			if (h.zLo >= h.zHi || h.reach <= 0) return fail(m, "empty hitbox");
		}
		if (m.kind == MoveKind::Throw && m.hits.empty()) return fail(m, "throw without hit");
		if (m.projectileSpeed > 0 && (m.hits.empty() || m.projectileLife <= 0)) return fail(m, "projectile without hit or life");
	}
	return true;
}

std::string DescribeCommand(const MoveDef& move)
{
	if (move.commands.empty()) return "Combo";
	const MoveCommand& c = move.commands.front();
	std::string s;
	switch (c.motion)
	{
	case Motion::None: break;
	case Motion::Fwd: s = "Forward + "; break;
	case Motion::Back: s = "Back + "; break;
	case Motion::Down: s = "Down + "; break;
	case Motion::Up: s = "Up + "; break;
	case Motion::FF: s = "Forward, Forward + "; break;
	case Motion::BB: s = "Back, Back + "; break;
	case Motion::QCF: s = "Down, Forward + "; break;
	case Motion::QCB: s = "Down, Back + "; break;
	}
	switch (c.button)
	{
	case kLP: s += "LP"; break;
	case kHP: s += "HP"; break;
	case kLK: s += "LK"; break;
	case kHK: s += "HK"; break;
	case kSpecial: s += "SPECIAL"; break;
	case kUlt: s += "ULTIMATE (SPECIAL+HP)"; break;
	case kGrab: s += "GRAB"; break;
	default: break;
	}
	if (move.stance == Stance::Crouch) s = "Crouch, " + s;
	if (move.stance == Stance::Air) s = "Air, " + s;
	if (move.stance == Stance::GuardCancel) s = "While blocking, " + s;
	return s;
}
}
