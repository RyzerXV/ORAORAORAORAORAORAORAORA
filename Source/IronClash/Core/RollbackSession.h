// Minimal two-player rollback driver (GGPO style) on top of the deterministic core.
// Transport is deliberately left out: feed remote inputs from any socket layer.
#pragma once
#include "FightSim.h"

namespace fc
{
class RollbackSession
{
public:
	static constexpr int kWindow = 64;          // ring size
	static constexpr int kMaxPrediction = 8;    // stall instead of predicting further than this

	void Start(const Roster* inRoster, const MatchRules& inRules, const MatchState& initial, int inLocalPlayer, int inInputDelay = 2)
	{
		roster = inRoster;
		rules = inRules;
		state = initial;
		localPlayer = inLocalPlayer;
		inputDelay = inInputDelay;
		frame = 0;
		confirmedRemote = inInputDelay - 1;     // both sides agree the first frames are neutral
		firstWrong = -1;
		resimulated = 0;
		for (Slot& s : slots) s = Slot();
	}

	// Call once per 60 Hz tick. Returns false when the remote is too far behind and we must wait.
	bool Advance(InputBits localInput)
	{
		if (frame - confirmedRemote > kMaxPrediction) return false;
		if (firstWrong >= 0) Resimulate();
		At(frame + inputDelay).input[localPlayer] = localInput;
		if (frame > confirmedRemote) At(frame).input[1 - localPlayer] = Predict();
		Simulate(frame);
		++frame;
		return true;
	}

	// Inputs must arrive in frame order (the transport resends until acknowledged).
	void AddRemoteInput(int remoteFrame, InputBits input)
	{
		if (remoteFrame != confirmedRemote + 1) return;
		if (remoteFrame < frame && At(remoteFrame).input[1 - localPlayer] != input && firstWrong < 0) firstWrong = remoteFrame;
		At(remoteFrame).input[1 - localPlayer] = input;
		lastRemote = input;
		confirmedRemote = remoteFrame;
	}

	// Applies pending corrections immediately; call before comparing checksums or when the match ends.
	void Flush() { if (firstWrong >= 0) Resimulate(); }

	const MatchState& State() const { return state; }
	int Frame() const { return frame; }
	int LocalInputFrame() const { return frame + inputDelay; } // frame number to attach to the next local input packet
	int ResimulatedFrames() const { return resimulated; }

private:
	struct Slot { MatchState before; InputBits input[2] = { 0, 0 }; };
	Slot& At(int f) { return slots[f % kWindow]; }
	// Attack buttons rarely repeat, held directions and block usually do.
	InputBits Predict() const { return static_cast<InputBits>(lastRemote & (kUp | kDown | kLeft | kRight | kBlock)); }

	void Simulate(int f)
	{
		At(f).before = state;
		Step(*roster, rules, state, At(f).input[0], At(f).input[1]);
	}

	void Resimulate()
	{
		state = At(firstWrong).before;
		for (int f = firstWrong; f < frame; ++f)
		{
			if (f > confirmedRemote) At(f).input[1 - localPlayer] = Predict();
			Simulate(f);
			++resimulated;
		}
		firstWrong = -1;
	}

	const Roster* roster = nullptr;
	MatchRules rules;
	MatchState state;
	Slot slots[kWindow];
	int localPlayer = 0, inputDelay = 2, frame = 0, confirmedRemote = 1, firstWrong = -1, resimulated = 0;
	InputBits lastRemote = 0;
};
}
