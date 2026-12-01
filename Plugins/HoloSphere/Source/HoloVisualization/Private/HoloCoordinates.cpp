#include "HoloCoordinates.h"

#include <cmath>

FVector3d FHoloCoordinates::RotationDegFromAxisUp(const holo::Vec3& AxisIn, const holo::Vec3& UpIn)
{
	holo::Vec3 Axis(1, 0, 0), Up(0, 0, 1);
	AxisIn.TryNormalized(Axis);
	UpIn.TryNormalized(Up);
	const double Pitch = std::asin(FMath::Clamp(-Axis.Z, -1.0, 1.0));
	const double Yaw = std::atan2(Axis.Y, Axis.X);
	// Undo yaw then pitch on the up vector; what remains is the roll about +X: (0, -sin r, cos r).
	const double Cy = std::cos(-Yaw), Sy = std::sin(-Yaw);
	const holo::Vec3 U1(Cy * Up.X - Sy * Up.Y, Sy * Up.X + Cy * Up.Y, Up.Z);
	const double Cp = std::cos(-Pitch), Sp = std::sin(-Pitch);
	const holo::Vec3 U2(Cp * U1.X + Sp * U1.Z, U1.Y, -Sp * U1.X + Cp * U1.Z);
	const double Roll = std::atan2(-U2.Y, U2.Z);
	const double R2D = 180.0 / holo::kPi;
	return FVector3d(Roll * R2D, Pitch * R2D, Yaw * R2D);
}

FQuat FHoloCoordinates::OrientationToUE(const FHoloTransform& T)
{
	const FVector X = DirectionSolverToUE(T.GetAxis());
	const FVector Z = DirectionSolverToUE(T.GetUp());
	return FRotationMatrix::MakeFromXZ(X, Z).ToQuat();
}

FTransform FHoloCoordinates::ToUETransform(const FHoloTransform& T)
{
	return FTransform(OrientationToUE(T), SolverToUE(T.PositionM));
}

FHoloTransform FHoloCoordinates::FromUETransform(const FTransform& T)
{
	FHoloTransform Out;
	const holo::Vec3 P = UEToSolver(T.GetLocation());
	Out.PositionM = FVector3d(P.X, P.Y, P.Z);
	const FQuat Q = T.GetRotation();
	Out.RotationDeg = RotationDegFromAxisUp(DirectionUEToSolver(Q.GetForwardVector()), DirectionUEToSolver(Q.GetUpVector()));
	return Out;
}
