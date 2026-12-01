#include "HoloProjectSerializer.h"

#include "HoloComponentCatalog.h"
#include "HoloPathSafety.h"
#include "HoloVersion.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Science/HoloSha256.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include <cmath>

namespace HoloSerializerDetail
{
	static std::string S(const FString& F) { return HoloToStd(F); }

	static TArray<TSharedPtr<FJsonValue>> Vec3ToJson(const FVector3d& V)
	{
		return { MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y), MakeShared<FJsonValueNumber>(V.Z) };
	}

	static bool Vec3FromJson(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FVector3d& Out, const std::string& Ctx, holo::ValidationReport& R)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Key, A) || A->Num() != 3)
		{
			R.Error("project.transform", holo::Format("%s: '%s' must be an array of 3 numbers.", Ctx.c_str(), TCHAR_TO_UTF8(Key)));
			return false;
		}
		double V[3];
		for (int32 I = 0; I < 3; ++I)
		{
			if (!(*A)[I].IsValid() || (*A)[I]->Type != EJson::Number)
			{
				R.Error("project.transform", holo::Format("%s: '%s' must contain numbers only.", Ctx.c_str(), TCHAR_TO_UTF8(Key)));
				return false;
			}
			V[I] = (*A)[I]->AsNumber();
		}
		Out = FVector3d(V[0], V[1], V[2]);
		return true;
	}

	static bool IsHex64(const FString& H)
	{
		if (H.Len() != 64) { return false; }
		for (const TCHAR C : H)
		{
			if (!FChar::IsHexDigit(C)) { return false; }
		}
		return true;
	}

	static void ParseTime(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FDateTime& Out, const std::string& Ctx, holo::ValidationReport& R)
	{
		FString T;
		if (O->TryGetStringField(Key, T) && !T.IsEmpty())
		{
			if (!FDateTime::ParseIso8601(*T, Out))
			{
				R.Warn("project.timestamp", holo::Format("%s: '%s' is not an ISO-8601 timestamp; it was reset.", Ctx.c_str(), TCHAR_TO_UTF8(Key)));
				Out = FDateTime::UtcNow();
			}
		}
	}

	static FString NumberToCanonical(double V)
	{
		if (!std::isfinite(V)) { return TEXT("null"); }
		if (V == 0.0) { return TEXT("0"); }
		return FString::Printf(TEXT("%.17g"), V);
	}

	static void AppendEscaped(FString& Out, const FString& In)
	{
		Out += TEXT("\"");
		for (const TCHAR C : In)
		{
			switch (C)
			{
			case TEXT('"'): Out += TEXT("\\\""); break;
			case TEXT('\\'): Out += TEXT("\\\\"); break;
			case TEXT('\n'): Out += TEXT("\\n"); break;
			case TEXT('\r'): Out += TEXT("\\r"); break;
			case TEXT('\t'): Out += TEXT("\\t"); break;
			default:
				if (C < 32) { Out += FString::Printf(TEXT("\\u%04x"), static_cast<int32>(C)); }
				else { Out.AppendChar(C); }
			}
		}
		Out += TEXT("\"");
	}

	static void WriteCanonical(FString& Out, const TSharedPtr<FJsonValue>& V)
	{
		if (!V.IsValid()) { Out += TEXT("null"); return; }
		switch (V->Type)
		{
		case EJson::Null: Out += TEXT("null"); break;
		case EJson::Boolean: Out += V->AsBool() ? TEXT("true") : TEXT("false"); break;
		case EJson::Number: Out += NumberToCanonical(V->AsNumber()); break;
		case EJson::String: AppendEscaped(Out, V->AsString()); break;
		case EJson::Array:
		{
			Out += TEXT("[");
			bool bFirst = true;
			for (const TSharedPtr<FJsonValue>& E : V->AsArray())
			{
				if (!bFirst) { Out += TEXT(","); }
				bFirst = false;
				WriteCanonical(Out, E);
			}
			Out += TEXT("]");
			break;
		}
		case EJson::Object:
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			TArray<FString> Keys;
			for (const auto& KV : O->Values) { Keys.Add(FString(*KV.Key)); }
			Keys.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });
			Out += TEXT("{");
			bool bFirst = true;
			for (const FString& K : Keys)
			{
				if (!bFirst) { Out += TEXT(","); }
				bFirst = false;
				AppendEscaped(Out, K);
				Out += TEXT(":");
				WriteCanonical(Out, O->TryGetField(K));
			}
			Out += TEXT("}");
			break;
		}
		default: Out += TEXT("null"); break;
		}
	}

	static TSharedPtr<FJsonObject> ParseObject(const FString& Json)
	{
		if (Json.IsEmpty()) { return nullptr; }
		TSharedPtr<FJsonObject> O;
		const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
		return (FJsonSerializer::Deserialize(Reader, O) && O.IsValid()) ? O : nullptr;
	}

	/** Schema 1.0.0 (the draft in the handoff package) -> 1.1.0. Operates on the raw JSON before parsing. */
	static void Migrate_1_0_to_1_1(const TSharedPtr<FJsonObject>& Root, holo::ValidationReport& R)
	{
		const TArray<TSharedPtr<FJsonValue>>* Comps = nullptr;
		if (Root->TryGetArrayField(TEXT("components"), Comps))
		{
			for (const TSharedPtr<FJsonValue>& V : *Comps)
			{
				const TSharedPtr<FJsonObject> C = V.IsValid() ? V->AsObject() : nullptr;
				if (!C.IsValid()) { continue; }
				FString Type;
				C->TryGetStringField(TEXT("type_id"), Type);
				const TSharedPtr<FJsonObject>* Params = nullptr;
				const bool bHasParams = C->TryGetObjectField(TEXT("parameters"), Params);
				if (Type == TEXT("source.coherent_gaussian"))
				{
					C->SetStringField(TEXT("type_id"), TEXT("source.gaussian"));
					if (bHasParams && (*Params)->HasField(TEXT("beam_waist_m")))
					{
						(*Params)->SetField(TEXT("waist_radius_m"), (*Params)->TryGetField(TEXT("beam_waist_m")));
						(*Params)->RemoveField(TEXT("beam_waist_m"));
					}
					R.Info("migration.type_renamed", "source.coherent_gaussian -> source.gaussian (beam_waist_m -> waist_radius_m).");
				}
				else if (Type == TEXT("source.coherent"))
				{
					C->SetStringField(TEXT("type_id"), TEXT("source.plane_wave"));
					R.Info("migration.type_renamed", "source.coherent -> source.plane_wave.");
				}
				if (!C->HasField(TEXT("enabled"))) { C->SetBoolField(TEXT("enabled"), true); }
			}
		}
		if (!Root->HasField(TEXT("connections"))) { Root->SetArrayField(TEXT("connections"), {}); }
		if (!Root->HasField(TEXT("coordinate_convention"))) { Root->SetStringField(TEXT("coordinate_convention"), HoloVersion::CoordinateConvention); }
		Root->SetStringField(TEXT("schema_version"), TEXT("1.1.0"));
	}
}

