// HOLOSPHERE VIRTUAL - geometric optics physics helpers (CPU reference). Engine-agnostic (ADR-010).
#include "Science/HoloRayPhysics.h"

#include <cmath>
#include <limits>

namespace holo::ray
{
	namespace ray_physics_detail
	{
		/** Minimum |sin| between Up and Axis for a well-conditioned frame (1 microradian). */
		constexpr double kMinUpSine = 1e-6;

		/** Minimum |d . n| for a ray-plane intersection to be computed. */
		constexpr double kMinPlaneDenominator = 1e-15;

		inline bool InsideShape(EShape Shape, double RadiusM, double WidthM, double HeightM, double U, double V)
		{
			if (Shape == EShape::Circle) { return U * U + V * V <= RadiusM * RadiusM; }
			return std::fabs(U) <= 0.5 * WidthM && std::fabs(V) <= 0.5 * HeightM;
		}
	}

	bool MakeLocalFrame(const Pose& InPose, LocalFrame& Out)
	{
		if (!InPose.PositionM.IsFinite() || !InPose.Axis.IsFinite() || !InPose.Up.IsFinite()) { return false; }
		Vec3 AxisN, UpN;
		if (!InPose.Axis.TryNormalized(AxisN) || !InPose.Up.TryNormalized(UpN)) { return false; }
		const Vec3 ZRaw = UpN - AxisN * UpN.Dot(AxisN);
		if (!(ZRaw.Length() > ray_physics_detail::kMinUpSine)) { return false; }
		Vec3 ZN;
		if (!ZRaw.TryNormalized(ZN)) { return false; }
		Out.OriginM = InPose.PositionM;
		Out.X = AxisN;
		Out.Z = ZN;
		Out.Y = ZN.Cross(AxisN);
		return true;
	}

	Vec3 Reflect(const Vec3& Direction, const Vec3& Normal)
	{
		return Direction - Normal * (2.0 * Direction.Dot(Normal));
	}

	bool Refract(const Vec3& Direction, const Vec3& Normal, double N1, double N2, Vec3& OutDirection)
	{
		if (!(N1 > 0.0) || !(N2 > 0.0)) { return false; }
		// Orient the normal against the incident direction: CosI = -d.n >= 0.
		Vec3 Nf = Normal;
		double CosI = -Direction.Dot(Normal);
		if (CosI < 0.0) { Nf = -Normal; CosI = -CosI; }
		// Tangential component d - (d.n) n; |t|^2 = sin^2(theta_i) is accurate near grazing incidence.
		const Vec3 Tangential = Direction + Nf * CosI;
		const double Eta = N1 / N2;
		const double Sin2T = Eta * Eta * Tangential.LengthSquared();
		if (!(Sin2T < 1.0)) { return false; } // TIR, exactly critical incidence, or NaN
		const Vec3 Refracted = Tangential * Eta - Nf * std::sqrt(1.0 - Sin2T);
		Vec3 Unit;
		if (!Refracted.TryNormalized(Unit)) { return false; }
		OutDirection = Unit;
		return true;
	}

	FresnelResult FresnelCoefficients(double N1, double N2, double CosThetaI)
	{
		FresnelResult F;
		double Ci = std::fabs(CosThetaI);
		if (!(Ci <= 1.0)) { Ci = 1.0; } // also maps NaN to normal incidence; inputs are validated upstream
		if (N1 == N2)
		{
			F.Ts = F.Tp = F.T = 1.0;
			F.CosThetaT = Ci;
			return F;
		}
		const double Sin2I = 1.0 - Ci * Ci;
		const double Eta = N1 / N2;
		const double Sin2T = Eta * Eta * Sin2I;
		if (!(Sin2T < 1.0))
		{
			F.Rs = F.Rp = F.R = 1.0;
			F.bTotalInternalReflection = true;
			return F;
		}
		const double Ct = std::sqrt(1.0 - Sin2T);
		const double DenS = N1 * Ci + N2 * Ct;
		const double DenP = N2 * Ci + N1 * Ct;
		const double Rs = (N1 * Ci - N2 * Ct) / DenS;
		const double Rp = (N2 * Ci - N1 * Ct) / DenP;
		const double Cross = 4.0 * N1 * N2 * Ci * Ct; // (n2 cos t / n1 cos i) |t|^2 written without dividing by cos i
		F.Rs = Rs * Rs;
		F.Rp = Rp * Rp;
		F.Ts = Cross / (DenS * DenS);
		F.Tp = Cross / (DenP * DenP);
		F.R = 0.5 * (F.Rs + F.Rp);
		F.T = 0.5 * (F.Ts + F.Tp);
		F.CosThetaT = Ct;
		return F;
	}

