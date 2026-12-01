#include "HoloAudioSubsystem.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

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
