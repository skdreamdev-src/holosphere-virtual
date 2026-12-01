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
	struct FFileStamp
	{
		FString Path;
		int64 Size = -1;
		FDateTime Stamp;
		bool IsCurrent() const { return IFileManager::Get().FileSize(*Path) == Size && IFileManager::Get().GetTimeStamp(*Path) == Stamp; }
		static FFileStamp Of(const FString& P) { return { P, IFileManager::Get().FileSize(*P), IFileManager::Get().GetTimeStamp(*P) }; }
	};

	struct FCacheEntry
	{
		TArray<FFileStamp> Files; // the model file first, then any glTF buffer files
		TSharedPtr<const holo::mesh::MeshData> Mesh;
	};
	static TMap<FString, FCacheEntry>& Cache()
	{
		static TMap<FString, FCacheEntry> C;
		return C;
	}

	static bool HasSupportedExtension(const FString& Path)
	{
		for (const std::string& Ext : holo::mesh::SupportedModelExtensions())
		{
			if (Path.EndsWith(UTF8_TO_TCHAR(Ext.c_str()), ESearchCase::IgnoreCase)) { return true; }
		}
		return false;
	}

	static bool ReadFile(const FString& Path, TArray<uint8>& Bytes, holo::ValidationReport& R)
	{
		if (Path.StartsWith(TEXT("\\\\")) || FPaths::IsRelative(Path))
		{
			R.Error("model.path", "Give the full local path of the model file (network and relative paths are not accepted).");
			return false;
		}
		if (!HasSupportedExtension(Path))
		{
			R.Error("model.format", TCHAR_TO_UTF8(*(TEXT("Supported model files: ") + FHoloModelImport::SupportedFormatsText() + TEXT("."))));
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

	/**
	 * Parses the file with the reader for its extension. glTF buffer files are read only from the model's folder or
	 * its subfolders (no absolute paths, drive letters, URL schemes or '..'), within the same 64 MB limit in total.
	 */
	static bool Parse(const FString& Path, const TArray<uint8>& Bytes, holo::mesh::MeshData& Mesh, holo::ValidationReport& R, TArray<FString>& OutDependencies, TArray<uint8>* OutAllBytes)
	{
		const FString Dir = FPaths::GetPath(Path);
		int64 Total = Bytes.Num();
		if (OutAllBytes) { *OutAllBytes = Bytes; }
		const holo::mesh::ResourceResolver Resolve = [&](const std::string& Uri, std::vector<uint8_t>& Out, std::string& Error)
		{
			const FString Rel = UTF8_TO_TCHAR(Uri.c_str());
			TArray<FString> Parts;
			Rel.ParseIntoArray(Parts, TEXT("/"), true);
			const bool bUnsafe = Rel.IsEmpty() || Rel.Contains(TEXT(":")) || Rel.StartsWith(TEXT("/")) || Rel.Contains(TEXT("\\")) ||
				Parts.ContainsByPredicate([](const FString& Part) { return Part == TEXT(".."); });
			if (bUnsafe)
			{
				Error = "The model refers to the buffer file '" + Uri + "' outside its folder; only files next to the model (or in its subfolders) are read.";
				return false;
			}
			const FString Full = FPaths::ConvertRelativePathToFull(Dir / Rel);
			const int64 Size = IFileManager::Get().FileSize(*Full);
			if (Size < 0)
			{
				Error = "The buffer file '" + Uri + "' is missing; keep it next to the model file.";
				return false;
			}
			Total += Size;
			if (Total > FHoloModelImport::MaxFileBytes)
			{
				Error = "The model and its buffer files are larger than 64 MB.";
				return false;
			}
			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Full))
			{
				Error = "The buffer file '" + Uri + "' could not be read.";
				return false;
			}
			Out.assign(Data.GetData(), Data.GetData() + Data.Num());
			OutDependencies.Add(Full);
			if (OutAllBytes) { OutAllBytes->Append(Data); }
			return true;
		};
		R.Append(holo::mesh::ParseModelFile(TCHAR_TO_UTF8(*FPaths::GetCleanFilename(Path)), Bytes.GetData(), static_cast<size_t>(Bytes.Num()), Resolve, Mesh));
		return !R.HasErrors();
	}

	static void Remember(const FString& Path, const TArray<FString>& Dependencies, const TSharedPtr<const holo::mesh::MeshData>& Mesh)
	{
		FCacheEntry E;
		E.Files.Add(FFileStamp::Of(Path));
		for (const FString& D : Dependencies) { E.Files.Add(FFileStamp::Of(D)); }
		E.Mesh = Mesh;
		Cache().Add(Path, E);
	}
}

FString FHoloModelImport::SupportedFormatsText()
{
	return TEXT("Wavefront OBJ (.obj, in metres), glTF 2.0 (.gltf with its buffer files, or .glb) and binary FBX (.fbx)");
}

TSharedPtr<const holo::mesh::MeshData> FHoloModelImport::LoadCached(const FString& Path, holo::ValidationReport* OutReport)
{
	using namespace HoloModelImportDetail;
	if (const FCacheEntry* E = Cache().Find(Path))
	{
		if (!E->Files.ContainsByPredicate([](const FFileStamp& F) { return !F.IsCurrent(); })) { return E->Mesh; }
	}
	holo::ValidationReport Local;
	holo::ValidationReport& R = OutReport ? *OutReport : Local;
	TArray<uint8> Bytes;
	if (!ReadFile(Path, Bytes, R)) { return nullptr; }
	TSharedPtr<holo::mesh::MeshData> Mesh = MakeShared<holo::mesh::MeshData>();
	TArray<FString> Deps;
	if (!Parse(Path, Bytes, *Mesh, R, Deps, nullptr)) { return nullptr; }
	Remember(Path, Deps, Mesh);
	return Mesh;
}

bool FHoloModelImport::AttachModel(FHoloProjectService& Service, const FGuid& ComponentId, const FString& Path, const FHoloModelLicence& L, holo::ValidationReport& R)
{
	using namespace HoloModelImportDetail;
	if (!Service.GetProject().FindComponent(ComponentId))
	{
		R.Error("component.not_found", "Select a component first.");
		return false;
	}
	TArray<uint8> Bytes;
	if (!ReadFile(Path, Bytes, R)) { return false; }
	// Geometry first (it may pull in glTF buffer files); the fingerprint covers the file and those buffers.
	TSharedPtr<holo::mesh::MeshData> Mesh = MakeShared<holo::mesh::MeshData>();
	TArray<FString> Deps;
	TArray<uint8> AllBytes;
	holo::ValidationReport Geometry;
	const bool bGeometryOk = Parse(Path, Bytes, *Mesh, Geometry, Deps, &AllBytes);
	const FString Sha = HoloToFString(holo::Sha256::HexDigest(AllBytes.GetData(), static_cast<size_t>(AllBytes.Num())));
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
	R.Append(Geometry);
	if (!bGeometryOk || R.HasErrors()) { return false; }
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
		Remember(Path, Deps, Mesh);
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
