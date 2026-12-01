#include "HoloAudioSubsystem.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWaveProcedural.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

bool UHoloAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UHoloAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UHoloSettingsSubsystem* S = UHoloSettingsSubsystem::Get(GetWorld()))
	{
		SettingsHandle = S->OnSettingsChanged.AddUObject(this, &UHoloAudioSubsystem::ApplySettings);
	}
}

void UHoloAudioSubsystem::Deinitialize()
{
	if (UHoloSettingsSubsystem* S = UHoloSettingsSubsystem::Get(GetWorld()))
	{
		S->OnSettingsChanged.Remove(SettingsHandle);
	}
	Super::Deinitialize();
}

UHoloAudioSubsystem* UHoloAudioSubsystem::Get(const UObject* WorldContextObject)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UHoloAudioSubsystem>() : nullptr;
}

UHoloUserSettings* UHoloAudioSubsystem::GetSettings() const
{
	const UHoloSettingsSubsystem* S = UHoloSettingsSubsystem::Get(GetWorld());
	return S ? S->GetSettings() : nullptr;
}

EHoloAudioBus UHoloAudioSubsystem::BusForCue(const FString& CueId)
{
	if (CueId.StartsWith(TEXT("HV_AUD_AMB_"))) { return EHoloAudioBus::Ambience; }
	if (CueId.StartsWith(TEXT("HV_AUD_EQ_"))) { return EHoloAudioBus::Equipment; }
	if (CueId.StartsWith(TEXT("HV_AUD_MUS_"))) { return EHoloAudioBus::Music; }
	if (CueId.StartsWith(TEXT("HV_AUD_VO_"))) { return EHoloAudioBus::Voice; }
	return EHoloAudioBus::UI;
}

FString UHoloAudioSubsystem::AssetPathForCue(const FString& CueId)
{
	const TCHAR* Folder = TEXT("UI");
	switch (BusForCue(CueId))
	{
	case EHoloAudioBus::Ambience: Folder = TEXT("Ambience"); break;
	case EHoloAudioBus::Equipment: Folder = TEXT("Equipment"); break;
	case EHoloAudioBus::Music: Folder = TEXT("Music"); break;
	case EHoloAudioBus::Voice: Folder = TEXT("Voice"); break;
	default: break;
	}
	return FString::Printf(TEXT("/Game/Audio/%s/%s.%s"), Folder, *CueId, *CueId);
}

float UHoloAudioSubsystem::GetEffectiveGain(EHoloAudioBus Bus) const
{
	const UHoloUserSettings* S = GetSettings();
	if (!S) { return Bus == EHoloAudioBus::Music ? 0.3f : 0.7f; }
	if (S->bMuteAll) { return 0.0f; }
	float G = S->MasterVolume * S->GetBusVolume(Bus);
	if (Bus == EHoloAudioBus::Music && bNarration) { G *= 0.501f; } // -6 dB
	return FMath::Clamp(G, 0.0f, 1.0f);
}

USoundBase* UHoloAudioSubsystem::LoadCue(const FString& CueId)
{
	if (TObjectPtr<USoundBase>* Found = Cache.Find(CueId)) { return Found->Get(); }
	USoundBase* Sound = LoadObject<USoundBase>(nullptr, *AssetPathForCue(CueId), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Cache.Add(CueId, Sound);
	return Sound;
}

USoundAttenuation* UHoloAudioSubsystem::GetAttenuation(float InnerCm, float FalloffCm)
{
	USoundAttenuation* A = NewObject<USoundAttenuation>(this);
	A->Attenuation.bAttenuate = true;
	A->Attenuation.bSpatialize = true;
	A->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	A->Attenuation.AttenuationShapeExtents = FVector(InnerCm, 0, 0);
	A->Attenuation.FalloffDistance = FalloffCm;
	A->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	Attenuations.Add(A);
	return A;
}

void UHoloAudioSubsystem::PlayCue(const FString& CueId, const FVector* Location)
{
	const EHoloAudioBus Bus = BusForCue(CueId);
	const float Gain = GetEffectiveGain(Bus);
	if (Gain <= 0.0f) { return; }
	USoundBase* Sound = LoadCue(CueId);
	if (!Sound || !GetWorld()) { return; }
	if (Location)
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), Sound, *Location, Gain, 1.0f, 0.0f, GetAttenuation(150.0f, 900.0f));
	}
	else
	{
		UGameplayStatics::PlaySound2D(GetWorld(), Sound, Gain);
	}
}

