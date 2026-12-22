#include "FightSynth.h"

#include <cmath>

namespace fc
{
namespace
{
constexpr float kTau = 6.2831853f;
float NoteHz(int midi) { return 440.f * std::pow(2.f, static_cast<float>(midi - 69) / 12.f); }

struct Song
{
	float bpm;
	int root;            // midi note of the bass
	int chords[8];       // semitone offsets, one per bar
	int lead[16];        // scale steps, -1 = rest
	const char* kick;
	const char* snare;
	bool drive;
};
const Song kSongs[kNumTracks] = {
	{ 100, 33, { 0, 0, 0, 0, 0, 0, 0, 0 }, { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 }, "................", "................", false },
	{ 104, 33, { 0, 0, 8, 8, 3, 3, 10, 10 }, { 0, -1, -1, 7, -1, -1, 10, -1, 12, -1, -1, 10, -1, -1, 7, -1 }, "x.....x...x.....", "....x.......x...", false },
	{ 148, 33, { 0, 0, 3, 5, 0, 0, 8, 10 }, { 12, -1, 12, 15, -1, 12, 10, -1, 7, -1, 10, 12, -1, 7, 5, 3 }, "x...x...x...x.x.", "....x.......x..x", true },
	{ 164, 29, { 0, 1, 0, 6, 0, 1, 8, 7 }, { 12, 13, 12, -1, 18, -1, 12, -1, 13, 12, 7, -1, 6, 7, 0, -1 }, "x.x.x.x.x.x.x.xx", "....x..x....x..x", true } };
}

float Synth::Noise()
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return static_cast<float>(rng & 0xFFFF) / 32768.f - 1.f;
}

Synth::Voice& Synth::Alloc(bool music)
{
	// Music may never steal the voices reserved for effects.
	const int from = music ? 0 : 28, to = music ? 28 : kVoices;
	int oldest = from;
	for (int i = from; i < to; ++i)
	{
		if (!voices[i].active) return voices[i];
		if (voices[i].time > voices[oldest].time) oldest = i;
	}
	return voices[oldest];
}

void Synth::Add(float tone, float freq, float freqEnd, float noise, float cutoff, float decay, float length, float volume, float delay, bool square, bool music, float attack)
{
	Voice v;
	v.tone = tone; v.freq = freq; v.freqEnd = freqEnd; v.noise = noise; v.cutoff = cutoff; v.decay = decay;
	v.length = length; v.volume = volume; v.delay = delay; v.square = square; v.music = music; v.attack = attack;
	v.active = true;
	Alloc(music) = v;
}

void Synth::PlaySample(const std::vector<float>* mono, int sourceRate, float volume)
{
	if (!mono || mono->empty()) return;
	Voice v;
	v.sample = mono;
	v.sampleStep = static_cast<double>(sourceRate) / sampleRate;
	v.volume = volume;
	v.active = true;
	Alloc(false) = v;
}

void Synth::Play(Sfx sfx, float volume)
{
	const float d = 0.92f + 0.08f * (Noise() + 1.f); // slight detune keeps repeated hits from sounding identical
	switch (sfx)
	{
	case Sfx::Whoosh: Add(0, 0, 0, 0.5f, 0.10f * d, 16, 0.22f, volume * 0.5f, 0, false, false, 0.05f); break;
	case Sfx::HitLight: Add(0.8f, 210 * d, 70, 0.8f, 0.35f, 22, 0.25f, volume); Add(0, 0, 0, 0.6f, 0.9f, 60, 0.06f, volume); break;
	case Sfx::HitHeavy: Add(1.f, 150 * d, 38, 0.6f, 0.22f, 9, 0.5f, volume * 1.2f); Add(0, 0, 0, 1.f, 0.7f, 34, 0.15f, volume); Add(0.3f, 900 * d, 200, 0, 1, 40, 0.1f, volume); break;
	case Sfx::Block: Add(0.4f, 320 * d, 240, 0.5f, 0.5f, 30, 0.18f, volume * 0.8f); break;
	case Sfx::PerfectBlock: Add(0.5f, 1500, 1480, 0.2f, 0.9f, 9, 0.5f, volume * 0.7f); Add(0.4f, 2250, 2240, 0, 1, 11, 0.5f, volume * 0.6f); break;
	case Sfx::Parry: Add(0.5f, 1900, 1880, 0.5f, 0.95f, 7, 0.7f, volume * 0.8f); Add(0.4f, 2850, 2800, 0, 1, 8, 0.6f, volume * 0.6f); Add(0.6f, 120, 50, 0, 1, 8, 0.4f, volume); break;
	case Sfx::Throw: Add(0.6f, 130 * d, 60, 0.6f, 0.15f, 14, 0.3f, volume); break;
	case Sfx::Land: Add(0.7f, 95 * d, 45, 0.4f, 0.10f, 18, 0.25f, volume * 0.8f); break;
	case Sfx::Special: Add(0.4f, 220, 880, 0.4f, 0.3f, 5, 0.45f, volume * 0.6f, 0, true, false, 0.03f); break;
	case Sfx::Projectile: Add(0.5f, 900, 180, 0.3f, 0.4f, 7, 0.4f, volume * 0.6f); break;
	case Sfx::UltStart: Add(0.7f, 55, 440, 0.4f, 0.25f, 1.5f, 1.0f, volume * 0.8f, 0, true, false, 0.3f); Add(1.f, 60, 30, 0.6f, 0.2f, 3, 1.2f, volume, 0.75f); break;
	case Sfx::Rage: Add(0.7f, 80, 160, 0.5f, 0.12f, 2.5f, 1.0f, volume * 0.8f, 0, true, false, 0.1f); break;
	case Sfx::Ko: Add(1.f, 110, 26, 0.7f, 0.2f, 2.4f, 1.8f, volume * 1.3f); Add(0, 0, 0, 1.f, 0.5f, 8, 0.6f, volume); break;
	case Sfx::Smash: for (int i = 0; i < 5; ++i) Add(0.2f, 700.f + 260.f * static_cast<float>(i) * d, 200, 0.8f, 0.6f, 14, 0.4f, volume * 0.5f, 0.035f * static_cast<float>(i)); break;
	case Sfx::UiMove: Add(0.4f, 660, 660, 0, 1, 40, 0.08f, volume * 0.5f, 0, true); break;
	case Sfx::UiAccept: Add(0.4f, 660, 660, 0, 1, 24, 0.12f, volume * 0.5f, 0, true); Add(0.4f, 990, 990, 0, 1, 14, 0.25f, volume * 0.5f, 0.07f, true); break;
	case Sfx::UiBack: Add(0.4f, 440, 300, 0, 1, 22, 0.15f, volume * 0.5f, 0, true); break;
	case Sfx::Gong: Add(0.6f, 196, 194, 0.1f, 0.3f, 1.6f, 2.5f, volume * 0.7f); Add(0.4f, 311, 309, 0, 1, 2, 2.f, volume * 0.6f); Add(0.3f, 523, 520, 0, 1, 3, 1.5f, volume * 0.5f); break;
	}
}