bool FHoloProjectSerializer::ParseSemVer(const FString& Version, int32& OutMajor, int32& OutMinor, int32& OutPatch)
{
	TArray<FString> Parts;
	Version.ParseIntoArray(Parts, TEXT("."), false);
	if (Parts.Num() != 3) { return false; }
	int32 V[3];
	for (int32 I = 0; I < 3; ++I)
	{
		if (Parts[I].IsEmpty() || Parts[I].Len() > 6) { return false; }
		for (const TCHAR C : Parts[I]) { if (!FChar::IsDigit(C)) { return false; } }
		V[I] = FCString::Atoi(*Parts[I]);
	}
	OutMajor = V[0]; OutMinor = V[1]; OutPatch = V[2];
	return true;
}

FString FHoloProjectSerializer::CanonicalJson(const TSharedPtr<FJsonValue>& Value)
{
	FString Out;
	HoloSerializerDetail::WriteCanonical(Out, Value);
	return Out;
}

FString FHoloProjectSerializer::CanonicalJson(const TSharedRef<FJsonObject>& Object)
{
	return CanonicalJson(MakeShared<FJsonValueObject>(Object));
}

FString FHoloProjectSerializer::Sha256Hex(const FString& Utf8Text)
{
	const FTCHARToUTF8 Utf8(*Utf8Text);
	return HoloToFString(holo::Sha256::HexDigest(Utf8.Get(), static_cast<size_t>(Utf8.Length())));
}

TSharedRef<FJsonObject> FHoloProjectSerializer::DesignToJson(const FHoloProject& Project)
{
	using namespace HoloSerializerDetail;
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Comps;
	for (const FHoloComponent& C : Project.Components)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), C.Id.ToString(EGuidFormats::DigitsWithHyphensLower));
		O->SetStringField(TEXT("type_id"), C.TypeId);
		O->SetStringField(TEXT("label"), C.Label);
		O->SetBoolField(TEXT("enabled"), C.bEnabled);
		TSharedRef<FJsonObject> T = MakeShared<FJsonObject>();
		T->SetArrayField(TEXT("position_m"), Vec3ToJson(C.Transform.PositionM));
		T->SetArrayField(TEXT("rotation_deg"), Vec3ToJson(C.Transform.RotationDeg));
		O->SetObjectField(TEXT("transform"), T);
		TSharedRef<FJsonObject> P = MakeShared<FJsonObject>();
		for (const TPair<FString, FHoloParamValue>& KV : C.Parameters)
		{
			switch (KV.Value.Type)
			{
			case EHoloParamType::Boolean: P->SetBoolField(KV.Key, KV.Value.bBool); break;
			case EHoloParamType::String: P->SetStringField(KV.Key, KV.Value.String); break;
			default: P->SetNumberField(KV.Key, KV.Value.Number); break;
			}
		}
		O->SetObjectField(TEXT("parameters"), P);
		TSharedRef<FJsonObject> M = MakeShared<FJsonObject>();
		for (const TPair<FString, FString>& KV : C.Metadata) { M->SetStringField(KV.Key, KV.Value); }
		O->SetObjectField(TEXT("metadata"), M);
		Comps.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("components"), Comps);
	TArray<TSharedPtr<FJsonValue>> Conns;
	for (const FHoloConnection& C : Project.Connections)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("from"), C.FromComponent.ToString(EGuidFormats::DigitsWithHyphensLower));
		O->SetStringField(TEXT("from_port"), C.FromPort);
		O->SetStringField(TEXT("to"), C.ToComponent.ToString(EGuidFormats::DigitsWithHyphensLower));
		O->SetStringField(TEXT("to_port"), C.ToPort);
		Conns.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("connections"), Conns);
	return Root;
}

