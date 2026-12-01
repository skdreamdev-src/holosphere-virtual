// HOLOSPHERE VIRTUAL - engine-agnostic science foundation.
// This header must not include any Unreal Engine header: it is compiled both inside UE modules and by
// the standalone test harness (Tools/Build/run_standalone_tests.ps1). See ADR-010.
#pragma once

#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>

#ifndef HOLOCORE_API
#define HOLOCORE_API
#endif

namespace holo
{
	using Complex = std::complex<double>; // ADR-006: {re, im} contiguous layout guaranteed by the standard.

	inline constexpr double kPi = 3.14159265358979323846264338327950288;
	inline constexpr double kTwoPi = 2.0 * kPi;

	/** Library semantic version of the science layer, recorded in every result (reproducibility rule). */
	inline constexpr const char* kScienceVersion = "1.0.0";

	inline bool IsFinite(double V) { return std::isfinite(V); }
	inline bool IsFinite(const Complex& V) { return std::isfinite(V.real()) && std::isfinite(V.imag()); }

	/** Wrap a phase into (-pi, pi]. */
	inline double WrapPhase(double Phi)
	{
		double W = std::remainder(Phi, kTwoPi); // [-pi, pi]
		if (W <= -kPi) { W += kTwoPi; }
		return W;
	}

	/**
	 * 3-vector in SI metres (or dimensionless for directions).
	 * Project coordinate convention (ADR-003): right-handed solver frame, +X is the default optical axis,
	 * +Z up. The UE boundary converts to UE's left-handed centimetre frame by negating Y and scaling by 100.
	 */
	struct Vec3
	{
		double X = 0.0, Y = 0.0, Z = 0.0;

		constexpr Vec3() = default;
		constexpr Vec3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}

		constexpr Vec3 operator+(const Vec3& O) const { return { X + O.X, Y + O.Y, Z + O.Z }; }
		constexpr Vec3 operator-(const Vec3& O) const { return { X - O.X, Y - O.Y, Z - O.Z }; }
		constexpr Vec3 operator-() const { return { -X, -Y, -Z }; }
		constexpr Vec3 operator*(double S) const { return { X * S, Y * S, Z * S }; }
		constexpr Vec3 operator/(double S) const { return { X / S, Y / S, Z / S }; }
		Vec3& operator+=(const Vec3& O) { X += O.X; Y += O.Y; Z += O.Z; return *this; }
		Vec3& operator-=(const Vec3& O) { X -= O.X; Y -= O.Y; Z -= O.Z; return *this; }
		Vec3& operator*=(double S) { X *= S; Y *= S; Z *= S; return *this; }

		constexpr double Dot(const Vec3& O) const { return X * O.X + Y * O.Y + Z * O.Z; }
		constexpr Vec3 Cross(const Vec3& O) const { return { Y * O.Z - Z * O.Y, Z * O.X - X * O.Z, X * O.Y - Y * O.X }; }
		double Length() const { return std::sqrt(Dot(*this)); }
		constexpr double LengthSquared() const { return Dot(*this); }
		bool IsFinite() const { return std::isfinite(X) && std::isfinite(Y) && std::isfinite(Z); }

		/** Returns false (and leaves Out untouched) for zero-length or non-finite vectors. */
		bool TryNormalized(Vec3& Out, double MinLength = 1e-300) const
		{
			const double L = Length();
			if (!(L > MinLength) || !std::isfinite(L)) { return false; }
			Out = *this / L;
			return true;
		}
	};

	inline constexpr Vec3 operator*(double S, const Vec3& V) { return V * S; }
}
