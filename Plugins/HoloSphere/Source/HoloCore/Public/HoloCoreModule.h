#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

HOLOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogHoloCore, Log, All);

class HOLOCORE_API FHoloCoreModule : public IModuleInterface
{
public:
	/** Directory holding the canonical data files (component catalogue, templates, presets). Empty if unavailable. */
	static FString GetPluginDataDir();
};