TSharedRef<FJsonObject> FHoloProjectSerializer::ExperimentToJson(const FHoloExperimentRecord& E)
{
	using namespace HoloSerializerDetail;
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("id"), E.Id.ToString(EGuidFormats::DigitsWithHyphensLower));
	O->SetStringField(TEXT("name"), E.Name);
	O->SetStringField(TEXT("template_id"), E.TemplateId);
	O->SetStringField(TEXT("solver_id"), E.SolverId);
	O->SetStringField(TEXT("solver_version"), E.SolverVersion);
	O->SetStringField(TEXT("precision"), E.Precision);
	O->SetNumberField(TEXT("seed"), static_cast<double>(E.Seed));
	O->SetStringField(TEXT("status"), E.Status);
	O->SetStringField(TEXT("validation_state"), E.ValidationState);
	O->SetStringField(TEXT("input_hash"), E.InputHash);
	O->SetStringField(TEXT("output_hash"), E.OutputHash);
	const TSharedPtr<FJsonObject> Settings = ParseObject(E.SettingsJson);
	O->SetObjectField(TEXT("settings"), Settings.IsValid() ? Settings : MakeShared<FJsonObject>());
	const TSharedPtr<FJsonObject> Snapshot = ParseObject(E.InputSnapshotJson);
	if (Snapshot.IsValid()) { O->SetObjectField(TEXT("input_snapshot"), Snapshot); }
	O->SetStringField(TEXT("environment"), E.Environment);
	O->SetStringField(TEXT("sweep_id"), E.SweepId);
	O->SetStringField(TEXT("started_utc"), E.StartedUtc.ToIso8601());
	O->SetStringField(TEXT("completed_utc"), E.CompletedUtc.ToIso8601());
	O->SetNumberField(TEXT("duration_s"), E.DurationSeconds);
	TArray<TSharedPtr<FJsonValue>> Metrics;
	for (const FHoloMetricRecord& M : E.Metrics)
	{
		TSharedRef<FJsonObject> MO = MakeShared<FJsonObject>();
		MO->SetStringField(TEXT("name"), M.Name);
		if (M.bDefined && std::isfinite(M.Value)) { MO->SetNumberField(TEXT("value"), M.Value); }
		else { MO->SetField(TEXT("value"), MakeShared<FJsonValueNull>()); }
		MO->SetBoolField(TEXT("defined"), M.bDefined && std::isfinite(M.Value));
		MO->SetStringField(TEXT("unit"), M.Unit);
		MO->SetStringField(TEXT("note"), M.Note);
		Metrics.Add(MakeShared<FJsonValueObject>(MO));
	}
	O->SetArrayField(TEXT("metrics"), Metrics);
	TArray<TSharedPtr<FJsonValue>> Diags;
	for (const FHoloDiagnosticRecord& D : E.Diagnostics)
	{
		TSharedRef<FJsonObject> DO = MakeShared<FJsonObject>();
		DO->SetStringField(TEXT("severity"), D.Severity);
		DO->SetStringField(TEXT("code"), D.Code);
		DO->SetStringField(TEXT("message"), D.Message);
		Diags.Add(MakeShared<FJsonValueObject>(DO));
	}
	O->SetArrayField(TEXT("diagnostics"), Diags);
	TArray<TSharedPtr<FJsonValue>> Sidecars;
	for (const FHoloSidecarRef& S2 : E.Sidecars)
	{
		TSharedRef<FJsonObject> SO = MakeShared<FJsonObject>();
		SO->SetStringField(TEXT("path"), S2.RelativePath);
		SO->SetStringField(TEXT("sha256"), S2.Sha256);
		SO->SetNumberField(TEXT("bytes"), static_cast<double>(S2.Bytes));
		SO->SetStringField(TEXT("description"), S2.Description);
		Sidecars.Add(MakeShared<FJsonValueObject>(SO));
	}
	O->SetArrayField(TEXT("sidecars"), Sidecars);
	O->SetStringField(TEXT("notes"), E.Notes);
	return O;
}

