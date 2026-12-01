#pragma once

#include "CoreMinimal.h"
#include "Science/HoloDiagnostics.h"
#include "Science/HoloObjImport.h"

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
 * Device-designer model import (Milestone 08): attaches a user-supplied Wavefront OBJ (metres) to a component as its
 * laboratory visual. Nothing is attached unless the licence passes the project policy and the geometry validates.
 * The model is a visual only: solvers keep using the component's catalogue model. Provenance (licence, creator,
 * source, SHA-256 of the file) is stored in the project's asset references and listed in reports.
 */
class HOLOSERVICES_API FHoloModelImport
{
public:
	static constexpr int64 MaxFileBytes = 64ll * 1024 * 1024;

	static bool AttachObj(FHoloProjectService& Service, const FGuid& ComponentId, const FString& AbsolutePath, const FHoloModelLicence& Licence, holo::ValidationReport& Report);
	static bool Detach(FHoloProjectService& Service, const FGuid& ComponentId, holo::ValidationReport& Report);

	/** Parsed mesh for a model file (cached by path, size and timestamp). Null when the file is missing or invalid. */
	static TSharedPtr<const holo::mesh::MeshData> LoadCached(const FString& AbsolutePath, holo::ValidationReport* OutReport = nullptr);

	static const TCHAR* MetadataKey() { return TEXT("custom_model"); }
	static const TCHAR* MetadataAssetKey() { return TEXT("custom_model_asset"); }
};
