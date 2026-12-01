#pragma once

#include "CoreMinimal.h"

/** File-path safety checks (DATA_MODEL: reject malformed or unsafe file paths). */
class HOLOCORE_API FHoloPathSafety
{
public:
	/**
	 * A relative path that cannot escape its base directory: no absolute/drive/UNC/device prefixes, no "..",
	 * no ':' (alternate data streams), no control or wildcard characters, no Windows reserved device names,
	 * at most 240 characters. Forward or back slashes are accepted as separators.
	 */
	static bool IsSafeRelativePath(const FString& RelativePath, FString* OutReason = nullptr);

	/** Resolves RelativePath inside BaseDir and verifies the normalised result is still inside BaseDir. */
	static bool ResolveInside(const FString& BaseDir, const FString& RelativePath, FString& OutAbsolutePath, FString* OutReason = nullptr);

	/** An absolute project file path ending in ".holo.json" without device-namespace prefixes or control characters. */
	static bool IsAcceptableProjectFilePath(const FString& AbsolutePath, FString* OutReason = nullptr);
};