bool FHoloProjectSerializer::ExperimentFromJson(const TSharedPtr<FJsonObject>& O, FHoloExperimentRecord& E, const FString& Context, holo::ValidationReport& R)
{
	using namespace HoloSerializerDetail;
	const std::string Ctx = S(Context);
	const size_t ErrorsBefore = R.Count(holo::ESeverity::Error);
	FString IdStr;
	if (!O->TryGetStringField(TEXT("id"), IdStr) || !FGuid::Parse(IdStr, E.Id) || !E.Id.IsValid())
	{
		R.Error("experiment.id", holo::Format("%s has no valid id.", Ctx.c_str()));
	}
	O->TryGetStringField(TEXT("name"), E.Name);
	O->TryGetStringField(TEXT("template_id"), E.TemplateId);
	O->TryGetStringField(TEXT("solver_id"), E.SolverId);
	O->TryGetStringField(TEXT("solver_version"), E.SolverVersion);
	O->TryGetStringField(TEXT("precision"), E.Precision);
	double Seed = 0;
	if (O->TryGetNumberField(TEXT("seed"), Seed))
	{
		if (!std::isfinite(Seed) || Seed < 0 || Seed > 9007199254740992.0 || Seed != std::floor(Seed))
		{
			R.Error("experiment.seed", holo::Format("%s: seed must be a whole number in [0, 2^53].", Ctx.c_str()));
		}
		E.Seed = static_cast<int64>(Seed);
	}
	O->TryGetStringField(TEXT("status"), E.Status);
	O->TryGetStringField(TEXT("validation_state"), E.ValidationState);
	O->TryGetStringField(TEXT("input_hash"), E.InputHash);
	O->TryGetStringField(TEXT("output_hash"), E.OutputHash);
	if ((!E.InputHash.IsEmpty() && !IsHex64(E.InputHash)) || (!E.OutputHash.IsEmpty() && !IsHex64(E.OutputHash)))
	{
		R.Error("experiment.hash", holo::Format("%s: hashes must be 64 hexadecimal characters.", Ctx.c_str()));
	}
	const TSharedPtr<FJsonObject>* Settings = nullptr;
	if (O->TryGetObjectField(TEXT("settings"), Settings)) { E.SettingsJson = CanonicalJson(Settings->ToSharedRef()); }
	const TSharedPtr<FJsonObject>* Snapshot = nullptr;
	if (O->TryGetObjectField(TEXT("input_snapshot"), Snapshot)) { E.InputSnapshotJson = CanonicalJson(Snapshot->ToSharedRef()); }
	O->TryGetStringField(TEXT("environment"), E.Environment);
	O->TryGetStringField(TEXT("sweep_id"), E.SweepId);
	ParseTime(O, TEXT("started_utc"), E.StartedUtc, Ctx, R);
	ParseTime(O, TEXT("completed_utc"), E.CompletedUtc, Ctx, R);
	O->TryGetNumberField(TEXT("duration_s"), E.DurationSeconds);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (O->TryGetArrayField(TEXT("metrics"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> MO = V->AsObject();
			if (!MO.IsValid()) { continue; }
			FHoloMetricRecord M;
			MO->TryGetStringField(TEXT("name"), M.Name);
			MO->TryGetBoolField(TEXT("defined"), M.bDefined);
			double Val = 0;
			if (MO->TryGetNumberField(TEXT("value"), Val)) { M.Value = Val; }
			else { M.bDefined = false; }
			MO->TryGetStringField(TEXT("unit"), M.Unit);
			MO->TryGetStringField(TEXT("note"), M.Note);
			E.Metrics.Add(M);
		}
	}
	if (O->TryGetArrayField(TEXT("diagnostics"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> DO = V->AsObject();
			if (!DO.IsValid()) { continue; }
			FHoloDiagnosticRecord D;
			DO->TryGetStringField(TEXT("severity"), D.Severity);
			DO->TryGetStringField(TEXT("code"), D.Code);
			DO->TryGetStringField(TEXT("message"), D.Message);
			E.Diagnostics.Add(D);
		}
	}
	if (O->TryGetArrayField(TEXT("sidecars"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> SO = V->AsObject();
			if (!SO.IsValid()) { continue; }
			FHoloSidecarRef Ref;
			SO->TryGetStringField(TEXT("path"), Ref.RelativePath);
			SO->TryGetStringField(TEXT("sha256"), Ref.Sha256);
			double Bytes = 0;
			SO->TryGetNumberField(TEXT("bytes"), Bytes);
			Ref.Bytes = static_cast<int64>(Bytes);
			SO->TryGetStringField(TEXT("description"), Ref.Description);
			FString Reason;
			if (!FHoloPathSafety::IsSafeRelativePath(Ref.RelativePath, &Reason))
			{
				R.Error("experiment.sidecar_path", holo::Format("%s: sidecar path '%s' is unsafe: %s", Ctx.c_str(), S(Ref.RelativePath).c_str(), S(Reason).c_str()));
				continue;
			}
			if (!IsHex64(Ref.Sha256))
			{
				R.Error("experiment.sidecar_hash", holo::Format("%s: sidecar '%s' has no valid SHA-256.", Ctx.c_str(), S(Ref.RelativePath).c_str()));
				continue;
			}
			E.Sidecars.Add(Ref);
		}
	}
	O->TryGetStringField(TEXT("notes"), E.Notes);
	return R.Count(holo::ESeverity::Error) == ErrorsBefore;
}

TSharedRef<FJsonObject> FHoloProjectSerializer::ToJson(const FHoloProject& P)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("schema_version"), HoloVersion::ProjectSchema);
	Root->SetStringField(TEXT("project_id"), P.ProjectId.ToString(EGuidFormats::DigitsWithHyphensLower));
	Root->SetStringField(TEXT("name"), P.Name);
	Root->SetStringField(TEXT("description"), P.Description);
	Root->SetStringField(TEXT("units"), P.Units.IsEmpty() ? FString(HoloVersion::UnitConvention) : P.Units);
	Root->SetStringField(TEXT("coordinate_convention"), HoloVersion::CoordinateConvention);
	const TSharedRef<FJsonObject> Design = DesignToJson(P);
	Root->SetField(TEXT("components"), Design->TryGetField(TEXT("components")));
	Root->SetField(TEXT("connections"), Design->TryGetField(TEXT("connections")));
	TArray<TSharedPtr<FJsonValue>> Exps;
	for (const FHoloExperimentRecord& E : P.Experiments) { Exps.Add(MakeShared<FJsonValueObject>(ExperimentToJson(E))); }
	Root->SetArrayField(TEXT("experiments"), Exps);
	TArray<TSharedPtr<FJsonValue>> Assets;
	for (const FHoloAssetRef& A : P.AssetRefs)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("asset_id"), A.AssetId);
		O->SetStringField(TEXT("ue_path"), A.UePath);
		O->SetStringField(TEXT("license_id"), A.LicenseId);
		O->SetStringField(TEXT("source_type"), A.SourceType);
		O->SetStringField(TEXT("creator"), A.Creator);
		O->SetStringField(TEXT("source_url"), A.SourceUrl);
		O->SetStringField(TEXT("attribution_text"), A.AttributionText);
		O->SetStringField(TEXT("sha256"), A.Sha256);
		O->SetStringField(TEXT("date_verified_utc"), A.DateVerifiedUtc);
		Assets.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("asset_refs"), Assets);
	TSharedRef<FJsonObject> Meta = MakeShared<FJsonObject>();
	Meta->SetStringField(TEXT("created_utc"), P.CreatedUtc.ToIso8601());
	Meta->SetStringField(TEXT("modified_utc"), P.ModifiedUtc.ToIso8601());
	Meta->SetStringField(TEXT("application_version"), HoloVersion::Application);
	if (!P.MigratedFrom.IsEmpty()) { Meta->SetStringField(TEXT("migrated_from"), P.MigratedFrom); }
	Root->SetObjectField(TEXT("metadata"), Meta);
	return Root;
}

