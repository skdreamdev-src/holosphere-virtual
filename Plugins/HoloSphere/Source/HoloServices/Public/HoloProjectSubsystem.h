#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "HoloExperimentService.h"
#include "HoloProjectService.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "HoloProjectSubsystem.generated.h"

/** UHoloProjectSubsystem (SYSTEM_ARCHITECTURE): owns the project service and runs autosave. */
UCLASS()
class HOLOSERVICES_API UHoloProjectSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UHoloProjectSubsystem* Get(const UObject* WorldContextObject);

	FHoloProjectService& GetService() const { return *Service; }
	TSharedRef<FHoloProjectService> GetServiceRef() const { return Service.ToSharedRef(); }

	/** Autosave folder: <Saved>/HoloSphere/Autosave. */
	static FString GetAutosaveDir();

	/** Seconds between autosaves of a dirty project (0 disables). */
	float AutosaveIntervalSeconds = 120.0f;

private:
	bool TickAutosave(float DeltaTime);

	TSharedPtr<FHoloProjectService> Service;
	FTSTicker::FDelegateHandle TickHandle;
	float SinceAutosave = 0.0f;
};


/** UHoloExperimentSubsystem (SYSTEM_ARCHITECTURE): owns the experiment service bound to the project service. */
UCLASS()
class HOLOSERVICES_API UHoloExperimentSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	static UHoloExperimentSubsystem* Get(const UObject* WorldContextObject);

	FHoloExperimentService& GetService() const { return *Service; }
	TSharedRef<FHoloExperimentService> GetServiceRef() const { return Service.ToSharedRef(); }

private:
	TSharedPtr<FHoloExperimentService> Service;
};
