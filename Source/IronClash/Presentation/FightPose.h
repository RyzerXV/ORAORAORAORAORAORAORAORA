// Procedural animation: turns simulation state into joint angles. No engine
// dependencies, so poses can be checked against hitboxes in the unit tests.
// Angles follow Unreal's FRotator convention (degrees; X forward, Y right, Z up).
#pragma once
#include "../Core/FightTypes.h"

namespace fc
{
enum Joint { JPelvis, JSpine, JHead, JArmL, JForeL, JArmR, JForeR, JThighL, JShinL, JThighR, JShinR, JCount };

struct Rot { float pitch = 0, yaw = 0, roll = 0; };

struct Pose
{
	float fwd = 0;   // pelvis offset along facing, cm
	float hop = 0;   // extra height above the solved ground contact, cm
	Rot r[JCount];
};

struct V3 { float x = 0, y = 0, z = 0; };

// Rest offsets of each joint from its parent, in cm for a 180 cm fighter.
int JointParent(int joint);
V3 JointOffset(int joint);
constexpr float kForearmLength = 34.f; // including the fist
constexpr float kShinLength = 46.f;
constexpr float kKatanaLength = 72.f;

struct Skeleton
{
	V3 joint[JCount];
	V3 handL, handR, footL, footR, headTop, bladeTip;
	float pelvisZ = 0;
};
// Solves world positions relative to the fighter origin and rests the lowest body part on the floor.
Skeleton SolveSkeleton(const Pose& pose, float scale);

Pose Blend(const Pose& a, const Pose& b, float t);
Pose Mirror(const Pose& p);
// time: seconds, used only for idle loops.
Pose SamplePose(const FighterDef& def, const FighterState& f, float time, bool intro);
Pose SampleMove(const FighterDef& def, const MoveDef& move, float moveFrame, float time);
bool HasAnim(const std::string& name);
}
