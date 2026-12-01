#include "HoloExperimentRunner.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HoloComponentCatalog.h"
#include "HoloLayout.h"
#include "HoloProjectSerializer.h"
#include "HoloRunKinds.h"
#include "HoloVersion.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Science/HoloScienceTypes.h"
#include "Science/HoloSha256.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include <cmath>

namespace HoloRunnerDetail
{
	static void AppendDoubles(holo::Sha256& H, const TArray<double>& V)
	{
		H.Update(V.GetData(), static_cast<size_t>(V.Num()) * sizeof(double));
	}

	static bool ApplySweepValue(FHoloProject& P, FHoloRunRequest& R, const FString& Parameter, double Value, holo::ValidationReport& Report)
	{
		FString Target, Name;
		if (!Parameter.Split(TEXT("/"), &Target, &Name))
		{
			Report.Error("sweep.parameter", holo::Format("Sweep parameter '%s' must look like '<component type or label>/<parameter>'.", TCHAR_TO_UTF8(*Parameter)));
			return false;
		}
		if (Target == TEXT("cgh") || Target == TEXT("wave") || Target == TEXT("research"))
		{
			if (Name == TEXT("iterations")) { R.CghIterations = static_cast<int32>(Value); }
			else if (Name == TEXT("phase_levels")) { R.CghPhaseLevels = static_cast<int32>(Value); }
			else if (Name == TEXT("distance_m")) { R.CghDistanceM = Value; }
			else if (Name == TEXT("focal_length_m")) { R.CghFocalLengthM = Value; }
			else if (Name == TEXT("grid_n")) { R.GridN = static_cast<int32>(Value); }
			else if (Name == TEXT("pitch_m")) { R.PitchM = Value; }
			else if (Name == TEXT("padding_factor")) { R.PaddingFactor = static_cast<int32>(Value); }
			else if (Name == TEXT("seed")) { R.Seed = static_cast<int64>(Value); }
			else
			{
				Report.Error("sweep.parameter", holo::Format("Unknown run setting '%s'.", TCHAR_TO_UTF8(*Name)));
				return false;
			}
			return true;
		}
		FHoloComponent* C = P.Components.FindByPredicate([&Target](const FHoloComponent& X) { return X.TypeId == Target || X.Label == Target; });
		if (!C)
		{
			Report.Error("sweep.component", holo::Format("No component matches '%s' (use its type id or label).", TCHAR_TO_UTF8(*Target)));
			return false;
		}
		if (Name == TEXT("position_x_m")) { C->Transform.PositionM.X = Value; return true; }
		if (Name == TEXT("position_y_m")) { C->Transform.PositionM.Y = Value; return true; }
		if (Name == TEXT("position_z_m")) { C->Transform.PositionM.Z = Value; return true; }
		const FHoloComponentType* T = FHoloComponentCatalog::Get().Find(C->TypeId);
		const FHoloParamDef* Def = T ? T->FindParam(Name) : nullptr;
		if (!Def)
		{
			Report.Error("sweep.parameter", holo::Format("'%s' has no parameter '%s'.", TCHAR_TO_UTF8(*C->Label), TCHAR_TO_UTF8(*Name)));
			return false;
		}
		C->Parameters.Add(Name, Def->Type == EHoloParamType::Integer ? FHoloParamValue::MakeInteger(static_cast<int64>(Value)) : FHoloParamValue::MakeNumber(Value));
		holo::ValidationReport V;
		FHoloComponentCatalog::Get().ValidateComponent(*C, V);
		Report.Append(V);
		return V.Ok();
	}

