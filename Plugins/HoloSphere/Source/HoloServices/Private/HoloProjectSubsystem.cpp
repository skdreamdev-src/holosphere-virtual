#include "HoloProjectSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/Paths.h"

void UHoloProjectSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Service = MakeShared<FHoloProjectService>();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UHoloProjectSubsystem::TickAutosave), 1.0f);
}

void UHoloProjectSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	holo::ValidationReport R;
	Service->Autosave(GetAutosaveDir(), R);
	Service.Reset();
	Super::Deinitialize();
}

UHoloProjectSubsystem* UHoloProjectSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UHoloProjectSubsystem>() : nullptr;
}

FString UHoloProjectSubsystem::GetAutosaveDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("HoloSphere"), TEXT("Autosave")));
}

bool UHoloProjectSubsystem::TickAutosave(float DeltaTime)
{
	SinceAutosave += DeltaTime;
	if (AutosaveIntervalSeconds > 0.0f && SinceAutosave >= AutosaveIntervalSeconds && Service.IsValid())
	{
		SinceAutosave = 0.0f;
		holo::ValidationReport R;
		Service->Autosave(GetAutosaveDir(), R);
	}
	return true;
}

#include "HoloComputeModule.h"
#include "HoloExperimentService.h"

void UHoloExperimentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UHoloProjectSubsystem* Project = Collection.InitializeDependency<UHoloProjectSubsystem>();
	Service = MakeShared<FHoloExperimentService>(Project->GetServiceRef());
	FString Reason;
	if (FHoloComputeModule::TryRegisterGpuBackend(&Reason)) { UE_LOG(LogTemp, Log, TEXT("HOLOSPHERE GPU backend registered (float32, CPU-validated).")); }
	else { UE_LOG(LogTemp, Log, TEXT("HOLOSPHERE GPU backend unavailable: %s. CPU reference only."), *Reason); }
}

void UHoloExperimentSubsystem::Deinitialize()
{
	if (Service.IsValid())
	{
		Service->Cancel();
		Service->WaitForCompletion();
	}
	Service.Reset();
	Super::Deinitialize();
}

UHoloExperimentSubsystem* UHoloExperimentSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UHoloExperimentSubsystem>() : nullptr;
}
