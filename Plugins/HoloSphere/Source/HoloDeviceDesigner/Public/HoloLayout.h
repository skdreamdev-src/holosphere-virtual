#pragma once

#include "CoreMinimal.h"
#include "HoloComponentCatalog.h"
#include "HoloProjectModel.h"
#include "Science/HoloDiagnostics.h"

/** Which solver family a layout is being validated for. */
enum class EHoloSolverDomain : uint8
{
	Ray,
	Wave,
	Any
};

/** One element of a coaxial wave-optics chain, in beam order, with its distance from the previous element. */
struct HOLODEVICEDESIGNER_API FHoloChainElement
{
	FGuid ComponentId;
	FString TypeId;
	double DistanceFromPreviousM = 0.0;
	double AxialPositionM = 0.0;
};

/** Ordered beam path from a single source to a detector, derived from connections (or axial order). */
struct HOLODEVICEDESIGNER_API FHoloOpticalChain
{
	TArray<FHoloChainElement> Elements; // [0] = source, last = detector
	bool bInferredFromGeometry = false;
	holo::Vec3 AxisDirection{ 1, 0, 0 };
};

/**
 * Layout rules of the virtual device designer (DESIGN/VIRTUAL_DEVICE_DESIGN.md). Every rule produces an actionable
 * diagnostic; nothing is silently changed.
 */
class HOLODEVICEDESIGNER_API FHoloLayoutValidator
{
public:
	/** Tolerances used by the coaxial checks. */
	static constexpr double CoaxialToleranceM = 1e-4;  // lateral offset from the source axis
	static constexpr double TiltToleranceRad = 1e-3;   // element axis vs beam axis
	static constexpr double OverlapDistanceM = 1e-3;   // two components closer than this overlap

	static holo::ValidationReport Validate(const FHoloProject& Project, const FHoloComponentCatalog& Catalog, EHoloSolverDomain Domain);

	/**
	 * Builds the coaxial chain used by the wave solvers. Follows connections from the single enabled source; when
	 * the project has no connections, orders enabled components by their position along the source axis.
	 * Reports non-coaxial, tilted, backwards or branching paths as errors.
	 */
	static bool BuildWaveChain(const FHoloProject& Project, const FHoloComponentCatalog& Catalog, FHoloOpticalChain& OutChain, holo::ValidationReport& Report);
};

/** Editing operations used by both the desktop layout view and the laboratory bench (same results in both modes). */
class HOLODEVICEDESIGNER_API FHoloLayoutOps
{
public:
	/** Rounds each coordinate to the nearest multiple of GridM (GridM <= 0 returns P unchanged). */
	static FVector3d Snap(const FVector3d& P, double GridM);

	/** Adds a catalogue component at a position. Returns the new id, or an invalid GUID for unknown types. */
	static FGuid AddComponent(FHoloProject& Project, const FHoloComponentCatalog& Catalog, const FString& TypeId, const FVector3d& PositionM, const FString& Label = FString());

	/** Copies a component (new id, offset position, label suffixed " (copy)"). Connections are not copied. */
	static FGuid Duplicate(FHoloProject& Project, const FGuid& Id, const FVector3d& OffsetM);

	/** Moves the listed components onto the optical axis of Reference (same lateral position and orientation). */
	static int32 AlignToAxisOf(FHoloProject& Project, const TArray<FGuid>& Ids, const FGuid& Reference);

	/** Spaces the listed components evenly along their current axial span (sorted by axial position). */
	static int32 DistributeAlongAxis(FHoloProject& Project, const TArray<FGuid>& Ids);

	/** Tags components with a group name (metadata "group"); empty name removes the tag. */
	static int32 SetGroup(FHoloProject& Project, const TArray<FGuid>& Ids, const FString& GroupName);

	/** Validates ports and adds a connection. Replaces nothing: an occupied input is an error. */
	static bool Connect(FHoloProject& Project, const FHoloComponentCatalog& Catalog, const FGuid& From, const FString& FromPort, const FGuid& To, const FString& ToPort, holo::ValidationReport& Report);
	static int32 DisconnectAll(FHoloProject& Project, const FGuid& Id);

	/** Replaces all connections by a simple chain in axial order from the first enabled source (main output -> main input). */
	static bool AutoConnectChain(FHoloProject& Project, const FHoloComponentCatalog& Catalog, holo::ValidationReport& Report);
};

/** Reusable component groups saved as *.holopreset.json (positions relative to the first component). */
class HOLODEVICEDESIGNER_API FHoloPresetLibrary
{
public:
	static FString ToJson(const FHoloProject& Project, const TArray<FGuid>& Ids, const FString& PresetName);
	/** Inserts the preset's components with fresh ids at Origin; internal connections are restored. Returns new ids. */
	static bool InsertFromJson(const FString& Json, FHoloProject& Project, const FHoloComponentCatalog& Catalog, const FVector3d& OriginM, TArray<FGuid>& OutNewIds, holo::ValidationReport& Report);
	static bool SaveToFile(const FString& Path, const FString& Json, holo::ValidationReport& Report);
	static bool LoadFromFile(const FString& Path, FString& OutJson, holo::ValidationReport& Report);
};