FString FHoloProjectSerializer::ToJsonString(const FHoloProject& Project, bool bPretty)
{
	FString Out;
	const TSharedRef<FJsonObject> Root = ToJson(Project);
	if (bPretty)
	{
		const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Root, W);
	}
	else
	{
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Root, W);
	}
	return Out;
}

holo::ValidationReport FHoloProjectSerializer::Validate(const FHoloProject& P, const FHoloComponentCatalog& Catalog)
{
	using namespace HoloSerializerDetail;
	holo::ValidationReport R;
	if (!P.ProjectId.IsValid()) { R.Error("project.id", "The project has no valid ID."); }
	if (P.Name.TrimStartAndEnd().IsEmpty()) { R.Error("project.name", "The project name must not be empty."); }
	if (P.Name.Len() > 256) { R.Error("project.name", "The project name is longer than 256 characters."); }
	if (!P.Units.IsEmpty() && P.Units != HoloVersion::UnitConvention)
	{
		R.Error("project.units", holo::Format("Unit convention '%s' is not supported; only SI is.", S(P.Units).c_str()));
	}
	if (P.Components.Num() > MaxComponents) { R.Error("project.too_many_components", holo::Format("More than %d components.", MaxComponents)); }
	TSet<FGuid> Ids;
	for (const FHoloComponent& C : P.Components)
	{
		if (Ids.Contains(C.Id))
		{
			R.Error("project.duplicate_id", holo::Format("Component ID %s is used more than once.", S(C.Id.ToString()).c_str()));
		}
		Ids.Add(C.Id);
		Catalog.ValidateComponent(C, R);
	}
	TSet<FString> UsedInputs;
	for (const FHoloConnection& C : P.Connections)
	{
		const FHoloComponent* From = P.FindComponent(C.FromComponent);
		const FHoloComponent* To = P.FindComponent(C.ToComponent);
		if (!From || !To)
		{
			R.Error("connection.dangling", "A connection refers to a component that does not exist.");
			continue;
		}
		if (C.FromComponent == C.ToComponent)
		{
			R.Error("connection.self", holo::Format("'%s' cannot be connected to itself.", S(From->Label).c_str()));
			continue;
		}
		const FHoloComponentType* FT = Catalog.Find(From->TypeId);
		const FHoloComponentType* TT = Catalog.Find(To->TypeId);
		const FHoloPortDef* FP = FT ? FT->FindPort(C.FromPort) : nullptr;
		const FHoloPortDef* TP = TT ? TT->FindPort(C.ToPort) : nullptr;
		if (!FP || !FP->bIsOutput)
		{
			R.Error("connection.from_port", holo::Format("'%s' has no output port '%s'.", S(From->Label).c_str(), S(C.FromPort).c_str()));
		}
		if (!TP || TP->bIsOutput)
		{
			R.Error("connection.to_port", holo::Format("'%s' has no input port '%s'.", S(To->Label).c_str(), S(C.ToPort).c_str()));
		}
		const FString Key = C.ToComponent.ToString() + TEXT("/") + C.ToPort;
		if (UsedInputs.Contains(Key))
		{
			R.Error("connection.input_taken", holo::Format("Input '%s' of '%s' already has a connection.", S(C.ToPort).c_str(), S(To->Label).c_str()));
		}
		UsedInputs.Add(Key);
	}
	if (P.Experiments.Num() > MaxExperiments) { R.Error("project.too_many_experiments", "Too many experiment records."); }
	return R;
}