void Synth::SetMusic(Track inTrack)
{
	if (track == inTrack) return;
	track = inTrack;
	step = 0;
	untilStep = 0;
	for (int i = 0; i < 28; ++i) voices[i].length = std::fmin(voices[i].length, voices[i].time + 0.1f);
}

void Synth::MusicStep()
{
	const Song& s = kSongs[static_cast<int>(track)];
	const int beat = step % 16, bar = (step / 16) % 8;
	const int root = s.root + s.chords[bar];
	if (s.kick[beat] == 'x') Add(1.f, 140, 42, 0.1f, 0.3f, 14, 0.3f, 0.75f, 0, false, true);
	if (s.snare[beat] == 'x') Add(0.3f, 210, 160, 0.9f, 0.6f, 17, 0.22f, 0.42f, 0, false, true);
	Add(0, 0, 0, 0.6f, 0.95f, beat % 4 == 2 ? 28.f : 70.f, 0.1f, 0.12f, 0, false, true);
	// Bass: driving eighths in fights, half-time pulses in menus
	if (s.drive ? beat % 2 == 0 || beat == 15 : beat % 8 == 0 || beat == 6)
		Add(0.6f, NoteHz(root + (beat == 14 ? 12 : 0)), NoteHz(root), 0, 1, s.drive ? 9.f : 3.f, s.drive ? 0.2f : 0.9f, 0.34f, 0, true, true);
	if (beat == 0)
	{
		for (int n : { 12, 19, 24 }) Add(0.35f, NoteHz(root + n), NoteHz(root + n), 0, 1, 0.9f, 1.5f, s.drive ? 0.13f : 0.2f, 0, true, true, 0.03f);
	}
	const bool leadOn = !s.drive || (step / 128) % 2 == 1 || bar >= 4;
	if (leadOn && s.lead[beat] >= 0)
	{
		const float hz = NoteHz(s.root + 24 + s.lead[beat]);
		Add(0.4f, hz, hz, 0, 1, 7, 0.35f, 0.15f, 0, s.drive, true, 0.005f);
		Add(0.3f, hz, hz, 0, 1, 7, 0.3f, 0.06f, static_cast<float>(60.0 / static_cast<double>(s.bpm)) * 0.75f, s.drive, true, 0.005f);
	}
	++step;
}

void Synth::Render(float* out, int numSamples)
{
	const float dt = 1.f / static_cast<float>(sampleRate);
	for (int n = 0; n < numSamples; ++n)
	{
		if (track != Track::None)
		{
			untilStep -= 1;
			if (untilStep <= 0)
			{
				untilStep += 60.0 / static_cast<double>(kSongs[static_cast<int>(track)].bpm) / 4.0 * sampleRate;
				MusicStep();
			}
		}
		float mix = 0;
		for (Voice& v : voices)
		{
			if (!v.active) continue;
			if (v.sample)
			{
				const size_t i = static_cast<size_t>(v.samplePos);
				if (i + 1 >= v.sample->size()) { v.active = false; continue; }
				const float frac = static_cast<float>(v.samplePos - static_cast<double>(i));
				mix += ((*v.sample)[i] * (1 - frac) + (*v.sample)[i + 1] * frac) * v.volume * sfxVolume;
				v.samplePos += v.sampleStep;
				v.time += dt;
				continue;
			}
			if (v.delay > 0) { v.delay -= dt; continue; }
			if (v.time >= v.length) { v.active = false; continue; }
			const float t = v.time / v.length;
			const float freq = v.freq + (v.freqEnd - v.freq) * std::sqrt(t);
			v.phase += freq * dt;
			if (v.phase >= 1.f) v.phase -= std::floor(v.phase);
			float s = std::sin(v.phase * kTau);
			if (v.square) s = std::tanh(s * 3.f) * 0.7f;
			float sig = s * v.tone;
			if (v.noise > 0) { v.low += v.cutoff * (Noise() - v.low); sig += v.low * v.noise; }
			const float fadeOut = std::fmin(1.f, (v.length - v.time) * 60.f);
			const float env = std::fmin(1.f, v.time / v.attack) * std::exp(-v.decay * v.time) * fadeOut;
			mix += sig * env * v.volume * (v.music ? musicVolume : sfxVolume);
			v.time += dt;
		}
		out[n] = std::tanh(mix * 0.8f);
	}
}
}
