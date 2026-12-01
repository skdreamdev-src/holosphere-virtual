#pragma once

#include "CoreMinimal.h"
#include "HoloResults.h"
#include "Science/HoloDiagnostics.h"
#include "Science/HoloSolverContract.h"

class FHoloProjectService;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnHoloRunStarted, const FHoloRunRequest&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnHoloRunFinished, TSharedPtr<const FHoloRunResult>);

/**
 * UHoloExperimentSubsystem's service (SYSTEM_ARCHITECTURE): validate, queue, execute and record experiments.
 * Runs on a UE::Tasks worker with a cancellation token (ADR-007); the design snapshot is copied before launch, so
 * edits during a run never affect it. Results are published on the game thread as immutable snapshots and the
 * experiment record is appended to the project (including failed and cancelled runs).
 */
class HOLOSERVICES_API FHoloExperimentService : public TSharedFromThis<FHoloExperimentService>
{
public:
	explicit FHoloExperimentService(TSharedRef<FHoloProjectService> InProject);
	~FHoloExperimentService();

	/** Shared run settings edited by the desktop Simulation panel and the lab stations. */
	FHoloRunRequest& EditRequest() { return Request; }
	const FHoloRunRequest& GetRequest() const { return Request; }

	holo::ValidationReport Preflight(const FHoloRunRequest& InRequest) const;

	/** Starts an asynchronous run. Returns false (with the reasons) if preflight fails or a run is active. */
	bool Start(const FHoloRunRequest& InRequest, holo::ValidationReport& OutReport);
	/** Runs on the calling thread (tests, headless tools). Records the result like Start(). */
	TSharedPtr<const FHoloRunResult> RunBlocking(const FHoloRunRequest& InRequest, holo::ValidationReport& OutReport);
	void Cancel();

	bool IsRunning() const { return bRunning; }
	double GetProgress() const;
	FString GetStage() const;
	/** Blocks until the active run (if any) has finished and been published (used at shutdown and in tests). */
	void WaitForCompletion();

	TSharedPtr<const FHoloRunResult> GetLatest() const { return Results.Num() > 0 ? Results.Last() : nullptr; }
	TSharedPtr<const FHoloRunResult> FindResult(const FGuid& RunId) const;
	/** Latest result of a kind (e.g. the newest CGH result for the studio). */
	TSharedPtr<const FHoloRunResult> GetLatestOfKind(EHoloRunKind Kind) const;
	const TArray<TSharedPtr<const FHoloRunResult>>& GetSessionResults() const { return Results; }

	/** Currently displayed result (selected in the history panel; defaults to the newest). Shared by desktop and lab. */
	void SetActiveResult(const FGuid& RunId);
	TSharedPtr<const FHoloRunResult> GetActiveResult() const;

	FOnHoloRunStarted OnStarted;
	FOnHoloRunFinished OnFinished;
	DECLARE_MULTICAST_DELEGATE(FOnActiveResultChanged);
	FOnActiveResultChanged OnActiveResultChanged;

	/** Maximum results kept in memory for this session (records stay in the project). */
	int32 MaxSessionResults = 32;

private:
	void Publish(TSharedRef<FHoloRunResult> Result);

	TSharedRef<FHoloProjectService> Project;
	FHoloRunRequest Request;
	TArray<TSharedPtr<const FHoloRunResult>> Results;
	FGuid ActiveResultId;

	TSharedPtr<holo::CancellationToken, ESPMode::ThreadSafe> Token;
	TAtomic<bool> bRunning{ false };
	TAtomic<int32> ProgressPermille{ 0 };
	mutable FCriticalSection StageLock;
	FString Stage;
	FEvent* DoneEvent = nullptr;
};
