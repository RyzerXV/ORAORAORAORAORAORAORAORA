// Godot binding for the engine-independent fight core in Source/IronClash.
// Converts the core's cm / Z-up space to Godot's metres / Y-up: (x, y, z) -> (x, z, y) / 100.
#pragma once
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <memory>

#include "Core/FightAI.h"
#include "Core/FightSim.h"
#include "Presentation/FightLook.h"
#include "Presentation/FightSynth.h"

class IronCore : public godot::RefCounted
{
	GDCLASS(IronCore, godot::RefCounted)

public:
	// Data. Returns an empty string or a readable error.
	godot::String load_roster(const godot::String& base, const godot::PackedStringArray& ids, const godot::PackedStringArray& texts);
	int fighter_count() const { return roster.Count(); }
	godot::Dictionary fighter_info(int index) const;
	godot::Array fighter_moves(int index) const;
	godot::Array fighter_portrait(int index) const;
	godot::Dictionary stage(int index) const;

	// Simulation
	void start_match(int fighter0, int fighter1, const godot::Dictionary& options, int64_t seed);
	void step(int input0, int input1);
	int ai_input(int player, int level);
	int block_input(int player) const; // training dummy: correct guard for the attack on screen
	godot::Dictionary snapshot() const;
	godot::Array events() const;
	godot::Array debug_boxes() const;
	godot::PackedInt32Array input_history(int player) const;
	int64_t checksum() const { return fc::Checksum(current); }

	// Animated bodies: two slots shared by matches and menus
	godot::Array build_body(int slot, int fighter, bool alternate_colors);
	void animate_match(int slot, double alpha, double delta);
	void animate_showcase(int slot, double delta, bool celebrate);
	godot::Dictionary body(int slot) const;

	// Audio
	void synth_start(int rate);
	void synth_play(int sfx, double volume);
	void synth_music(int track);
	void synth_volumes(double music, double sfx);
	godot::PackedVector2Array synth_render(int frames);

protected:
	static void _bind_methods();

private:
	struct Body
	{
		fc::FighterDef def;
		fc::Pose shown;
		fc::Skeleton solved;
		godot::Vector3 position;
		float clock = 0, celebrate = 0, yaw = 0;
		bool first = true;
	};
	void Show(Body& b, const fc::Pose& target, float sharpness, float delta);

	fc::Roster roster;
	fc::MatchRules rules;
	fc::MatchState current, previous;
	fc::AiState ai[2];
	Body bodies[2];
	int freeFrame[2] = { 0, 0 }, advantage = 0;
	bool measuring = false;
	std::unique_ptr<fc::Synth> synth;
};