void UHoloAudioSubsystem::AddAmbienceZone(const FString& CueId, const FVector& Location, float InnerRadiusCm, float FalloffCm)
{
	USoundBase* Sound = LoadCue(CueId);
	if (!Sound || !GetWorld()) { return; }
	UAudioComponent* C = UGameplayStatics::SpawnSoundAtLocation(GetWorld(), Sound, Location, FRotator::ZeroRotator, GetEffectiveGain(EHoloAudioBus::Ambience), 1.0f, 0.0f,
		GetAttenuation(InnerRadiusCm, FalloffCm), nullptr, /*bAutoDestroy*/ false);
	if (C)
	{
		C->FadeIn(2.0f, GetEffectiveGain(EHoloAudioBus::Ambience));
		Loops.Add({ C, EHoloAudioBus::Ambience });
	}
}

void UHoloAudioSubsystem::PlayMusic(const FString& ThemeId)
{
	if (ThemeId == MusicId) { return; }
	if (Music) { Music->FadeOut(2.0f, 0.0f); Music = nullptr; }
	MusicId = ThemeId;
	if (ThemeId.IsEmpty() || !GetWorld()) { return; }
	USoundBase* Sound = LoadCue(ThemeId);
	if (!Sound) { return; }
	Music = UGameplayStatics::SpawnSound2D(GetWorld(), Sound, GetEffectiveGain(EHoloAudioBus::Music), 1.0f, 0.0f, nullptr, false, /*bAutoDestroy*/ false);
	if (Music) { Music->FadeIn(2.0f, GetEffectiveGain(EHoloAudioBus::Music)); }
}

void UHoloAudioSubsystem::SetNarrationActive(bool bActive)
{
	if (bNarration != bActive)
	{
		bNarration = bActive;
		ApplySettings();
	}
}

void UHoloAudioSubsystem::ApplySettings()
{
	Loops.RemoveAll([](const FLoop& L) { return !L.Component.IsValid(); });
	for (const FLoop& L : Loops)
	{
		L.Component->AdjustVolume(0.5f, GetEffectiveGain(L.Bus));
	}
	if (Music) { Music->AdjustVolume(0.5f, GetEffectiveGain(EHoloAudioBus::Music)); }
}

FString UHoloAudioSubsystem::GetBundledNarrationDir()
{
	return FPaths::Combine(FPaths::ProjectDir(), TEXT("Art"), TEXT("Audio"), TEXT("Voice"));
}

FString UHoloAudioSubsystem::FindNarrationFile(int32 StepNumber, bool bAllowBundled, bool* bOutBundled)
{
	const FString Name = FString::Printf(TEXT("tour_step_%d.wav"), StepNumber);
	if (bOutBundled) { *bOutBundled = false; }
	const FString User = FPaths::Combine(GetNarrationDir(), Name);
	if (IFileManager::Get().FileExists(*User)) { return User; }
	const FString Bundled = FPaths::ConvertRelativePathToFull(FPaths::Combine(GetBundledNarrationDir(), Name));
	if (bAllowBundled && IFileManager::Get().FileExists(*Bundled))
	{
		if (bOutBundled) { *bOutBundled = true; }
		return Bundled;
	}
	return FString();
}

FString UHoloAudioSubsystem::GetNarrationDir()
{
	return FPaths::Combine(FPlatformProcess::UserDir(), TEXT("HOLOSPHERE VIRTUAL"), TEXT("Narration"));
}

