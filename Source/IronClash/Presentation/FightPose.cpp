#include "FightPose.h"

#include <cmath>
#include <map>

namespace fc
{
namespace
{
constexpr float kDeg = 3.14159265f / 180.f;

struct M3 { V3 x, y, z; }; // rows = local axes in parent space, same as FRotationMatrix

M3 ToMatrix(const Rot& r)
{
	const float sp = std::sin(r.pitch * kDeg), cp = std::cos(r.pitch * kDeg);
	const float sy = std::sin(r.yaw * kDeg), cy = std::cos(r.yaw * kDeg);
	const float sr = std::sin(r.roll * kDeg), cr = std::cos(r.roll * kDeg);
	return { { cp * cy, cp * sy, sp }, { sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp },
		{ -(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp } };
}
V3 Apply(const M3& m, const V3& v)
{
	return { v.x * m.x.x + v.y * m.y.x + v.z * m.z.x, v.x * m.x.y + v.y * m.y.y + v.z * m.z.y, v.x * m.x.z + v.y * m.y.z + v.z * m.z.z };
}
M3 Mul(const M3& child, const M3& parent) { return { Apply(parent, child.x), Apply(parent, child.y), Apply(parent, child.z) }; }
V3 Add(const V3& a, const V3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }

float Smooth(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }

// Compact pose builder ----------------------------------------------------
struct B
{
	Pose p;
	B& Hips(float pitch, float yaw, float roll = 0) { p.r[JPelvis] = { pitch, yaw, roll }; return *this; }
	B& Spine(float pitch, float yaw, float roll = 0) { p.r[JSpine] = { pitch, yaw, roll }; return *this; }
	B& ArmL(float pitch, float out, float elbow, float yaw = 0) { p.r[JArmL] = { pitch, yaw, out }; p.r[JForeL] = { elbow, 0, 0 }; return *this; }
	B& ArmR(float pitch, float out, float elbow, float yaw = 0) { p.r[JArmR] = { pitch, yaw, -out }; p.r[JForeR] = { elbow, 0, 0 }; return *this; }
	B& LegL(float pitch, float out, float knee) { p.r[JThighL] = { pitch, 0, out }; p.r[JShinL] = { -knee, 0, 0 }; return *this; }
	B& LegR(float pitch, float out, float knee) { p.r[JThighR] = { pitch, 0, -out }; p.r[JShinR] = { -knee, 0, 0 }; return *this; }
	// Cancel the torso twist so the striking arm drives straight at the opponent.
	B& AimL(float inward = 0) { p.r[JArmL].yaw = -(p.r[JPelvis].yaw + p.r[JSpine].yaw) + inward; return *this; }
	B& AimR(float inward = 0) { p.r[JArmR].yaw = -(p.r[JPelvis].yaw + p.r[JSpine].yaw) - inward; return *this; }
	B& Fwd(float v) { p.fwd = v; return *this; }
	B& Hop(float v) { p.hop = v; return *this; }
	B& Head(float pitch, float yaw = 0) { headSet = true; p.r[JHead] = { pitch, yaw, 0 }; return *this; }
	operator Pose() const
	{
		Pose out = p;
		if (!headSet) // keep looking at the opponent
		{
			float yaw = -(p.r[JPelvis].yaw + p.r[JSpine].yaw);
			yaw = yaw > 80 ? 80 : yaw < -80 ? -80 : yaw;
			out.r[JHead] = { -(p.r[JPelvis].pitch + p.r[JSpine].pitch) * 0.7f, yaw, 0 };
		}
		return out;
	}
	bool headSet = false;
};

// Neutral fighting stance; strikes are written as edits of it.
B Guard()
{
	B b;
	b.Hips(-4, 32).Spine(-6, 4).ArmL(48, 12, 88).ArmR(34, 14, 112).LegL(28, 8, 30).LegR(-16, 10, 34);
	return b;
}
B LowGuard()
{
	B b;
	b.Hips(-12, 32).Spine(-18, 4).ArmL(56, 12, 86).ArmR(44, 14, 104).LegL(92, 14, 112).LegR(48, 16, 128);
	return b;
}

struct Clip { Pose windup, strike; bool mirrorAlternate = false; float spin = 0; };

const std::map<std::string, Clip>& Clips()
{
	static const std::map<std::string, Clip> clips = []
	{
		std::map<std::string, Clip> c;
		c["jab"] = { Guard().Spine(-4, -6).ArmL(40, 14, 110), Guard().Hips(-6, 38).Spine(-8, 26).ArmL(94, 2, 2).LegL(36, 8, 34).LegR(-28, 10, 16).AimL().Fwd(18), true };
		c["cross"] = { Guard().Spine(-2, 26).ArmR(20, 22, 126), Guard().Hips(-8, -10).Spine(-10, -52).ArmR(98, 0, 2).ArmL(44, 14, 112).LegL(40, 8, 40).LegR(-34, 8, 14).AimR().Fwd(22), true };
		c["hook"] = { Guard().Spine(-4, 34).ArmR(40, 60, 92), Guard().Hips(-6, -22).Spine(-8, -46).ArmR(92, 18, 26).ArmL(40, 12, 116).LegL(40, 8, 42).LegR(-34, 8, 16).AimR(20).Fwd(24), true };
		c["overhand"] = { Guard().Spine(12, 30).ArmR(160, 24, 80), Guard().Hips(-14, -12).Spine(-22, -44).ArmR(104, 4, 4).ArmL(30, 14, 118).LegL(50, 8, 52).LegR(-40, 8, 12).AimR().Fwd(22), false };
		c["bodyblow"] = { Guard().Spine(-6, 34).ArmR(-20, 24, 96), Guard().Hips(-12, -14).Spine(-14, -44).ArmR(96, 2, 6).LegL(56, 8, 58).LegR(-36, 8, 22).AimR().Fwd(22), true };
		c["elbow"] = { Guard().Spine(4, 30).ArmR(60, 50, 120), Guard().Hips(-8, -24).Spine(-12, -56).ArmR(98, 6, 140).ArmL(36, 12, 116).LegL(46, 8, 44).LegR(-38, 8, 12).AimR(30).Fwd(42), true };
		c["backfist"] = { Guard().Spine(-4, 40).ArmR(80, -30, 90), Guard().Hips(-4, -40).Spine(-6, -46).ArmR(8, 92, 4).ArmL(40, 12, 114).LegL(36, 8, 36).LegR(-28, 8, 18).Fwd(18), false, -360 };
		c["lariat"] = { Guard().Spine(2, 44).ArmR(40, 80, 30), Guard().Hips(-8, -26).Spine(-10, -40).ArmR(90, 24, 10).ArmL(0, 40, 60).LegL(48, 10, 44).LegR(-38, 10, 10).AimR(14).Fwd(24), false };
		c["uppercut"] = { LowGuard().Spine(-20, 30).ArmR(0, 16, 80), Guard().Hips(8, -20).Spine(10, -40).ArmR(118, 2, 24).ArmL(20, 14, 120).LegL(16, 6, 12).LegR(-12, 8, 24).AimR().Fwd(22), false };
		c["dragon"] = { LowGuard().Spine(-20, 34).ArmR(-10, 20, 90), Guard().Hips(0, -18).Spine(-14, -46).ArmR(112, 2, 4).ArmL(-30, 24, 60).LegL(48, 8, 44).LegR(-40, 8, 8).AimR().Fwd(36), true };
		c["flurry"] = { Guard().Spine(-4, 24).ArmR(30, 24, 120), Guard().Hips(-14, -12).Spine(-12, -48).ArmR(94, 2, 4).ArmL(30, 16, 120).LegL(56, 8, 54).LegR(-46, 8, 6).AimR().Fwd(36), true };
		c["dashpunch"] = { LowGuard().Spine(-10, 36).ArmR(-24, 18, 100), Guard().Hips(-18, -10).Spine(-14, -52).ArmR(106, 2, 0).ArmL(-26, 24, 70).LegL(68, 8, 64).LegR(-48, 6, 4).AimR().Fwd(26), false };
		c["palm"] = { Guard().Spine(-2, 30).ArmL(20, 20, 116).ArmR(-10, 20, 110), Guard().Hips(-10, 0).Spine(-8, 0).ArmL(92, -10, 6).ArmR(92, -10, 6).LegL(48, 10, 46).LegR(-38, 10, 10).Fwd(18), false };
		c["slam"] = { Guard().Hips(8, 0).Spine(16, 0).ArmL(170, 6, 30).ArmR(170, 6, 30).LegL(14, 12, 16).LegR(-10, 12, 20), LowGuard().Hips(-34, 0).Spine(-52, 0).ArmL(100, 2, 4).ArmR(100, 2, 4).LegL(110, 20, 96).LegR(50, 20, 112).Fwd(30), false };
		c["tackle"] = { LowGuard().Spine(-20, 20), Guard().Hips(-30, -40).Spine(-18, -30).ArmR(40, 20, 120).ArmL(10, 20, 100).LegL(76, 10, 66).LegR(-40, 10, 6).Fwd(38), false };
		c["grab"] = { Guard().Hips(-6, 0).Spine(-4, 0).ArmL(60, 46, 40).ArmR(60, 46, 40), Guard().Hips(-14, 0).Spine(-14, 0).ArmL(86, 0, 30).ArmR(86, 0, 30).LegL(48, 12, 46).LegR(-34, 12, 16).Fwd(0), false };
		c["parry"] = { Guard(), Guard().Hips(0, 20).Spine(2, 14).ArmL(74, 6, 70).ArmR(20, 30, 100).LegL(24, 14, 34).LegR(-22, 14, 30), false };
		c["cjab"] = { LowGuard().Spine(-14, -8), LowGuard().Hips(-14, 38).Spine(-14, 24).ArmL(108, 2, 2).AimL().Fwd(6), false };
		// Slashes hold the blade in the right hand; the tip continues the forearm.
		c["slash"] = { Guard().Spine(-4, 50).ArmR(40, -40, 70), Guard().Hips(-10, -24).Spine(-10, -50).ArmR(92, 6, 2).ArmL(-10, 40, 40).LegL(54, 10, 50).LegR(-42, 10, 8).AimR().Fwd(6), true };
		c["slashdown"] = { Guard().Spine(14, 10).ArmR(176, 4, 40).ArmL(168, 4, 46), Guard().Hips(-14, -8).Spine(-16, -20).ArmR(84, 0, 0).ArmL(60, 0, 40).LegL(58, 10, 56).LegR(-42, 10, 8).AimR().Fwd(6), false };
		c["slashup"] = { LowGuard().Spine(-20, 34).ArmR(-20, 10, 30), Guard().Hips(2, -20).Spine(2, -40).ArmR(116, 4, 0).ArmL(-10, 30, 50).LegL(36, 10, 34).LegR(-28, 10, 14).AimR().Fwd(4), false };
		// Kicks: with the hips turned side-on, abducting the leg drives it at the opponent.
		c["midkick"] = { Guard().Hips(4, -10).LegR(80, 6, 100), Guard().Hips(14, -20).Spine(-4, 6).LegR(84, 4, 4).LegL(-10, 6, 12).ArmR(-10, 26, 60).Fwd(8), true };
		c["sidekick"] = { Guard().Hips(4, -60).LegR(80, 30, 120), Guard().Hips(0, -86, -26).Spine(0, 24, 8).LegR(8, 74, 2).LegL(4, 24, 10).ArmR(-10, 30, 40).ArmL(50, 14, 100).Fwd(14).Head(0, 60), false };
		c["roundhouse"] = { Guard().Hips(2, 10).LegR(20, 50, 100), Guard().Hips(0, -84, -34).Spine(-2, 20, 10).LegR(6, 86, 6).LegL(4, 32, 10).ArmR(-20, 40, 30).ArmL(56, 14, 90).Fwd(8).Head(0, 60), true };
		c["highkick"] = { Guard().Hips(6, -20).LegR(96, 10, 110), Guard().Hips(0, -84, -38).Spine(-2, 20, 12).LegR(6, 88, 0).LegL(4, 36, 6).ArmR(-24, 40, 24).ArmL(56, 14, 90).Fwd(16).Head(0, 60), false };
		c["spinkick"] = { Guard().Hips(2, 60).LegR(30, 40, 96), Guard().Hips(0, -84, -26).Spine(-2, 20, 8).LegR(6, 84, 2).LegL(4, 24, 14).ArmR(-20, 60, 20).ArmL(30, 60, 30).Fwd(10).Head(0, 60), false, -360 };
		c["axekick"] = { Guard().Hips(20, 0).LegR(142, 4, 4), Guard().Hips(6, -10).Spine(-10, 4).LegR(82, 4, 2).LegL(-8, 8, 14).ArmR(-10, 40, 40).ArmL(20, 40, 60).Fwd(14), false };
		c["knee"] = { Guard().LegR(-20, 6, 60).ArmL(100, 20, 30).ArmR(100, 20, 30), Guard().Hips(12, -10).Spine(-4, 0).LegR(100, 2, 124).LegL(-14, 6, 6).ArmL(60, 14, 80).ArmR(40, 20, 90).Fwd(36), false };
		c["flipkick"] = { LowGuard(), Guard().Hips(40, 0).Spine(16, 0).LegR(88, 4, 0).LegL(30, 6, 40).ArmL(-30, 40, 20).ArmR(-30, 40, 20).Fwd(6).Hop(18), false };
		c["clowkick"] = { LowGuard(), LowGuard().Hips(4, 10).Spine(-14, 10).LegR(66, 6, 4).LegL(70, 14, 128).Fwd(4), false };
		c["sweep"] = { LowGuard().Hips(-12, 90), LowGuard().Hips(0, -70, 0).Spine(-24, 30).LegR(20, 58, 4).LegL(80, 16, 132).ArmL(30, 20, 40).Fwd(14).Head(0, 50), false, -360 };
		c["airpunch"] = { Guard().ArmR(150, 20, 60).LegL(70, 8, 90).LegR(30, 8, 90), Guard().Hips(-20, -10).Spine(-20, -30).ArmR(84, 4, 6).LegL(66, 10, 90).LegR(10, 10, 80).AimR().Fwd(6), false };
		c["airkick"] = { Guard().LegL(80, 8, 110).LegR(70, 8, 110), Guard().Hips(10, -30).Spine(-10, 10).LegR(62, 14, 4).LegL(76, 10, 116).ArmR(-20, 40, 40).Fwd(4), false };
		return c;
	}();
	return clips;
}

Pose IdlePose(const FighterDef& def, float time)
{
	const float s = std::sin(time * 3.2f), fast = std::sin(time * 6.5f);
	const std::string& a = def.idleAnim;
	if (a == "idle_bounce") return Guard().Hips(-4, 36).Spine(-6 + fast, 2).ArmL(56, 12, 94 + 4 * fast).ArmR(42, 12, 112).LegL(26, 6, 34 + 6 * fast).LegR(-14, 8, 36 + 6 * fast).Hop(1.5f + 1.5f * fast);
	if (a == "idle_wrestler") return Guard().Hips(-14, 10).Spine(-20 + 2 * s, 0).ArmL(52, 34, 62 + 4 * s).ArmR(48, 34, 62 - 4 * s).LegL(46, 20, 52).LegR(10, 20, 54);
	if (a == "idle_ninja") return Guard().Hips(-10, 50).Spine(-16 + s, 6).ArmL(70, 4, 74).ArmR(-26, 22, 74).LegL(62, 14, 70 + 2 * s).LegR(-4, 16, 72);
	if (a == "idle_muaythai") return Guard().Hips(0, 18).Spine(-3 + s, 0).ArmL(72, 20, 100 + 3 * s).ArmR(66, 20, 106 - 3 * s).LegL(24 + 5 * fast, 8, 30 + 9 * fast).LegR(-10, 8, 22);
	if (a == "idle_tkd") return Guard().Hips(0, 64).Spine(-2 + s, 6).ArmL(24, 12, 84).ArmR(20, 12, 100).LegL(16, 10, 18 + 5 * fast).LegR(-10, 10, 20 + 5 * fast).Hop(1.f + fast);
	if (a == "idle_iai") return Guard().Hips(-6, 40).Spine(-12 + s, 14).ArmL(10, 14, 70).ArmR(26, -10, 74 + 2 * s).LegL(40, 10, 44).LegR(-20, 12, 40);
	if (a == "idle_boxer") return Guard().Hips(-6, 36).Spine(-8 + s, 6 + 5 * s).ArmL(60 + 4 * fast, 8, 92).ArmR(46, 10, 118 + 3 * fast).LegL(30, 8, 36 + 4 * fast).LegR(-18, 8, 38);
	if (a == "idle_boss") return Guard().Hips(0, 10).Spine(4 + s, 0).ArmL(8, 20, 24 + 3 * s).ArmR(8, 20, 24 - 3 * s).LegL(12, 12, 12).LegR(-6, 12, 14);
	return Guard().Spine(-6 + 1.5f * s, 4).ArmL(48 + 2 * s, 12, 88).ArmR(20 + 2 * s, 14, 106);
}

Pose WinPose(const FighterDef& def, float t)
{
	const float s = std::sin(t * 3.f);
	const std::string& a = def.winAnim;
	if (a == "win_bow") { const float bow = Smooth(t * 1.5f) * (1 - Smooth((t - 1.2f) * 2.f)); return B().Hips(-30 * bow, 0).Spine(-24 * bow, 0).ArmL(4 + 40 * bow, 10, 20).ArmR(4 + 40 * bow, 10, 20).LegL(4, 4, 4).LegR(-2, 4, 4); }
	if (a == "win_kick") return Guard().Hips(0, -70, -30).Spine(0, 10, 10).LegR(8, 96 + 4 * s, 4).LegL(4, 30, 6).ArmL(60, 20, 90).ArmR(-10, 50, 60);
	if (a == "win_flex") return B().Hips(4, 0).Spine(6, 0).ArmL(20, 86, 110 + 10 * s).ArmR(20, 86, 110 + 10 * s).LegL(10, 14, 10).LegR(-6, 14, 10);
	if (a == "win_vanish") return B().Hips(-6, 60).Spine(-10, 10).ArmL(76, 0, 100).ArmR(70, 0, 104).LegL(20, 6, 26).LegR(-8, 8, 26);
	if (a == "win_sheathe") return B().Hips(-2, 40).Spine(-4, 10 - 8 * Smooth(t)).ArmL(16, 10, 66).ArmR(40 - 16 * Smooth(t), -20, 80).LegL(14, 8, 16).LegR(-10, 8, 14);
	return B().Hips(4, 0).Spine(8, 0).ArmL(168 + 4 * s, 14, 6).ArmR(168 - 4 * s, 14, 6).LegL(10, 12, 8).LegR(-6, 12, 8);
}

Pose LosePose(const FighterDef& def)
{
	const std::string& a = def.loseAnim;
	if (a == "lose_sit") return B().Hips(18, 0).Spine(-34, 0).Head(-30).ArmL(40, 16, 20).ArmR(40, 16, 20).LegL(96, 18, 80).LegR(88, 18, 60);
	if (a == "lose_flat") return B().Hips(-88, 0).Spine(-4, 0).Head(20, 40).ArmL(172, 30, 0).ArmR(174, 40, 0).LegL(0, 10, 4).LegR(4, 10, 8);
	return B().Hips(-10, 0).Spine(-34, 0).Head(-34).ArmL(20, 8, 10).ArmR(50, 6, 40).LegL(84, 8, 90).LegR(-6, 8, 92);
}

Pose Lying() { return B().Hips(88, 0).Spine(4, 0).Head(-6).ArmL(14, 60, 20).ArmR(20, 50, 30).LegL(6, 12, 12).LegR(20, 14, 34); }
}

int JointParent(int j)
{
	static const int parents[JCount] = { -1, JPelvis, JSpine, JSpine, JArmL, JSpine, JArmR, JPelvis, JThighL, JPelvis, JThighR };
	return parents[j];
}

V3 JointOffset(int j)
{
	static const V3 offsets[JCount] = { { 0, 0, 0 }, { 0, 0, 10 }, { 0, 0, 46 }, { 0, -21, 38 }, { 0, 0, -30 }, { 0, 21, 38 }, { 0, 0, -30 },
		{ 0, -11, -4 }, { 0, 0, -44 }, { 0, 11, -4 }, { 0, 0, -44 } };
	return offsets[j];
}

bool HasAnim(const std::string& name) { return Clips().count(name) > 0; }

Skeleton SolveSkeleton(const Pose& pose, float scale)
{
	Skeleton s;
	M3 world[JCount];
	for (int j = 0; j < JCount; ++j)
	{
		const M3 local = ToMatrix(pose.r[j]);
		const int parent = JointParent(j);
		if (parent < 0) { world[j] = local; s.joint[j] = { pose.fwd, 0, 0 }; continue; }
		world[j] = Mul(local, world[parent]);
		s.joint[j] = Add(s.joint[parent], Apply(world[parent], JointOffset(j)));
	}
	s.handL = Add(s.joint[JForeL], Apply(world[JForeL], { 0, 0, -kForearmLength }));
	s.handR = Add(s.joint[JForeR], Apply(world[JForeR], { 0, 0, -kForearmLength }));
	s.bladeTip = Add(s.handR, Apply(world[JForeR], { 0, 0, -kKatanaLength }));
	s.footL = Add(s.joint[JShinL], Apply(world[JShinL], { 0, 0, -kShinLength }));
	s.footR = Add(s.joint[JShinR], Apply(world[JShinR], { 0, 0, -kShinLength }));
	s.headTop = Add(s.joint[JHead], Apply(world[JHead], { 0, 0, 26 }));

	float lowest = 1e9f;
	const auto low = [&](const V3& p, float radius) { if (p.z - radius < lowest) lowest = p.z - radius; };
	low(s.footL, 2); low(s.footR, 2); low(s.joint[JShinL], 7); low(s.joint[JShinR], 7);
	low(s.joint[JPelvis], 13); low(s.joint[JArmL], 8); low(s.joint[JArmR], 8); low(s.headTop, 0); low(s.joint[JHead], 8);
	const float lift = -lowest + pose.hop;
	for (V3* p : { &s.handL, &s.handR, &s.footL, &s.footR, &s.headTop, &s.bladeTip }) p->z += lift;
	for (V3& p : s.joint) p.z += lift;
	for (V3* p : { &s.handL, &s.handR, &s.footL, &s.footR, &s.headTop, &s.bladeTip }) { p->x *= scale; p->y *= scale; p->z *= scale; }
	for (V3& p : s.joint) { p.x *= scale; p.y *= scale; p.z *= scale; }
	s.pelvisZ = s.joint[JPelvis].z;
	return s;
}

Pose Blend(const Pose& a, const Pose& b, float t)
{
	Pose p;
	p.fwd = Lerp(a.fwd, b.fwd, t);
	p.hop = Lerp(a.hop, b.hop, t);
	for (int j = 0; j < JCount; ++j)
		p.r[j] = { Lerp(a.r[j].pitch, b.r[j].pitch, t), Lerp(a.r[j].yaw, b.r[j].yaw, t), Lerp(a.r[j].roll, b.r[j].roll, t) };
	return p;
}

Pose Mirror(const Pose& p)
{
	Pose m = p;
	std::swap(m.r[JArmL], m.r[JArmR]);
	std::swap(m.r[JForeL], m.r[JForeR]);
	std::swap(m.r[JThighL], m.r[JThighR]);
	std::swap(m.r[JShinL], m.r[JShinR]);
	for (Rot& r : m.r) { r.yaw = -r.yaw; r.roll = -r.roll; }
	return m;
}

Pose SampleMove(const FighterDef& def, const MoveDef& move, float frame, float time)
{
	const Pose rest = move.stance == Stance::Crouch ? static_cast<Pose>(LowGuard()) : IdlePose(def, time);
	const auto it = Clips().find(move.anim);
	const Clip& clip = it != Clips().end() ? it->second : Clips().at("jab");
	if (move.hits.empty()) // parries: snap into the pose, hold, relax
	{
		const float in = Smooth(frame / 4.f), out = Smooth((frame - static_cast<float>(move.parryTo)) / 10.f);
		return Blend(Blend(rest, clip.strike, in), rest, move.parryTo > 0 ? out : 0.f);
	}
	Pose from = rest;
	float previousEnd = 0;
	for (size_t k = 0; k < move.hits.size(); ++k)
	{
		// The last hit of a long move always uses the primary side, so finishers read clearly.
		const bool mirrored = clip.mirrorAlternate && ((move.hits.size() - 1 - k) & 1);
		const Pose windup = mirrored ? Mirror(clip.windup) : clip.windup;
		const Pose strike = mirrored ? Mirror(clip.strike) : clip.strike;
		const float start = static_cast<float>(move.hits[k].startup), end = start + static_cast<float>(move.hits[k].active);
		if (frame < start)
		{
			const float t = (frame - previousEnd) / (start - previousEnd);
			Pose p = t < 0.6f ? Blend(from, windup, Smooth(t / 0.6f)) : Blend(windup, strike, (t - 0.6f) / 0.4f * ((t - 0.6f) / 0.4f));
			p.r[JPelvis].yaw += clip.spin * (Smooth(t) - 1.f); // full turn that lands exactly on the strike
			return p;
		}
		if (frame <= end) return strike;
		from = strike;
		previousEnd = end;
	}
	const float hold = 4.f, tail = static_cast<float>(move.total) - previousEnd - hold;
	return Blend(from, rest, tail > 0 ? Smooth((frame - previousEnd - hold) / tail) : 1.f);
}

static Pose SampleRaw(const FighterDef& def, const FighterState& f, float time, bool intro)
{
	const float sf = static_cast<float>(f.stateFrame);
	const Pose idle = IdlePose(def, time);
	if (intro)
	{
		const Pose tall = B().Hips(0, 10).Spine(2, 0).ArmL(6, 12, 14).ArmR(6, 12, 14).LegL(4, 6, 4).LegR(-2, 6, 4);
		return Blend(tall, idle, Smooth((time - 1.5f) / 0.7f));
	}
	switch (f.state)
	{
	case St::Idle: case St::Crouch: case St::BlockStun:
	{
		if (f.blocking)
		{
			B b = f.crouching ? LowGuard() : Guard();
			const float shock = f.state == St::BlockStun ? 8.f : 0.f;
			b.Spine((f.crouching ? -18.f : 2.f) + shock, 0).ArmL(76, -8, 104).ArmR(74, -8, 108).Fwd(-shock);
			return b;
		}
		return f.crouching ? static_cast<Pose>(LowGuard()) : idle;
	}
	case St::WalkF: case St::WalkB:
	{
		const float dir = f.state == St::WalkF ? 1.f : -1.f, c = std::sin(sf * 0.21f * dir);
		Pose p = idle;
		p.r[JThighL].pitch += 20 * c; p.r[JThighR].pitch -= 20 * c;
		p.r[JShinL].pitch -= 14 * std::fmax(0.f, std::cos(sf * 0.21f * dir)); p.r[JShinR].pitch -= 14 * std::fmax(0.f, -std::cos(sf * 0.21f * dir));
		p.r[JSpine].yaw += 5 * c;
		return p;
	}
	case St::JumpSquat: return Blend(idle, LowGuard(), 0.7f);
	case St::Air: return Guard().Hips(-6, 24).LegL(76, 10, 100).LegR(24, 10, 86).ArmL(50, 34, 70).ArmR(20, 40, 70);
	case St::Dash: return Guard().Hips(-26, 20).Spine(-12, 0).LegL(64, 8, 60).LegR(-44, 8, 20).ArmL(30, 16, 90).ArmR(-20, 18, 80);
	case St::Backdash: return Guard().Hips(12, 26).Spine(8, 0).LegL(48, 8, 24).LegR(-4, 10, 44).ArmL(60, 14, 84);
	case St::Sidestep: return Guard().Hips(-8, 30, f.sideDir * 14.f).LegL(34, 24, 40).LegR(-6, 24, 40);
	case St::Attack:
	{
		const MoveDef* m = def.Move(f.move);
		return m ? SampleMove(def, *m, static_cast<float>(f.moveFrame), time) : idle;
	}
	case St::HitStun:
	{
		const float relax = Smooth(sf / std::fmax(8.f, static_cast<float>(f.stun)));
		const Pose hurt = f.crouching ? static_cast<Pose>(LowGuard().Spine(16, -20).Head(18, 20).ArmL(20, 40, 50).ArmR(0, 40, 50))
			: static_cast<Pose>(Guard().Hips(16, 20).Spine(24, -26).Head(26, 24).ArmL(10, 44, 40).ArmR(-20, 44, 40).LegL(30, 12, 20).LegR(-20, 12, 50).Fwd(-10));
		return Blend(hurt, idle, relax * relax);
	}
	case St::ThrowBreak: return Guard().Hips(10, 10).Spine(8, 0).ArmL(86, 30, 20).ArmR(86, 30, 20);
	case St::Launched: return B().Hips(62, 0).Spine(14, 0).Head(16).ArmL(60, 50, 30).ArmR(40, 60, 30).LegL(50, 14, 40).LegR(34, 14, 70);
	case St::Thrown: return B().Hips(30, 0).Spine(-20, 0).ArmL(80, 40, 40).ArmR(70, 44, 40).LegL(70, 14, 70).LegR(50, 14, 80).Hop(40.f * Smooth(sf / 20.f));
	case St::Throwing:
	{
		const Pose hold = Guard().Hips(6, 0).Spine(6, 0).ArmL(110, 8, 30).ArmR(110, 8, 30).LegL(30, 16, 34).LegR(-12, 16, 30);
		const Pose slam = Guard().Hips(-26, 0).Spine(-36, 0).ArmL(76, 6, 6).ArmR(76, 6, 6).LegL(70, 16, 66).LegR(-10, 16, 60);
		const float cycle = sf < 30 ? Smooth((sf - 20) / 10.f) : std::fmod(sf - 30.f, 20.f) < 10.f ? 1.f - Smooth(std::fmod(sf - 30.f, 20.f) / 10.f) : Smooth((std::fmod(sf - 30.f, 20.f) - 10.f) / 10.f);
		return Blend(hold, slam, cycle);
	}
	case St::Knockdown: case St::KO: return Lying();
	case St::GetUp: return Blend(Lying(), LowGuard(), Smooth(sf / 18.f));
	case St::Win: return Blend(idle, WinPose(def, sf / 60.f), Smooth(sf / 24.f));
	case St::Lose: return Blend(idle, LosePose(def), Smooth(sf / 34.f));
	}
	return idle;
}

// Straightens whichever leg hovers slightly above the floor until its foot touches down.
// A foot that is clearly lifted (kicks, knees) is left alone.
static void PlantFeet(Pose& p)
{
	Skeleton s = SolveSkeleton(p, 1.f);
	const float gap = std::fabs(s.footL.z - s.footR.z);
	if (gap < 1.f || gap > 40.f) return;
	const bool left = s.footL.z > s.footR.z;
	Rot& thigh = p.r[left ? JThighL : JThighR];
	Rot& shin = p.r[left ? JShinL : JShinR];
	const Rot thigh0 = thigh, shin0 = shin;
	float best = gap, bestT = 0;
	for (int i = 1; i <= 24; ++i)
	{
		const float t = static_cast<float>(i) / 24.f;
		thigh.pitch = thigh0.pitch * (1 - 0.45f * t);
		shin.pitch = shin0.pitch * (1 - t);
		s = SolveSkeleton(p, 1.f);
		const float g = std::fabs(s.footL.z - s.footR.z);
		if (g < best) { best = g; bestT = t; }
	}
	thigh.pitch = thigh0.pitch * (1 - 0.45f * bestT);
	shin.pitch = shin0.pitch * (1 - bestT);
}

Pose SamplePose(const FighterDef& def, const FighterState& f, float time, bool intro)
{
	Pose p = SampleRaw(def, f, time, intro);
	switch (f.state)
	{
	case St::Air: case St::Launched: case St::Thrown: case St::Knockdown: case St::KO: case St::GetUp: case St::Lose:
		return p;
	default:
		if (f.z <= 0) PlantFeet(p);
		return p;
	}
}
}
