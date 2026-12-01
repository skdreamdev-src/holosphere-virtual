// HOLOSPHERE VIRTUAL - common solver contract (ARCHITECTURE/API_CONTRACTS.md), engine-agnostic (ADR-010).
#pragma once

#include "Science/HoloDiagnostics.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace holo
{
	enum class ESolverStatus : unsigned char { Queued, Running, Completed, Cancelled, Failed };

	inline const char* ToString(ESolverStatus S)
	{
		switch (S)
		{
		case ESolverStatus::Queued: return "queued";
		case ESolverStatus::Running: return "running";
		case ESolverStatus::Completed: return "completed";
		case ESolverStatus::Cancelled: return "cancelled";
		case ESolverStatus::Failed: return "failed";
		}
		return "unknown";
	}

	/** Cooperative cancellation: solvers poll IsCancelled() at loop boundaries and return ESolverStatus::Cancelled. */
	class CancellationToken
	{
	public:
		void Cancel() { bCancelled.store(true, std::memory_order_relaxed); }
		bool IsCancelled() const { return bCancelled.load(std::memory_order_relaxed); }
	private:
		std::atomic<bool> bCancelled{ false };
	};

	/** Progress callback: fraction in [0,1] and a short stage label. May be called from a worker thread. */
	using ProgressFn = std::function<void(double Fraction, const char* Stage)>;

	/** Declared capabilities of a solver (API_CONTRACTS: domains, precision, max dimensions, assumptions, limits). */
	struct SolverInfo
	{
		std::string Id;           // stable, e.g. "wave.angular_spectrum"
		std::string Version;      // semver of the algorithm implementation
		std::string Domain;       // e.g. "scalar paraxial wave optics"
		std::string Precision;    // e.g. "float64_cpu_reference"
		int64_t MaxSamplesPerAxis = 0;
		std::vector<std::string> Assumptions;
		std::vector<std::string> Limitations;
	};

	/** Resource estimate produced before allocation (COMPUTE_ARCHITECTURE: enforce limits before allocating). */
	struct ResourceEstimate
	{
		uint64_t PeakBytes = 0;
		double ApproxFlops = 0.0;
		bool bWithinLimits = true;
		std::string Note;
	};

	/** Default memory ceiling for a single CPU solver run (can be raised by the caller explicitly). */
	inline constexpr uint64_t kDefaultMaxSolverBytes = 4ull * 1024ull * 1024ull * 1024ull;

	/** Error metric with an explicit "defined" flag (NUMERICAL_METHODS: report undefined metrics explicitly). */
	struct Metric
	{
		std::string Name;
		double Value = 0.0;
		bool bDefined = false;
		std::string Unit;
		std::string Note;
	};
}