	static void FinishRecord(FHoloRunResult& Result, const FHoloProject& Snapshot, const FHoloRunRequest& Request, const holo::ValidationReport& Report,
		const FDateTime& Started, double Seconds, bool bCancelled)
	{
		FHoloExperimentRecord& E = Result.Record;
		E.Id = Result.RunId;
		E.Name = Request.Name.IsEmpty() ? FString::Printf(TEXT("%s %s"), LexToString(Request.Kind), *Started.ToString(TEXT("%Y-%m-%d %H:%M:%S"))) : Request.Name;
		E.TemplateId = Request.TemplateId;
		E.Precision = Request.ComputeBackend == TEXT("gpu_float32") && Request.Kind == EHoloRunKind::WavePropagation ? TEXT("float32_gpu (CPU-validated)") : TEXT("float64_cpu_reference");
		E.Seed = Request.Seed;
		E.SettingsJson = FHoloExperimentRunner::RequestToJson(Request);
		E.InputSnapshotJson = FHoloProjectSerializer::CanonicalJson(FHoloProjectSerializer::DesignToJson(Snapshot));
		E.InputHash = FHoloProjectSerializer::Sha256Hex(E.InputSnapshotJson + TEXT("\n") + E.SettingsJson);
		E.OutputHash = HoloRun::HashOutputs(Result);
		E.Environment = FHoloExperimentRunner::DescribeEnvironment();
		E.StartedUtc = Started;
		E.CompletedUtc = FDateTime::UtcNow();
		E.DurationSeconds = Seconds;
		E.Diagnostics = HoloToDiagnosticRecords(Report);
		if (bCancelled)
		{
			E.Status = TEXT("cancelled");
			E.ValidationState = TEXT("unvalidated");
		}
		else if (Report.HasErrors())
		{
			E.Status = TEXT("failed");
			E.ValidationState = TEXT("failed");
		}
		else
		{
			E.Status = TEXT("completed");
			if (E.ValidationState.IsEmpty()) { E.ValidationState = TEXT("unvalidated"); }
		}
	}

	static TSharedRef<FHoloRunResult> ExecuteSingle(const FHoloProject& Snapshot, const FHoloRunRequest& Request, const holo::CancellationToken* Cancel, const FHoloProgressFn& Progress)
	{
		TSharedRef<FHoloRunResult> Result = MakeShared<FHoloRunResult>();
		Result->RunId = FGuid::NewGuid();
		Result->Kind = Request.Kind;
		const FDateTime Started = FDateTime::UtcNow();
		const double T0 = FPlatformTime::Seconds();
		holo::ValidationReport Report = FHoloExperimentRunner::Preflight(Snapshot, Request);
		if (!Report.HasErrors())
		{
			HoloRun::FContext Ctx{ Snapshot, Request, Cancel, Progress, *Result, Report };
			switch (Request.Kind)
			{
			case EHoloRunKind::RayTrace: HoloRun::ExecuteRay(Ctx); break;
			case EHoloRunKind::WavePropagation: HoloRun::ExecuteWave(Ctx); break;
			case EHoloRunKind::CghGeneration: HoloRun::ExecuteCgh(Ctx); break;
			case EHoloRunKind::FocalStack: HoloRun::ExecuteFocalStack(Ctx); break;
			case EHoloRunKind::LightField: HoloRun::ExecuteLightField(Ctx); break;
			case EHoloRunKind::MultiPlaneCgh: HoloRun::ExecuteMultiPlaneCgh(Ctx); break;
			}
		}
		const bool bCancelled = Cancel && Cancel->IsCancelled();
		FinishRecord(*Result, Snapshot, Request, Report, Started, FPlatformTime::Seconds() - T0, bCancelled);
		if (Progress) { Progress(1.0, bCancelled ? TEXT("cancelled") : TEXT("done")); }
		return Result;
	}
}

void HoloRun::FContext::AddMetric(const FString& Name, double Value, const FString& Unit, const FString& Note, bool bDefined) const
{
	FHoloMetricRecord M;
	M.Name = Name;
	M.Value = Value;
	M.bDefined = bDefined && std::isfinite(Value);
	M.Unit = Unit;
	M.Note = Note;
	Result.Record.Metrics.Add(M);
}

void HoloRun::FContext::AddMetric(const holo::Metric& M) const
{
	AddMetric(HoloToFString(M.Name), M.Value, HoloToFString(M.Unit), HoloToFString(M.Note), M.bDefined);
}

FString HoloRun::HashOutputs(const FHoloRunResult& Result)
{
	holo::Sha256 H;
	for (const FHoloImageProduct& I : Result.Images)
	{
		HoloRunnerDetail::AppendDoubles(H, I.Values);
	}
	for (const FHoloRaySegmentView& S : Result.Rays)
	{
		const double V[7] = { S.StartM.X, S.StartM.Y, S.StartM.Z, S.EndM.X, S.EndM.Y, S.EndM.Z, S.RelativePower };
		H.Update(V, sizeof(V));
	}
	for (const FHoloMetricRecord& M : Result.Record.Metrics)
	{
		H.Update(&M.Value, sizeof(double));
	}
	return HoloToFString(holo::Sha256::ToHex(H.Finish()));
}

