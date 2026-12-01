// Standalone runner for the engine-agnostic science tests (ADR-008 / ADR-010).
// Usage: holo_science_tests.exe [substring-filter] [--verbose]
#include "Science/HoloTest.h"

#include <chrono>
#include <cstdio>
#include <cstring>

int main(int Argc, char** Argv)
{
	const char* Filter = nullptr;
	bool bVerbose = false;
	for (int I = 1; I < Argc; ++I)
	{
		if (std::strcmp(Argv[I], "--verbose") == 0) { bVerbose = true; }
		else { Filter = Argv[I]; }
	}

	int Ran = 0, Failed = 0, Checks = 0;
	const auto Start = std::chrono::steady_clock::now();
	for (const holo::test::Entry& E : holo::test::Registry())
	{
		const std::string Full = std::string(E.Suite) + "." + E.Name;
		if (Filter && Full.find(Filter) == std::string::npos) { continue; }
		holo::test::Context Ctx;
		const auto T0 = std::chrono::steady_clock::now();
		E.Fn(Ctx);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		++Ran;
		Checks += Ctx.Checks;
		if (Ctx.Failures > 0)
		{
			++Failed;
			std::printf("FAIL  %-60s (%d/%d checks failed, %.1f ms)\n", Full.c_str(), Ctx.Failures, Ctx.Checks, Ms);
			for (const std::string& S : Ctx.Errors) { std::printf("      %s\n", S.c_str()); }
		}
		else
		{
			std::printf("ok    %-60s (%d checks, %.1f ms)\n", Full.c_str(), Ctx.Checks, Ms);
		}
		if (bVerbose || Ctx.Failures > 0)
		{
			for (const std::string& S : Ctx.Notes) { std::printf("      note: %s\n", S.c_str()); }
		}
	}
	const double Total = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
	std::printf("\n%d tests, %d failed, %d checks, %.2f s\n", Ran, Failed, Checks, Total);
	return (Failed == 0 && Ran > 0) ? 0 : 1;
}
