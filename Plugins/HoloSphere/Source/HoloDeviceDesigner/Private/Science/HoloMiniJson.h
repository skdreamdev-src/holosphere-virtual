// HOLOSPHERE VIRTUAL - minimal strict JSON reader (RFC 8259) for glTF import (private, engine-agnostic, no exceptions).
// Depth-limited recursive descent; numbers via std::from_chars (locale-independent).
#pragma once

#include <charconv>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace holo::mesh::json
{
	struct Value
	{
		enum class EType : uint8_t { Null, Bool, Number, String, Array, Object };
		EType Type = EType::Null;
		bool Bool = false;
		double Number = 0.0;
		std::string String;
		std::vector<Value> Items;      // array elements, or object member values
		std::vector<std::string> Keys; // object member names (parallel to Items)

		bool IsObject() const { return Type == EType::Object; }
		bool IsArray() const { return Type == EType::Array; }
		bool IsNumber() const { return Type == EType::Number; }
		bool IsString() const { return Type == EType::String; }

		const Value* Find(const char* Key) const
		{
			if (Type != EType::Object) { return nullptr; }
			for (size_t I = 0; I < Keys.size(); ++I) { if (Keys[I] == Key) { return &Items[I]; } }
			return nullptr;
		}
		/** Non-negative integer member; Default when absent; false (Out untouched) when present but not an index. */
		bool GetIndex(const char* Key, int64_t& Out, int64_t Default = -1) const
		{
			const Value* V = Find(Key);
			if (!V) { Out = Default; return true; }
			if (!V->IsNumber() || V->Number < 0 || V->Number > 9.0e15 || V->Number != static_cast<double>(static_cast<int64_t>(V->Number))) { return false; }
			Out = static_cast<int64_t>(V->Number);
			return true;
		}
		double GetNumber(const char* Key, double Default) const
		{
			const Value* V = Find(Key);
			return V && V->IsNumber() ? V->Number : Default;
		}
		std::string GetString(const char* Key) const
		{
			const Value* V = Find(Key);
			return V && V->IsString() ? V->String : std::string();
		}
	};

	class Reader
	{
	public:
		Reader(const char* Begin, size_t Size) : P(Begin), End(Begin + Size) {}

		bool Parse(Value& Out, std::string& Error)
		{
			if (End - P >= 3 && static_cast<uint8_t>(P[0]) == 0xEF && static_cast<uint8_t>(P[1]) == 0xBB && static_cast<uint8_t>(P[2]) == 0xBF) { P += 3; }
			SkipWs();
			if (!ParseValue(Out, 0)) { Error = Err; return false; }
			SkipWs();
			while (P < End && *P == '\0') { ++P; } // GLB JSON chunks may be padded with spaces or zeros
			SkipWs();
			if (P != End) { Error = "Unexpected text after the JSON document."; return false; }
			return true;
		}

	private:
		const char* P;
		const char* End;
		std::string Err;
		static constexpr int kMaxDepth = 128;

		bool Fail(const char* Msg) { if (Err.empty()) { Err = Msg; } return false; }
		void SkipWs() { while (P < End && (*P == ' ' || *P == '\t' || *P == '\n' || *P == '\r')) { ++P; } }
		bool Literal(const char* L)
		{
			const size_t N = std::strlen(L);
			if (static_cast<size_t>(End - P) < N || std::memcmp(P, L, N) != 0) { return Fail("Invalid JSON literal."); }
			P += N;
			return true;
		}

		static void AppendUtf8(std::string& S, uint32_t Cp)
		{
			if (Cp < 0x80) { S += static_cast<char>(Cp); }
			else if (Cp < 0x800) { S += static_cast<char>(0xC0 | (Cp >> 6)); S += static_cast<char>(0x80 | (Cp & 0x3F)); }
			else if (Cp < 0x10000) { S += static_cast<char>(0xE0 | (Cp >> 12)); S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F)); S += static_cast<char>(0x80 | (Cp & 0x3F)); }
			else { S += static_cast<char>(0xF0 | (Cp >> 18)); S += static_cast<char>(0x80 | ((Cp >> 12) & 0x3F)); S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F)); S += static_cast<char>(0x80 | (Cp & 0x3F)); }
		}

		bool Hex4(uint32_t& Out)
		{
			if (End - P < 4) { return Fail("Truncated \\u escape."); }
			Out = 0;
			for (int I = 0; I < 4; ++I)
			{
				const char C = *P++;
				Out <<= 4;
				if (C >= '0' && C <= '9') { Out |= static_cast<uint32_t>(C - '0'); }
				else if (C >= 'a' && C <= 'f') { Out |= static_cast<uint32_t>(C - 'a' + 10); }
				else if (C >= 'A' && C <= 'F') { Out |= static_cast<uint32_t>(C - 'A' + 10); }
				else { return Fail("Invalid \\u escape."); }
			}
			return true;
		}

		bool ParseString(std::string& Out)
		{
			++P; // opening quote
			while (P < End)
			{
				const char C = *P++;
				if (C == '"') { return true; }
				if (static_cast<uint8_t>(C) < 0x20) { return Fail("Control character inside a JSON string."); }
				if (C != '\\') { Out += C; continue; }
				if (P >= End) { break; }
				const char E = *P++;
				switch (E)
				{
				case '"': Out += '"'; break;
				case '\\': Out += '\\'; break;
				case '/': Out += '/'; break;
				case 'b': Out += '\b'; break;
				case 'f': Out += '\f'; break;
				case 'n': Out += '\n'; break;
				case 'r': Out += '\r'; break;
				case 't': Out += '\t'; break;
				case 'u':
				{
					uint32_t Cp = 0;
					if (!Hex4(Cp)) { return false; }
					if (Cp >= 0xD800 && Cp <= 0xDBFF)
					{
						uint32_t Lo = 0;
						if (End - P < 6 || P[0] != '\\' || P[1] != 'u') { return Fail("Unpaired surrogate in a JSON string."); }
						P += 2;
						if (!Hex4(Lo)) { return false; }
						if (Lo < 0xDC00 || Lo > 0xDFFF) { return Fail("Unpaired surrogate in a JSON string."); }
						Cp = 0x10000 + ((Cp - 0xD800) << 10) + (Lo - 0xDC00);
					}
					else if (Cp >= 0xDC00 && Cp <= 0xDFFF) { return Fail("Unpaired surrogate in a JSON string."); }
					AppendUtf8(Out, Cp);
					break;
				}
				default: return Fail("Invalid escape in a JSON string.");
				}
			}
			return Fail("Unterminated JSON string.");
		}

		bool ParseNumber(double& Out)
		{
			const char* S = P;
			if (P < End && *P == '-') { ++P; }
			if (P >= End || !(*P >= '0' && *P <= '9')) { return Fail("Invalid JSON number."); }
			if (*P == '0') { ++P; } else { while (P < End && *P >= '0' && *P <= '9') { ++P; } }
			if (P < End && *P == '.')
			{
				++P;
				if (P >= End || !(*P >= '0' && *P <= '9')) { return Fail("Invalid JSON number."); }
				while (P < End && *P >= '0' && *P <= '9') { ++P; }
			}
			if (P < End && (*P == 'e' || *P == 'E'))
			{
				++P;
				if (P < End && (*P == '+' || *P == '-')) { ++P; }
				if (P >= End || !(*P >= '0' && *P <= '9')) { return Fail("Invalid JSON number."); }
				while (P < End && *P >= '0' && *P <= '9') { ++P; }
			}
			const auto Res = std::from_chars(S, P, Out);
			if (Res.ec != std::errc() || Res.ptr != P) { return Fail("JSON number out of range."); }
			return true;
		}

		bool ParseValue(Value& V, int Depth)
		{
			if (Depth > kMaxDepth) { return Fail("JSON nesting is too deep."); }
			if (P >= End) { return Fail("Unexpected end of JSON."); }
			switch (*P)
			{
			case '{':
			{
				V.Type = Value::EType::Object;
				++P;
				SkipWs();
				if (P < End && *P == '}') { ++P; return true; }
				for (;;)
				{
					SkipWs();
					if (P >= End || *P != '"') { return Fail("Expected a member name in a JSON object."); }
					std::string Key;
					if (!ParseString(Key)) { return false; }
					SkipWs();
					if (P >= End || *P != ':') { return Fail("Expected ':' in a JSON object."); }
					++P;
					SkipWs();
					V.Keys.push_back(std::move(Key));
					V.Items.emplace_back();
					if (!ParseValue(V.Items.back(), Depth + 1)) { return false; }
					SkipWs();
					if (P < End && *P == ',') { ++P; continue; }
					if (P < End && *P == '}') { ++P; return true; }
					return Fail("Expected ',' or '}' in a JSON object.");
				}
			}
			case '[':
			{
				V.Type = Value::EType::Array;
				++P;
				SkipWs();
				if (P < End && *P == ']') { ++P; return true; }
				for (;;)
				{
					SkipWs();
					V.Items.emplace_back();
					if (!ParseValue(V.Items.back(), Depth + 1)) { return false; }
					SkipWs();
					if (P < End && *P == ',') { ++P; continue; }
					if (P < End && *P == ']') { ++P; return true; }
					return Fail("Expected ',' or ']' in a JSON array.");
				}
			}
			case '"': V.Type = Value::EType::String; return ParseString(V.String);
			case 't': V.Type = Value::EType::Bool; V.Bool = true; return Literal("true");
			case 'f': V.Type = Value::EType::Bool; V.Bool = false; return Literal("false");
			case 'n': V.Type = Value::EType::Null; return Literal("null");
			default: V.Type = Value::EType::Number; return ParseNumber(V.Number);
			}
		}
	};
}