holo::ValidationReport FHoloExperimentRunner::Preflight(const FHoloProject& Snapshot, const FHoloRunRequest& Request)
{
	holo::ValidationReport R;
	if (Request.Seed < 0)
	{
		R.Error("run.seed", "The random seed must be zero or positive.");
	}
	if (!Request.SweepParameter.IsEmpty())
	{
		if (Request.SweepValues.Num() == 0 || Request.SweepValues.Num() > 200)
		{
			R.Error("sweep.values", "A sweep needs between 1 and 200 values.");
		}
		for (const double V : Request.SweepValues)
		{
			if (!std::isfinite(V)) { R.Error("sweep.values", "Sweep values must be finite."); break; }
		}
	}
	switch (Request.Kind)
	{
	case EHoloRunKind::RayTrace: HoloRun::PreflightRay(Snapshot, Request, R); break;
	case EHoloRunKind::WavePropagation: HoloRun::PreflightWave(Snapshot, Request, R); break;
	case EHoloRunKind::CghGeneration: HoloRun::PreflightCgh(Snapshot, Request, R); break;
	default: HoloRun::PreflightResearch(Snapshot, Request, R); break;
	}
	return R;
}

TSharedRef<FHoloRunResult> FHoloExperimentRunner::Execute(const FHoloProject& Snapshot, const FHoloRunRequest& Request, const holo::CancellationToken* Cancel, const FHoloProgressFn& Progress)
{
	using namespace HoloRunnerDetail;
	if (Request.SweepParameter.IsEmpty())
	{
		return ExecuteSingle(Snapshot, Request, Cancel, Progress);
	}

	// Parameter sweep: one complete record per point, plus a summary result with metric-vs-parameter curves.
	TSharedRef<FHoloRunResult> Summary = MakeShared<FHoloRunResult>();
	Summary->RunId = FGuid::NewGuid();
	Summary->Kind = Request.Kind;
	const FString SweepId = Summary->RunId.ToString(EGuidFormats::DigitsWithHyphensLower);
	const FDateTime Started = FDateTime::UtcNow();
	const double T0 = FPlatformTime::Seconds();
	holo::ValidationReport SummaryReport;
	TMap<FString, FHoloPlotSeries> Curves;
	TSharedPtr<FHoloRunResult> Last;
	const int32 N = Request.SweepValues.Num();
	for (int32 I = 0; I < N; ++I)
	{
		if (Cancel && Cancel->IsCancelled()) { break; }
		FHoloProject P = Snapshot;
		FHoloRunRequest R = Request;
		R.SweepParameter.Reset();
		R.SweepValues.Reset();
		const double Value = Request.SweepValues[I];
		holo::ValidationReport ApplyReport;
		if (!ApplySweepValue(P, R, Request.SweepParameter, Value, ApplyReport))
		{
			SummaryReport.Append(ApplyReport);
			break;
		}
		R.Name = FString::Printf(TEXT("%s [%s = %.6g]"), Request.Name.IsEmpty() ? LexToString(Request.Kind) : *Request.Name, *Request.SweepParameter, Value);
		const FHoloProgressFn PointProgress = [&Progress, I, N](double F, const FString& Stage)
		{
			if (Progress) { Progress((I + F) / N, FString::Printf(TEXT("sweep %d/%d: %s"), I + 1, N, *Stage)); }
		};
		TSharedRef<FHoloRunResult> Point = ExecuteSingle(P, R, Cancel, PointProgress);
		Point->Record.SweepId = SweepId;
		Summary->ChildRecords.Add(Point->Record);
		for (const FHoloMetricRecord& M : Point->Record.Metrics)
		{
			if (!M.bDefined) { continue; }
			FHoloPlotSeries& S = Curves.FindOrAdd(M.Name);
			S.Name = M.Name;
			S.XLabel = Request.SweepParameter;
			S.YLabel = M.Name;
			S.YUnit = M.Unit;
			S.X.Add(Value);
			S.Y.Add(M.Value);
		}
		if (Point->Record.Status != TEXT("completed"))
		{
			SummaryReport.Warn("sweep.point_failed", holo::Format("Sweep point %d (%.6g) %s; the sweep stopped.", I + 1, Value, TCHAR_TO_UTF8(*Point->Record.Status)));
			Last = Point;
			break;
		}
		Last = Point;
	}
	if (Last.IsValid())
	{
		Summary->Images = Last->Images;
		Summary->Rays = Last->Rays;
		Summary->Plots = Last->Plots;
		Summary->Assumptions = Last->Assumptions;
		Summary->Limitations = Last->Limitations;
		Summary->ScopeLabel = Last->ScopeLabel;
		Summary->Disclaimer = Last->Disclaimer;
		Summary->Record.SolverId = Last->Record.SolverId;
		Summary->Record.SolverVersion = Last->Record.SolverVersion;
	}
	for (TPair<FString, FHoloPlotSeries>& KV : Curves)
	{
		if (KV.Value.X.Num() >= 2) { Summary->Plots.Insert(KV.Value, 0); }
	}
	FHoloRunRequest SummaryRequest = Request;
	if (SummaryRequest.Name.IsEmpty()) { SummaryRequest.Name = FString::Printf(TEXT("Sweep of %s"), *Request.SweepParameter); }
	FinishRecord(*Summary, Snapshot, SummaryRequest, SummaryReport, Started, FPlatformTime::Seconds() - T0, Cancel && Cancel->IsCancelled());
	Summary->Record.SweepId = SweepId;
	Summary->Record.Notes = FString::Printf(TEXT("Sweep summary: %d of %d points completed. Per-point records share sweep_id %s."), Summary->ChildRecords.Num(), N, *SweepId);
	int32 Within = 0, Outside = 0;
	for (const FHoloExperimentRecord& C : Summary->ChildRecords)
	{
		Within += C.ValidationState == TEXT("within_tolerance") ? 1 : 0;
		Outside += (C.ValidationState == TEXT("outside_tolerance") || C.ValidationState == TEXT("failed")) ? 1 : 0;
	}
	if (Summary->Record.Status == TEXT("completed"))
	{
		Summary->Record.ValidationState = Outside > 0 ? TEXT("outside_tolerance") : (Within == Summary->ChildRecords.Num() && Within > 0 ? TEXT("within_tolerance") : TEXT("unvalidated"));
	}
	return Summary;
}

