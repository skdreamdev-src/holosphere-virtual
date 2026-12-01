#pragma once

#include "CoreMinimal.h"
#include "Misc/DateTime.h"
#include "Misc/Guid.h"
#include "Science/HoloDiagnostics.h"
#include "Science/HoloScienceTypes.h"

/**
 * Canonical project model (ARCHITECTURE/DATA_MODEL.md). Plain C++ (no UObject) so it can be serialised,
 * validated, diffed and snapshotted without the engine. SI units throughout (ADR-003).
 */

enum class EHoloParamType : uint8
{
	Number,
	Integer,
	Boolean,
	String
};

/** A typed parameter value. Integers are stored in Number and validated to be integral. */
struct HOLOCORE_API FHoloParamValue
{
	EHoloParamType Type = EHoloParamType::Number;
	double Number = 0.0;
	bool bBool = false;
	FString String;

	static FHoloParamValue MakeNumber(double V) { FHoloParamValue P; P.Type = EHoloParamType::Number; P.Number = V; return P; }
	static FHoloParamValue MakeInteger(int64 V) { FHoloParamValue P; P.Type = EHoloParamType::Integer; P.Number = static_cast<double>(V); return P; }
	static FHoloParamValue MakeBool(bool V) { FHoloParamValue P; P.Type = EHoloParamType::Boolean; P.bBool = V; return P; }
	static FHoloParamValue MakeString(const FString& V) { FHoloParamValue P; P.Type = EHoloParamType::String; P.String = V; return P; }

	bool operator==(const FHoloParamValue& O) const
	{
		return Type == O.Type && (Type == EHoloParamType::String ? String == O.String : Type == EHoloParamType::Boolean ? bBool == O.bBool : Number == O.Number);
	}
};

/** Position (m) and orientation (deg) in the right-handed solver frame. See HoloVersion::CoordinateConvention. */
struct HOLOCORE_API FHoloTransform
{
	FVector3d PositionM = FVector3d::ZeroVector;
	/** X = roll about +X, Y = pitch about +Y, Z = yaw about +Z; applied as R = Rz(yaw) * Ry(pitch) * Rx(roll). */
	FVector3d RotationDeg = FVector3d::ZeroVector;

	/** Local +X (optical axis) in the solver frame. */
	holo::Vec3 GetAxis() const;
	/** Local +Z (up) in the solver frame. */
	holo::Vec3 GetUp() const;
	holo::Vec3 GetPosition() const { return holo::Vec3(PositionM.X, PositionM.Y, PositionM.Z); }
	bool IsFinite() const;
	bool operator==(const FHoloTransform& O) const { return PositionM == O.PositionM && RotationDeg == O.RotationDeg; }
};

struct HOLOCORE_API FHoloComponent
{
	FGuid Id;
	FString TypeId;
	FString Label;
	FHoloTransform Transform;
	bool bEnabled = true;
	/** Parameter values keyed by catalogue parameter name. Unknown names are preserved (forward compatibility). */
	TMap<FString, FHoloParamValue> Parameters;
	/** Free-form metadata (group tags, notes). Never interpreted by solvers. */
	TMap<FString, FString> Metadata;

	const FHoloParamValue* FindParam(const FString& Name) const { return Parameters.Find(Name); }
	double GetNumber(const FString& Name, double Fallback) const;
	int64 GetInteger(const FString& Name, int64 Fallback) const;
	void SetNumber(const FString& Name, double V) { Parameters.Add(Name, FHoloParamValue::MakeNumber(V)); }
	void SetInteger(const FString& Name, int64 V) { Parameters.Add(Name, FHoloParamValue::MakeInteger(V)); }
	bool operator==(const FHoloComponent& O) const;
};

/** Directed optical connection from an output port to an input port. */
struct HOLOCORE_API FHoloConnection
{
	FGuid FromComponent;
	FString FromPort;
	FGuid ToComponent;
	FString ToPort;
	bool operator==(const FHoloConnection& O) const { return FromComponent == O.FromComponent && FromPort == O.FromPort && ToComponent == O.ToComponent && ToPort == O.ToPort; }
};

