// Picture targets for the hologram studio (wild world with dinosaurs, T. rex, savanna animals).
// HOLO_SCENE_DUMP=<dir> additionally writes each target and its hologram reconstruction as PGM images for review.
#include "Science/HoloTest.h"

#include "Science/HoloCgh.h"
#include "Science/HoloCghScenes.h"
#include "Science/HoloWaveReference.h"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
	std::string DumpDir()
	{
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4996) // getenv: read-only use
#endif
		const char* E = std::getenv("HOLO_SCENE_DUMP");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
		return E ? std::string(E) : std::string();
	}

	/** Writes an N x N image (row 0 at the bottom) as binary PGM, top row first. */
	void WritePgm(const std::string& Path, const std::vector<double>& Img, int N)
	{
		std::FILE* F = nullptr;
#ifdef _MSC_VER
		if (fopen_s(&F, Path.c_str(), "wb") != 0) { return; }
#else
		F = std::fopen(Path.c_str(), "wb");
#endif
		if (!F) { return; }
		std::fprintf(F, "P5\n%d %d\n255\n", N, N);
		double Max = 1e-12;
		for (double V : Img) { Max = V > Max ? V : Max; }
		for (int Y = N - 1; Y >= 0; --Y)
		{
			for (int X = 0; X < N; ++X)
			{
				const double V = Img[static_cast<size_t>(Y) * static_cast<size_t>(N) + static_cast<size_t>(X)] / Max;
				std::fputc(static_cast<int>(V * 255.0 + 0.5), F);
			}
		}
		std::fclose(F);
	}

	double Mean(const std::vector<double>& V)
	{
		double S = 0.0;
		for (double X : V) { S += X; }
		return V.empty() ? 0.0 : S / static_cast<double>(V.size());
	}
}

HOLO_TEST(Cgh, SceneTargetsRenderConsistently)
{
	const std::string Dump = DumpDir();
	HOLO_CHECK(holo::cgh::SceneTargets().size() == 3);
	for (const holo::cgh::SceneTargetInfo& T : holo::cgh::SceneTargets())
	{
		std::vector<double> A, B, Small;
		HOLO_CHECK_MSG(holo::cgh::RenderSceneTarget(T.Id, 256, A) && holo::cgh::RenderSceneTarget(T.Id, 256, B), "%s renders", T.Id.c_str());
		HOLO_CHECK_MSG(A == B, "%s is deterministic", T.Id.c_str());
		HOLO_CHECK(holo::cgh::RenderSceneTarget(T.Id, 128, Small));
		size_t Bright = 0;
		double Min = 1.0, Max = 0.0;
		for (double V : A) { Bright += V > 0.5 ? 1 : 0; Min = V < Min ? V : Min; Max = V > Max ? V : Max; }
		const double Fill = static_cast<double>(Bright) / static_cast<double>(A.size());
		HOLO_CHECK_MSG(Fill > 0.03 && Fill < 0.5, "%s: bright fraction %.3f", T.Id.c_str(), Fill);
		HOLO_CHECK_MSG(Min >= 0.0 && Max <= 1.0 && Max > 0.9, "%s: range [%.3f, %.3f]", T.Id.c_str(), Min, Max);
		// Anti-aliased vector art: the same picture at another resolution has nearly the same mean brightness.
		HOLO_CHECK_MSG(std::fabs(Mean(A) - Mean(Small)) < 0.03 * Mean(A) + 1e-3, "%s: mean %.4f at 256 vs %.4f at 128", T.Id.c_str(), Mean(A), Mean(Small));
		if (!Dump.empty())
		{
			std::vector<double> Big;
			holo::cgh::RenderSceneTarget(T.Id, 512, Big);
			WritePgm(Dump + "/" + T.Id + "_target.pgm", Big, 512);
		}
	}
	std::vector<double> X;
	HOLO_CHECK(!holo::cgh::RenderSceneTarget("unicorn", 64, X) && X.empty());
	HOLO_CHECK(!holo::cgh::RenderSceneTarget("t_rex", 8, X));
}

HOLO_TEST(Cgh, DinosaurHologramReconstructs)
{
	// A phase-only Fourier hologram of the T. rex: Gerchberg-Saxton must rebuild a recognisable picture.
	const int N = 128;
	holo::cgh::CghSettings S;
	S.Geometry = holo::cgh::ECghGeometry::Fourier;
	S.WavelengthM = 532e-9;
	S.PixelPitchXM = S.PixelPitchYM = 8e-6;
	S.Nx = S.Ny = N;
	S.FocalLengthM = 0.2;
	S.Iterations = 30;
	S.Seed = 7;
	holo::cgh::CghTarget T;
	HOLO_CHECK(holo::cgh::RenderSceneTarget("t_rex", N, T.Intensity));
	const holo::cgh::CghResult R = holo::cgh::ComputeHologram(S, T);
	HOLO_CHECK_MSG(R.Status == holo::ESolverStatus::Completed, "%s", R.Diagnostics.ToText().c_str());
	const holo::Metric* Corr = holo::wave::FindMetric(R.Metrics, "pearson_correlation");
	HOLO_CHECK_MSG(Corr && Corr->Value > 0.7, "pearson correlation %.3f", Corr ? Corr->Value : -1.0);
	const std::string Dump = DumpDir();
	if (!Dump.empty())
	{
		S.Nx = S.Ny = 512;
		S.Iterations = 30;
		for (const char* Id : { "wild_world", "t_rex", "savanna" })
		{
			holo::cgh::CghTarget Big;
			holo::cgh::RenderSceneTarget(Id, 512, Big.Intensity);
			const holo::cgh::CghResult RB = holo::cgh::ComputeHologram(S, Big);
			WritePgm(Dump + "/" + Id + "_reconstruction.pgm", RB.NormalisedIntensity, 512);
			WritePgm(Dump + "/" + Id + "_phase.pgm", RB.DisplayTexture, 512);
			const holo::Metric* C = holo::wave::FindMetric(RB.Metrics, "pearson_correlation");
			Ctx.Note(holo::Format("%s at 512: pearson %.3f", Id, C ? C->Value : -1.0));
		}
	}
}