FString FHoloExperimentRunner::ResolveWaveMethod(const FHoloProject& Snapshot, const FHoloRunRequest& Request, holo::ValidationReport& Report)
{
	// Implemented with the wave solver integration (HoloRunWave.cpp); declared here for the UI.
	extern FString HoloResolveWaveMethodImpl(const FHoloProject&, const FHoloRunRequest&, holo::ValidationReport&);
	return HoloResolveWaveMethodImpl(Snapshot, Request, Report);
}

FString FHoloExperimentRunner::RequestToJson(const FHoloRunRequest& R)
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("kind"), LexToString(R.Kind));
	O->SetStringField(TEXT("template_id"), R.TemplateId);
	O->SetStringField(TEXT("wave_method"), R.WaveMethod);
	O->SetNumberField(TEXT("grid_n"), R.GridN);
	O->SetNumberField(TEXT("pitch_m"), R.PitchM);
	O->SetNumberField(TEXT("padding_factor"), R.PaddingFactor);
	O->SetStringField(TEXT("evanescent_policy"), R.EvanescentPolicy);
	O->SetStringField(TEXT("compute_backend"), R.ComputeBackend);
	O->SetNumberField(TEXT("max_interactions_per_ray"), R.MaxInteractionsPerRay);
	O->SetNumberField(TEXT("max_total_rays"), R.MaxTotalRays);
	O->SetStringField(TEXT("cgh_target"), R.CghTarget);
	O->SetStringField(TEXT("cgh_geometry"), R.CghGeometry);
	O->SetStringField(TEXT("cgh_algorithm"), R.CghAlgorithm);
	O->SetNumberField(TEXT("cgh_iterations"), R.CghIterations);
	O->SetNumberField(TEXT("cgh_phase_levels"), R.CghPhaseLevels);
	O->SetNumberField(TEXT("cgh_distance_m"), R.CghDistanceM);
	O->SetNumberField(TEXT("cgh_focal_length_m"), R.CghFocalLengthM);
	O->SetNumberField(TEXT("stack_planes"), R.StackPlanes);
	O->SetNumberField(TEXT("stack_start_m"), R.StackStartM);
	O->SetNumberField(TEXT("stack_end_m"), R.StackEndM);
	O->SetNumberField(TEXT("seed"), static_cast<double>(R.Seed));
	O->SetStringField(TEXT("sweep_parameter"), R.SweepParameter);
	TArray<TSharedPtr<FJsonValue>> Vals;
	for (const double V : R.SweepValues) { Vals.Add(MakeShared<FJsonValueNumber>(V)); }
	O->SetArrayField(TEXT("sweep_values"), Vals);
	return FHoloProjectSerializer::CanonicalJson(O);
}

