#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

/**
 * Registers the float32 RDG implementation of holo::wave's GPU propagator when a real RHI with compute shaders is
 * present (not under -nullrhi). See Science/HoloGpuBackend.h for the contract.
 */
class HOLOCOMPUTE_API FHoloComputeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** True once the backend has been registered (requires an initialised RHI). */
	static bool IsGpuBackendRegistered();
	/** Registers the backend if the RHI is ready (called lazily: the RHI initialises after PostConfigInit). */
	static bool TryRegisterGpuBackend(FString* OutReason = nullptr);
};
