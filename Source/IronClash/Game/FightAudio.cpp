#include "Game/FightAudio.h"

#include "IronClash.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UFightAudio::UFightAudio(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NumChannels = 1;
	bAllowSpatialization = false;
	bIsUISound = true; // keeps playing while the match is paused
}

bool UFightAudio::Init(int32& SampleRate)
{
	NumChannels = 1;
	Voices = MakeUnique<fc::Synth>(SampleRate);
	return true;
}

int32 UFightAudio::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Voices)
	{
		FMemory::Memzero(OutAudio, NumSamples * sizeof(float));
		return NumSamples;
	}
	FCommand Command;
	while (Commands.Dequeue(Command))
	{
		switch (Command.Type)
		{
		case FCommand::Sfx: Voices->Play(static_cast<fc::Sfx>(Command.Id), Command.A); break;
		case FCommand::Music: Voices->SetMusic(static_cast<fc::Track>(Command.Id)); break;
		case FCommand::Volumes: Voices->SetVolumes(Command.A, Command.B); break;
		case FCommand::Voice:
			InUse.AddUnique(Command.Clip);
			Voices->PlaySample(&Command.Clip->Samples, Command.Clip->Rate, Command.A);
			break;
		}
	}
	Voices->Render(OutAudio, NumSamples);
	return NumSamples;
}

void UFightAudio::PlaySfx(fc::Sfx Sfx, float Volume)
{
	FCommand Command;
	Command.Type = FCommand::Sfx;
	Command.Id = static_cast<int32>(Sfx);
	Command.A = Volume;
	Commands.Enqueue(Command);
}

void UFightAudio::PlayMusic(fc::Track Track)
{
	FCommand Command;
	Command.Type = FCommand::Music;
	Command.Id = static_cast<int32>(Track);
	Commands.Enqueue(Command);
}

void UFightAudio::SetVolumes(float Music, float Sfx)
{
	FCommand Command;
	Command.Type = FCommand::Volumes;
	Command.A = Music;
	Command.B = Sfx;
	Commands.Enqueue(Command);
}

void UFightAudio::PlayVoice(const FString& Name, float Volume)
{
	TSharedPtr<FClip>* Found = Clips.Find(Name);
	if (!Found) Found = &Clips.Add(Name, LoadWav(FPaths::ProjectContentDir() / TEXT("Audio") / Name + TEXT(".wav")));
	if (!Found->IsValid()) return;
	FCommand Command;
	Command.Type = FCommand::Voice;
	Command.A = Volume;
	Command.Clip = *Found;
	Commands.Enqueue(Command);
}

TSharedPtr<UFightAudio::FClip> UFightAudio::LoadWav(const FString& Path)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() < 44 || FMemory::Memcmp(Bytes.GetData(), "RIFF", 4) != 0)
	{
		UE_LOG(LogIronClash, Warning, TEXT("Cannot read %s"), *Path);
		return nullptr;
	}
	const auto Read32 = [&Bytes](int64 At) { uint32 Value; FMemory::Memcpy(&Value, Bytes.GetData() + At, 4); return Value; };
	const auto Read16 = [&Bytes](int64 At) { int16 Value; FMemory::Memcpy(&Value, Bytes.GetData() + At, 2); return Value; };
	TSharedPtr<FClip> Clip = MakeShared<FClip>();
	int32 Channels = 1;
	for (int64 At = 12; At + 8 <= Bytes.Num();)
	{
		const int64 Size = FMath::Min<int64>(Read32(At + 4), Bytes.Num() - At - 8);
		if (FMemory::Memcmp(Bytes.GetData() + At, "fmt ", 4) == 0 && Size >= 16)
		{
			Channels = FMath::Max<int32>(1, Read16(At + 10));
			Clip->Rate = static_cast<int32>(Read32(At + 12));
			if (Read16(At + 8) != 1 || Read16(At + 22) != 16)
			{
				UE_LOG(LogIronClash, Warning, TEXT("%s must be 16-bit PCM"), *Path);
				return nullptr;
			}
		}
		else if (FMemory::Memcmp(Bytes.GetData() + At, "data", 4) == 0)
		{
			const int64 Step = 2 * Channels;
			Clip->Samples.reserve(static_cast<size_t>(Size / Step));
			for (int64 i = 0; i + Step <= Size; i += Step) Clip->Samples.push_back(static_cast<float>(Read16(At + 8 + i)) / 32768.f);
		}
		At += 8 + Size + (Size & 1);
	}
	return Clip;
}