FString FHoloExperimentRunner::DescribeEnvironment()
{
	return FString::Printf(TEXT("HOLOSPHERE VIRTUAL %s; science %s; Unreal Engine %s; %s; CPU %s; build %s; fp precise; float64 CPU reference"),
		HoloVersion::Application, UTF8_TO_TCHAR(holo::kScienceVersion), *FEngineVersion::Current().ToString(EVersionComponent::Patch),
		*FPlatformMisc::GetOSVersion(), *FPlatformMisc::GetCPUBrand().TrimStartAndEnd(), LexToString(FApp::GetBuildConfiguration()));
}

FHoloRunComparison FHoloRunComparison::Compare(const FHoloExperimentRecord& A, const FHoloExperimentRecord& B)
{
	FHoloRunComparison Out;
	Out.bSameInputs = !A.InputHash.IsEmpty() && A.InputSnapshotJson == B.InputSnapshotJson;
	Out.bSameSettings = A.SettingsJson == B.SettingsJson;
	TArray<FString> Names;
	for (const FHoloMetricRecord& M : A.Metrics) { Names.AddUnique(M.Name); }
	for (const FHoloMetricRecord& M : B.Metrics) { Names.AddUnique(M.Name); }
	for (const FString& Name : Names)
	{
		FRow Row;
		Row.Metric = Name;
		const FHoloMetricRecord* Ma = A.Metrics.FindByPredicate([&Name](const FHoloMetricRecord& M) { return M.Name == Name; });
		const FHoloMetricRecord* Mb = B.Metrics.FindByPredicate([&Name](const FHoloMetricRecord& M) { return M.Name == Name; });
		Row.Unit = Ma ? Ma->Unit : (Mb ? Mb->Unit : FString());
		Row.bDefinedA = Ma && Ma->bDefined;
		Row.bDefinedB = Mb && Mb->bDefined;
		Row.A = Row.bDefinedA ? Ma->Value : 0.0;
		Row.B = Row.bDefinedB ? Mb->Value : 0.0;
		if (Row.bDefinedA && Row.bDefinedB)
		{
			Row.AbsoluteDifference = std::fabs(Row.B - Row.A);
			Row.RelativeDifference = Row.A != 0.0 ? Row.AbsoluteDifference / std::fabs(Row.A) : std::nan("");
		}
		else
		{
			Row.AbsoluteDifference = Row.RelativeDifference = std::nan("");
		}
		Out.Rows.Add(Row);
	}
	Out.Summary = FString::Printf(TEXT("%s vs %s: %d metrics; inputs %s; settings %s."), *A.Name, *B.Name, Out.Rows.Num(),
		Out.bSameInputs ? TEXT("identical") : TEXT("differ"), Out.bSameSettings ? TEXT("identical") : TEXT("differ"));
	return Out;
}

