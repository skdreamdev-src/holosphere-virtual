#include "Modules/ModuleManager.h"
#include "Misc/AutomationTest.h"
#include <complex>
#include <cmath>

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, HoloProbe, "HoloProbe");

#if WITH_AUTOMATION_TESTS
// Toolchain/harness probe only: a naive DFT round trip in double precision.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloProbeDftRoundTrip, "HoloProbe.Toolchain.DftRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHoloProbeDftRoundTrip::RunTest(const FString&)
{
	constexpr int32 N = 16;
	const double Pi = 3.14159265358979323846;
	std::complex<double> X[N], F[N], Y[N];
	for (int32 n = 0; n < N; ++n) X[n] = { std::sin(0.3 * n), std::cos(0.7 * n) };
	for (int32 k = 0; k < N; ++k) { F[k] = 0; for (int32 n = 0; n < N; ++n) F[k] += X[n] * std::polar(1.0, -2 * Pi * k * n / N); }
	double MaxErr = 0;
	for (int32 n = 0; n < N; ++n) { Y[n] = 0; for (int32 k = 0; k < N; ++k) Y[n] += F[k] * std::polar(1.0, 2 * Pi * k * n / N); Y[n] /= N; MaxErr = FMath::Max(MaxErr, std::abs(Y[n] - X[n])); }
	AddInfo(FString::Printf(TEXT("DFT round-trip max abs error = %.3e"), MaxErr));
	TestTrue(TEXT("Round trip within 1e-12"), MaxErr < 1e-12);
	return true;
}
#endif
