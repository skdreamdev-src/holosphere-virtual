#pragma once

#include "CoreMinimal.h"
#include "HoloExperimentRunner.h"

/** Internal: one implementation per run kind (HoloRun*.cpp). */
namespace HoloRun
{
	struct FContext
	{
		const FHoloProject& Snapshot;
		const FHoloRunRequest& Request;
		const holo::CancellationToken* Cancel;
		const FHoloProgressFn& Progress;
		FHoloRunResult& Result;
		holo::ValidationReport& Report;

		bool IsCancelled() const { return Cancel && Cancel->IsCancelled(); }
		void SetProgress(double F, const TCHAR* Stage) const { if (Progress) { Progress(F, Stage); } }
		void AddMetric(const FString& Name, double Value, const FString& Unit, const FString& Note = FString(), bool bDefined = true) const;
		void AddMetric(const holo::Metric& M) const;
	};

	/** Solver id/version/assumptions filled in by each kind. */
	void PreflightRay(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out);
	void PreflightWave(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out);
	void PreflightCgh(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out);
	void PreflightResearch(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out);

	void ExecuteRay(FContext& C);
	void ExecuteWave(FContext& C);
	void ExecuteCgh(FContext& C);
	void ExecuteFocalStack(FContext& C);
	void ExecuteLightField(FContext& C);
	void ExecuteMultiPlaneCgh(FContext& C);

	/** Hash of the primary output data (all image values and ray segments, little-endian doubles). */
	FString HashOutputs(const FHoloRunResult& Result);
}