bool UHoloAudioSubsystem::ParseWavPcm16(const TArray<uint8>& B, int32& OutChannels, int32& OutSampleRate, TArray<uint8>& OutPcm, FString& OutError)
{
	auto U32 = [&B](int32 At) { return static_cast<uint32>(B[At]) | (static_cast<uint32>(B[At + 1]) << 8) | (static_cast<uint32>(B[At + 2]) << 16) | (static_cast<uint32>(B[At + 3]) << 24); };
	auto U16 = [&B](int32 At) { return static_cast<uint16>(B[At] | (B[At + 1] << 8)); };
	if (B.Num() < 44 || FMemory::Memcmp(B.GetData(), "RIFF", 4) != 0 || FMemory::Memcmp(B.GetData() + 8, "WAVE", 4) != 0)
	{
		OutError = TEXT("not a RIFF/WAVE file");
		return false;
	}
	bool bFmt = false;
	int32 At = 12;
	while (At + 8 <= B.Num())
	{
		const uint32 Size = U32(At + 4);
		const int32 Body = At + 8;
		if (static_cast<int64>(Body) + Size > B.Num()) { OutError = TEXT("truncated chunk"); return false; }
		if (FMemory::Memcmp(B.GetData() + At, "fmt ", 4) == 0 && Size >= 16)
		{
			const uint16 Format = U16(Body);
			OutChannels = U16(Body + 2);
			OutSampleRate = static_cast<int32>(U32(Body + 4));
			const uint16 Bits = U16(Body + 14);
			if (Format != 1 || Bits != 16 || OutChannels < 1 || OutChannels > 2 || OutSampleRate < 8000 || OutSampleRate > 192000)
			{
				OutError = TEXT("only 16-bit PCM, mono or stereo, 8-192 kHz is supported");
				return false;
			}
			bFmt = true;
		}
		else if (FMemory::Memcmp(B.GetData() + At, "data", 4) == 0)
		{
			if (!bFmt) { OutError = TEXT("data chunk before fmt chunk"); return false; }
			OutPcm.Reset();
			OutPcm.Append(B.GetData() + Body, static_cast<int32>(Size));
			return OutPcm.Num() > 0;
		}
		At = Body + static_cast<int32>(Size) + (Size & 1);
	}
	OutError = TEXT("no data chunk");
	return false;
}

void UHoloAudioSubsystem::StopUserNarration()
{
	if (Narration) { Narration->Stop(); Narration = nullptr; }
}

bool UHoloAudioSubsystem::PlayUserNarration(const FString& WavPath, FString& OutError, float* OutSeconds)
{
	TArray<uint8> Bytes;
	if (IFileManager::Get().FileSize(*WavPath) > 50ll * 1024 * 1024) { OutError = TEXT("narration file larger than 50 MB"); return false; }
	if (!FFileHelper::LoadFileToArray(Bytes, *WavPath)) { OutError = TEXT("cannot read the file"); return false; }
	int32 Channels = 0, Rate = 0;
	TArray<uint8> Pcm;
	if (!ParseWavPcm16(Bytes, Channels, Rate, Pcm, OutError)) { return false; }
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = Channels;
	Wave->Duration = static_cast<float>(Pcm.Num()) / (2.0f * Channels * Rate);
	Wave->SoundGroup = SOUNDGROUP_Voice;
	Wave->bLooping = false;
	Wave->QueueAudio(Pcm.GetData(), Pcm.Num());
	if (OutSeconds) { *OutSeconds = Wave->Duration; }
	StopUserNarration();
	const float Gain = GetEffectiveGain(EHoloAudioBus::Voice);
	if (Gain <= 0.0f) { return true; } // muted: captions carry the content
	Narration = UGameplayStatics::SpawnSound2D(GetWorld(), Wave, Gain, 1.0f, 0.0f, nullptr, false, /*bAutoDestroy*/ true);
	return Narration != nullptr;
}