FHoloLoadResult FHoloProjectSerializer::FromJsonString(const FString& Json, FHoloProject& Out, const FHoloComponentCatalog& Catalog)
{
	using namespace HoloSerializerDetail;
	FHoloLoadResult Result;
	holo::ValidationReport& R = Result.Report;
	if (!Catalog.IsLoaded())
	{
		R.Error("project.catalog_unavailable", "The component catalogue is not available, so the project cannot be validated.");
		return Result;
	}
	if (static_cast<int64>(Json.Len()) > MaxFileBytes)
	{
		R.Error("project.too_large", "The project file is larger than 64 MB.");
		return Result;
	}
	TSharedPtr<FJsonObject> Root = ParseObject(Json);
	if (!Root.IsValid())
	{
		R.Error("project.parse", "The file is not valid JSON.");
		return Result;
	}
	FString Version;
	if (!Root->TryGetStringField(TEXT("schema_version"), Version))
	{
		R.Error("project.schema_missing", "The file has no schema_version; it is not a HOLOSPHERE project.");
		return Result;
	}
	Result.FileSchemaVersion = Version;
	int32 Major = 0, Minor = 0, Patch = 0;
	if (!ParseSemVer(Version, Major, Minor, Patch))
	{
		R.Error("project.schema_invalid", holo::Format("schema_version '%s' is not major.minor.patch.", S(Version).c_str()));
		return Result;
	}
	if (Major != HoloVersion::ProjectSchemaMajor)
	{
		R.Error("project.schema_major", holo::Format("Schema %s has an unsupported major version (this application reads %d.x).", S(Version).c_str(), HoloVersion::ProjectSchemaMajor));
		return Result;
	}
	FHoloProject P;
	if (Minor < 1)
	{
		Migrate_1_0_to_1_1(Root, R);
		P.MigratedFrom = Version;
		Result.bMigrated = true;
		R.Info("migration.applied", holo::Format("Migrated from schema %s to %s.", S(Version).c_str(), TCHAR_TO_UTF8(HoloVersion::ProjectSchema)));
	}
	else if (Minor > HoloVersion::ProjectSchemaMinor)
	{
		P.bReadOnlyNewerSchema = true;
		R.Warn("project.schema_newer", holo::Format("Schema %s is newer than %s. Unknown fields are ignored; the project opens read-only (use Save As to write a %s copy).",
			S(Version).c_str(), TCHAR_TO_UTF8(HoloVersion::ProjectSchema), TCHAR_TO_UTF8(HoloVersion::ProjectSchema)));
	}
	P.SchemaVersion = HoloVersion::ProjectSchema;

	FString IdStr;
	if (!Root->TryGetStringField(TEXT("project_id"), IdStr) || !FGuid::Parse(IdStr, P.ProjectId) || !P.ProjectId.IsValid())
	{
		R.Error("project.id", "project_id is missing or not a valid UUID.");
	}
	if (!Root->TryGetStringField(TEXT("name"), P.Name)) { R.Error("project.name", "name is missing."); }
	Root->TryGetStringField(TEXT("description"), P.Description);
	if (!Root->TryGetStringField(TEXT("units"), P.Units)) { R.Error("project.units", "units is missing."); }
	Root->TryGetStringField(TEXT("coordinate_convention"), P.CoordinateConvention);

	const TArray<TSharedPtr<FJsonValue>>* Comps = nullptr;
	if (!Root->TryGetArrayField(TEXT("components"), Comps))
	{
		R.Error("project.components", "components must be an array.");
	}
	else
	{
		int32 Index = 0;
		for (const TSharedPtr<FJsonValue>& V : *Comps)
		{
			const std::string Ctx = holo::Format("components[%d]", Index++);
			const TSharedPtr<FJsonObject> C = V.IsValid() ? V->AsObject() : nullptr;
			if (!C.IsValid()) { R.Error("component.not_object", holo::Format("%s is not an object.", Ctx.c_str())); continue; }
			FHoloComponent Comp;
			FString CId;
			if (!C->TryGetStringField(TEXT("id"), CId) || !FGuid::Parse(CId, Comp.Id) || !Comp.Id.IsValid())
			{
				R.Error("component.id", holo::Format("%s: id is missing or not a valid UUID.", Ctx.c_str()));
			}
			C->TryGetStringField(TEXT("type_id"), Comp.TypeId);
			C->TryGetStringField(TEXT("label"), Comp.Label);
			C->TryGetBoolField(TEXT("enabled"), Comp.bEnabled);
			const TSharedPtr<FJsonObject>* T = nullptr;
			if (C->TryGetObjectField(TEXT("transform"), T))
			{
				Vec3FromJson(*T, TEXT("position_m"), Comp.Transform.PositionM, Ctx, R);
				Vec3FromJson(*T, TEXT("rotation_deg"), Comp.Transform.RotationDeg, Ctx, R);
			}
			else
			{
				R.Error("component.transform", holo::Format("%s: transform is missing.", Ctx.c_str()));
			}
			const FHoloComponentType* Type = Catalog.Find(Comp.TypeId);
			const TSharedPtr<FJsonObject>* Params = nullptr;
			if (C->TryGetObjectField(TEXT("parameters"), Params))
			{
				for (const auto& KV : (*Params)->Values)
				{
					const FString Key(*KV.Key);
					const FHoloParamDef* Def = Type ? Type->FindParam(Key) : nullptr;
					switch (KV.Value.IsValid() ? KV.Value->Type : EJson::None)
					{
					case EJson::Number:
						Comp.Parameters.Add(Key, (Def && Def->Type == EHoloParamType::Integer)
							? FHoloParamValue{ EHoloParamType::Integer, KV.Value->AsNumber(), false, FString() }
							: FHoloParamValue::MakeNumber(KV.Value->AsNumber()));
						break;
					case EJson::Boolean: Comp.Parameters.Add(Key, FHoloParamValue::MakeBool(KV.Value->AsBool())); break;
					case EJson::String: Comp.Parameters.Add(Key, FHoloParamValue::MakeString(KV.Value->AsString())); break;
					default:
						R.Error("component.param_value", holo::Format("%s: parameter '%s' must be a number, boolean or string.", Ctx.c_str(), S(Key).c_str()));
						break;
					}
				}
			}
			const TSharedPtr<FJsonObject>* Meta = nullptr;
			if (C->TryGetObjectField(TEXT("metadata"), Meta))
			{
				for (const auto& KV : (*Meta)->Values)
				{
					FString Str;
					if (KV.Value.IsValid() && KV.Value->TryGetString(Str)) { Comp.Metadata.Add(FString(*KV.Key), Str); }
				}
			}
			if (Comp.Label.IsEmpty() && Type) { Comp.Label = Type->Name; }
			Catalog.ValidateComponent(Comp, /*bFillMissing*/ true, R);
			P.Components.Add(MoveTemp(Comp));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Conns = nullptr;
	if (Root->TryGetArrayField(TEXT("connections"), Conns))
	{
		for (const TSharedPtr<FJsonValue>& V : *Conns)
		{
			const TSharedPtr<FJsonObject> C = V.IsValid() ? V->AsObject() : nullptr;
			if (!C.IsValid()) { R.Error("connection.not_object", "A connection is not an object."); continue; }
			FHoloConnection Conn;
			FString A, B;
			if (!C->TryGetStringField(TEXT("from"), A) || !FGuid::Parse(A, Conn.FromComponent) || !C->TryGetStringField(TEXT("to"), B) || !FGuid::Parse(B, Conn.ToComponent))
			{
				R.Error("connection.id", "A connection has an invalid component reference.");
				continue;
			}
			C->TryGetStringField(TEXT("from_port"), Conn.FromPort);
			C->TryGetStringField(TEXT("to_port"), Conn.ToPort);
			P.Connections.Add(Conn);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Exps = nullptr;
	if (Root->TryGetArrayField(TEXT("experiments"), Exps))
	{
		int32 Index = 0;
		for (const TSharedPtr<FJsonValue>& V : *Exps)
		{
			const TSharedPtr<FJsonObject> E = V.IsValid() ? V->AsObject() : nullptr;
			if (!E.IsValid()) { R.Error("experiment.not_object", "An experiment record is not an object."); continue; }
			FHoloExperimentRecord Rec;
			if (ExperimentFromJson(E, Rec, FString::Printf(TEXT("experiments[%d]"), Index++), R)) { P.Experiments.Add(MoveTemp(Rec)); }
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
	if (Root->TryGetArrayField(TEXT("asset_refs"), Assets))
	{
		for (const TSharedPtr<FJsonValue>& V : *Assets)
		{
			const TSharedPtr<FJsonObject> A = V.IsValid() ? V->AsObject() : nullptr;
			if (!A.IsValid()) { continue; }
			FHoloAssetRef Ref;
			A->TryGetStringField(TEXT("asset_id"), Ref.AssetId);
			A->TryGetStringField(TEXT("ue_path"), Ref.UePath);
			A->TryGetStringField(TEXT("license_id"), Ref.LicenseId);
			A->TryGetStringField(TEXT("source_type"), Ref.SourceType);
			A->TryGetStringField(TEXT("creator"), Ref.Creator);
			A->TryGetStringField(TEXT("source_url"), Ref.SourceUrl);
			A->TryGetStringField(TEXT("attribution_text"), Ref.AttributionText);
			A->TryGetStringField(TEXT("sha256"), Ref.Sha256);
			A->TryGetStringField(TEXT("date_verified_utc"), Ref.DateVerifiedUtc);
			P.AssetRefs.Add(Ref);
		}
	}

	const TSharedPtr<FJsonObject>* Meta = nullptr;
	P.CreatedUtc = FDateTime::UtcNow();
	P.ModifiedUtc = P.CreatedUtc;
	if (Root->TryGetObjectField(TEXT("metadata"), Meta))
	{
		ParseTime(*Meta, TEXT("created_utc"), P.CreatedUtc, "metadata", R);
		ParseTime(*Meta, TEXT("modified_utc"), P.ModifiedUtc, "metadata", R);
		(*Meta)->TryGetStringField(TEXT("application_version"), P.ApplicationVersion);
		FString Migrated;
		if ((*Meta)->TryGetStringField(TEXT("migrated_from"), Migrated) && P.MigratedFrom.IsEmpty()) { P.MigratedFrom = Migrated; }
	}

	// Structural validation (duplicate IDs, connections) on the parsed model.
	const holo::ValidationReport Structural = Validate(P, Catalog);
	for (const holo::Diagnostic& D : Structural.Items)
	{
		// Component-level diagnostics were already reported during parsing.
		if (D.Code.rfind("component.", 0) != 0 && D.Code.rfind("param.", 0) != 0) { R.Items.push_back(D); }
	}
	Result.bSuccess = !R.HasErrors();
	if (Result.bSuccess)
	{
		Out = MoveTemp(P);
	}
	return Result;
}

bool FHoloProjectSerializer::SaveToFile(const FHoloProject& Project, const FString& Path, const FHoloComponentCatalog& Catalog, holo::ValidationReport& R)
{
	FString Reason;
	if (!FHoloPathSafety::IsAcceptableProjectFilePath(Path, &Reason))
	{
		R.Error("save.path", HoloToStd(Reason));
		return false;
	}
	if (Project.bReadOnlyNewerSchema)
	{
		R.Error("save.read_only", "This project was written by a newer schema version and is read-only. Use Save As to create a copy in the current format.");
		return false;
	}
	R.Append(Validate(Project, Catalog));
	if (R.HasErrors())
	{
		return false;
	}
	const FString Json = ToJsonString(Project, true);
	const FString Tmp = Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(Json, *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		R.Error("save.write", holo::Format("Could not write '%s'. Check that the folder exists and is writable.", TCHAR_TO_UTF8(*Tmp)));
		return false;
	}
	IFileManager& FM = IFileManager::Get();
	if (FM.FileExists(*Path))
	{
		FM.Copy(*(Path + TEXT(".bak")), *Path, /*Replace*/ true);
	}
	if (!FM.Move(*Path, *Tmp, /*Replace*/ true))
	{
		R.Error("save.rename", holo::Format("Could not replace '%s'; the new data is in '%s'.", TCHAR_TO_UTF8(*Path), TCHAR_TO_UTF8(*Tmp)));
		return false;
	}
	return true;
}

FHoloLoadResult FHoloProjectSerializer::LoadFromFile(const FString& Path, FHoloProject& OutProject, const FHoloComponentCatalog& Catalog)
{
	FHoloLoadResult Result;
	FString Reason;
	if (!FHoloPathSafety::IsAcceptableProjectFilePath(Path, &Reason))
	{
		Result.Report.Error("load.path", HoloToStd(Reason));
		return Result;
	}
	const int64 Size = IFileManager::Get().FileSize(*Path);
	if (Size < 0)
	{
		Result.Report.Error("load.missing", holo::Format("'%s' does not exist.", TCHAR_TO_UTF8(*Path)));
		return Result;
	}
	if (Size > MaxFileBytes)
	{
		Result.Report.Error("load.too_large", "The project file is larger than 64 MB. Large arrays belong in sidecar files.");
		return Result;
	}
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		Result.Report.Error("load.read", holo::Format("Could not read '%s'.", TCHAR_TO_UTF8(*Path)));
		return Result;
	}
	return FromJsonString(Json, OutProject, Catalog);
}
