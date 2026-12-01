// HOLOSPHERE VIRTUAL - one test source, two runners (ADR-008 / ADR-010).
//  * Standalone: Tests/Standalone/standalone_main.cpp runs every registered test (seconds, no editor).
//  * Unreal: HoloScienceAutomation.cpp exposes each test as "HoloSphere.Science.<Suite>.<Name>" automation test.
// Test files live in Plugins/HoloSphere/Source/HoloTests/Private/Science/Test*.cpp and must not include UE headers.
#pragma once

#include "Science/HoloDiagnostics.h"

#include <cmath>
#include <string>
#include <vector>

namespace holo::test
{
	struct Context
	{
		int Checks = 0;
		int Failures = 0;
		std::vector<std::string> Errors;
		std::vector<std::string> Notes;

		void Fail(const char* File, int Line, const std::string& What)
		{
			++Failures;
			const char* Base = File;
			for (const char* P = File; *P; ++P) { if (*P == '/' || *P == '\\') { Base = P + 1; } }
			Errors.push_back(holo::Format("%s:%d: %s", Base, Line, What.c_str()));
		}
		void Note(const std::string& S) { Notes.push_back(S); }
	};

	using TestFn = void (*)(Context&);

	struct Entry
	{
		const char* Suite;
		const char* Name;
		TestFn Fn;
	};

	inline std::vector<Entry>& Registry()
	{
		static std::vector<Entry> Entries;
		return Entries;
	}

	struct Registrar
	{
		Registrar(const char* Suite, const char* Name, TestFn Fn) { Registry().push_back({ Suite, Name, Fn }); }
	};

	inline bool Near(double A, double B, double Tol) { return std::isfinite(A) && std::isfinite(B) && std::fabs(A - B) <= Tol; }
}

#define HOLO_TEST(Suite, Name)                                                                                  \
	static void HoloTest_##Suite##_##Name(::holo::test::Context& Ctx);                                          \
	static ::holo::test::Registrar HoloTestReg_##Suite##_##Name(#Suite, #Name, &HoloTest_##Suite##_##Name);      \
	static void HoloTest_##Suite##_##Name(::holo::test::Context& Ctx)

#define HOLO_CHECK(Cond)                                                                                        \
	do { ++Ctx.Checks; if (!(Cond)) { Ctx.Fail(__FILE__, __LINE__, "CHECK(" #Cond ") failed"); } } while (0)

#define HOLO_CHECK_MSG(Cond, ...)                                                                               \
	do { ++Ctx.Checks; if (!(Cond)) { Ctx.Fail(__FILE__, __LINE__, ::holo::Format(__VA_ARGS__)); } } while (0)

#define HOLO_CHECK_NEAR(A, B, Tol)                                                                              \
	do {                                                                                                        \
		++Ctx.Checks;                                                                                           \
		const double HoloA_ = static_cast<double>(A), HoloB_ = static_cast<double>(B), HoloT_ = static_cast<double>(Tol); \
		if (!::holo::test::Near(HoloA_, HoloB_, HoloT_))                                                        \
		{                                                                                                       \
			Ctx.Fail(__FILE__, __LINE__, ::holo::Format("NEAR(" #A ", " #B ") failed: %.17g vs %.17g (|diff| %.3g > tol %.3g)", \
				HoloA_, HoloB_, std::fabs(HoloA_ - HoloB_), HoloT_));                                           \
		}                                                                                                       \
	} while (0)

#define HOLO_NOTE(...) Ctx.Note(::holo::Format(__VA_ARGS__))
