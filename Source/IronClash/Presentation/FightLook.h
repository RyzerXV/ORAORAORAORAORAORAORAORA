// Describes how fighters, portraits and stages look as plain lists of primitives.
// The Unreal layer instantiates them; replace them with real meshes at any time.
#pragma once
#include "FightPose.h"

namespace fc
{
enum class Shape : uint8_t { Cube, Sphere, Cylinder, Cone };

struct Part
{
	int joint = JPelvis;      // stages ignore this
	Shape shape = Shape::Cube;
	V3 pos;                   // cm, centre
	Rot rot;
	V3 size;                  // cm, full extents
	uint32_t color = 0xFFFFFF;
	bool glow = false;
};
std::vector<Part> BuildFighter(const FighterDef& def);

// 2D portrait in a unit square (0,0 top-left), painter's order, convex polygons.
struct Poly { std::vector<V3> points; uint32_t color = 0; };
std::vector<Poly> BuildPortrait(const FighterDef& def);

enum class Anim : uint8_t { None, Pulse, Sway, Spin, Crowd, Drive };
enum class Weather : uint8_t { None, Rain, Petals, Sparks, Snow, Confetti };

struct StagePart { Part part; Anim anim = Anim::None; float phase = 0; bool perimeter = false; };
struct StageProp { V3 pos; std::vector<Part> parts; };  // breaks when a fighter is knocked into it
struct StageLight { V3 pos; uint32_t color = 0xFFFFFF; float intensity = 1; float radius = 1200; bool flicker = false; };

struct StageDef
{
	std::string id, name, tagline;
	uint32_t sky = 0, fog = 0, sun = 0xFFFFFF, ambient = 0x808080;
	float sunIntensity = 3, sunPitch = -45, sunYaw = 40, fogDensity = 0.01f;
	Weather weather = Weather::None;
	std::vector<StagePart> parts;
	std::vector<StageProp> props;
	std::vector<StageLight> lights;
};
constexpr int kNumStages = 5;
StageDef BuildStage(int index);
const char* StageName(int index);
const char* StageTagline(int index);
}
