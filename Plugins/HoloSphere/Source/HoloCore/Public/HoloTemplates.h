#pragma once

#include "CoreMinimal.h"
#include "HoloComponentCatalog.h"
#include "HoloProjectModel.h"
#include "Science/HoloDiagnostics.h"

/** One component of a template's default layout. */
struct HOLOCORE_API FHoloTemplateComponent
{
	FString TypeId;
	FString Label;
	FVector3d PositionM = FVector3d::ZeroVector;
	TMap<FString, double> Parameters;
};

/** Experiment template (Resources/Data/experiment_templates.json). */
struct HOLOCORE_API FHoloExperimentTemplate
{
	FString Id;
	FString Name;
	FString Goal;
	FString Solver;
	FString Validation;
	FString Reference;
	TArray<FString> RequiredComponents;
	TArray<FString> Measurements;
	TArray<FHoloTemplateComponent> Layout;
	int32 GridWidth = 0;
	int32 GridHeight = 0;
	double GridPitchM = 0.0;
	FString SweepParameter;     // "<type_id>/<param>" or "cgh/<setting>"
	TArray<double> SweepValues;
};

/** Simulation preset (Resources/Data/simulation_presets.json). */
struct HOLOCORE_API FHoloSimulationPreset
{
	FString Id;
	FString Name;
	FString Solver;
	double WavelengthM = 0.0;
	int32 GridWidth = 0;
	int32 GridHeight = 0;
	double GridPitchM = 0.0;
	double DistanceM = 0.0;
	int32 PaddingFactor = 1;
	FString Precision;
	FString Notes;
};

class HOLOCORE_API FHoloTemplateLibrary
{
public:
	bool LoadTemplatesFromJson(const FString& Json, holo::ValidationReport& Report);
	bool LoadPresetsFromJson(const FString& Json, holo::ValidationReport& Report);

	/** Process-wide library loaded from the plugin data directory. */
	static const FHoloTemplateLibrary& Get();

	const TArray<FHoloExperimentTemplate>& GetTemplates() const { return Templates; }
	const TArray<FHoloSimulationPreset>& GetPresets() const { return Presets; }
	const FHoloExperimentTemplate* FindTemplate(const FString& Id) const;
	const FHoloSimulationPreset* FindPreset(const FString& Id) const;

	/**
	 * Creates a project from a template's default layout (components only; the caller connects them).
	 * Every required component type must exist in the catalogue and every parameter must validate.
	 */
	bool CreateProject(const FString& TemplateId, const FHoloComponentCatalog& Catalog, FHoloProject& OutProject, holo::ValidationReport& Report) const;

private:
	TArray<FHoloExperimentTemplate> Templates;
	TArray<FHoloSimulationPreset> Presets;
};
