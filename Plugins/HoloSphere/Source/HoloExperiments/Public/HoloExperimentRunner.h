#pragma once

#include "CoreMinimal.h"
#include "HoloProjectModel.h"
#include "HoloResults.h"
#include "Science/HoloDiagnostics.h"
#include "Science/HoloSolverContract.h"

/** Progress sink: fraction [0,1] and a short stage label. May be called from a worker thread. */
using FHoloProgressFn = TFunction<void(double Fraction, const FString& Stage)>;

/**
 * Runs one experiment (or a parameter sweep) on an immutable design snapshot with the CPU reference solvers.
 * Thread-safe: no shared mutable state; safe to call from a worker thread (ADR-007).
 */
class HOLOEXPERIMENTS_API FHoloExperimentRunner
{
public:
	/**
	 * Validates everything that can be checked before allocating: layout for the solver domain, solver inputs,
	 * sampling (warnings), resource limits. Errors block the run; warnings are recorded with the run.
	 */
	static holo::ValidationReport Preflight(const FHoloProject& Snapshot, const FHoloRunRequest& Request);

	/**
	 * Executes the request. Never returns null: failures and cancellation produce a result whose record status is
	 * "failed" / "cancelled" with diagnostics. The returned record is complete (hashes, settings, metrics,
	 * validation state, environment) and ready to append to the project.
	 */
	static TSharedRef<FHoloRunResult> Execute(const FHoloProject& Snapshot, const FHoloRunRequest& Request,
		const holo::CancellationToken* Cancel = nullptr, const FHoloProgressFn& Progress = FHoloProgressFn());

	/** Choose the wave method for "auto": the first valid method for the grid/distance (reported in the record). */
	static FString ResolveWaveMethod(const FHoloProject& Snapshot, const FHoloRunRequest& Request, holo::ValidationReport& Report);

	/** Canonical JSON of the request (settings echo stored in records). */
	static FString RequestToJson(const FHoloRunRequest& Request);

	/** Environment string recorded with every run. */
	static FString DescribeEnvironment();
};

/** Comparison of two experiment records (MASTER_PRODUCT_SPEC journey C: compare against a previous run). */
struct HOLOEXPERIMENTS_API FHoloRunComparison
{
	struct FRow
	{
		FString Metric;
		FString Unit;
		bool bDefinedA = false;
		bool bDefinedB = false;
		double A = 0.0;
		double B = 0.0;
		double AbsoluteDifference = 0.0;
		double RelativeDifference = 0.0; // |B - A| / |A|; undefined (NaN) when A == 0
	};
	TArray<FRow> Rows;
	bool bSameInputs = false;     // identical input hashes
	bool bSameSettings = false;   // identical settings JSON
	FString Summary;

	static FHoloRunComparison Compare(const FHoloExperimentRecord& A, const FHoloExperimentRecord& B);
};

/** Report export (Markdown for people, CSV for metrics, JSON for machines). */
class HOLOEXPERIMENTS_API FHoloReportExporter
{
public:
	static FString ToMarkdown(const FHoloProject& Project, const TArray<FHoloExperimentRecord>& Records);
	static FString MetricsToCsv(const TArray<FHoloExperimentRecord>& Records);
	static FString ToJson(const TArray<FHoloExperimentRecord>& Records);
	/** Writes report.md, metrics.csv and records.json into Dir. */
	static bool ExportAll(const FHoloProject& Project, const TArray<FHoloExperimentRecord>& Records, const FString& Dir, holo::ValidationReport& Report);
};
