// HOLOSPHERE VIRTUAL - structured diagnostics shared by all solvers (engine-agnostic, see ADR-010).
#pragma once

#include <cstdarg>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#ifndef HOLOCORE_API
#define HOLOCORE_API
#endif

namespace holo
{
	/** printf-style formatting into std::string (no iostreams: UE builds have exceptions disabled). */
	inline std::string Format(const char* Fmt, ...)
	{
		char Stack[512];
		va_list Args;
		va_start(Args, Fmt);
		const int N = std::vsnprintf(Stack, sizeof(Stack), Fmt, Args);
		va_end(Args);
		if (N < 0) { return std::string(); }
		if (static_cast<size_t>(N) < sizeof(Stack)) { return std::string(Stack, static_cast<size_t>(N)); }
		std::string Out(static_cast<size_t>(N) + 1, '\0');
		va_start(Args, Fmt);
		std::vsnprintf(Out.data(), Out.size(), Fmt, Args);
		va_end(Args);
		Out.resize(static_cast<size_t>(N));
		return Out;
	}

	enum class ESeverity : unsigned char { Info, Warning, Error };

	inline const char* ToString(ESeverity S)
	{
		switch (S)
		{
		case ESeverity::Info: return "info";
		case ESeverity::Warning: return "warning";
		case ESeverity::Error: return "error";
		}
		return "unknown";
	}

	/**
	 * One actionable diagnostic. Code is a stable machine-readable identifier (e.g. "wave.sampling.aliasing"),
	 * Message is user-facing and must say what is wrong and what to change.
	 */
	struct Diagnostic
	{
		ESeverity Severity = ESeverity::Info;
		std::string Code;
		std::string Message;
	};

	/** Result of ValidateInput(): errors block a run; warnings are recorded in experiment history. */
	struct ValidationReport
	{
		std::vector<Diagnostic> Items;

		void Add(ESeverity S, std::string Code, std::string Message) { Items.push_back({ S, std::move(Code), std::move(Message) }); }
		void Info(std::string Code, std::string Message) { Add(ESeverity::Info, std::move(Code), std::move(Message)); }
		void Warn(std::string Code, std::string Message) { Add(ESeverity::Warning, std::move(Code), std::move(Message)); }
		void Error(std::string Code, std::string Message) { Add(ESeverity::Error, std::move(Code), std::move(Message)); }

		bool HasErrors() const { for (const Diagnostic& D : Items) { if (D.Severity == ESeverity::Error) { return true; } } return false; }
		bool Ok() const { return !HasErrors(); }
		size_t Count(ESeverity S) const { size_t N = 0; for (const Diagnostic& D : Items) { N += (D.Severity == S) ? 1u : 0u; } return N; }
		bool HasCode(const std::string& Code) const { for (const Diagnostic& D : Items) { if (D.Code == Code) { return true; } } return false; }
		void Append(const ValidationReport& O) { Items.insert(Items.end(), O.Items.begin(), O.Items.end()); }

		std::string ToText() const
		{
			std::string S;
			for (const Diagnostic& D : Items) { S += Format("[%s] %s: %s\n", ToString(D.Severity), D.Code.c_str(), D.Message.c_str()); }
			return S;
		}
	};
}
