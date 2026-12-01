#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HoloImageProduct.h"

#include "HoloRayOverlayActor.generated.h"

class ULineBatchComponent;

/**
 * Draws traced rays in the laboratory. Scientific mode: thin lines coloured by relative power with the selected
 * colour map. Cinematic mode: thicker cyan beams with an optional slow pulse (disabled by reduced motion). Both modes
 * read the same segment list; neither changes it.
 */
UCLASS()
class HOLOVISUALIZATION_API AHoloRayOverlayActor : public AActor
{
	GENERATED_BODY()

public:
	AHoloRayOverlayActor();

	/** WorldOffsetUE: lab-space location of the optical bench origin (solver origin). */
	void ShowRays(const TArray<FHoloRaySegmentView>& Segments, EHoloPresentation Mode, holo::viz::EColormap Map, bool bReducedMotion, const FVector& WorldOffsetUE);
	void ClearRays();
	int32 GetNumDrawnSegments() const { return DrawnSegments; }

	virtual void Tick(float DeltaSeconds) override;

private:
	void Redraw(float PulsePhase);

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> Lines;

	TArray<FHoloRaySegmentView> Cached;
	EHoloPresentation CachedMode = EHoloPresentation::Scientific;
	holo::viz::EColormap CachedMap = holo::viz::EColormap::Viridis;
	bool bAnimate = false;
	FVector Offset = FVector::ZeroVector;
	float Time = 0.0f;
	int32 DrawnSegments = 0;
};
