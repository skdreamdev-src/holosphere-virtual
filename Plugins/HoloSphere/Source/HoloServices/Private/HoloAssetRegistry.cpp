#include "HoloAssetRegistry.h"

#include "Dom/JsonObject.h"
#include "HoloCoreModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

bool FHoloAssetRegistry::IsAllowedLicense(const FString& LicenseId)
{
	// NonCommercial and NoDerivatives licences are excluded because commercial release is possible (audit §12).
	return LicenseId == TEXT("Project-Original") || LicenseId == TEXT("CC0-1.0") || LicenseId == TEXT("CC-BY-4.0") || LicenseId == TEXT("CC-BY-3.0");
}

void FHoloAssetRegistry::ValidateRecord(const FHoloAssetRecord& A, holo::ValidationReport& R)
{
	const std::string Id = TCHAR_TO_UTF8(*A.AssetId);
	if (A.AssetId.IsEmpty()) { R.Error("asset.id", "An asset record has no asset_id."); }
	if (!IsAllowedLicense(A.LicenseId))
	{
		R.Error("asset.license", holo::Format("%s: licence '%s' is not allowed (accepted: Project-Original, CC0-1.0, CC-BY-3.0/4.0). Do not use the asset until resolved.", Id.c_str(), TCHAR_TO_UTF8(*A.LicenseId)));
	}
	if (A.LicenseId.StartsWith(TEXT("CC-BY")) && A.AttributionText.TrimStartAndEnd().IsEmpty())
	{
		R.Error("asset.attribution", holo::Format("%s: CC BY requires attribution text.", Id.c_str()));
	}
	if (A.SourceType == TEXT("external") && A.SourceUrl.IsEmpty())
	{
		R.Error("asset.source_url", holo::Format("%s: external assets must record the source URL where the licence was verified.", Id.c_str()));
	}
	if (A.SourceType != TEXT("original") && A.SourceType != TEXT("external"))
	{
		R.Error("asset.source_type", holo::Format("%s: source_type must be 'original' or 'external'.", Id.c_str()));
	}
	if (A.DateVerifiedUtc.IsEmpty())
	{
		R.Error("asset.date", holo::Format("%s: the licence verification date is missing.", Id.c_str()));
	}
	if ((A.AssetType == TEXT("audio") || A.AssetType == TEXT("voice")) && A.Caption.IsEmpty()) // spoken lines need their text
	{
		R.Warn("asset.caption", holo::Format("%s: audio without a caption/visual equivalent.", Id.c_str()));
	}
}

bool FHoloAssetRegistry::LoadFromJson(const FString& Json, holo::ValidationReport& R)
{
	Records.Reset();
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("assets"), Arr))
	{
		R.Error("asset_registry.parse", "asset_registry.json is not valid.");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& V : *Arr)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) { continue; }
		FHoloAssetRecord A;
		O->TryGetStringField(TEXT("asset_id"), A.AssetId);
		O->TryGetStringField(TEXT("asset_name"), A.Name);
		O->TryGetStringField(TEXT("asset_type"), A.AssetType);
		O->TryGetStringField(TEXT("source_type"), A.SourceType);
		O->TryGetStringField(TEXT("source_url"), A.SourceUrl);
		O->TryGetStringField(TEXT("creator"), A.Creator);
		O->TryGetStringField(TEXT("license_id"), A.LicenseId);
		O->TryGetStringField(TEXT("license_url"), A.LicenseUrl);
		O->TryGetBoolField(TEXT("attribution_required"), A.bAttributionRequired);
		O->TryGetStringField(TEXT("attribution_text"), A.AttributionText);
		O->TryGetStringField(TEXT("date_verified_utc"), A.DateVerifiedUtc);
		O->TryGetStringField(TEXT("local_source_file"), A.LocalSourceFile);
		O->TryGetStringField(TEXT("ue_asset_path"), A.UeAssetPath);
		O->TryGetStringField(TEXT("caption_or_transcript"), A.Caption);
		O->TryGetStringField(TEXT("verification_notes"), A.Notes);
		ValidateRecord(A, R);
		Records.Add(MoveTemp(A));
	}
	return !R.HasErrors();
}

const FHoloAssetRegistry& FHoloAssetRegistry::Get()
{
	static FHoloAssetRegistry Instance = []()
	{
		FHoloAssetRegistry Reg;
		FString Json;
		holo::ValidationReport R;
		const FString Path = FPaths::Combine(FHoloCoreModule::GetPluginDataDir(), TEXT("asset_registry.json"));
		if (FFileHelper::LoadFileToString(Json, *Path))
		{
			Reg.LoadFromJson(Json, R);
			if (R.HasErrors()) { UE_LOG(LogHoloCore, Error, TEXT("Asset registry policy violations:\n%s"), UTF8_TO_TCHAR(R.ToText().c_str())); }
		}
		else
		{
			UE_LOG(LogHoloCore, Warning, TEXT("No asset registry at %s"), *Path);
		}
		return Reg;
	}();
	return Instance;
}

const FHoloAssetRecord* FHoloAssetRegistry::Find(const FString& AssetId) const
{
	return Records.FindByPredicate([&AssetId](const FHoloAssetRecord& A) { return A.AssetId == AssetId; });
}

const FHoloAssetRecord* FHoloAssetRegistry::FindByUePath(const FString& UePath) const
{
	return Records.FindByPredicate([&UePath](const FHoloAssetRecord& A) { return A.UeAssetPath == UePath; });
}

bool FHoloAssetRegistry::RegisterExternal(const FHoloAssetRecord& Record, holo::ValidationReport& R)
{
	ValidateRecord(Record, R);
	if (Find(Record.AssetId))
	{
		R.Error("asset.duplicate", holo::Format("Asset id '%s' is already registered.", TCHAR_TO_UTF8(*Record.AssetId)));
	}
	if (R.HasErrors())
	{
		return false;
	}
	Records.Add(Record);
	return true;
}

FString FHoloAssetRegistry::BuildThirdPartyNotices() const
{
	FString Out = TEXT("# Third-Party Notices\n\nHOLOSPHERE VIRTUAL contains the following assets. Assets marked Project-Original were created for this project by procedural scripts in the source repository.\n\n");
	Out += TEXT("| Asset | Type | Creator | Licence | Attribution | Source |\n|---|---|---|---|---|---|\n");
	for (const FHoloAssetRecord& A : Records)
	{
		Out += FString::Printf(TEXT("| %s (%s) | %s | %s | %s | %s | %s |\n"), *A.Name, *A.AssetId, *A.AssetType, *A.Creator, *A.LicenseId,
			A.AttributionText.IsEmpty() ? TEXT("-") : *A.AttributionText, A.SourceUrl.IsEmpty() ? *A.LocalSourceFile : *A.SourceUrl);
	}
	Out += TEXT("\nUnreal Engine is a trademark of Epic Games, Inc. This application uses Unreal Engine under the Unreal Engine EULA.\n");
	return Out;
}