	Vec3 ThinLensDeflect(const Vec3& Direction, const Vec3& LensAxis, const Vec3& OffsetFromCentreM, double FocalLengthM)
	{
		const double AbsDA = std::fabs(Direction.Dot(LensAxis));
		if (!(AbsDA > 1e-300) || FocalLengthM == 0.0 || !std::isfinite(FocalLengthM)) { return Direction; }
		const Vec3 HPerp = OffsetFromCentreM - LensAxis * OffsetFromCentreM.Dot(LensAxis);
		const Vec3 Out = Direction / AbsDA - HPerp / FocalLengthM;
		Vec3 Unit;
		if (!Out.TryNormalized(Unit)) { return Direction; }
		return Unit;
	}

	Vec3 ThinLensFocalPlanePoint(const Vec3& Direction, const Vec3& LensCentreM, const Vec3& LensAxis, double FocalLengthM)
	{
		const double AbsDA = std::fabs(Direction.Dot(LensAxis));
		return LensCentreM + Direction * (FocalLengthM / AbsDA);
	}

	double ThinLensImageDistance(double FocalLengthM, double ObjectDistanceM)
	{
		if (!std::isfinite(FocalLengthM) || FocalLengthM == 0.0 || std::isnan(ObjectDistanceM)) { return std::numeric_limits<double>::quiet_NaN(); }
		if (std::isinf(ObjectDistanceM)) { return FocalLengthM; }
		const double Den = ObjectDistanceM - FocalLengthM;
		if (Den == 0.0) { return std::numeric_limits<double>::infinity(); }
		return FocalLengthM * ObjectDistanceM / Den;
	}

	Vec3 SphericalMirrorCentre(const LocalFrame& Frame, double CurvatureRadiusM)
	{
		return Frame.OriginM - Frame.X * CurvatureRadiusM;
	}

	Vec3 SphericalMirrorFrontNormal(const Vec3& PointM, const Vec3& CentreM, double CurvatureRadiusM)
	{
		const Vec3 N = (CentreM - PointM) / CurvatureRadiusM;
		Vec3 Unit;
		return N.TryNormalized(Unit) ? Unit : N;
	}

	bool IntersectSphere(const Vec3& OriginM, const Vec3& Direction, const Vec3& CentreM, double RadiusM, double& OutT0, double& OutT1)
	{
		// t^2 + 2 B t + C = 0 for a unit direction; numerically stable root pair (q, C / q).
		const Vec3 OC = OriginM - CentreM;
		const double B = OC.Dot(Direction);
		const double C = OC.Dot(OC) - RadiusM * RadiusM;
		const double Disc = B * B - C;
		if (!(Disc >= 0.0)) { return false; }
		const double S = std::sqrt(Disc);
		const double Q = (B >= 0.0) ? -(B + S) : (S - B);
		double T0 = 0.0, T1 = 0.0;
		if (Q != 0.0) { T0 = Q; T1 = C / Q; }
		if (T0 > T1) { const double Tmp = T0; T0 = T1; T1 = Tmp; }
		OutT0 = T0;
		OutT1 = T1;
		return std::isfinite(T0) && std::isfinite(T1);
	}

	bool IsInsideElementExtent(const ElementSpec& Element, double U, double V)
	{
		switch (Element.Type)
		{
		case EElementType::CircularAperture:
		case EElementType::RectangularAperture:
			if (!(Element.ScreenHalfSizeM > 0.0)) { return true; } // unbounded opaque plane
			return std::fabs(U) <= Element.ScreenHalfSizeM && std::fabs(V) <= Element.ScreenHalfSizeM;
		case EElementType::Sensor:
		{
			int Col = 0, Row = 0;
			return SensorPixelIndex(Element, U, V, Col, Row);
		}
		default:
			return ray_physics_detail::InsideShape(Element.Shape, Element.ApertureRadiusM, Element.WidthM, Element.HeightM, U, V);
		}
	}

	bool IsInsideApertureOpening(const ElementSpec& Element, double U, double V)
	{
		if (Element.Type == EElementType::CircularAperture)
		{
			return ray_physics_detail::InsideShape(EShape::Circle, Element.ApertureRadiusM, 0.0, 0.0, U, V);
		}
		if (Element.Type == EElementType::RectangularAperture)
		{
			return ray_physics_detail::InsideShape(EShape::Rectangle, 0.0, Element.WidthM, Element.HeightM, U, V);
		}
		return false;
	}

