#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "Containers/Queue.h"
#include "Presentation/FightSynth.h"
#include "FightAudio.generated.h"

/** Streams fc::Synth into the audio mixer and plays the announcer WAV files from Content/Audio. */
UCLASS()
class IRONCLASH_API UFightAudio : public USynthComponent
{
	GENERATED_BODY()

public:
	UFightAudio(const FObjectInitializer& ObjectInitializer);

	void PlaySfx(fc::Sfx Sfx, float Volume = 1.f);
	void PlayVoice(const FString& Name, float Volume = 1.f);
	void PlayMusic(fc::Track Track);
	void SetVolumes(float Music, float Sfx);

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	struct FClip { std::vector<float> Samples; int32 Rate = 22050; };
	struct FCommand
	{
		enum EType { Sfx, Voice, Music, Volumes } Type = Sfx;
		int32 Id = 0;
		float A = 1.f, B = 1.f;
		TSharedPtr<FClip> Clip;
	};
	static TSharedPtr<FClip> LoadWav(const FString& Path);

	TMap<FString, TSharedPtr<FClip>> Clips;               // game thread
	TQueue<FCommand, EQueueMode::Spsc> Commands;          // game thread -> audio thread
	TUniquePtr<fc::Synth> Voices;                         // audio thread
	TArray<TSharedPtr<FClip>> InUse;                      // audio thread; keeps clips alive for the synth
};
