#pragma once

#include "CoreMinimal.h"
#include "HoloProjectModel.h"
#include "Science/HoloScienceTypes.h"

/**
 * The only conversion between the solver frame and Unreal world space (ADR-003).
 * Solver: right-handed, metres, +X optical axis, +Z up.  Unreal: left-handed, centimetres, +X forward, +Z up.
 * Positions: UE = (X, -Y, Z) * 100.  Orientations are converted through the axis/up vectors, never through Euler angles.
 */
struct HOLOVISUALIZATION_API FHoloCoordinates
{
	static constexpr double CentimetresPerMetre = 100.0;

	static FVector SolverToUE(const holo::Vec3& P) { return FVector(P.X, -P.Y, P.Z) * CentimetresPerMetre; }
	static FVector SolverToUE(const FVector3d& P) { return FVector(P.X, -P.Y, P.Z) * CentimetresPerMetre; }
	static holo::Vec3 UEToSolver(const FVector& P) { return holo::Vec3(P.X, -P.Y, P.Z) / CentimetresPerMetre; }
	static FVector DirectionSolverToUE(const holo::Vec3& D) { return FVector(D.X, -D.Y, D.Z).GetSafeNormal(); }
	static holo::Vec3 DirectionUEToSolver(const FVector& D) { const FVector N = D.GetSafeNormal(); return holo::Vec3(N.X, -N.Y, N.Z); }

	/** Solver rotation (roll, pitch, yaw in degrees, R = Rz*Ry*Rx) from an axis and an up vector. */
	static FVector3d RotationDegFromAxisUp(const holo::Vec3& Axis, const holo::Vec3& Up);

	static FQuat OrientationToUE(const FHoloTransform& T);
	static FTransform ToUETransform(const FHoloTransform& T);
	static FHoloTransform FromUETransform(const FTransform& T);
};