	double ElementMaxLateralExtentM(const ElementSpec& Element)
	{
		switch (Element.Type)
		{
		case EElementType::CircularAperture:
		case EElementType::RectangularAperture:
			return (Element.ScreenHalfSizeM > 0.0) ? Element.ScreenHalfSizeM * std::sqrt(2.0) : std::numeric_limits<double>::infinity();
		case EElementType::Sensor:
		{
			const double HalfU = (static_cast<double>(Element.PixelsX / 2) + 0.5) * Element.PixelPitchM;
			const double HalfV = (static_cast<double>(Element.PixelsY / 2) + 0.5) * Element.PixelPitchM;
			return std::sqrt(HalfU * HalfU + HalfV * HalfV);
		}
		default:
			if (Element.Shape == EShape::Circle) { return Element.ApertureRadiusM; }
			return 0.5 * std::sqrt(Element.WidthM * Element.WidthM + Element.HeightM * Element.HeightM);
		}
	}

	bool IntersectElement(const ElementSpec& Element, const LocalFrame& Frame, const Vec3& OriginM, const Vec3& Direction,
		double MinT, double& OutT, Vec3& OutHitM)
	{
		if (Element.Type == EElementType::SphericalMirror)
		{
			const double R = Element.CurvatureRadiusM;
			if (!(std::fabs(R) > 0.0) || !std::isfinite(R)) { return false; }
			const Vec3 C = SphericalMirrorCentre(Frame, R);
			double Roots[2] = { 0.0, 0.0 };
			if (!IntersectSphere(OriginM, Direction, C, std::fabs(R), Roots[0], Roots[1])) { return false; }
			const Vec3 CapDir = Frame.X * (R > 0.0 ? 1.0 : -1.0); // (vertex - C) / |R|
			for (const double T : Roots)
			{
				if (!(T > MinT)) { continue; }
				const Vec3 P = OriginM + Direction * T;
				if (!((P - C).Dot(CapDir) > 0.0)) { continue; } // far side of the sphere
				const Vec3 Rel = P - Frame.OriginM;
				if (!IsInsideElementExtent(Element, Rel.Dot(Frame.Y), Rel.Dot(Frame.Z))) { continue; }
				OutT = T;
				OutHitM = P;
				return true;
			}
			return false;
		}

		const double Den = Direction.Dot(Frame.X);
		if (!(std::fabs(Den) > ray_physics_detail::kMinPlaneDenominator)) { return false; }
		const double T = (Frame.OriginM - OriginM).Dot(Frame.X) / Den;
		if (!(T > MinT) || !std::isfinite(T)) { return false; }
		const Vec3 P = OriginM + Direction * T;
		const Vec3 Rel = P - Frame.OriginM;
		if (!IsInsideElementExtent(Element, Rel.Dot(Frame.Y), Rel.Dot(Frame.Z))) { return false; }
		OutT = T;
		OutHitM = P;
		return true;
	}

	double SensorPixelCentreM(int Index, int Count, double PitchM)
	{
		return static_cast<double>(Index - Count / 2) * PitchM;
	}

	bool SensorPixelIndex(const ElementSpec& Sensor, double U, double V, int& OutColumn, int& OutRow)
	{
		if (Sensor.PixelsX <= 0 || Sensor.PixelsY <= 0 || !(Sensor.PixelPitchM > 0.0)) { return false; }
		// Pixel (c, r) covers U in [(c - Nx/2 - 0.5) p, (c - Nx/2 + 0.5) p) (half-open), likewise V.
		const double Col = std::floor(U / Sensor.PixelPitchM + 0.5) + static_cast<double>(Sensor.PixelsX / 2);
		const double Row = std::floor(V / Sensor.PixelPitchM + 0.5) + static_cast<double>(Sensor.PixelsY / 2);
		if (!(Col >= 0.0) || !(Row >= 0.0) || !(Col < static_cast<double>(Sensor.PixelsX)) || !(Row < static_cast<double>(Sensor.PixelsY))) { return false; }
		OutColumn = static_cast<int>(Col);
		OutRow = static_cast<int>(Row);
		return true;
	}

	bool GratingOrderDirection(const Vec3& Direction, const LocalFrame& Frame, double PeriodM, double WavelengthM,
		double MediumIndex, int Order, Vec3& OutDirection)
	{
		if (!(PeriodM > 0.0) || !(WavelengthM > 0.0) || !(MediumIndex > 0.0)) { return false; }
		const Vec3 L = Frame.ToLocalDirection(Direction);
		const double Dy = L.Y + static_cast<double>(Order) * WavelengthM / (MediumIndex * PeriodM);
		const double Dz = L.Z;
		const double S = 1.0 - Dy * Dy - Dz * Dz;
		if (!(S > 0.0)) { return false; }
		const double Dx = (L.X >= 0.0 ? 1.0 : -1.0) * std::sqrt(S);
		Vec3 Unit;
		if (!Frame.ToWorldDirection(Vec3(Dx, Dy, Dz)).TryNormalized(Unit)) { return false; }
		OutDirection = Unit;
		return true;
	}
}
