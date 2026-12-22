#include "FightLook.h"

#include <algorithm>
#include <cmath>

namespace fc
{
namespace
{
constexpr float kPi = 3.14159265f;

bool Has(const FighterDef& d, const char* accessory)
{
	return std::find(d.accessories.begin(), d.accessories.end(), accessory) != d.accessories.end();
}

uint32_t Shade(uint32_t c, float k)
{
	const auto ch = [&](int shift) { const float v = static_cast<float>((c >> shift) & 255u) * k; return static_cast<uint32_t>(v > 255 ? 255 : v) << shift; };
	return ch(16) | ch(8) | ch(0);
}

struct Rng
{
	uint32_t s;
	float operator()(float lo, float hi)
	{
		s ^= s << 13; s ^= s >> 17; s ^= s << 5;
		return lo + (hi - lo) * static_cast<float>(s & 0xFFFFF) / 1048575.f;
	}
};
}

std::vector<Part> BuildFighter(const FighterDef& d)
{
	std::vector<Part> out;
	const float w = static_cast<float>(d.bulk) / 100.f;     // girth
	const float m = 0.6f + 0.4f * w;                         // hands, feet and gear grow more slowly
	const uint32_t cloth = d.primary, dark = d.secondary, skin = d.skin;
	const auto add = [&](int joint, Shape s, V3 pos, V3 size, uint32_t color, bool glow = false, Rot rot = Rot()) { out.push_back({ joint, s, pos, rot, size, color, glow }); };

	const bool gi = Has(d, "gi"), armor = Has(d, "armor"), shorts = Has(d, "shorts"), hood = d.hairStyle == "hood";
	const bool bareTorso = shorts || d.id == "titan";
	const bool bareArms = bareTorso || d.id == "reina" || d.id == "kaizen";
	const uint32_t torso = bareTorso ? skin : cloth, sleeve = bareArms ? skin : gi ? cloth : armor ? dark : cloth;
	const uint32_t thigh = shorts ? cloth : gi ? cloth : dark, shin = shorts ? skin : gi ? cloth : dark;

	// Torso: layered ellipsoids read as muscle volumes
	add(JPelvis, Shape::Sphere, { 0, 0, 0 }, { 25 * w, 34 * w, 25 }, thigh);
	add(JSpine, Shape::Sphere, { 0, 0, 8 }, { 23 * w, 31 * w, 34 }, torso);
	add(JSpine, Shape::Sphere, { 1, 0, 28 }, { 27 * w, 44 * w, 33 }, torso);
	add(JSpine, Shape::Sphere, { 9 * w, -9 * w, 30 }, { 14 * w, 19 * w, 15 }, Shade(torso, 1.08f));
	add(JSpine, Shape::Sphere, { 9 * w, 9 * w, 30 }, { 14 * w, 19 * w, 15 }, Shade(torso, 1.08f));
	add(JSpine, Shape::Sphere, { -2, 0, 40 }, { 18 * w, 32 * w, 13 }, bareTorso ? skin : Shade(torso, 0.9f));
	add(JSpine, Shape::Cylinder, { 0, 0, 45 }, { 11 * m, 11 * m, 12 }, hood ? dark : skin);

	// Head
	add(JHead, Shape::Sphere, { 1, 0, 13 }, { 20, 16.5f, 24 }, hood ? dark : skin);
	add(JHead, Shape::Sphere, { 4, 0, 6 }, { 14, 12.5f, 12 }, Has(d, "mask") ? dark : skin);
	add(JHead, Shape::Cube, { 11, 0, 12 }, { 3, 2.6f, 5 }, Has(d, "mask") ? dark : Shade(skin, 0.92f), false, { -14, 0, 0 });
	for (float side : { -1.f, 1.f })
	{
		add(JHead, Shape::Sphere, { 10, 4 * side, 15.5f }, { 2.6f, 4, 2.2f }, Has(d, "mask") ? d.glow : 0xF4F4F4, Has(d, "mask"));
		if (!Has(d, "mask")) add(JHead, Shape::Sphere, { 11, 4 * side, 15.5f }, { 1.4f, 1.8f, 2 }, 0x15151A);
		add(JHead, Shape::Cube, { 10.4f, 4 * side, 18.2f }, { 2, 5, 1.2f }, hood ? 0x000000 : Shade(d.hair, 0.8f), false, { 0, 0, -10 * side });
	}

	// Limbs
	for (int s = 0; s < 2; ++s)
	{
		const float side = s == 0 ? -1.f : 1.f;
		const int arm = s == 0 ? JArmL : JArmR, fore = s == 0 ? JForeL : JForeR, th = s == 0 ? JThighL : JThighR, sh = s == 0 ? JShinL : JShinR;
		add(arm, Shape::Sphere, { 0, 0, -1 }, { 17 * w, 17 * w, 19 }, sleeve);
		add(arm, Shape::Sphere, { 0.5f, 0, -15 }, { 13 * w, 12.5f * w, 34 }, sleeve);
		add(fore, Shape::Sphere, { 0, 0, 0 }, { 10 * w, 10 * w, 11 }, bareArms || gi ? skin : sleeve);
		add(fore, Shape::Sphere, { 0, 0, -11 }, { 11.5f * w, 11 * w, 30 }, bareArms || gi ? skin : sleeve);
		add(fore, Shape::Sphere, { 0, 0, -28 }, { 11 * m, 9.5f * m, 13 }, Has(d, "gloves") ? d.primary == torso ? dark : cloth : skin);
		if (Has(d, "gloves")) add(fore, Shape::Cylinder, { 0, 0, -20 }, { 11 * m, 11 * m, 8 }, Shade(d.glow, 0.7f));
		if (Has(d, "wristbands")) add(fore, Shape::Cylinder, { 0, 0, -17 }, { 11.5f * w, 11.5f * w, 11 }, bareTorso ? cloth : d.glow);
		if (Has(d, "armbands")) add(arm, Shape::Cylinder, { 0, 0, -13 }, { 14.5f * w, 14.5f * w, 4 }, d.glow, true);
		if (Has(d, "pads"))
		{
			add(arm, Shape::Sphere, { 0, 3 * side, 4 }, { 23 * w, 23 * w, 17 }, armor ? cloth : dark);
			add(arm, Shape::Cube, { 0, 9 * side * w, 0 }, { 17 * w, 3, 13 }, armor ? dark : cloth, false, { 0, 0, -18 * side });
		}
		add(th, Shape::Sphere, { 0, 0, -3 }, { 20 * w, 20 * w, 24 }, thigh);
		add(th, Shape::Sphere, { 1, 0, -21 }, { 18 * w, 17 * w, 48 }, thigh);
		add(sh, Shape::Sphere, { 1, 0, 0 }, { 13 * w, 12.5f * w, 14 }, shin);
		add(sh, Shape::Sphere, { -1.5f, 0, -15 }, { 14 * w, 13 * w, 36 }, shin);
		add(sh, Shape::Cylinder, { 0, 0, -34 }, { 8.5f * m, 8.5f * m, 18 }, gi || shorts ? skin : shin);
		add(sh, Shape::Sphere, { 6, 0, -42.5f }, { 26 * m, 10.5f * m, 8 }, gi || shorts ? skin : Shade(dark, 0.7f));
		if (gi) add(sh, Shape::Cylinder, { -1, 0, -22 }, { 17 * w, 17 * w, 14 }, cloth);
		if (Has(d, "shinpads")) add(sh, Shape::Sphere, { 5 * w, 0, -16 }, { 8 * w, 12 * w, 32 }, d.id == "vortex" ? 0x34403E : cloth);
		if (shorts) add(th, Shape::Cylinder, { 0, 0, -14 }, { 23 * w, 23 * w, 26 }, cloth);
		if (d.id == "vortex")
		{
			add(fore, Shape::Cube, { -5, 0, -11 }, { 2, 3, 20 }, d.glow, true);
			add(sh, Shape::Cube, { 9.2f, 0, -16 }, { 2, 2.5f, 22 }, d.glow, true);
			add(arm, Shape::Cube, { 0, 7 * side, -14 }, { 3, 2, 14 }, d.glow, true);
		}
		if (d.id == "warden") add(fore, Shape::Cube, { 4 * w, 0, -12 }, { 3, 3, 18 }, d.glow, true);
	}

	if (gi) // lapels
	{
		add(JSpine, Shape::Cube, { 13.5f * w, -5, 26 }, { 2.5f, 5, 30 }, dark, false, { 8, 0, 24 });
		add(JSpine, Shape::Cube, { 13.8f * w, 5, 26 }, { 2.5f, 5, 30 }, dark, false, { 8, 0, -24 });
	}
	if (Has(d, "belt"))
	{
		add(JPelvis, Shape::Cylinder, { 0, 0, 9 }, { 27 * w, 34 * w, 6 }, gi ? dark : Shade(d.glow, 0.7f));
		if (gi)
		{
			add(JPelvis, Shape::Cube, { 14 * w, -4, 0 }, { 2, 4, 20 }, dark, false, { 6, 0, 12 });
			add(JPelvis, Shape::Cube, { 14 * w, 4, 1 }, { 2, 4, 17 }, dark, false, { 6, 0, -14 });
		}
		else add(JPelvis, Shape::Cube, { 14 * w, 0, 9 }, { 3, 11 * m, 8 }, d.id == "titan" ? 0xE8B838 : dark);
	}
	if (armor)
	{
		add(JSpine, Shape::Cube, { 11.5f * w, 0, 28 }, { 8, 33 * w, 24 }, dark, false, { 6, 0, 0 });
		add(JSpine, Shape::Cube, { 12.5f * w, 0, 11 }, { 6, 25 * w, 11 }, cloth, false, { -4, 0, 0 });
		add(JSpine, Shape::Cube, { -11 * w, 0, 26 }, { 8, 31 * w, 30 }, dark);
		for (float a : { -1.f, 0.f, 1.f }) add(JPelvis, Shape::Cube, { a == 0 ? 13 * w : 6 * w, a * 15 * w, -9 }, { 4, 13 * w, 20 }, cloth, false, { 10, a * 60, 0 });
	}
	if (Has(d, "core")) add(JSpine, Shape::Sphere, { 16 * w, 0, 29 }, { 5, 11, 11 }, d.glow, true);
	if (Has(d, "headband"))
	{
		add(JHead, Shape::Cylinder, { 1, 0, 19 }, { 21.5f, 18, 4 }, d.primary);
		add(JHead, Shape::Cube, { -14, 3, 14 }, { 12, 1.5f, 4 }, d.primary, false, { 38, -14, 0 });
		add(JHead, Shape::Cube, { -13, -3, 12 }, { 14, 1.5f, 4 }, d.primary, false, { 52, 12, 0 });
	}
	if (Has(d, "scarf"))
	{
		add(JSpine, Shape::Cylinder, { 0, 0, 44 }, { 23, 25, 10 }, d.glow);
		add(JSpine, Shape::Cube, { -17, 5, 32 }, { 3, 10, 34 }, d.glow, false, { 24, 0, 8 });
		add(JSpine, Shape::Cube, { -18, -5, 28 }, { 3, 9, 42 }, Shade(d.glow, 0.8f), false, { 18, 0, -8 });
	}
	if (Has(d, "beard")) add(JHead, Shape::Sphere, { 6, 0, 3 }, { 13, 14, 14 }, d.hair);
	if (Has(d, "katana"))
	{
		add(JForeR, Shape::Cylinder, { 0, 0, -30 }, { 3.5f, 3.5f, 22 }, 0x1A1A22);
		add(JForeR, Shape::Cylinder, { 0, 0, -41 }, { 9, 9, 1.5f }, 0xC8A040);
		add(JForeR, Shape::Cube, { 0, 0, -73 }, { 4, 1.1f, 64 }, 0xD8E2EC);
		add(JForeR, Shape::Cube, { 2.1f, 0, -73 }, { 0.8f, 1.3f, 64 }, d.glow, true);
		add(JPelvis, Shape::Cylinder, { -16, -19 * w, 4 }, { 5, 5, 74 }, 0x16161C, false, { 62, 0, 0 });
	}

	// Hair
	const std::string& h = d.hairStyle;
	if (h == "spiky" || h == "ponytail" || h == "topknot" || h == "long" || h == "short")
		add(JHead, Shape::Sphere, { -2, 0, 17 }, { 21.5f, 18.5f, 20 }, d.hair);
	if (h == "spiky")
	{
		for (int i = 0; i < 9; ++i)
		{
			const float a = static_cast<float>(i) / 9.f * 2 * kPi;
			add(JHead, Shape::Cone, { -2 + 6 * std::cos(a), 6 * std::sin(a), 27 }, { 8, 8, 15 }, d.hair, false, { -24 * std::cos(a) + 12, 0, 26 * std::sin(a) });
		}
	}
	if (h == "ponytail")
	{
		add(JHead, Shape::Sphere, { -11, 0, 23 }, { 9, 9, 9 }, d.glow);
		add(JHead, Shape::Sphere, { -18, 0, 10 }, { 9, 9, 34 }, d.hair, false, { -20, 0, 0 });
	}
	if (h == "long")
	{
		add(JHead, Shape::Sphere, { -8, 0, 0 }, { 12, 20, 46 }, d.hair, false, { -6, 0, 0 });
		for (float side : { -1.f, 1.f }) add(JHead, Shape::Sphere, { 2, 8.5f * side, 6 }, { 7, 4, 28 }, d.hair);
	}
	if (h == "topknot")
	{
		add(JHead, Shape::Sphere, { -7, 0, 28 }, { 8, 8, 9 }, d.hair);
		add(JHead, Shape::Cylinder, { -6, 0, 25 }, { 6, 6, 3 }, d.glow);
	}
	if (h == "mohawk")
	{
		for (int i = 0; i < 6; ++i) add(JHead, Shape::Cone, { 9 - 4.4f * static_cast<float>(i), 0, 28 - 0.6f * static_cast<float>(i * i) }, { 8, 5, 16 }, d.hair, false, { -10 + 15.f * static_cast<float>(i), 0, 0 });
	}
	if (h == "hood")
	{
		add(JHead, Shape::Sphere, { -2.5f, 0, 15 }, { 25, 22, 28 }, Shade(dark, 0.6f));
		add(JHead, Shape::Cube, { 8.8f, 0, 15.5f }, { 3, 13, 4.5f }, skin);
	}
	if (h == "visor")
	{
		add(JHead, Shape::Sphere, { -1.5f, 0, 15 }, { 23, 20, 25 }, 0x1A2422);
		add(JHead, Shape::Cube, { 9.6f, 0, 15.5f }, { 5, 15, 4 }, d.glow, true);
		for (float side : { -1.f, 1.f }) add(JHead, Shape::Cylinder, { 0, 10 * side, 14 }, { 8, 8, 3 }, 0x34403E, false, { 0, 0, 90 });
	}
	if (h == "horns")
	{
		add(JHead, Shape::Sphere, { -1.5f, 0, 15 }, { 24, 21, 27 }, 0x101014);
		add(JHead, Shape::Cube, { 9.5f, 0, 15.5f }, { 4, 13, 2.5f }, d.glow, true);
		for (float side : { -1.f, 1.f })
		{
			add(JHead, Shape::Cone, { 1, 11 * side, 28 }, { 7, 7, 24 }, dark, false, { 0, 0, 22 * side });
			add(JHead, Shape::Cone, { 1, 11.5f * side, 9 }, { 5, 5, 14 }, dark, false, { 0, 0, 100 * side });
		}
	}
	return out;
}

std::vector<Poly> BuildPortrait(const FighterDef& d)
{
	std::vector<Poly> out;
	const auto poly = [&](std::vector<V3> pts, uint32_t c) { out.push_back({ std::move(pts), c }); };
	const auto ellipse = [&](float cx, float cy, float rx, float ry, uint32_t c, float from = 0, float to = 2 * kPi)
	{
		std::vector<V3> pts;
		for (int i = 0; i < 22; ++i) { const float a = from + (to - from) * static_cast<float>(i) / 21.f; pts.push_back({ cx + rx * std::cos(a), cy + ry * std::sin(a), 0 }); }
		poly(std::move(pts), c);
	};
	const float w = static_cast<float>(d.bulk) / 100.f;
	const bool masked = Has(d, "mask"), bare = Has(d, "shorts") || d.id == "titan";
	const std::string& h = d.hairStyle;

	poly({ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }, Shade(d.primary, 0.30f));
	poly({ { 0.55f, 0 }, { 1, 0 }, { 1, 1 }, { 0.2f, 1 } }, Shade(d.primary, 0.45f));
	if (h == "long") ellipse(0.5f, 0.55f, 0.27f, 0.42f, Shade(d.hair, 0.85f));
	if (h == "ponytail") ellipse(0.76f, 0.45f, 0.08f, 0.28f, d.hair);
	const float sh = 0.32f * w;
	poly({ { 0.5f - sh, 0.86f }, { 0.42f, 0.72f }, { 0.58f, 0.72f }, { 0.5f + sh, 0.86f }, { 0.5f + sh * 1.15f, 1 }, { 0.5f - sh * 1.15f, 1 } }, bare ? d.skin : d.primary);
	poly({ { 0.42f, 0.6f }, { 0.58f, 0.6f }, { 0.59f, 0.78f }, { 0.5f, 0.86f }, { 0.41f, 0.78f } }, masked ? d.secondary : Shade(d.skin, 0.8f));
	if (Has(d, "gi")) { poly({ { 0.38f, 0.74f }, { 0.44f, 0.72f }, { 0.55f, 1 }, { 0.46f, 1 } }, d.secondary); poly({ { 0.62f, 0.74f }, { 0.56f, 0.72f }, { 0.45f, 1 }, { 0.54f, 1 } }, Shade(d.secondary, 0.85f)); }
	if (Has(d, "scarf")) ellipse(0.5f, 0.76f, 0.2f, 0.08f, d.glow);
	if (Has(d, "pads")) for (float s : { -1.f, 1.f }) ellipse(0.5f + s * sh * 1.02f, 0.9f, 0.13f, 0.1f, Has(d, "armor") ? Shade(d.primary, 1.2f) : d.secondary);

	if (h == "hood" || h == "visor" || h == "horns") ellipse(0.5f, 0.42f, 0.23f, 0.29f, h == "visor" ? 0x1A2422 : h == "horns" ? 0x101014 : Shade(d.secondary, 0.6f));
	else if (h != "bald" && h != "mohawk") ellipse(0.5f, 0.38f, 0.21f, 0.25f, d.hair);
	poly({ { 0.33f, 0.33f }, { 0.38f, 0.24f }, { 0.5f, 0.21f }, { 0.62f, 0.24f }, { 0.67f, 0.33f }, { 0.66f, 0.5f }, { 0.58f, 0.64f }, { 0.5f, 0.68f }, { 0.42f, 0.64f }, { 0.34f, 0.5f } }, h == "visor" || h == "horns" ? Shade(d.skin, 0.9f) : d.skin);
	poly({ { 0.5f, 0.21f }, { 0.62f, 0.24f }, { 0.67f, 0.33f }, { 0.66f, 0.5f }, { 0.58f, 0.64f }, { 0.5f, 0.68f }, { 0.54f, 0.5f } }, Shade(d.skin, h == "visor" || h == "horns" ? 0.7f : 0.86f));
	if (Has(d, "beard")) poly({ { 0.34f, 0.48f }, { 0.42f, 0.54f }, { 0.58f, 0.54f }, { 0.66f, 0.48f }, { 0.6f, 0.68f }, { 0.5f, 0.75f }, { 0.4f, 0.68f } }, d.hair);
	if (masked) poly({ { 0.33f, 0.45f }, { 0.67f, 0.45f }, { 0.65f, 0.54f }, { 0.58f, 0.66f }, { 0.5f, 0.71f }, { 0.42f, 0.66f }, { 0.35f, 0.54f } }, Shade(d.secondary, 0.8f));
	else poly({ { 0.45f, 0.585f }, { 0.55f, 0.58f }, { 0.54f, 0.6f }, { 0.46f, 0.6f } }, Shade(d.skin, 0.5f));

	if (h == "visor") poly({ { 0.31f, 0.38f }, { 0.69f, 0.38f }, { 0.65f, 0.46f }, { 0.35f, 0.46f } }, d.glow);
	else for (float s : { -1.f, 1.f })
	{
		const float x = 0.5f + s * 0.085f;
		poly({ { x - 0.045f, 0.42f }, { x + 0.045f, 0.42f }, { x + 0.03f, 0.445f }, { x - 0.03f, 0.445f } }, masked ? d.glow : 0xF4F4F4);
		if (!masked) ellipse(x, 0.431f, 0.013f, 0.014f, 0x101014);
		poly({ { x - s * 0.05f, 0.40f }, { x + s * 0.06f, 0.37f }, { x + s * 0.06f, 0.39f }, { x - s * 0.05f, 0.42f } }, h == "hood" || h == "horns" ? 0x000000 : Shade(d.hair, 0.8f));
	}
	// Fringe / crown
	if (h == "spiky") for (int i = 0; i < 7; ++i) { const float x = 0.27f + 0.065f * static_cast<float>(i); poly({ { x, 0.33f }, { x + 0.1f, 0.3f }, { x + 0.02f + 0.02f * static_cast<float>(i - 2), 0.05f + 0.03f * std::fabs(static_cast<float>(i) - 3.f) } }, Shade(d.hair, i & 1 ? 1.5f : 1.f)); }
	if (h == "mohawk") poly({ { 0.42f, 0.27f }, { 0.4f, 0.06f }, { 0.5f, 0.01f }, { 0.6f, 0.06f }, { 0.58f, 0.27f } }, d.hair);
	if (h == "ponytail" || h == "long") { poly({ { 0.3f, 0.42f }, { 0.32f, 0.24f }, { 0.5f, 0.16f }, { 0.52f, 0.24f }, { 0.38f, 0.32f } }, d.hair); poly({ { 0.7f, 0.42f }, { 0.68f, 0.24f }, { 0.5f, 0.16f }, { 0.52f, 0.24f }, { 0.62f, 0.32f } }, Shade(d.hair, 0.85f)); }
	if (h == "topknot") { ellipse(0.5f, 0.11f, 0.06f, 0.06f, d.hair); poly({ { 0.32f, 0.32f }, { 0.36f, 0.2f }, { 0.5f, 0.15f }, { 0.64f, 0.2f }, { 0.68f, 0.32f }, { 0.5f, 0.24f } }, d.hair); }
	if (h == "horns") for (float s : { -1.f, 1.f }) poly({ { 0.5f + s * 0.12f, 0.2f }, { 0.5f + s * 0.22f, 0.28f }, { 0.5f + s * 0.27f, 0.02f } }, d.secondary);
	if (Has(d, "headband")) poly({ { 0.32f, 0.29f }, { 0.68f, 0.29f }, { 0.67f, 0.34f }, { 0.33f, 0.34f } }, d.primary);
	return out;
}

// ------------------------------------------------------------------ Stages
namespace
{
const char* const kStageNames[kNumStages] = { "Neon City", "Dragon Temple", "Steel Factory", "Frozen Summit", "Grand Colosseum" };
const char* const kStageTaglines[kNumStages] = { "Rooftop above a rain-soaked skyline", "Moonlit shrine among cherry blossoms", "Foundry floor over molten steel", "Monastery gate on a frozen peak", "Ancient sand, roaring crowd" };

struct Builder
{
	StageDef s;
	Rng rnd;
	StagePart& Add(Shape shape, V3 pos, V3 size, uint32_t color, bool glow = false, Rot rot = Rot())
	{
		StagePart p;
		p.part = { 0, shape, pos, rot, size, color, glow };
		s.parts.push_back(p);
		return s.parts.back();
	}
	void Animate(Anim a, float phase) { s.parts.back().anim = a; s.parts.back().phase = phase; }
	void Perimeter() { s.parts.back().perimeter = true; }
	void Prop(V3 pos, std::vector<Part> parts) { s.props.push_back({ pos, std::move(parts) }); }
	void Light(V3 pos, uint32_t c, float intensity, float radius, bool flicker = false) { s.lights.push_back({ pos, c, intensity, radius, flicker }); }
	// Runs fn(x, y, yaw, i) along a rectangle around the arena.
	template <typename F> void Ring(float hx, float hy, float spacing, F fn)
	{
		int i = 0;
		for (float x = -hx; x <= hx + 1; x += spacing) { fn(x, -hy, 90.f, i++); fn(x, hy, -90.f, i++); }
		for (float y = -hy + spacing; y < hy - 1; y += spacing) { fn(-hx, y, 0.f, i++); fn(hx, y, 180.f, i++); }
	}
	void Floor(uint32_t a, uint32_t b, float tile)
	{
		const int nx = static_cast<int>(2000 / tile), ny = static_cast<int>(1400 / tile);
		for (int x = 0; x < nx; ++x) for (int y = 0; y < ny; ++y)
			Add(Shape::Cube, { (static_cast<float>(x) + 0.5f) * tile - 1000, (static_cast<float>(y) + 0.5f) * tile - 700, -10 }, { tile - 2, tile - 2, 20 }, (x + y) & 1 ? a : b);
	}
};

Part P(Shape s, V3 pos, V3 size, uint32_t c, bool glow = false, Rot rot = Rot()) { return { 0, s, pos, rot, size, c, glow }; }

void NeonCity(Builder& b)
{
	b.s.sky = 0x070A1C; b.s.fog = 0x2A1648; b.s.sun = 0x7C8CFF; b.s.ambient = 0x44508A; b.s.sunIntensity = 2.6f; b.s.sunPitch = -50; b.s.sunYaw = 60; b.s.fogDensity = 0.02f; b.s.weather = Weather::Rain;
	b.Floor(0x1B1E28, 0x222634, 200);
	b.Add(Shape::Cube, { 0, 0, -320 }, { 2060, 1460, 600 }, 0x11131B);
	const uint32_t neon[] = { 0xFF2A6D, 0x05D9E8, 0xF9C80E, 0x9D4EDD, 0x39FF88 };
	for (float side : { -1.f, 1.f })
	{
		b.Add(Shape::Cube, { 0, 700 * side, 22 }, { 2000, 6, 6 }, 0xFF2A6D, true); b.Animate(Anim::Pulse, side);
		b.Add(Shape::Cube, { 1000 * side, 0, 22 }, { 6, 1400, 6 }, 0x05D9E8, true); b.Animate(Anim::Pulse, side + 2);
	}
	for (int i = 0; i < 74; ++i)
	{
		const float a = static_cast<float>(i) / 74.f * 2 * kPi, r = b.rnd(1900, 5200), hgt = b.rnd(700, 2600), w = b.rnd(260, 560);
		const V3 c = { r * std::cos(a), r * std::sin(a), hgt / 2 - 900 };
		b.Add(Shape::Cube, c, { w, w, hgt }, Shade(0x1A2036, b.rnd(0.6f, 1.2f)));
		const uint32_t n = neon[i % 5];
		const float inward = w / 2 + 3;
		const float dx = std::fabs(std::cos(a)) > std::fabs(std::sin(a)) ? (std::cos(a) > 0 ? -1.f : 1.f) : 0.f, dy = dx != 0 ? 0.f : (std::sin(a) > 0 ? -1.f : 1.f);
		for (int k = 0; k < 3; ++k)
			b.Add(Shape::Cube, { c.x + dx * inward, c.y + dy * inward, c.z + hgt * (0.12f + 0.12f * static_cast<float>(k)) }, { dx != 0 ? 4 : w * b.rnd(0.4f, 0.9f), dy != 0 ? 4 : w * b.rnd(0.4f, 0.9f), b.rnd(8, 30) }, k == 0 ? n : 0xFFD9A0, true);
		if (i % 4 == 0) { b.Add(Shape::Cube, { c.x + dx * (inward + 6), c.y + dy * (inward + 6), c.z + hgt * 0.42f }, { dx != 0 ? 8.f : 90.f, dy != 0 ? 8.f : 90.f, 240 }, neon[(i / 4) % 5], true); b.Animate(Anim::Pulse, static_cast<float>(i)); }
	}
	for (int i = 0; i < 8; ++i) { b.Add(Shape::Cube, { b.rnd(-3000, 3000), i & 1 ? 1700.f : -1700.f, b.rnd(260, 800) }, { 90, 34, 18 }, i & 2 ? 0xFF3040 : 0xD8F0FF, true); b.Animate(Anim::Drive, static_cast<float>(i) * 1.7f); }
	b.Ring(1060, 760, 530, [&](float x, float y, float yaw, int i)
	{
		b.Add(Shape::Cube, { x, y, 60 }, { 130, 170, 120 }, 0x2A3040, false, { 0, yaw, 0 }); b.Perimeter();
		b.Add(Shape::Cylinder, { x, y, 126 }, { 90, 90, 12 }, 0x3C4458); b.Perimeter();
		if (i % 3 == 0) { b.Add(Shape::Cylinder, { x, y, 260 }, { 8, 8, 280 }, 0x3C4458); b.Perimeter(); b.Add(Shape::Sphere, { x, y, 404 }, { 18, 18, 18 }, 0xFF2030, true); b.Animate(Anim::Pulse, static_cast<float>(i)); b.Perimeter(); }
	});
	for (int i = 0; i < 6; ++i)
		b.Prop({ i < 3 ? -940.f : 940.f, -420.f + 420.f * static_cast<float>(i % 3), 0 }, { P(Shape::Cube, { 0, 0, 45 }, { 60, 90, 90 }, 0x30384C), P(Shape::Cube, { i < 3 ? 32.f : -32.f, 0, 50 }, { 4, 74, 60 }, neon[i % 5], true), P(Shape::Cube, { 0, 0, 96 }, { 70, 100, 10 }, 0x444E66) });
	b.Light({ -700, -500, 320 }, 0xFF2A6D, 5, 1500); b.Light({ 700, 500, 320 }, 0x05D9E8, 5, 1500); b.Light({ 0, 0, 620 }, 0xC8D0FF, 5, 1500); b.Light({ 700, -500, 320 }, 0x9D4EDD, 4, 1300, true);
}

void DragonTemple(Builder& b)
{
	b.s.sky = 0x2A2148; b.s.fog = 0x8A5A80; b.s.sun = 0xFFC9A0; b.s.ambient = 0x8878A8; b.s.sunIntensity = 3.2f; b.s.sunPitch = -28; b.s.sunYaw = 215; b.s.fogDensity = 0.012f; b.s.weather = Weather::Petals;
	b.Floor(0x8A8478, 0x7C766C, 200);
	b.Add(Shape::Cylinder, { 0, 0, -22 }, { 9000, 9000, 40 }, 0x3E4A34);
	b.Add(Shape::Sphere, { -5200, -5200, 2300 }, { 900, 900, 900 }, 0xFFF0D0, true);
	// Pagoda and side halls on every side, so each camera angle has a landmark
	for (int k = 0; k < 4; ++k)
	{
		const float a = static_cast<float>(k) * kPi / 2, cx = std::cos(a) * (k & 1 ? 1500.f : 2100.f), cy = std::sin(a) * 1700, yaw = static_cast<float>(k) * 90;
		const int floors = k == 3 ? 5 : 2;
		for (int f = 0; f < floors; ++f)
		{
			const float z = 40 + static_cast<float>(f) * 230, w = (k == 3 ? 760.f : 900.f) - static_cast<float>(f) * 90;
			b.Add(Shape::Cube, { cx, cy, z + 90 }, { w * 0.7f, w * 0.7f, 180 }, 0xE8DCC0, false, { 0, yaw, 0 });
			b.Add(Shape::Cube, { cx, cy, z + 90 }, { w * 0.72f, w * 0.3f, 130 }, 0xFFB860, true, { 0, yaw, 0 });
			b.Add(Shape::Cube, { cx, cy, z + 195 }, { w, w, 24 }, 0x3A2430, false, { 0, yaw, 0 });
			b.Add(Shape::Cube, { cx, cy, z + 216 }, { w * 0.8f, w * 0.8f, 24 }, 0x503040, false, { 0, yaw, 0 });
			for (int c = 0; c < 4; ++c)
			{
				const float ca = kPi / 4 + static_cast<float>(c) * kPi / 2;
				b.Add(Shape::Cylinder, { cx + std::cos(ca) * w * 0.5f, cy + std::sin(ca) * w * 0.5f, z + 90 }, { 26, 26, 190 }, 0xB02A24);
			}
		}
	}
	for (int i = 0; i < 18; ++i)
	{
		const float a = (static_cast<float>(i) + 0.5f) / 18.f * 2 * kPi, r = b.rnd(1450, 2300), x = r * std::cos(a), y = r * std::sin(a) * 0.85f;
		b.Add(Shape::Cylinder, { x, y, 130 }, { 44, 44, 280 }, 0x4A342C, false, { b.rnd(-8, 8), 0, b.rnd(-8, 8) });
		for (int k = 0; k < 6; ++k) { b.Add(Shape::Sphere, { x + b.rnd(-130, 130), y + b.rnd(-130, 130), b.rnd(270, 420) }, { b.rnd(170, 280), b.rnd(170, 280), b.rnd(110, 170) }, k & 1 ? 0xF7A8C4 : 0xE888AE); b.Animate(Anim::Sway, static_cast<float>(i + k)); }
	}
	b.Ring(1050, 750, 350, [&](float x, float y, float yaw, int i)
	{
		b.Add(Shape::Cylinder, { x, y, 45 }, { 24, 24, 90 }, 0xB02A24); b.Perimeter();
		b.Add(Shape::Cube, { x, y, 78 }, { 10, 350, 12 }, 0x8E201C, false, { 0, yaw, 0 }); b.Perimeter();
		if (i % 4 == 0) { b.Add(Shape::Sphere, { x, y, 150 }, { 46, 46, 56 }, 0xFF7A30, true); b.Animate(Anim::Sway, static_cast<float>(i)); b.Perimeter(); }
	});
	for (int i = 0; i < 6; ++i)
		b.Prop({ i < 3 ? -930.f : 930.f, -440.f + 440.f * static_cast<float>(i % 3), 0 }, { P(Shape::Cylinder, { 0, 0, 12 }, { 70, 70, 24 }, 0x8C8880), P(Shape::Cylinder, { 0, 0, 56 }, { 34, 34, 70 }, 0x9A968C), P(Shape::Cube, { 0, 0, 108 }, { 56, 56, 36 }, 0xFFC070, true), P(Shape::Cone, { 0, 0, 142 }, { 96, 96, 34 }, 0x7C786E) });
	b.Light({ -800, 0, 260 }, 0xFF9040, 4, 1200, true); b.Light({ 800, 0, 260 }, 0xFF9040, 4, 1200, true); b.Light({ 0, 0, 640 }, 0xFFE0D0, 4, 1500);
}

void SteelFactory(Builder& b)
{
	b.s.sky = 0x120A08; b.s.fog = 0x5A2410; b.s.sun = 0xFFB080; b.s.ambient = 0x7A5A48; b.s.sunIntensity = 2.6f; b.s.sunPitch = -60; b.s.sunYaw = 20; b.s.fogDensity = 0.02f; b.s.weather = Weather::Sparks;
	b.Floor(0x3A3C40, 0x32343A, 200);
	b.Add(Shape::Cube, { 0, 0, -130 }, { 7000, 7000, 20 }, 0xFF5A10, true); b.Animate(Anim::Pulse, 0);
	b.Add(Shape::Cube, { 0, 0, -70 }, { 2040, 1440, 100 }, 0x24262A);
	for (int i = 0; i < 26; ++i)
	{
		const float a = static_cast<float>(i) / 26.f * 2 * kPi, x = 2500 * std::cos(a), y = 2100 * std::sin(a), yaw = a * 180 / kPi;
		b.Add(Shape::Cube, { x * 1.15f, y * 1.15f, 700 }, { 60, 720, 1700 }, i & 1 ? 0x2A2622 : 0x332D28, false, { 0, yaw, 0 });
		b.Add(Shape::Cube, { x, y, 700 }, { 90, 90, 1700 }, 0x4A3A2C, false, { 0, yaw, 0 });
		if (i % 3 == 0) b.Add(Shape::Cube, { x * 1.12f, y * 1.12f, 900 }, { 20, 300, 160 }, 0xFFB050, true, { 0, yaw, 0 });
	}
	for (int k = 0; k < 6; ++k)
	{
		const float a = (static_cast<float>(k) + 0.5f) / 6.f * 2 * kPi, x = 1750 * std::cos(a), y = 1450 * std::sin(a);
		b.Add(Shape::Cylinder, { x, y, 260 }, { 420, 420, 640 }, 0x54483C); b.Add(Shape::Cylinder, { x, y, 590 }, { 350, 350, 14 }, 0xFFA020, true); b.Animate(Anim::Pulse, static_cast<float>(k));
		b.Add(Shape::Cylinder, { x * 0.92f, y * 0.92f, 230 }, { 90, 90, 720 }, 0xFF6A18, true); b.Animate(Anim::Pulse, static_cast<float>(k) + 1);
		const float ga = a + kPi / 6, gx = 1700 * std::cos(ga), gy = 1400 * std::sin(ga);
		for (int t = 0; t < 6; ++t) { b.Add(Shape::Cube, { gx, gy, 260 }, { 40, 560, 70 }, 0x6A6E74, false, { 0, ga * 180 / kPi, static_cast<float>(t) * 30 }); b.Animate(Anim::Spin, k & 1 ? 1.f : -1.f); }
	}
	for (int i = 0; i < 4; ++i) b.Add(Shape::Cube, { 0, -900.f + 600.f * static_cast<float>(i), 1250 }, { 4600, 70, 90 }, 0x4A3A2C);
	b.Ring(1040, 740, 520, [&](float x, float y, float yaw, int)
	{
		b.Add(Shape::Cylinder, { x, y, 55 }, { 14, 14, 110 }, 0xE8B020); b.Perimeter();
		b.Add(Shape::Cube, { x, y, 104 }, { 8, 520, 10 }, 0xE8B020, false, { 0, yaw, 0 }); b.Perimeter();
		b.Add(Shape::Cube, { x, y, 56 }, { 8, 520, 8 }, 0x202226, false, { 0, yaw, 0 }); b.Perimeter();
	});
	for (int i = 0; i < 6; ++i)
		b.Prop({ i < 3 ? -930.f : 930.f, -420.f + 420.f * static_cast<float>(i % 3), 0 }, { P(Shape::Cylinder, { 0, 0, 45 }, { 60, 60, 90 }, i & 1 ? 0xB03018 : 0x2C5A8C), P(Shape::Cylinder, { 0, 0, 62 }, { 64, 64, 6 }, 0x181A1E), P(Shape::Cylinder, { 0, 0, 28 }, { 64, 64, 6 }, 0x181A1E), P(Shape::Cylinder, { 0, 62, 45 }, { 56, 56, 90 }, 0x5A5E64) });
	b.Light({ -900, -600, 120 }, 0xFF6A18, 6, 1500, true); b.Light({ 900, 600, 120 }, 0xFF6A18, 6, 1500, true); b.Light({ 0, 0, 640 }, 0xFFD8B0, 6, 1600);
}

void FrozenSummit(Builder& b)
{
	b.s.sky = 0x7FA6CC; b.s.fog = 0xC4DAEC; b.s.sun = 0xE8F2FF; b.s.ambient = 0xA8C0DC; b.s.sunIntensity = 4.0f; b.s.sunPitch = -38; b.s.sunYaw = 130; b.s.fogDensity = 0.025f; b.s.weather = Weather::Snow;
	b.Floor(0xA8B4C2, 0x9CAAB8, 200);
	b.Add(Shape::Cylinder, { 0, 0, -26 }, { 5200, 5200, 40 }, 0xDDE8F2);
	for (int i = 0; i < 30; ++i)
	{
		const float a = static_cast<float>(i) / 30.f * 2 * kPi + b.rnd(-0.08f, 0.08f), r = b.rnd(4200, 7600), hgt = b.rnd(1800, 4200), w = b.rnd(2200, 3800);
		b.Add(Shape::Cone, { r * std::cos(a), r * std::sin(a), hgt / 2 - 500 }, { w, w, hgt }, 0x6E8298, false, { 0, b.rnd(0, 90), 0 });
		b.Add(Shape::Cone, { r * std::cos(a), r * std::sin(a), hgt * 0.8f - 480 }, { w * 0.42f, w * 0.42f, hgt * 0.42f }, 0xF2F8FF);
	}
	for (int k = 0; k < 4; ++k)
	{
		const float a = static_cast<float>(k) * kPi / 2, yaw = static_cast<float>(k) * 90, x = std::cos(a) * 1700, y = std::sin(a) * 1350;
		const float tx = -std::sin(a), ty = std::cos(a);
		for (float s : { -1.f, 1.f }) { b.Add(Shape::Cylinder, { x + tx * 280 * s, y + ty * 280 * s, 250 }, { 70, 70, 540 }, 0x8A3038); b.Add(Shape::Cylinder, { x + tx * 280 * s, y + ty * 280 * s, 18 }, { 110, 110, 40 }, 0x5A6470); }
		b.Add(Shape::Cube, { x, y, 530 }, { 90, 860, 60 }, 0x8A3038, false, { 0, yaw, 0 }); b.Add(Shape::Cube, { x, y, 572 }, { 130, 940, 28 }, 0xF2F8FF, false, { 0, yaw, 0 }); b.Add(Shape::Cube, { x, y, 420 }, { 56, 640, 44 }, 0x8A3038, false, { 0, yaw, 0 });
	}
	for (int i = 0; i < 26; ++i)
	{
		const float a = b.rnd(0, 2 * kPi), r = b.rnd(1550, 2450), x = r * std::cos(a), y = r * std::sin(a);
		b.Add(Shape::Cylinder, { x, y, 40 }, { 30, 30, 120 }, 0x4A3A34);
		for (int k = 0; k < 3; ++k) b.Add(Shape::Cone, { x, y, 140 + 85.f * static_cast<float>(k) }, { 210 - 50.f * static_cast<float>(k), 210 - 50.f * static_cast<float>(k), 150 }, k == 2 ? 0xF2F8FF : 0x3A5A58);
	}
	b.Ring(1060, 760, 265, [&](float x, float y, float yaw, int i)
	{
		b.Add(Shape::Cube, { x, y, 34 }, { 70, 240, 68 }, 0x7C8896, false, { 0, yaw, 0 }); b.Perimeter();
		b.Add(Shape::Sphere, { x, y, 70 }, { 90, 260, 34 }, 0xF2F8FF, false, { 0, yaw, 0 }); b.Perimeter();
		if (i % 5 == 0) { b.Add(Shape::Cube, { x, y, 190 }, { 6, 60, 200 }, 0x2E60B0, false, { 0, yaw, 0 }); b.Animate(Anim::Sway, static_cast<float>(i)); b.Perimeter(); }
	});
	for (int i = 0; i < 6; ++i)
		b.Prop({ i < 3 ? -930.f : 930.f, -420.f + 420.f * static_cast<float>(i % 3), 0 }, { P(Shape::Cone, { 0, 0, 70 }, { 60, 60, 150 }, 0xA8E4FF), P(Shape::Cone, { 18, 26, 45 }, { 44, 44, 100 }, 0xC8F0FF, false, { 0, 0, 16 }), P(Shape::Cone, { -14, -26, 40 }, { 44, 44, 90 }, 0x90D4F8, false, { 0, 0, -18 }) });
	b.Light({ 0, 0, 640 }, 0xE0F0FF, 3, 1600);
}

void GrandColosseum(Builder& b)
{
	b.s.sky = 0xE0A060; b.s.fog = 0xE8B880; b.s.sun = 0xFFD8A0; b.s.ambient = 0xB89878; b.s.sunIntensity = 5.0f; b.s.sunPitch = -34; b.s.sunYaw = 300; b.s.fogDensity = 0.008f; b.s.weather = Weather::Confetti;
	b.Floor(0xC8A268, 0xC09A60, 200);
	b.Add(Shape::Cylinder, { 0, 0, -24 }, { 4200, 4200, 40 }, 0xB89058);
	const uint32_t shirts[] = { 0xB02A24, 0xE8DCC0, 0x2E60B0, 0xE8B020, 0x4A7A3A, 0x7A3A7A };
	const int seg = 36;
	for (int i = 0; i < seg; ++i)
	{
		const float a = (static_cast<float>(i) + 0.5f) / seg * 2 * kPi, yaw = a * 180 / kPi, ca = std::cos(a), sa = std::sin(a);
		for (int t = 0; t < 3; ++t)
		{
			const float r = 1520 + 190.f * static_cast<float>(t), z = 130 + 110.f * static_cast<float>(t), len = 2 * kPi * r / seg + 8;
			b.Add(Shape::Cube, { r * ca, r * sa, z / 2 }, { 190, len, z }, t & 1 ? 0xB8A078 : 0xC8B088, false, { 0, yaw, 0 });
			for (int c = 0; c < 2; ++c)
			{
				const float off = (static_cast<float>(c) - 0.5f) * len * 0.5f + b.rnd(-20, 20);
				b.Add(Shape::Sphere, { r * ca - sa * off, r * sa + ca * off, z + 42 }, { 44, 56, 84 }, shirts[(i * 7 + t * 3 + c) % 6], false, { 0, yaw, 0 }); b.Animate(Anim::Crowd, b.rnd(0, 6));
				b.Add(Shape::Sphere, { r * ca - sa * off, r * sa + ca * off, z + 98 }, { 26, 26, 30 }, (i + c) & 1 ? 0xD8A077 : 0x8A5A3C); b.Animate(Anim::Crowd, b.s.parts[b.s.parts.size() - 2].phase); // head bobs with its body
			}
		}
		b.Add(Shape::Cylinder, { 2180 * ca, 2180 * sa, 620 }, { 90, 90, 560 }, 0xD8C49C);
		b.Add(Shape::Cube, { 2180 * ca, 2180 * sa, 930 }, { 150, 400, 80 }, 0xC8B088, false, { 0, yaw, 0 });
		if (i % 3 == 0) { b.Add(Shape::Cube, { 2120 * ca, 2120 * sa, 700 }, { 8, 130, 340 }, i % 2 ? 0xB02A24 : 0xE8B020, false, { 0, yaw, 0 }); b.Animate(Anim::Sway, static_cast<float>(i)); }
	}
	for (int i = 0; i < 6; ++i)
		b.Prop({ i < 3 ? -930.f : 930.f, -420.f + 420.f * static_cast<float>(i % 3), 0 }, { P(Shape::Cylinder, { 0, 0, 10 }, { 84, 84, 20 }, 0xC8B088), P(Shape::Cylinder, { 0, 0, 80 }, { 56, 56, 120 }, 0xE0D0AC), P(Shape::Cube, { 0, 0, 146 }, { 84, 84, 14 }, 0xC8B088), P(Shape::Sphere, { 0, 0, 178 }, { 50, 50, 54 }, 0xFF9030, true) });
	b.Light({ -930, 0, 240 }, 0xFF9030, 3, 1000, true); b.Light({ 930, 0, 240 }, 0xFF9030, 3, 1000, true); b.Light({ 0, 0, 640 }, 0xFFE8C8, 3, 1600);
}
}

const char* StageName(int i) { return kStageNames[((i % kNumStages) + kNumStages) % kNumStages]; }
const char* StageTagline(int i) { return kStageTaglines[((i % kNumStages) + kNumStages) % kNumStages]; }

StageDef BuildStage(int index)
{
	const int i = ((index % kNumStages) + kNumStages) % kNumStages;
	Builder b{ StageDef(), Rng{ 7919u * static_cast<uint32_t>(i + 1) } };
	b.s.name = StageName(i);
	b.s.tagline = StageTagline(i);
	switch (i)
	{
	case 0: b.s.id = "neon"; NeonCity(b); break;
	case 1: b.s.id = "temple"; DragonTemple(b); break;
	case 2: b.s.id = "factory"; SteelFactory(b); break;
	case 3: b.s.id = "summit"; FrozenSummit(b); break;
	default: b.s.id = "colosseum"; GrandColosseum(b); break;
	}
	return b.s;
}
}
