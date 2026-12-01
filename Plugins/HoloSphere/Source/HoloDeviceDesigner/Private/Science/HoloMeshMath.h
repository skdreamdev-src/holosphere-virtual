// HOLOSPHERE VIRTUAL - small 4x4 affine matrix helper for model import (private, engine-agnostic).
// Row-major storage, column vectors: p' = M * p.
#pragma once

#include "Science/HoloScienceTypes.h"

#include <cmath>

namespace holo::mesh::detail
{
	struct Mat4
	{
		double M[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };

		static Mat4 Identity() { return Mat4(); }

		static Mat4 Translation(const Vec3& T)
		{
			Mat4 R;
			R.M[0][3] = T.X;
			R.M[1][3] = T.Y;
			R.M[2][3] = T.Z;
			return R;
		}

		static Mat4 Scale(const Vec3& S)
		{
			Mat4 R;
			R.M[0][0] = S.X;
			R.M[1][1] = S.Y;
			R.M[2][2] = S.Z;
			return R;
		}

		/** Rotation about one axis (0 = X, 1 = Y, 2 = Z), angle in radians, right-handed. */
		static Mat4 AxisRotation(int Axis, double Angle)
		{
			Mat4 R;
			const double C = std::cos(Angle), S = std::sin(Angle);
			const int A = (Axis + 1) % 3, B = (Axis + 2) % 3;
			R.M[A][A] = C;
			R.M[A][B] = -S;
			R.M[B][A] = S;
			R.M[B][B] = C;
			return R;
		}

		/** Unit quaternion (x, y, z, w) to rotation; the quaternion is normalised first (identity if degenerate). */
		static Mat4 Quaternion(double X, double Y, double Z, double W)
		{
			const double L = std::sqrt(X * X + Y * Y + Z * Z + W * W);
			Mat4 R;
			if (!(L > 0.0) || !std::isfinite(L)) { return R; }
			X /= L; Y /= L; Z /= L; W /= L;
			R.M[0][0] = 1 - 2 * (Y * Y + Z * Z); R.M[0][1] = 2 * (X * Y - Z * W);     R.M[0][2] = 2 * (X * Z + Y * W);
			R.M[1][0] = 2 * (X * Y + Z * W);     R.M[1][1] = 1 - 2 * (X * X + Z * Z); R.M[1][2] = 2 * (Y * Z - X * W);
			R.M[2][0] = 2 * (X * Z - Y * W);     R.M[2][1] = 2 * (Y * Z + X * W);     R.M[2][2] = 1 - 2 * (X * X + Y * Y);
			return R;
		}

		Mat4 operator*(const Mat4& O) const
		{
			Mat4 R;
			for (int I = 0; I < 4; ++I)
			{
				for (int J = 0; J < 4; ++J)
				{
					double S = 0.0;
					for (int K = 0; K < 4; ++K) { S += M[I][K] * O.M[K][J]; }
					R.M[I][J] = S;
				}
			}
			return R;
		}

		Vec3 TransformPoint(const Vec3& P) const
		{
			return Vec3(M[0][0] * P.X + M[0][1] * P.Y + M[0][2] * P.Z + M[0][3],
				M[1][0] * P.X + M[1][1] * P.Y + M[1][2] * P.Z + M[1][3],
				M[2][0] * P.X + M[2][1] * P.Y + M[2][2] * P.Z + M[2][3]);
		}

		Vec3 TransformVector(const Vec3& V) const
		{
			return Vec3(M[0][0] * V.X + M[0][1] * V.Y + M[0][2] * V.Z,
				M[1][0] * V.X + M[1][1] * V.Y + M[1][2] * V.Z,
				M[2][0] * V.X + M[2][1] * V.Y + M[2][2] * V.Z);
		}

		double Determinant3() const
		{
			return M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1])
				- M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0])
				+ M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]);
		}

		/** Inverse of an affine matrix; false when the linear part is singular. */
		bool InverseAffine(Mat4& Out) const
		{
			const double D = Determinant3();
			if (!(std::fabs(D) > 1e-300) || !std::isfinite(D)) { return false; }
			Mat4 R;
			R.M[0][0] = (M[1][1] * M[2][2] - M[1][2] * M[2][1]) / D;
			R.M[0][1] = (M[0][2] * M[2][1] - M[0][1] * M[2][2]) / D;
			R.M[0][2] = (M[0][1] * M[1][2] - M[0][2] * M[1][1]) / D;
			R.M[1][0] = (M[1][2] * M[2][0] - M[1][0] * M[2][2]) / D;
			R.M[1][1] = (M[0][0] * M[2][2] - M[0][2] * M[2][0]) / D;
			R.M[1][2] = (M[0][2] * M[1][0] - M[0][0] * M[1][2]) / D;
			R.M[2][0] = (M[1][0] * M[2][1] - M[1][1] * M[2][0]) / D;
			R.M[2][1] = (M[0][1] * M[2][0] - M[0][0] * M[2][1]) / D;
			R.M[2][2] = (M[0][0] * M[1][1] - M[0][1] * M[1][0]) / D;
			const Vec3 T = R.TransformVector(Vec3(M[0][3], M[1][3], M[2][3]));
			R.M[0][3] = -T.X;
			R.M[1][3] = -T.Y;
			R.M[2][3] = -T.Z;
			Out = R;
			return true;
		}

		/** Transforms a normal with the inverse transpose of the linear part (not normalised). */
		Vec3 TransformNormal(const Vec3& N) const
		{
			Mat4 Inv;
			if (!InverseAffine(Inv)) { return N; }
			return Vec3(Inv.M[0][0] * N.X + Inv.M[1][0] * N.Y + Inv.M[2][0] * N.Z,
				Inv.M[0][1] * N.X + Inv.M[1][1] * N.Y + Inv.M[2][1] * N.Z,
				Inv.M[0][2] * N.X + Inv.M[1][2] * N.Y + Inv.M[2][2] * N.Z);
		}

		bool IsFinite() const
		{
			for (const auto& Row : M) { for (double V : Row) { if (!std::isfinite(V)) { return false; } } }
			return true;
		}
	};
}
