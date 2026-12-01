#include "HoloModelImport.h"

#include "HAL/FileManager.h"
#include "HoloAssetRegistry.h"
#include "HoloProjectService.h"
#include "HoloProjectSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Science/HoloSha256.h"

namespace HoloModelImportDetail
{
	struct FCacheEntry
	{
		int64 Size = -1;
		FDateTime Stamp;
		TSharedPtr<const holo::mesh::MeshData> Mesh;
	};
	static TMap<FString, FCacheEntry>& Cache()
	{
		static TMap<FString, FCacheEntry> C;
		return C;
	}

	static bool ReadFile(const FString& Path, TArray<uint8>& Bytes, holo::ValidationReport& R)
	{
		if (Path.StartsWith(TEXT("\\\\")) || FPaths::IsRelative(Path))
		{
			R.Error("model.path", "Give the full local path of the .obj file (network and relative paths are not accepted).");
			return false;
		}
		if (!Path.EndsWith(TEXT(".obj"), ESearchCase::IgnoreCase))
		{
			R.Error("model.format", "Only Wavefront OBJ files (.obj, in metres) can be imported in the application. Use the editor pipeline (Tools/Unreal/import_content.py) for FBX/glTF.");
			return false;
		}
		const int64 Size = IFileManager::Get().FileSize(*Path);
		if (Size < 0)
		{
			R.Error("model.missing", holo::Format("'%s' does not exist.", TCHAR_TO_UTF8(*Path)));
			return false;
		}
		if (Size > FHoloModelImport::MaxFileBytes)
		{
			R.Error("model.too_large", "The model file is larger than 64 MB.");
			return false;
		}
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			R.Error("model.read", holo::Format("Could not read '%s'.", TCHAR_TO_UTF8(*Path)));
			return false;
		}
		return true;
	}
}

TSharedPtr<const holo::mesh::MeshData> FHoloModelImport::LoadCached(const FString& Path, holo::ValidationReport* OutReport)
{
	using namespace HoloModelImportDetail;
	const int64 Size = IFileManager::Get().FileSize(*Path);
	const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Path);
	if (const FCacheEntry* E = Cache().Find(Path))
	{
		if (E->Size == Size && E->Stamp == Stamp) { return E->Mesh; }
	}
	holo::ValidationReport Local;
	holo::ValidationReport& R = OutReport ? *OutReport : Local;
	TArray<uint8> Bytes;
	if (!ReadFile(Path, Bytes, R)) { return nullptr; }
	TSharedPtr<holo::mesh::MeshData> Mesh = MakeShared<holo::mesh::MeshData>();
	R.Append(holo::mesh::ParseObj(std::string(reinterpret_cast<const char*>(Bytes.GetData()), Bytes.Num()), *Mesh));
	if (R.HasErrors()) { return nullptr; }
	Cache().Add(Path, { Size, Stamp, Mesh });
	return Mesh;
}

bool FHoloModelImport::AttachObj(FHoloProjectService& Service, const FGuid& ComponentId, const FString& Path, const FHoloModelLicence& L, holo::ValidationReport& R)
{
	using namespace HoloModelImportDetail;
	if (!Service.GetProject().FindComponent(ComponentId))
	{
		R.Error("component.not_found", "Select a component first.");
		return false;
	}
	TArray<uint8> Bytes;
	if (!ReadFile(Path, Bytes, R)) { return false; }
	const FString Sha = HoloToFString(holo::Sha256::HexDigest(Bytes.GetData(), static_cast<size_t>(Bytes.Num())));
	// Licence first: an asset whose terms cannot be verified is never used (ASSET_LICENSE_POLICY #7).
	FHoloAssetRecord Rec;
	Rec.AssetId = TEXT("USER_MODEL_") + Sha.Left(12).ToUpper();
	Rec.Name = FPaths::GetCleanFilename(Path);
	Rec.AssetType = TEXT("3d_model");
	Rec.SourceType = L.bOwnWork ? TEXT("original") : TEXT("external");
	Rec.LicenseId = L.bOwnWork ? TEXT("Project-Original") : L.LicenseId;
	Rec.Creator = L.Creator.TrimStartAndEnd();
	Rec.SourceUrl = L.SourceUrl.TrimStartAndEnd();
	Rec.AttributionText = L.AttributionText.TrimStartAndEnd();
	Rec.DateVerifiedUtc = FDateTime::UtcNow().ToIso8601();
	Rec.LocalSourceFile = Path;
	FHoloAssetRegistry::ValidateRecord(Rec, R);
	if (Rec.Creator.IsEmpty()) { R.Error("asset.creator", "Name the creator of the model."); }
	if (R.HasErrors()) { return false; }
	TSharedPtr<holo::mesh::MeshData> Mesh = MakeShared<holo::mesh::MeshData>();
	R.Append(holo::mesh::ParseObj(std::string(reinterpret_cast<const char*>(Bytes.GetData()), Bytes.Num()), *Mesh));
	if (R.HasErrors()) { return false; }
	const bool bOk = Service.Edit(TEXT("Attach model"), [&](FHoloProject& P, holo::ValidationReport&)
	{
		FHoloComponent* C = P.FindComponent(ComponentId);
		C->Metadata.Add(MetadataKey(), Path);
		C->Metadata.Add(MetadataAssetKey(), Rec.AssetId);
		FHoloAssetRef* Existing = P.AssetRefs.FindByPredicate([&Rec](const FHoloAssetRef& A) { return A.AssetId == Rec.AssetId; });
		FHoloAssetRef Ref{ Rec.AssetId, Path, Rec.LicenseId, Rec.SourceType, Rec.Creator, Rec.SourceUrl, Rec.AttributionText, Sha, Rec.DateVerifiedUtc };
		if (Existing) { *Existing = Ref; } else { P.AssetRefs.Add(Ref); }
		return true;
	}, R);
	if (bOk)
	{
		Cache().Add(Path, { IFileManager::Get().FileSize(*Path), IFileManager::Get().GetTimeStamp(*Path), Mesh });
		R.Info("model.attached", holo::Format("%s attached (%zu triangles, %.3g x %.3g x %.3g m). It is a visual only; the solver model of the component is unchanged.",
			TCHAR_TO_UTF8(*Rec.Name), Mesh->NumTriangles(), Mesh->Extent().X, Mesh->Extent().Y, Mesh->Extent().Z));
	}
	return bOk;
}

bool FHoloModelImport::Detach(FHoloProjectService& Service, const FGuid& ComponentId, holo::ValidationReport& R)
{
	return Service.Edit(TEXT("Remove model"), [&](FHoloProject& P, holo::ValidationReport& Out)
	{
		FHoloComponent* C = P.FindComponent(ComponentId);
		if (!C || !C->Metadata.Contains(MetadataKey()))
		{
			Out.Error("model.none", "This component has no custom model.");
			return false;
		}
		C->Metadata.Remove(MetadataKey());
		C->Metadata.Remove(MetadataAssetKey());
		return true; // the asset reference is kept: provenance of earlier runs and screenshots
	}, R);
}
