#include "HoloUserSettings.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

const TCHAR* UHoloSettingsSubsystem::SlotName = TEXT("HoloUserSettings");

void UHoloUserSettings::Sanitize()
{
	auto Fix = [](float& V, float Lo, float Hi, float Default)
	{
		V = FMath::IsFinite(V) ? FMath::Clamp(V, Lo, Hi) : Default;
	};
	Fix(UIScale, 0.75f, 2.0f, 1.0f);
	Fix(MasterVolume, 0.0f, 1.0f, 0.8f);
	Fix(AmbienceVolume, 0.0f, 1.0f, 0.6f);
	Fix(EquipmentVolume, 0.0f, 1.0f, 0.7f);
	Fix(UIVolume, 0.0f, 1.0f, 0.6f);
	Fix(MusicVolume, 0.0f, 1.0f, 0.3f);
	Fix(VoiceVolume, 0.0f, 1.0f, 0.9f);
	Fix(SnapTurnDegrees, 10.0f, 90.0f, 30.0f);
	Fix(MoveSpeedMetresPerSecond, 0.5f, 6.0f, 2.0f);
	Fix(MouseSensitivity, 0.1f, 5.0f, 1.0f);
	Fix(FieldOfViewDegrees, 60.0f, 110.0f, 90.0f);
	Fix(LayoutSnapMetres, 0.0f, 0.1f, 0.005f);
	if (RecentProjects.Num() > 10) { RecentProjects.SetNum(10); }
}

float UHoloUserSettings::GetBusVolume(EHoloAudioBus Bus) const
{
	switch (Bus)
	{
	case EHoloAudioBus::Master: return MasterVolume;
	case EHoloAudioBus::Ambience: return AmbienceVolume;
	case EHoloAudioBus::Equipment: return EquipmentVolume;
	case EHoloAudioBus::UI: return UIVolume;
	case EHoloAudioBus::Music: return MusicVolume;
	case EHoloAudioBus::Voice: return VoiceVolume;
	}
	return 0.0f;
}

void UHoloUserSettings::SetBusVolume(EHoloAudioBus Bus, float Value)
{
	const float V = FMath::Clamp(Value, 0.0f, 1.0f);
	switch (Bus)
	{
	case EHoloAudioBus::Master: MasterVolume = V; break;
	case EHoloAudioBus::Ambience: AmbienceVolume = V; break;
	case EHoloAudioBus::Equipment: EquipmentVolume = V; break;
	case EHoloAudioBus::UI: UIVolume = V; break;
	case EHoloAudioBus::Music: MusicVolume = V; break;
	case EHoloAudioBus::Voice: VoiceVolume = V; break;
	}
}

void UHoloUserSettings::AddRecentProject(const FString& Path)
{
	RecentProjects.Remove(Path);
	RecentProjects.Insert(Path, 0);
	if (RecentProjects.Num() > 10) { RecentProjects.SetNum(10); }
}

void UHoloSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		Settings = Cast<UHoloUserSettings>(UGameplayStatics::LoadGameFromSlot(SlotName, 0));
	}
	if (!Settings)
	{
		Settings = NewObject<UHoloUserSettings>(this);
	}
	Settings->Sanitize();
}

UHoloSettingsSubsystem* UHoloSettingsSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UHoloSettingsSubsystem>() : nullptr;
}

void UHoloSettingsSubsystem::SaveAndApply()
{
	Settings->Sanitize();
	UGameplayStatics::SaveGameToSlot(Settings, SlotName, 0);
	OnSettingsChanged.Broadcast();
}
