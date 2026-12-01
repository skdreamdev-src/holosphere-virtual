#pragma once

#include "CoreMinimal.h"
#include "HoloProjectModel.h"
#include "Science/HoloDiagnostics.h"

struct HOLOCORE_API FHoloParamDef
{
	FString Name;
	EHoloParamType Type = EHoloParamType::Number;
	FString Unit;        // SI unit ("m", "rad", "ratio", ...); empty for dimensionless counts
	FString DisplayUnit; // UI hint only
	TOptional<double> Min, Max, MinExclusive, MaxExclusive;
	bool bNonZero = false;
	FHoloParamValue Default;
	FString Description;

	/** Human-readable allowed range, e.g. "(0, 0.0001] m". */
	FString DescribeRange() const;
};

struct HOLOCORE_API FHoloPortDef
{
	FString Name;
	bool bIsOutput = false;
};

/** Cross-parameter rule: lt (A < B), sum_le (A + B <= Value), abs_gt (|A| > |B|). */
struct HOLOCORE_API FHoloParamRule
{
	FString Rule;
	FString A;
	FString B;
	double Value = 0.0;
	FString Message;
};

/** Component type metadata (API_CONTRACTS component contract). */
struct HOLOCORE_API FHoloComponentType
{
	FString TypeId;
	FString Name;
	FString Category;
	FString Description;
	FString Mesh;
	TArray<FString> Solvers;
	TArray<FHoloPortDef> Ports;
	TArray<FHoloParamDef> Parameters;
	TArray<FHoloParamRule> Rules;
	TArray<FString> Assumptions;

	const FHoloParamDef* FindParam(const FString& ParamName) const;
	const FHoloPortDef* FindPort(const FString& PortName) const;
	bool SupportsSolver(const FString& Solver) const { return Solvers.Contains(Solver); }
	bool IsSource() const { return Category == TEXT("Source"); }
	bool IsSensor() const { return Category == TEXT("Sensor"); }
};

/**
 * The component registry's data: loaded from Plugins/HoloSphere/Resources/Data/optical_component_catalog.json.
 * Thread-safe for concurrent reads after loading.
 */
class HOLOCORE_API FHoloComponentCatalog
{
public:
	bool LoadFromJsonString(const FString& Json, holo::ValidationReport& Report);
	bool LoadFromFile(const FString& Path, holo::ValidationReport& Report);

	/** Process-wide catalogue loaded once from the plugin data directory. Empty (and logged) if loading failed. */
	static const FHoloComponentCatalog& Get();

	const FHoloComponentType* Find(const FString& TypeId) const;
	const TArray<FHoloComponentType>& GetTypes() const { return Types; }
	FString GetSchemaVersion() const { return SchemaVersion; }
	bool IsLoaded() const { return Types.Num() > 0; }

	/** New component of the given type with a fresh GUID and default parameters. Returns false for unknown types. */
	bool MakeDefaultComponent(const FString& TypeId, FHoloComponent& Out) const;

	/** Validates one parameter value against its definition (type, finiteness, bounds). */
	static void ValidateParam(const FHoloParamDef& Def, const FHoloParamValue& Value, const FString& Context, holo::ValidationReport& Report);

	/**
	 * Validates a component: known type, label, transform, parameter types/bounds, cross-parameter rules.
	 * Missing parameters are reported as errors unless bFillMissing, in which case defaults are inserted (info).
	 */
	void ValidateComponent(FHoloComponent& Component, bool bFillMissing, holo::ValidationReport& Report) const;
	void ValidateComponent(const FHoloComponent& Component, holo::ValidationReport& Report) const;

private:
	FString SchemaVersion;
	TArray<FHoloComponentType> Types;
	TMap<FString, int32> IndexByTypeId;
};
