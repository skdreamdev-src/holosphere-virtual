#include "HoloRayOverlayActor.h"

#include "Components/LineBatchComponent.h"
#include "HoloCoordinates.h"

AHoloRayOverlayActor::AHoloRayOverlayActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.0f / 30.0f;
	Lines = CreateDefaultSubobject<ULineBatchComponent>(TEXT("Rays"));
	RootComponent = Lines;
}

void AHoloRayOverlayActor::ShowRays(const TArray<FHoloRaySegmentView>& Segments, EHoloPresentation Mode, holo::viz::EColormap Map, bool bReducedMotion, const FVector& WorldOffsetUE)
{
	Cached = Segments;
	CachedMode = Mode;
	CachedMap = Map;
	Offset = WorldOffsetUE;
	bAnimate = Mode == EHoloPresentation::Cinematic && !bReducedMotion;
	Redraw(0.0f);
}

void AHoloRayOverlayActor::ClearRays()
{
	Cached.Reset();
	Lines->Flush();
	DrawnSegments = 0;
}

void AHoloRayOverlayActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bAnimate && Cached.Num() > 0)
	{
		Time += DeltaSeconds;
		Redraw(0.5f + 0.5f * FMath::Sin(Time * 1.5f));
	}
}

void AHoloRayOverlayActor::Redraw(float PulsePhase)
{
	Lines->Flush();
	DrawnSegments = 0;
	const bool bCinematic = CachedMode == EHoloPresentation::Cinematic;
	for (const FHoloRaySegmentView& S : Cached)
	{
		const FVector A = Offset + FHoloCoordinates::SolverToUE(S.StartM);
		const FVector B = Offset + FHoloCoordinates::SolverToUE(S.EndM);
		const double P = FMath::Clamp(S.RelativePower, 0.0, 1.0);
		FLinearColor Color;
		float Thickness;
		if (bCinematic)
		{
			// Illustrative: VISUAL_DIRECTION cyan (#48D8E8) brightened by power and the pulse.
			const float Glow = 0.6f + 0.4f * static_cast<float>(P) * (bAnimate ? PulsePhase : 1.0f);
			Color = FLinearColor(FColor(0x48, 0xD8, 0xE8)) * (1.5f * Glow);
			Color.A = 1.0f;
			Thickness = 0.35f + 0.5f * static_cast<float>(P);
		}
		else
		{
			const holo::viz::Rgb8 C = holo::viz::Sample(CachedMap, 0.15 + 0.85 * P);
			Color = FLinearColor(FColor(C.R, C.G, C.B));
			Thickness = 0.08f;
		}
		Lines->DrawLine(A, B, Color, SDPG_World, Thickness, 0.0f);
		++DrawnSegments;
	}
}
