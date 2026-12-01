#include "HoloExperimentService.h"

#include "Async/Async.h"
#include "HAL/Event.h"
#include "HAL/PlatformProcess.h"
#include "HoloExperimentRunner.h"
#include "HoloProjectService.h"
#include "Tasks/Task.h"

FHoloExperimentService::FHoloExperimentService(TSharedRef<FHoloProjectService> InProject)
	: Project(InProject)
{
	DoneEvent = FPlatformProcess::GetSynchEventFromPool(/*bIsManualReset*/ true);
	DoneEvent->Trigger();
}

FHoloExperimentService::~FHoloExperimentService()
{
	Cancel();
	WaitForCompletion();
	FPlatformProcess::ReturnSynchEventToPool(DoneEvent);
	DoneEvent = nullptr;
}

holo::ValidationReport FHoloExperimentService::Preflight(const FHoloRunRequest& InRequest) const
{
	return FHoloExperimentRunner::Preflight(Project->GetProject(), InRequest);
}

double FHoloExperimentService::GetProgress() const
{
	return ProgressPermille.Load() / 1000.0;
}

FString FHoloExperimentService::GetStage() const
{
	FScopeLock Lock(&StageLock);
	return Stage;
}

bool FHoloExperimentService::Start(const FHoloRunRequest& InRequest, holo::ValidationReport& OutReport)
{
	check(IsInGameThread());
	if (bRunning)
	{
		OutReport.Error("run.busy", "A simulation is already running. Wait for it to finish or cancel it.");
		return false;
	}
	OutReport.Append(Preflight(InRequest));
	if (OutReport.HasErrors())
	{
		return false;
	}
	bRunning = true;
	ProgressPermille = 0;
	{
		FScopeLock Lock(&StageLock);
		Stage = TEXT("queued");
	}
	DoneEvent->Reset();
	Token = MakeShared<holo::CancellationToken, ESPMode::ThreadSafe>();
	OnStarted.Broadcast(InRequest);

	// Immutable inputs: copies captured by value (ADR-007).
	const FHoloProject Snapshot = Project->GetProject();
	const FHoloRunRequest Req = InRequest;
	TSharedPtr<holo::CancellationToken, ESPMode::ThreadSafe> LocalToken = Token;
	TWeakPtr<FHoloExperimentService> Weak = AsShared();
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Snapshot, Req, LocalToken, Weak]()
	{
		auto ProgressFn = [Weak](double Fraction, const FString& InStage)
		{
			if (TSharedPtr<FHoloExperimentService> Self = Weak.Pin())
			{
				Self->ProgressPermille = FMath::Clamp(static_cast<int32>(Fraction * 1000.0), 0, 1000);
				FScopeLock Lock(&Self->StageLock);
				Self->Stage = InStage;
			}
		};
		TSharedRef<FHoloRunResult> Result = FHoloExperimentRunner::Execute(Snapshot, Req, LocalToken.Get(), ProgressFn);
		AsyncTask(ENamedThreads::GameThread, [Weak, Result]()
		{
			if (TSharedPtr<FHoloExperimentService> Self = Weak.Pin())
			{
				Self->Publish(Result);
				Self->bRunning = false;
				Self->DoneEvent->Trigger();
			}
		});
	});
	return true;
}

TSharedPtr<const FHoloRunResult> FHoloExperimentService::RunBlocking(const FHoloRunRequest& InRequest, holo::ValidationReport& OutReport)
{
	if (bRunning)
	{
		OutReport.Error("run.busy", "A simulation is already running.");
		return nullptr;
	}
	OutReport.Append(Preflight(InRequest));
	if (OutReport.HasErrors())
	{
		return nullptr;
	}
	OnStarted.Broadcast(InRequest);
	holo::CancellationToken LocalToken;
	TSharedRef<FHoloRunResult> Result = FHoloExperimentRunner::Execute(Project->GetProject(), InRequest, &LocalToken, FHoloProgressFn());
	Publish(Result);
	return Result;
}

void FHoloExperimentService::Cancel()
{
	if (Token.IsValid())
	{
		Token->Cancel();
	}
}

void FHoloExperimentService::WaitForCompletion()
{
	if (!bRunning)
	{
		return;
	}
	if (IsInGameThread())
	{
		// The completion is published through the game-thread task queue: pump it while waiting.
		while (bRunning)
		{
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			FPlatformProcess::Sleep(0.005f);
		}
	}
	else
	{
		DoneEvent->Wait();
	}
}

void FHoloExperimentService::Publish(TSharedRef<FHoloRunResult> Result)
{
	for (const FHoloExperimentRecord& Child : Result->ChildRecords)
	{
		Project->AddExperimentRecord(Child);
	}
	Project->AddExperimentRecord(Result->Record);
	Results.Add(Result);
	if (Results.Num() > MaxSessionResults)
	{
		Results.RemoveAt(0);
	}
	ActiveResultId = Result->RunId;
	OnFinished.Broadcast(Result);
	OnActiveResultChanged.Broadcast();
}

TSharedPtr<const FHoloRunResult> FHoloExperimentService::FindResult(const FGuid& RunId) const
{
	for (const TSharedPtr<const FHoloRunResult>& R : Results)
	{
		if (R->RunId == RunId)
		{
			return R;
		}
	}
	return nullptr;
}

TSharedPtr<const FHoloRunResult> FHoloExperimentService::GetLatestOfKind(EHoloRunKind Kind) const
{
	for (int32 I = Results.Num() - 1; I >= 0; --I)
	{
		if (Results[I]->Kind == Kind)
		{
			return Results[I];
		}
	}
	return nullptr;
}

void FHoloExperimentService::SetActiveResult(const FGuid& RunId)
{
	if (ActiveResultId != RunId)
	{
		ActiveResultId = RunId;
		OnActiveResultChanged.Broadcast();
	}
}

TSharedPtr<const FHoloRunResult> FHoloExperimentService::GetActiveResult() const
{
	TSharedPtr<const FHoloRunResult> R = FindResult(ActiveResultId);
	return R.IsValid() ? R : GetLatest();
}
