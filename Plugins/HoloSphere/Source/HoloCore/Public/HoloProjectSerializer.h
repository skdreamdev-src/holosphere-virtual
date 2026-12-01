#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "HoloProjectModel.h"
#include "Science/HoloDiagnostics.h"

class FHoloComponentCatalog;

struct HOLOCORE_API FHoloLoadResult
{
	bool bSuccess = false;
	holo::ValidationReport Report;
	FString FileSchemaVersion;
	bool bMigrated = false;
};

/**
 * Versioned JSON persistence for FHoloProject (ADR-004, ARCHITECTURE/PROJECT_FILE_FORMAT.md).
 *  - Canonical project file: <name>.holo.json, UTF-8, schema_version semver.
 *  - Unknown major versions are refused; older versions are migrated; newer minor versions load read-only.
 *  - Every value is validated (types, finiteness, bounds, IDs, connections, sidecar path safety).
 *  - Saves are atomic (temp file + rename) and keep one .bak of the previous file.
 */
class HOLOCORE_API FHoloProjectSerializer
{
public:
	static constexpr int64 MaxFileBytes = 64ll * 1024 * 1024;
	static constexpr int32 MaxComponents = 10000;
	static constexpr int32 MaxExperiments = 100000;

	static TSharedRef<FJsonObject> ToJson(const FHoloProject& Project);
	static FString ToJsonString(const FHoloProject& Project, bool bPretty = true);
	static FHoloLoadResult FromJsonString(const FString& Json, FHoloProject& OutProject, const FHoloComponentCatalog& Catalog);

	/** Validates the in-memory project (same rules as loading, without migration). */
	static holo::ValidationReport Validate(const FHoloProject& Project, const FHoloComponentCatalog& Catalog);

	static bool SaveToFile(const FHoloProject& Project, const FString& Path, const FHoloComponentCatalog& Catalog, holo::ValidationReport& OutReport);
	static FHoloLoadResult LoadFromFile(const FString& Path, FHoloProject& OutProject, const FHoloComponentCatalog& Catalog);

	/** Experiment record <-> JSON (also used by report export). */
	static TSharedRef<FJsonObject> ExperimentToJson(const FHoloExperimentRecord& Record);
	static bool ExperimentFromJson(const TSharedPtr<FJsonObject>& Obj, FHoloExperimentRecord& Out, const FString& Context, holo::ValidationReport& Report);

	/** Components + connections only, used for input snapshots and hashing. */
	static TSharedRef<FJsonObject> DesignToJson(const FHoloProject& Project);

	/** Deterministic compact JSON (sorted keys, %.17g numbers): the basis of every input/output hash. */
	static FString CanonicalJson(const TSharedPtr<FJsonValue>& Value);
	static FString CanonicalJson(const TSharedRef<FJsonObject>& Object);
	static FString Sha256Hex(const FString& Utf8Text);

	/** Parses "major.minor.patch". */
	static bool ParseSemVer(const FString& Version, int32& OutMajor, int32& OutMinor, int32& OutPatch);
};
