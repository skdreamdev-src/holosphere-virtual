#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HoloLabLayout.h"
#include "HoloUIContext.h"

#include "HoloLabDirector.generated.h"

class AHoloBenchComponentActor;
class AHoloChamberDisplayActor;
class AHoloRayOverlayActor;
class AHoloStationActor;
class UBoxComponent;

/**
 * Builds the laboratory from lab_layout.json and keeps it in sync with the shared services: bench actors mirror the
 * project's components (desktop/lab parity), the ray overlay shows the active ray-trace result, the chamber shows the
 * active result, and every station screen hosts a live HOLOSPHERE panel.
 */
UCLASS()
class HOLOLABORATORY_API AHoloLabDirector : public AActor
{
	GENERATED_BODY()

public:
	AHoloLabDirector();
	void Build(FHoloUIContextRef InContext);

	/** Solver frame (metres) -> laboratory world (cm), relative to the bench surface origin. */
	FVector BenchToWorld(const FVector3d& SolverPositionM) const;
	const FHoloLabLayout& GetLayout() const { return Layout; }
	const FHoloLabLayout::FStation* NearestStation(const FVector& WorldLocation, float MaxDistanceCm) const;
	AHoloStationActor* FindStationActor(EHoloStation Station) const;
	AHoloChamberDisplayActor* GetChamber() const { return Chamber; }

	/** For tests: number of bench actors and their component ids. */
	int32 GetNumBenchActors() const { return BenchActors.Num(); }
	const AHoloBenchComponentActor* FindBenchActor(const FGuid& Id) const;
	int32 GetNumDrawnRaySegments() const;

	void SyncBench();
	void SyncRays();

private:
	void BuildEnvironment();
	void AddMeshComponent(UStaticMesh* Mesh, const FTransform& T, UMaterialInterface* Material = nullptr);

	TSharedPtr<FHoloUIContext> Ctx;
	FHoloLabLayout Layout;

	UPROPERTY() TMap<FGuid, TObjectPtr<AHoloBenchComponentActor>> BenchActors;
	UPROPERTY() TObjectPtr<AHoloRayOverlayActor> Rays;
	UPROPERTY() TObjectPtr<AHoloChamberDisplayActor> Chamber;
	UPROPERTY() TArray<TObjectPtr<AHoloStationActor>> Stations;
	UPROPERTY() TArray<TObjectPtr<UActorComponent>> EnvironmentComponents;
};
