#pragma once

#include "CoreMinimal.h"

/** Application and data-format versions (semantic versioning). */
namespace HoloVersion
{
	/** Application version recorded in every project and experiment record. */
	inline const TCHAR* Application = TEXT("1.0.0");

	/** Current project schema. 1.0.0 = draft format in the handoff package (migrated on load). */
	inline const TCHAR* ProjectSchema = TEXT("1.1.0");
	inline constexpr int32 ProjectSchemaMajor = 1;
	inline constexpr int32 ProjectSchemaMinor = 1;

	/** Unit convention written to every project file (ADR-003). */
	inline const TCHAR* UnitConvention = TEXT("SI");
	inline const TCHAR* CoordinateConvention = TEXT("right-handed; +X optical axis; +Z up; metres; rotation_deg = intrinsic Z-Y-X (yaw, pitch, roll) about +Z, +Y, +X");
}
