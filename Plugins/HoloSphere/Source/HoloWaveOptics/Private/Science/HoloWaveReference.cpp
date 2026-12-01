#include "Science/HoloWaveReference.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace holo::wave
{
	namespace ref_detail
	{
		inline Metric MakeMetric(const char* Name, const char* Unit)
		{
			Metric M;
			M.Name = Name;
			M.Unit = Unit;
			return M;
		}

		inline bool Included(const std::vector<uint8_t>* Mask, size_t K) { return Mask == nullptr || (*Mask)[K] != 0; }

		/** Common shape check; returns false (and fills Note) when the metric cannot be evaluated. */
		template <typename T>
		bool CheckShapes(const std::vector<T>& R, const std::vector<T>& C, const std::vector<uint8_t>* Mask, Metric& M)
		{
			if (R.size() != C.size())
			{
				M.Note = Format("undefined: size mismatch (%llu vs %llu)", static_cast<unsigned long long>(R.size()),
					static_cast<unsigned long long>(C.size()));
				return false;
			}
			if (R.empty()) { M.Note = "undefined: empty input"; return false; }
			if (Mask != nullptr && Mask->size() != R.size()) { M.Note = "undefined: mask size mismatch"; return false; }
			return true;
		}

		inline double SqDiff(const Complex& A, const Complex& B) { return std::norm(A - B); }
		inline double SqDiff(double A, double B) { return (A - B) * (A - B); }
		inline double Sq(const Complex& A) { return std::norm(A); }
		inline double Sq(double A) { return A * A; }
		inline double AbsDiff(const Complex& A, const Complex& B) { return std::abs(A - B); }
		inline double AbsDiff(double A, double B) { return std::fabs(A - B); }

		template <typename T>
		Metric MaxAbs(const std::vector<T>& R, const std::vector<T>& C, const std::vector<uint8_t>* Mask)
		{
			Metric M = MakeMetric("max_abs_error", "field units");
			if (!CheckShapes(R, C, Mask, M)) { return M; }
			double Max = 0.0;
			size_t N = 0;
			for (size_t K = 0; K < R.size(); ++K)
			{
				if (!Included(Mask, K)) { continue; }
				Max = std::max(Max, AbsDiff(C[K], R[K]));
				++N;
			}
			if (N == 0) { M.Note = "undefined: mask selects no samples"; return M; }
			M.Value = Max;
			M.bDefined = std::isfinite(Max);
			if (!M.bDefined) { M.Note = "undefined: non-finite input"; }
			return M;
		}

		template <typename T>
		bool SumSquares(const std::vector<T>& R, const std::vector<T>& C, const std::vector<uint8_t>* Mask, double& Num, double& Den, size_t& N)
		{
			Num = 0.0; Den = 0.0; N = 0;
			for (size_t K = 0; K < R.size(); ++K)
			{
				if (!Included(Mask, K)) { continue; }
				Num += SqDiff(C[K], R[K]);
				Den += Sq(R[K]);
				++N;
			}
			return std::isfinite(Num) && std::isfinite(Den);
		}

		template <typename T>
		Metric RelL2(const std::vector<T>& R, const std::vector<T>& C, const std::vector<uint8_t>* Mask, bool bSquared)
		{
			Metric M = MakeMetric(bSquared ? "nmse" : "relative_l2_error", "1");
			if (!CheckShapes(R, C, Mask, M)) { return M; }
			double Num = 0.0, Den = 0.0;
			size_t N = 0;
			if (!SumSquares(R, C, Mask, Num, Den, N)) { M.Note = "undefined: non-finite input"; return M; }
			if (N == 0) { M.Note = "undefined: mask selects no samples"; return M; }
			if (!(Den > 0.0)) { M.Note = "undefined: reference norm is zero"; return M; }
			M.Value = bSquared ? Num / Den : std::sqrt(Num / Den);
			M.bDefined = true;
			return M;
		}
	}

	GaussianBeamQuantities ComputeGaussianBeam(double WavelengthM, double WaistRadiusM, double DistanceFromWaistM)
	{
		GaussianBeamQuantities Q;
		const double Z = DistanceFromWaistM;
		Q.RayleighRangeM = kPi * WaistRadiusM * WaistRadiusM / WavelengthM;
		const double Zr = Q.RayleighRangeM;
		Q.BeamRadiusM = WaistRadiusM * std::sqrt(1.0 + (Z / Zr) * (Z / Zr));
		Q.InverseCurvatureRadiusPerM = Z / (Z * Z + Zr * Zr);
		Q.GouyPhaseRad = std::atan(Z / Zr);
		return Q;
	}

	Complex GaussianBeamValue(double XM, double YM, double WavelengthM, const GaussianBeamParams& P)
	{
		const GaussianBeamQuantities Q = ComputeGaussianBeam(WavelengthM, P.WaistRadiusM, P.DistanceFromWaistM);
		const double K = kTwoPi / WavelengthM;
		const double Dx = XM - P.CentreXM, Dy = YM - P.CentreYM;
		const double R2 = Dx * Dx + Dy * Dy;
		const double W = Q.BeamRadiusM;
		const double Amp = P.Amplitude * (P.WaistRadiusM / W) * std::exp(-R2 / (W * W));
		// k z can be ~1e6 rad: reduce it separately so the small curvature and Gouy terms keep full precision.
		const double Phase = std::fmod(K * P.DistanceFromWaistM, kTwoPi) + 0.5 * K * R2 * Q.InverseCurvatureRadiusPerM - Q.GouyPhaseRad;
		return std::polar(Amp, Phase);
	}

	double Sinc(double X)
	{
		if (std::fabs(X) < 1e-8) { const double P = kPi * X; return 1.0 - P * P / 6.0; }
		return std::sin(kPi * X) / (kPi * X);
	}

	double FraunhoferSingleSlitIntensity(double XM, double SlitWidthM, double WavelengthM, double DistanceM)
	{
		const double S = Sinc(SlitWidthM * XM / (WavelengthM * DistanceM));
		return S * S;
	}

	double FraunhoferDoubleSlitIntensity(double XM, double SlitWidthM, double SeparationM, double WavelengthM, double DistanceM)
	{
		const double S = Sinc(SlitWidthM * XM / (WavelengthM * DistanceM));
		const double C = std::cos(kPi * SeparationM * XM / (WavelengthM * DistanceM));
		return S * S * C * C;
	}

	Complex FraunhoferRectangularApertureField(double XM, double YM, double WidthM, double HeightM, double Amplitude,
		double WavelengthM, double DistanceM)
	{
		const double K = kTwoPi / WavelengthM;
		const double LZ = WavelengthM * DistanceM;
		const double Phase = std::fmod(K * DistanceM, kTwoPi) + K * (XM * XM + YM * YM) / (2.0 * DistanceM);
		const double Mag = Amplitude * WidthM * HeightM * Sinc(WidthM * XM / LZ) * Sinc(HeightM * YM / LZ) / LZ;
		return std::polar(1.0, Phase) * Complex(0.0, -1.0) * Mag; // 1/i = -i
	}

	double FraunhoferCircularApertureIntensity(double RadiusM, double DiameterM, double WavelengthM, double DistanceM)
	{
		const double V = kPi * DiameterM * RadiusM / (WavelengthM * DistanceM);
		if (std::fabs(V) < 1e-8) { return 1.0; }
		const double J = 2.0 * std::cyl_bessel_j(1.0, std::fabs(V)) / std::fabs(V);
		return J * J;
	}

	Metric MaxAbsoluteError(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate, const std::vector<uint8_t>* Mask)
	{
		return ref_detail::MaxAbs(Reference, Candidate, Mask);
	}

	Metric MaxAbsoluteError(const std::vector<double>& Reference, const std::vector<double>& Candidate, const std::vector<uint8_t>* Mask)
	{
		return ref_detail::MaxAbs(Reference, Candidate, Mask);
	}

	Metric RelativeL2Error(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate, const std::vector<uint8_t>* Mask)
	{
		return ref_detail::RelL2(Reference, Candidate, Mask, false);
	}

	Metric RelativeL2Error(const std::vector<double>& Reference, const std::vector<double>& Candidate, const std::vector<uint8_t>* Mask)
	{
		return ref_detail::RelL2(Reference, Candidate, Mask, false);
	}

	Metric NormalizedMeanSquareError(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate, const std::vector<uint8_t>* Mask)
	{
		return ref_detail::RelL2(Reference, Candidate, Mask, true);
	}

	Metric NormalizedMeanSquareError(const std::vector<double>& Reference, const std::vector<double>& Candidate, const std::vector<uint8_t>* Mask)
	{
		return ref_detail::RelL2(Reference, Candidate, Mask, true);
	}

	Metric NmseWithOptimalScale(const std::vector<double>& Reference, const std::vector<double>& Candidate, const std::vector<uint8_t>* Mask)
	{
		using namespace ref_detail;
		Metric M = MakeMetric("nmse_optimal_scale", "1");
		if (!CheckShapes(Reference, Candidate, Mask, M)) { return M; }
		double Rc = 0.0, Cc = 0.0, Rr = 0.0;
		size_t N = 0;
		for (size_t K = 0; K < Reference.size(); ++K)
		{
			if (!Included(Mask, K)) { continue; }
			Rc += Reference[K] * Candidate[K];
			Cc += Candidate[K] * Candidate[K];
			Rr += Reference[K] * Reference[K];
			++N;
		}
		if (!std::isfinite(Rc) || !std::isfinite(Cc) || !std::isfinite(Rr)) { M.Note = "undefined: non-finite input"; return M; }
		if (N == 0) { M.Note = "undefined: mask selects no samples"; return M; }
		if (!(Rr > 0.0)) { M.Note = "undefined: reference norm is zero"; return M; }
		const double S = Cc > 0.0 ? Rc / Cc : 0.0;
		double Num = 0.0;
		for (size_t K = 0; K < Reference.size(); ++K)
		{
			if (!Included(Mask, K)) { continue; }
			const double D = S * Candidate[K] - Reference[K];
			Num += D * D;
		}
		M.Value = Num / Rr;
		M.bDefined = true;
		M.Note = Format("optimal scale s* = %.9g", S);
		return M;
	}

	Metric PhaseError(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate, double RelativeAmplitudeThreshold,
		bool bRemovePiston, const std::vector<uint8_t>* Mask)
	{
		using namespace ref_detail;
		Metric M = MakeMetric("phase_error_rms_rad", "rad");
		if (!CheckShapes(Reference, Candidate, Mask, M)) { return M; }
		if (!std::isfinite(RelativeAmplitudeThreshold) || RelativeAmplitudeThreshold < 0.0)
		{
			M.Note = "undefined: invalid amplitude threshold";
			return M;
		}
		double MaxR = 0.0, MaxC = 0.0;
		for (size_t K = 0; K < Reference.size(); ++K)
		{
			if (!Included(Mask, K)) { continue; }
			MaxR = std::max(MaxR, std::abs(Reference[K]));
			MaxC = std::max(MaxC, std::abs(Candidate[K]));
		}
		if (!std::isfinite(MaxR) || !std::isfinite(MaxC)) { M.Note = "undefined: non-finite input"; return M; }
		const double Tr = RelativeAmplitudeThreshold * MaxR, Tc = RelativeAmplitudeThreshold * MaxC;
		auto Valid = [&](size_t K) {
			const double Ar = std::abs(Reference[K]), Ac = std::abs(Candidate[K]);
			return Included(Mask, K) && Ar > 0.0 && Ac > 0.0 && Ar >= Tr && Ac >= Tc;
		};
		double Piston = 0.0;
		if (bRemovePiston)
		{
			Complex Acc(0.0, 0.0);
			for (size_t K = 0; K < Reference.size(); ++K) { if (Valid(K)) { Acc += Candidate[K] * std::conj(Reference[K]); } }
			Piston = std::arg(Acc);
		}
		double Num = 0.0, Den = 0.0;
		size_t N = 0;
		for (size_t K = 0; K < Reference.size(); ++K)
		{
			if (!Valid(K)) { continue; }
			const double D = WrapPhase(std::arg(Candidate[K] * std::conj(Reference[K])) - Piston);
			const double W = std::abs(Reference[K]);
			Num += W * D * D;
			Den += W;
			++N;
		}
		if (N == 0 || !(Den > 0.0))
		{
			M.Note = "undefined: no samples above the amplitude threshold";
			return M;
		}
		M.Value = std::sqrt(Num / Den);
		M.bDefined = true;
		M.Note = Format("%llu samples above relative amplitude %.3g%s", static_cast<unsigned long long>(N), RelativeAmplitudeThreshold,
			bRemovePiston ? Format(", piston %.6g rad removed", Piston).c_str() : "");
		return M;
	}

	Metric PowerDeviation(double ReferencePower, double CandidatePower)
	{
		Metric M = ref_detail::MakeMetric("power_deviation", "1");
		if (!std::isfinite(ReferencePower) || !std::isfinite(CandidatePower)) { M.Note = "undefined: non-finite power"; return M; }
		if (!(std::fabs(ReferencePower) > 0.0)) { M.Note = "undefined: reference power is zero"; return M; }
		M.Value = (CandidatePower - ReferencePower) / ReferencePower;
		M.bDefined = true;
		return M;
	}

	Metric PearsonCorrelation(const std::vector<double>& A, const std::vector<double>& B, const std::vector<uint8_t>* Mask)
	{
		using namespace ref_detail;
		Metric M = MakeMetric("pearson_correlation", "1");
		if (!CheckShapes(A, B, Mask, M)) { return M; }
		double Sa = 0.0, Sb = 0.0;
		size_t N = 0;
		for (size_t K = 0; K < A.size(); ++K) { if (Included(Mask, K)) { Sa += A[K]; Sb += B[K]; ++N; } }
		if (N < 2) { M.Note = "undefined: fewer than two samples"; return M; }
		const double Ma = Sa / static_cast<double>(N), Mb = Sb / static_cast<double>(N);
		double Cab = 0.0, Caa = 0.0, Cbb = 0.0;
		for (size_t K = 0; K < A.size(); ++K)
		{
			if (!Included(Mask, K)) { continue; }
			const double Da = A[K] - Ma, Db = B[K] - Mb;
			Cab += Da * Db; Caa += Da * Da; Cbb += Db * Db;
		}
		if (!std::isfinite(Cab) || !std::isfinite(Caa) || !std::isfinite(Cbb)) { M.Note = "undefined: non-finite input"; return M; }
		if (!(Caa > 0.0) || !(Cbb > 0.0)) { M.Note = "undefined: an input has zero variance"; return M; }
		M.Value = Cab / std::sqrt(Caa * Cbb);
		M.bDefined = true;
		return M;
	}

	std::vector<Metric> CompareFields(const Field2D& Reference, const Field2D& Candidate, ValidationReport* OutReport)
	{
		std::vector<Metric> Out;
		const bool bCompatible = Reference.IsConsistent() && Candidate.IsConsistent() && Reference.Grid.SameAs(Candidate.Grid)
			&& std::fabs(Reference.WavelengthM - Candidate.WavelengthM) <= 1e-12 * std::fabs(Reference.WavelengthM);
		if (!bCompatible)
		{
			if (OutReport != nullptr)
			{
				OutReport->Error("wave.compare.grid_mismatch", "Reference and candidate fields must share sample counts, pitches and "
					"wavelength; resample or recompute one of them on the other's grid.");
			}
			for (const char* Name : { "max_abs_error", "relative_l2_error", "nmse", "phase_error_rms_rad", "power_deviation" })
			{
				Metric M;
				M.Name = Name;
				M.Note = "undefined: grid or wavelength mismatch";
				Out.push_back(M);
			}
			return Out;
		}
		Out.push_back(MaxAbsoluteError(Reference.Data, Candidate.Data));
		Out.push_back(RelativeL2Error(Reference.Data, Candidate.Data));
		Out.push_back(NormalizedMeanSquareError(Reference.Data, Candidate.Data));
		Out.push_back(PhaseError(Reference.Data, Candidate.Data));
		Out.push_back(PowerDeviation(Reference.Power(), Candidate.Power()));
		return Out;
	}

	const Metric* FindMetric(const std::vector<Metric>& Metrics, const char* Name)
	{
		for (const Metric& M : Metrics) { if (std::strcmp(M.Name.c_str(), Name) == 0) { return &M; } }
		return nullptr;
	}
}
