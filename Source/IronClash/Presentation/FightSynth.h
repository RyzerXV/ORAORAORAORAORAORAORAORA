// Software synthesizer for every sound effect and the music, so the game has
// complete audio without a single imported asset. No engine dependencies.
// Call Play/SetMusic from one thread and Render from another only through an
// external queue (UFightAudio does this).
#pragma once
#include <cstdint>
#include <vector>

namespace fc
{
enum class Sfx : uint8_t { Whoosh, HitLight, HitHeavy, Block, PerfectBlock, Parry, Throw, Land, Special, Projectile, UltStart, Rage, Ko, Smash, UiMove, UiAccept, UiBack, Gong };
constexpr int kNumSfx = 18;
enum class Track : uint8_t { None, Menu, Fight, Boss };
constexpr int kNumTracks = 4;

class Synth
{
public:
	explicit Synth(int inSampleRate) : sampleRate(inSampleRate) {}
	void Play(Sfx sfx, float volume);
	void PlaySample(const std::vector<float>* mono, int sourceRate, float volume); // the buffer must outlive the synth
	void SetMusic(Track inTrack);
	void SetVolumes(float inMusic, float inSfx) { musicVolume = inMusic; sfxVolume = inSfx; }
	void Render(float* outMono, int numSamples);

private:
	struct Voice
	{
		const std::vector<float>* sample = nullptr;
		double samplePos = 0, sampleStep = 1;
		float volume = 0;
		float phase = 0, freq = 0, freqEnd = 0;   // tone sweep
		float tone = 0, noise = 0, cutoff = 0.2f; // mix levels and one-pole low-pass coefficient
		float decay = 5;                          // 1/s
		float length = 0.3f, time = 0, delay = 0, attack = 0.002f;
		float low = 0;
		bool square = false, music = false, active = false;
	};
	Voice& Alloc(bool music);
	void Add(float tone, float freq, float freqEnd, float noise, float cutoff, float decay, float length, float volume, float delay = 0, bool square = false, bool music = false, float attack = 0.002f);
	void MusicStep();
	float Noise();

	static constexpr int kVoices = 56;
	Voice voices[kVoices];
	int sampleRate;
	Track track = Track::None;
	int step = 0;
	double untilStep = 0;
	float musicVolume = 0.6f, sfxVolume = 0.9f;
	uint32_t rng = 22222;
};
}
