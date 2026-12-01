#include "Science/HoloObjImport.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <tuple>

namespace holo::mesh
{
	namespace obj_detail
	{
		/** Parses a double; false when the token is not a finite number. */
		bool ParseNumber(const char*& P, double& Out)
		{
			while (*P == ' ' || *P == '\t') { ++P; }
			char* End = nullptr;
			Out = std::strtod(P, &End);
			if (End == P) { return false; }
			P = End;
			return std::isfinite(Out);
		}

		/** Resolves a 1-based (or negative, relative) OBJ index to 0-based; -1 when invalid. */
		long Resolve(long Index, size_t Count)
		{
			if (Index > 0) { return Index <= static_cast<long>(Count) ? Index - 1 : -1; }
			if (Index < 0) { const long R = static_cast<long>(Count) + Index; return R >= 0 ? R : -1; }
			return -1;
		}
	}

	ValidationReport ParseObj(const std::string& Text, MeshData& Out, const ObjLimits& Limits)
	{
		using namespace obj_detail;
		ValidationReport R;
		Out = MeshData();
		if (Text.size() > Limits.MaxBytes)
		{
			R.Error("mesh.obj.too_large", Format("The OBJ file is larger than %zu MB.", Limits.MaxBytes / (1024 * 1024)));
			return R;
		}
		std::vector<Vec3> P, N;
		std::vector<std::pair<double, double>> T;
		std::map<std::tuple<long, long, long>, uint32_t> CornerIndex;
		bool bHasNormals = false;
		bool bIgnoredNotified = false;
		size_t LineNo = 0, Pos = 0;
		while (Pos < Text.size())
		{
			size_t End = Text.find('\n', Pos);
			if (End == std::string::npos) { End = Text.size(); }
			std::string Line = Text.substr(Pos, End - Pos);
			Pos = End + 1;
			++LineNo;
			if (!Line.empty() && Line.back() == '\r') { Line.pop_back(); }
			const char* C = Line.c_str();
			while (*C == ' ' || *C == '\t') { ++C; }
			if (*C == '\0' || *C == '#') { continue; }
			if (C[0] == 'v' && (C[1] == ' ' || C[1] == '\t'))
			{
				const char* Q = C + 1;
				double X, Y, Z;
				if (!ParseNumber(Q, X) || !ParseNumber(Q, Y) || !ParseNumber(Q, Z))
				{
					R.Error("mesh.obj.vertex", Format("Line %zu: a vertex needs three finite numbers.", LineNo));
					return R;
				}
				P.push_back(Vec3(X, Y, Z));
			}
			else if (C[0] == 'v' && C[1] == 't')
			{
				const char* Q = C + 2;
				double A = 0, B = 0;
				if (!ParseNumber(Q, A)) { R.Error("mesh.obj.uv", Format("Line %zu: invalid texture coordinate.", LineNo)); return R; }
				ParseNumber(Q, B);
				T.emplace_back(A, B);
			}
			else if (C[0] == 'v' && C[1] == 'n')
			{
				const char* Q = C + 2;
				double X, Y, Z;
				if (!ParseNumber(Q, X) || !ParseNumber(Q, Y) || !ParseNumber(Q, Z))
				{
					R.Error("mesh.obj.normal", Format("Line %zu: a normal needs three finite numbers.", LineNo));
					return R;
				}
				N.push_back(Vec3(X, Y, Z));
				bHasNormals = true;
			}
			else if (C[0] == 'f' && (C[1] == ' ' || C[1] == '\t'))
			{
				std::vector<uint32_t> Poly;
				const char* Q = C + 1;
				while (*Q)
				{
					while (*Q == ' ' || *Q == '\t') { ++Q; }
					if (!*Q) { break; }
					long Vi = 0, Ti = 0, Ni = 0;
					char* E = nullptr;
					Vi = std::strtol(Q, &E, 10);
					if (E == Q) { R.Error("mesh.obj.face", Format("Line %zu: malformed face.", LineNo)); return R; }
					Q = E;
					if (*Q == '/')
					{
						++Q;
						if (*Q != '/') { Ti = std::strtol(Q, &E, 10); Q = E; }
						if (*Q == '/') { ++Q; Ni = std::strtol(Q, &E, 10); Q = E; }
					}
					const long V = Resolve(Vi, P.size());
					const long Tt = Ti ? Resolve(Ti, T.size()) : -1;
					const long Nn = Ni ? Resolve(Ni, N.size()) : -1;
					if (V < 0 || (Ti && Tt < 0) || (Ni && Nn < 0))
					{
						R.Error("mesh.obj.index", Format("Line %zu: a face refers to a vertex, texture coordinate or normal that does not exist.", LineNo));
						return R;
					}
					const auto Key = std::make_tuple(V, Tt, Nn);
					auto It = CornerIndex.find(Key);
					uint32_t Index;
					if (It == CornerIndex.end())
					{
						Index = static_cast<uint32_t>(Out.Positions.size());
						Out.Positions.push_back(P[static_cast<size_t>(V)]);
						Out.Normals.push_back(Nn >= 0 ? N[static_cast<size_t>(Nn)] : Vec3());
						Out.U.push_back(Tt >= 0 ? T[static_cast<size_t>(Tt)].first : 0.0);
						Out.V.push_back(Tt >= 0 ? 1.0 - T[static_cast<size_t>(Tt)].second : 0.0);
						CornerIndex.emplace(Key, Index);
					}
					else
					{
						Index = It->second;
					}
					Poly.push_back(Index);
					while (*Q && *Q != ' ' && *Q != '\t') { ++Q; }
				}
				if (Poly.size() < 3) { R.Error("mesh.obj.face", Format("Line %zu: a face needs at least three vertices.", LineNo)); return R; }
				for (size_t K = 1; K + 1 < Poly.size(); ++K)
				{
					Out.Indices.push_back(Poly[0]);
					Out.Indices.push_back(Poly[K]);
					Out.Indices.push_back(Poly[K + 1]);
				}
				if (Out.NumTriangles() > Limits.MaxTriangles)
				{
					R.Error("mesh.obj.too_many_triangles", Format("The model has more than %zu triangles; simplify it first.", Limits.MaxTriangles));
					Out = MeshData();
					return R;
				}
			}
			else if (!bIgnoredNotified)
			{
				bIgnoredNotified = true;
				R.Info("mesh.obj.ignored", "Materials, groups, smoothing and curves are ignored; the model is shown with the instrument material.");
			}
		}
		if (Out.Indices.empty())
		{
			R.Error("mesh.obj.empty", "The OBJ file contains no faces.");
			Out = MeshData();
			return R;
		}
		// Flat normals for corners without file normals.
		if (!bHasNormals || [&]() { for (const Vec3& Nv : Out.Normals) { if (Nv.LengthSquared() == 0.0) { return true; } } return false; }())
		{
			std::vector<Vec3> Acc(Out.Positions.size());
			for (size_t I = 0; I + 2 < Out.Indices.size(); I += 3)
			{
				const Vec3& A = Out.Positions[Out.Indices[I]];
				const Vec3& B = Out.Positions[Out.Indices[I + 1]];
				const Vec3& Cc = Out.Positions[Out.Indices[I + 2]];
				const Vec3 Fn = (B - A).Cross(Cc - A);
				for (int K = 0; K < 3; ++K) { Acc[Out.Indices[I + K]] += Fn; }
			}
			for (size_t I = 0; I < Out.Normals.size(); ++I)
			{
				if (Out.Normals[I].LengthSquared() == 0.0)
				{
					Vec3 Nrm(0, 0, 1);
					Acc[I].TryNormalized(Nrm);
					Out.Normals[I] = Nrm;
				}
			}
		}
		Out.BoundsMin = Out.BoundsMax = Out.Positions[0];
		for (const Vec3& V : Out.Positions)
		{
			Out.BoundsMin = Vec3(std::fmin(Out.BoundsMin.X, V.X), std::fmin(Out.BoundsMin.Y, V.Y), std::fmin(Out.BoundsMin.Z, V.Z));
			Out.BoundsMax = Vec3(std::fmax(Out.BoundsMax.X, V.X), std::fmax(Out.BoundsMax.Y, V.Y), std::fmax(Out.BoundsMax.Z, V.Z));
		}
		const Vec3 Ext = Out.Extent();
		const double Largest = std::fmax(Ext.X, std::fmax(Ext.Y, Ext.Z));
		if (Largest > Limits.MaxExtentM)
		{
			R.Error("mesh.obj.too_big", Format("The model is %.3g m across (limit %.3g m). OBJ files are read in metres: export in metres or scale the model.", Largest, Limits.MaxExtentM));
			Out = MeshData();
			return R;
		}
		if (Largest > Limits.WarnExtentM)
		{
			R.Warn("mesh.obj.large", Format("The model is %.3g m across, large for a bench component (check that it was exported in metres).", Largest));
		}
		if (Largest < 1e-4)
		{
			R.Warn("mesh.obj.tiny", "The model is smaller than 0.1 mm (check that it was exported in metres, not kilometres).");
		}
		return R;
	}
}