FString FHoloReportExporter::ToMarkdown(const FHoloProject& P, const TArray<FHoloExperimentRecord>& Records)
{
	FString S = FString::Printf(TEXT("# Experiment report: %s\n\n"), *P.Name);
	S += FString::Printf(TEXT("- Project ID: `%s`\n- Exported: %s UTC\n- Application: HOLOSPHERE VIRTUAL %s (schema %s)\n- Units: SI. Coordinates: %s\n\n"),
		*P.ProjectId.ToString(EGuidFormats::DigitsWithHyphensLower), *FDateTime::UtcNow().ToIso8601(), HoloVersion::Application, HoloVersion::ProjectSchema, HoloVersion::CoordinateConvention);
	S += TEXT("> Simulation results are produced by the documented scalar/geometric models and their stated assumptions. They are not measurements of a physical device.\n\n");
	S += TEXT("## Runs\n\n| Name | Solver | Status | Validation | Started (UTC) | Duration (s) | Seed |\n|---|---|---|---|---|---|---|\n");
	for (const FHoloExperimentRecord& E : Records)
	{
		S += FString::Printf(TEXT("| %s | %s %s | %s | %s | %s | %.3f | %lld |\n"), *E.Name, *E.SolverId, *E.SolverVersion, *E.Status, *E.ValidationState,
			*E.StartedUtc.ToIso8601(), E.DurationSeconds, E.Seed);
	}
	for (const FHoloExperimentRecord& E : Records)
	{
		S += FString::Printf(TEXT("\n## %s\n\n- Run ID: `%s`\n- Solver: %s %s, precision %s\n- Input hash: `%s`\n- Output hash: `%s`\n- Environment: %s\n"),
			*E.Name, *E.Id.ToString(EGuidFormats::DigitsWithHyphensLower), *E.SolverId, *E.SolverVersion, *E.Precision, *E.InputHash, *E.OutputHash, *E.Environment);
		if (!E.SweepId.IsEmpty()) { S += FString::Printf(TEXT("- Sweep: `%s`\n"), *E.SweepId); }
		S += FString::Printf(TEXT("- Settings: `%s`\n\n"), *E.SettingsJson);
		if (E.Metrics.Num() > 0)
		{
			S += TEXT("| Metric | Value | Unit | Note |\n|---|---|---|---|\n");
			for (const FHoloMetricRecord& M : E.Metrics)
			{
				S += FString::Printf(TEXT("| %s | %s | %s | %s |\n"), *M.Name, M.bDefined ? *FString::Printf(TEXT("%.9g"), M.Value) : TEXT("undefined"), *M.Unit, *M.Note);
			}
		}
		if (E.Diagnostics.Num() > 0)
		{
			S += TEXT("\nDiagnostics:\n\n");
			for (const FHoloDiagnosticRecord& D : E.Diagnostics) { S += FString::Printf(TEXT("- **%s** `%s`: %s\n"), *D.Severity, *D.Code, *D.Message); }
		}
		if (!E.Notes.IsEmpty()) { S += FString::Printf(TEXT("\n%s\n"), *E.Notes); }
	}
	return S;
}

FString FHoloReportExporter::MetricsToCsv(const TArray<FHoloExperimentRecord>& Records)
{
	auto Quote = [](const FString& V) { return TEXT("\"") + V.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\""); };
	FString S = TEXT("run_id,run_name,solver_id,solver_version,status,validation_state,sweep_id,metric,value,defined,unit,note\n");
	for (const FHoloExperimentRecord& E : Records)
	{
		for (const FHoloMetricRecord& M : E.Metrics)
		{
			S += FString::Printf(TEXT("%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n"), *E.Id.ToString(EGuidFormats::DigitsWithHyphensLower), *Quote(E.Name),
				*Quote(E.SolverId), *Quote(E.SolverVersion), *E.Status, *E.ValidationState, *E.SweepId, *Quote(M.Name),
				M.bDefined ? *FString::Printf(TEXT("%.17g"), M.Value) : TEXT(""), M.bDefined ? TEXT("true") : TEXT("false"), *Quote(M.Unit), *Quote(M.Note));
		}
	}
	return S;
}

FString FHoloReportExporter::ToJson(const TArray<FHoloExperimentRecord>& Records)
{
	TArray<TSharedPtr<FJsonValue>> Arr;
	for (const FHoloExperimentRecord& E : Records) { Arr.Add(MakeShared<FJsonValueObject>(FHoloProjectSerializer::ExperimentToJson(E))); }
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("schema_version"), HoloVersion::ProjectSchema);
	Root->SetArrayField(TEXT("experiments"), Arr);
	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Root, W);
	return Out;
}

bool FHoloReportExporter::ExportAll(const FHoloProject& Project, const TArray<FHoloExperimentRecord>& Records, const FString& Dir, holo::ValidationReport& Report)
{
	if (!IFileManager::Get().MakeDirectory(*Dir, true))
	{
		Report.Error("export.dir", holo::Format("Cannot create '%s'.", TCHAR_TO_UTF8(*Dir)));
		return false;
	}
	const bool bOk = FFileHelper::SaveStringToFile(ToMarkdown(Project, Records), *FPaths::Combine(Dir, TEXT("report.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& FFileHelper::SaveStringToFile(MetricsToCsv(Records), *FPaths::Combine(Dir, TEXT("metrics.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& FFileHelper::SaveStringToFile(ToJson(Records), *FPaths::Combine(Dir, TEXT("records.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (!bOk)
	{
		Report.Error("export.write", holo::Format("Could not write the report files into '%s'.", TCHAR_TO_UTF8(*Dir)));
	}
	return bOk;
}
