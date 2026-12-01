#pragma once

#include "CoreMinimal.h"
#include "Science/HoloDiagnostics.h"
#include "Science/HoloMeshImport.h"

class FHoloProjectService;

/** Licence information the user supplies with a model (DESIGN/ASSET_LICENSE_POLICY.md). */
struct HOLOSERVICES_API FHoloModelLicence
{
	bool bOwnWork = false;     // the user created the model (recorded as Project-Original)
	FString LicenseId;         // CC0-1.0 | CC-BY-4.0 | CC-BY-3.0 when not own work
	FString Creator;
	FString SourceUrl;         // page where the licence was verified (required for external models)
	FString AttributionText;   // required for CC BY
};

/**
 * Device-designer model import (Milestone 08): attaches a user-supplied model to a component as its laboratory visual.
 * Formats: Wavefront OBJ (metres, +Z up), glTF 2.0 (.gltf with its buffer files, or .glb) and binary FBX; glTF and FBX
 * are converted from their own unit and axis system (holo::mesh::ParseModelFile). Nothing is attached unless the
 * licence passes the project policy and the geometry validates. The model is a visual only: solvers keep using the
 * component's catalogue model. Provenance (licence, creator, source, SHA-256 of the file and of any glTF buffer files)
 * is stored in the project's asset references and listed in reports.
 */
class HOLOSERVICES_API FHoloModelImport
{
public:
	static constexpr int64 MaxFileBytes = 64ll * 1024 * 1024;

	static bool AttachModel(FHoloProjectService& Service, const FGuid& ComponentId, const FString& AbsolutePath, const FHoloModelLicence& Licence, holo::ValidationReport& Report);
	/** Kept for existing callers: same as AttachModel (any supported format). */
	static bool AttachObj(FHoloProjectService& Service, const FGuid& ComponentId, const FString& AbsolutePath, const FHoloModelLicence& Licence, holo::ValidationReport& Report)
	{
		return AttachModel(Service, ComponentId, AbsolutePath, Licence, Report);
	}

	/** Human-readable list of the supported formats, for messages and hints. */
	static FString SupportedFormatsText();
	static bool Detach(FHoloProjectService& Service, const FGuid& ComponentId, holo::ValidationReport& Report);

	/** Parsed mesh for a model file (cached by path, size and timestamp of the file and its buffer files). Null when missing or invalid. */
	static TSharedPtr<const holo::mesh::MeshData> LoadCached(const FString& AbsolutePath, holo::ValidationReport* OutReport = nullptr);

	static const TCHAR* MetadataKey() { return TEXT("custom_model"); }
	static const TCHAR* MetadataAssetKey() { return TEXT("custom_model_asset"); }
};
