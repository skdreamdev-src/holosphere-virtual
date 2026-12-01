#pragma once

#include "CoreMinimal.h"
#include "HoloProjectModel.h"

/**
 * Plain-data simulation products shared by the runner (HoloExperiments), services, visualisation and UI.
 * A published FHoloRunResult is immutable (ADR-007): consumers hold TSharedPtr<const FHoloRunResult>.
 */

/**
 * Scalar image derived from a solver result (intensity, amplitude, phase, hit map, phase map, reconstruction).
 * Pixel (0,0) is the most negative x and y of the grid. Displays flip rows so +y is up, as seen by an observer
 * looking along the beam (+X) with +x to the right.
 */
struct HOLOCORE_API FHoloImageProduct
{
	FString Title;          // e.g. "Intensity at Screen"
	FString Quantity;       // intensity | amplitude | phase | hit_power | phase_map | reconstruction
	FString ValueUnit;      // "a.u.", "rad", "W"
	int32 Width = 0;
	int32 Height = 0;
	double PitchXM = 0.0;
	double PitchYM = 0.0;
	TArray<double> Values;  // row-major, Width * Height
	bool bIsPhase = false;  // forces the cyclic map and a fixed (-pi, pi] range

	bool IsValid() const { return Width > 0 && Height > 0 && Values.Num() == Width * Height; }
	double ExtentXM() const { return Width * PitchXM; }
	double ExtentYM() const { return Height * PitchYM; }
};

/** Display copy of one traced ray segment (solver frame, metres). */
struct HOLOCORE_API FHoloRaySegmentView
{
	FVector3d StartM = FVector3d::ZeroVector;
	FVector3d EndM = FVector3d::ZeroVector;
	double RelativePower = 1.0; // power / max segment power, in [0, 1]
	uint32 RayId = 0;
};

/** One line in a plot. Reference series (analytical) are drawn dashed so they are distinguishable without colour. */
struct HOLOCORE_API FHoloPlotSeries
{
	FString Name;
	FString XLabel;
	FString XUnit;
	FString YLabel;
	FString YUnit;
	TArray<double> X;
	TArray<double> Y;
	bool bReference = false;
	bool bLogY = false;
};

enum class EHoloRunKind : uint8
{
	RayTrace,
	WavePropagation,
	CghGeneration,
	FocalStack,
	LightField,
	MultiPlaneCgh
};

HOLOCORE_API const TCHAR* LexToString(EHoloRunKind Kind);

/** Everything a run needs besides the design snapshot. Echoed into the experiment record's settings JSON. */
struct HOLOCORE_API FHoloRunRequest
{
	EHoloRunKind Kind = EHoloRunKind::WavePropagation;
	FString Name;
	FString TemplateId;

	// Wave optics
	FString WaveMethod = TEXT("auto");     // auto | angular_spectrum | band_limited_angular_spectrum | fresnel_transfer_function | fresnel_impulse_response | fresnel_single_fft | fraunhofer
	int32 GridN = 512;
	double PitchM = 8e-6;
	int32 PaddingFactor = 1;
	FString EvanescentPolicy = TEXT("drop");
	FString ComputeBackend = TEXT("cpu");          // cpu (float64 reference) | gpu_float32 (angular spectrum only)

	// Ray tracing
	int32 MaxInteractionsPerRay = 64;
	int32 MaxTotalRays = 200000;

	// CGH (studio)
	FString CghTarget = TEXT("wild_world");   // pictures: wild_world | t_rex | savanna; patterns: holo_letters | point_grid | ring | checker
	FString CghGeometry = TEXT("fourier");    // fourier | fresnel
	FString CghAlgorithm = TEXT("gerchberg_saxton"); // direct | gerchberg_saxton
	int32 CghIterations = 30;
	int32 CghPhaseLevels = 256;
	double CghDistanceM = 0.2;
	double CghFocalLengthM = 0.2;

	// Research demos (focal stack / light field / multi-plane)
	int32 StackPlanes = 21;
	double StackStartM = 0.05;
	double StackEndM = 0.15;

	int64 Seed = 1;

	/** Parameter sweep: "<component label or type_id>/<parameter>" or "position_x_m"; empty = single run. */
	FString SweepParameter;
	TArray<double> SweepValues;
};

/** Immutable result snapshot of one run (ADR-007). */
struct HOLOCORE_API FHoloRunResult
{
	FGuid RunId;
	EHoloRunKind Kind = EHoloRunKind::WavePropagation;
	FHoloExperimentRecord Record;           // what is appended to the project (sweeps: the summary record)
	TArray<FHoloExperimentRecord> ChildRecords; // sweeps: one record per sweep point (same SweepId)
	TArray<FHoloImageProduct> Images;
	TArray<FHoloRaySegmentView> Rays;
	TArray<FHoloPlotSeries> Plots;
	TArray<FString> Assumptions;
	TArray<FString> Limitations;
	FString ScopeLabel;                     // non-empty for research demonstrations
	FString Disclaimer;                     // e.g. CGH: numerical quality does not prove physical correctness

	const FHoloImageProduct* FindImage(const FString& Quantity) const
	{
		return Images.FindByPredicate([&Quantity](const FHoloImageProduct& I) { return I.Quantity == Quantity; });
	}
	const FHoloMetricRecord* FindMetric(const FString& Name) const
	{
		return Record.Metrics.FindByPredicate([&Name](const FHoloMetricRecord& M) { return M.Name == Name; });
	}
};