struct HOLOCORE_API FHoloMetricRecord
{
	FString Name;
	double Value = 0.0;
	bool bDefined = false;
	FString Unit;
	FString Note;
};

struct HOLOCORE_API FHoloDiagnosticRecord
{
	FString Severity; // "info" | "warning" | "error"
	FString Code;
	FString Message;
};

/** Reference to a large binary result stored next to the project file (ADR-004). */
struct HOLOCORE_API FHoloSidecarRef
{
	FString RelativePath;
	FString Sha256;
	int64 Bytes = 0;
	FString Description;
};

/**
 * Immutable record of one simulation run (reproducibility rule #10): input snapshot hash, settings, solver
 * version, precision, seed, outputs, metrics, diagnostics and validation status.
 */
struct HOLOCORE_API FHoloExperimentRecord
{
	FGuid Id;
	FString Name;
	FString TemplateId;
	FString SolverId;
	FString SolverVersion;
	FString Precision;
	int64 Seed = 0;
	FString Status;           // completed | cancelled | failed
	FString ValidationState;  // validated | within_tolerance | unvalidated | failed
	FString InputHash;        // SHA-256 of the canonical input snapshot JSON
	FString OutputHash;       // SHA-256 of the primary output
	FString SettingsJson;     // canonical compact JSON of the solver settings
	FString InputSnapshotJson;// canonical compact JSON of the design snapshot used
	FString Environment;      // application/engine/platform/build string
	FString SweepId;          // non-empty when part of a parameter sweep
	FDateTime StartedUtc;
	FDateTime CompletedUtc;
	double DurationSeconds = 0.0;
	TArray<FHoloMetricRecord> Metrics;
	TArray<FHoloDiagnosticRecord> Diagnostics;
	TArray<FHoloSidecarRef> Sidecars;
	FString Notes;
};

/** Reference to an asset with verified provenance (see FHoloAssetRecord in HoloAssetRegistry). */
struct HOLOCORE_API FHoloAssetRef
{
	FString AssetId;
	FString UePath;          // Unreal asset path, or the absolute file path of a user-supplied model
	FString LicenseId;
	FString SourceType;      // original | external
	FString Creator;
	FString SourceUrl;
	FString AttributionText;
	FString Sha256;          // of the referenced file (user models)
	FString DateVerifiedUtc;
};

struct HOLOCORE_API FHoloProject
{
	FString SchemaVersion;
	FGuid ProjectId;
	FString Name;
	FString Units;
	FString CoordinateConvention;
	FString Description;
	TArray<FHoloComponent> Components;
	TArray<FHoloConnection> Connections;
	TArray<FHoloExperimentRecord> Experiments;
	TArray<FHoloAssetRef> AssetRefs;
	FDateTime CreatedUtc;
	FDateTime ModifiedUtc;
	FString ApplicationVersion;
	/** Schema version the file was loaded from when it differs from the current schema (informational). */
	FString MigratedFrom;
	/** Set when the file was written by a newer minor schema: plain Save is refused to avoid dropping unknown data. */
	bool bReadOnlyNewerSchema = false;

	/** A new, empty, valid project with fresh ID and timestamps. */
	static FHoloProject CreateNew(const FString& InName);

	FHoloComponent* FindComponent(const FGuid& Id);
	const FHoloComponent* FindComponent(const FGuid& Id) const;
	int32 IndexOfComponent(const FGuid& Id) const;
	/** Removes the component and every connection touching it. */
	bool RemoveComponent(const FGuid& Id);
	TArray<const FHoloConnection*> ConnectionsFrom(const FGuid& Id) const;
	TArray<const FHoloConnection*> ConnectionsTo(const FGuid& Id) const;
};

/** Converts a validation report to persistent diagnostic records. */
HOLOCORE_API TArray<FHoloDiagnosticRecord> HoloToDiagnosticRecords(const holo::ValidationReport& Report);
HOLOCORE_API FString HoloToFString(const std::string& S);
HOLOCORE_API std::string HoloToStd(const FString& S);
