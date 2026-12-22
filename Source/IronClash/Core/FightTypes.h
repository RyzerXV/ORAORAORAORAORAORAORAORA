// IRON CLASH - engine-independent combat core.
// Rules for everything in Core/: no Unreal includes, integers only inside the
// simulation, no global mutable state. That is what makes it deterministic,
// unit-testable outside the editor, and safe to rewind for rollback netcode.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fc
{
constexpr int kFps = 60;
constexpr int kUnit = 100;         // fixed point: 100 units = 1 cm
constexpr int kDirOne = 1024;      // fixed point: length of a unit direction vector
constexpr int kMeterMax = 1000;
constexpr int kInputHistory = 40;
constexpr int kMaxEvents = 24;
constexpr int kNoMove = -1;

// ---------------------------------------------------------------- Input
enum Btn : uint16_t
{
	kUp = 1 << 0,
	kDown = 1 << 1,
	kLeft = 1 << 2,   // screen-relative; the core converts to forward/back
	kRight = 1 << 3,
	kLP = 1 << 4,
	kHP = 1 << 5,
	kLK = 1 << 6,
	kHK = 1 << 7,
	kBlock = 1 << 8,
	kGrab = 1 << 9,
	kSideIn = 1 << 10,  // sidestep into the background
	kSideOut = 1 << 11, // sidestep towards the camera
	kDash = 1 << 12,
	kSpecial = 1 << 13,
	kUlt = 1 << 14
};
constexpr int kNumButtons = 15;
using InputBits = uint16_t;

// ---------------------------------------------------------------- Move data
enum class HitLevel : uint8_t { High, Mid, Low, Throw };
enum class React : uint8_t { Stagger, Knockback, Knockdown, Launch, Freeze };
enum class Stance : uint8_t { Stand, Crouch, Air, GuardCancel, None };
enum class Motion : uint8_t { None, Fwd, Back, Down, Up, FF, BB, QCF, QCB };
enum class MoveKind : uint8_t { Normal, Special, Ultimate, Throw };
enum class Fx : uint8_t { None, Lightning, Crimson, Earth, Shadow, Fire, Ice, Slash, Energy };

struct HitDef
{
	int startup = 10;    // first active frame (1-based move frame)
	int active = 2;
	int reach = 100;     // cm in front of the attacker's centre
	int halfWidth = 25;  // cm to each side: what sidesteps have to clear
	int zLo = 90;        // cm above the attacker's feet
	int zHi = 160;
	HitLevel level = HitLevel::Mid;
	int damage = 50;
	int hitstun = 18;
	int blockstun = 12;
	int push = 250;      // cm/s
	int launch = 0;      // cm/s upwards
	React react = React::Stagger;
};

struct MoveCommand
{
	Motion motion = Motion::None;
	InputBits button = 0;
};

struct ChainDef
{
	InputBits button = 0;
	std::string targetId;
	int target = kNoMove;
};

struct MoveDef
{
	std::string id;
	std::string name;
	std::string anim = "jab";
	MoveKind kind = MoveKind::Normal;
	Stance stance = Stance::Stand;
	Fx fx = Fx::None;
	int total = 30;
	int cost = 0;                      // energy
	std::vector<HitDef> hits;
	std::vector<MoveCommand> commands; // empty = only reachable through a chain
	std::vector<ChainDef> chains;
	int cancelFrom = 0, cancelTo = 0;
	bool whiffChain = false;           // chains allowed without contact
	int moveFrom = 0, moveTo = 0, moveSpeed = 0; // cm/s along facing
	int lift = 0;                      // cm/s upwards at moveFrom
	int invulnFrom = 0, invulnTo = 0;
	int armorFrom = 0, armorTo = 0;    // absorbs one hit
	int parryFrom = 0, parryTo = 0;
	std::string parryTargetId;
	int parryTarget = kNoMove;
	int track = 0;                     // frames during which facing still follows the opponent
	int projectileSpeed = 0;           // cm/s; >0 makes hits[0] a projectile
	int projectileLife = 0;
	int escape = 14;                   // throw-escape window; 0 = cannot be escaped
	int cinematic = 0;                 // freeze frames on activation (ultimates)
};

struct FighterDef
{
	std::string id, name, style, difficulty, strength, weakness, bio;
	int health = 1000;
	int walkF = 230, walkB = 180;      // cm/s
	int dashSpeed = 700, dashFrames = 16;
	int backdashSpeed = 720, backdashFrames = 20, backdashInvuln = 7;
	int sideSpeed = 480, sideFrames = 18;
	int jumpVel = 620, jumpFwd = 330;
	int critPercent = 5;
	int radius = 32;
	int height = 180;
	bool boss = false;
	// Presentation only (never read by the simulation)
	uint32_t primary = 0xAA2222, secondary = 0x222222, skin = 0xD9A27E, hair = 0x111111, glow = 0xFF4444;
	int bulk = 100;
	std::string hairStyle = "short";
	std::vector<std::string> accessories;
	std::string idleAnim = "idle_karate", winAnim = "win_arms", loseAnim = "lose_kneel";
	std::vector<MoveDef> moves;

	int FindMove(const std::string& moveId) const;
	const MoveDef* Move(int index) const
	{
		return index >= 0 && index < static_cast<int>(moves.size()) ? &moves[static_cast<size_t>(index)] : nullptr;
	}
};

struct Roster
{
	std::vector<FighterDef> fighters;
	int Find(const std::string& id) const;
	int Count() const { return static_cast<int>(fighters.size()); }
};

// ---------------------------------------------------------------- Match state
enum class St : uint8_t
{
	Idle, WalkF, WalkB, Crouch, JumpSquat, Air, Dash, Backdash, Sidestep, Attack,
	BlockStun, HitStun, Launched, Knockdown, GetUp, Throwing, Thrown, ThrowBreak, KO, Win, Lose
};

enum class Phase : uint8_t { Intro, RoundCall, Fight, RoundOver, WinPose, MatchOver };

enum class Ev : uint8_t
{
	None, MoveStart, Whoosh, Hit, HeavyHit, Counter, Critical, Punish, Block, PerfectBlock, ThrowConnect, ThrowEscape,
	Parry, Armor, Knockdown, Land, Jump, Dash, WallHit, Projectile, ProjectileEnd, UltStart, RageStart, UltReady,
	RoundCall, Fight, KO, Perfect, TimeUp, Draw, RoundWon, MatchWon, NoEnergy
};

struct Event
{
	Ev type = Ev::None;
	int8_t who = 0;     // fighter that caused the event
	int16_t move = kNoMove;
	int32_t value = 0;
	int32_t x = 0, y = 0, z = 0;
};

struct FighterState
{
	int32_t x = 0, y = 0, z = 0;       // units (1/100 cm)
	int32_t vx = 0, vy = 0, vz = 0;    // units per frame
	int32_t faceX = kDirOne, faceY = 0;
	int32_t health = 1000, energy = 400, ult = 0;
	int32_t rageFrames = 0;
	int32_t stateFrame = 0;
	int32_t stun = 0;
	int32_t moveFrame = 0;
	int32_t comboHits = 0, comboDamage = 0;      // of the combo this fighter is performing
	int32_t lastComboHits = 0, lastComboDamage = 0, comboShow = 0;
	int32_t juggle = 0;                          // air hits taken in the current combo
	int32_t blockHeld = 0;                       // frames the block button has been held
	int32_t sideDir = 0;
	int32_t attackDirX = kDirOne, attackDirY = 0; // direction of the last hit taken
	int32_t moveStamp = 0;                       // increments whenever a move starts
	uint16_t history[kInputHistory] = {};        // relative directions + buttons, newest at histPos
	int16_t pressAge[kNumButtons] = {};          // frames since press, large = none/consumed
	uint16_t pressMotions[kNumButtons] = {};     // bitmask of Motion values satisfied at press time
	int16_t move = kNoMove;
	uint8_t histPos = 0;
	St state = St::Idle;
	uint8_t roundsWon = 0;
	uint8_t hitMask = 0;                         // which hits of the move already connected
	bool contact = false, contactHit = false;    // current move touched / hit the opponent
	bool rageUsed = false;
	bool crouching = false, blocking = false;
	bool armorUsed = false, airUsed = false, wallUsed = false;
	bool wasDamaged = false;                     // this round, for "Perfect!"
	bool onLeft = true;                          // screen side
};

struct ProjectileState
{
	int32_t x = 0, y = 0, z = 0, vx = 0, vy = 0;
	int16_t life = 0, move = kNoMove;
	bool alive = false;
};

struct MatchRules
{
	int roundsToWin = 2;
	int roundSeconds = 99;       // 0 = infinite
	int stageHalfLength = 900;   // cm
	int stageHalfWidth = 600;
	bool training = false;       // no KO, health and meters refill
	int startHealthPct0 = 100;   // survival mode carries health over
	int startHealthPct1 = 100;
	bool skipIntro = false;
};

struct MatchState
{
	FighterState f[2];
	ProjectileState proj[2];
	int32_t def[2] = { 0, 0 };
	int32_t frame = 0;
	int32_t phaseFrame = 0;
	int32_t timer = 0;             // frames left in the round
	int32_t hitstop = 0;
	int32_t freeze = 0;            // cinematic freeze
	int32_t freezeOwner = 0;
	int32_t viewX = kDirOne, viewY = 0; // screen-right on the ground plane
	uint32_t rng = 0x1234567u;
	int32_t round = 1;
	int32_t numEvents = 0;
	Phase phase = Phase::Intro;
	int8_t roundWinner = -1;       // -1 none, 0/1 player, 2 draw
	int8_t matchWinner = -1;
	Event events[kMaxEvents];      // produced by the last Step only
};

// ---------------------------------------------------------------- Collision volumes
struct HurtVolume { int32_t x, y, radius, zLo, zHi; };                               // cylinder; all in units
struct HitVolume { int32_t x, y, faceX, faceY, reach, halfWidth, zLo, zHi; };        // oriented box; all in units
}
