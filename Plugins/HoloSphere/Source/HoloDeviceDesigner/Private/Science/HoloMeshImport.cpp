#include "Science/HoloMeshImport.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace holo::mesh
{
	void FinalizeMesh(MeshData& Out, const ObjLimits& Limits, ValidationReport& R, const std::string& Prefix, const char* UnitsHint)
	{
		if (Out.Indices.empty() || Out.Positions.empty())
		{
			R.Error(Prefix + ".empty", "The file contains no triangle faces.");
			Out = MeshData();
			return;
		}
		if (Out.Normals.size() != Out.Positions.size()) { Out.Normals.resize(Out.Positions.size()); }
		if (Out.U.size() != Out.Positions.size()) { Out.U.resize(Out.Positions.size(), 0.0); }
		if (Out.V.size() != Out.Positions.size()) { Out.V.resize(Out.Positions.size(), 0.0); }
		for (const Vec3& P : Out.Positions)
		{
			if (!P.IsFinite())
			{
				R.Error(Prefix + ".vertex", "The model contains a vertex that is not a finite number.");
				Out = MeshData();
				return;
			}
		}
		// Normals for corners without one (or with a non-finite one): area-weighted average of the adjacent faces.
		bool bNeedNormals = false;
		for (Vec3& N : Out.Normals)
		{
			if (!N.IsFinite()) { N = Vec3(); }
			if (N.LengthSquared() == 0.0) { bNeedNormals = true; }
		}
		if (bNeedNormals)
		{
			std::vector<Vec3> Acc(Out.Positions.size());
			for (size_t I = 0; I + 2 < Out.Indices.size(); I += 3)
			{
				const Vec3& A = Out.Positions[Out.Indices[I]];
				const Vec3& B = Out.Positions[Out.Indices[I + 1]];
				const Vec3& C = Out.Positions[Out.Indices[I + 2]];
				const Vec3 Fn = (B - A).Cross(C - A);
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
			R.Error(Prefix + ".too_big", Format("The model is %.3g m across (limit %.3g m). %s", Largest, Limits.MaxExtentM, UnitsHint));
			Out = MeshData();
			return;
		}
		if (Largest > Limits.WarnExtentM)
		{
			R.Warn(Prefix + ".large", Format("The model is %.3g m across, large for a bench component (check the export units).", Largest));
		}
		if (Largest < 1e-4)
		{
			R.Warn(Prefix + ".tiny", "The model is smaller than 0.1 mm (check the export units).");
		}
	}

	const std::vector<std::string>& SupportedModelExtensions()
	{
		static const std::vector<std::string> Ext = { ".obj", ".gltf", ".glb", ".fbx" };
		return Ext;
	}

	ValidationReport ParseModelFile(const std::string& FileName, const uint8_t* Data, size_t Size, const ResourceResolver& Resolve, MeshData& Out, const ObjLimits& Limits)
	{
		std::string Lower = FileName;
		std::transform(Lower.begin(), Lower.end(), Lower.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); });
		const size_t Dot = Lower.find_last_of('.');
		const std::string Ext = Dot == std::string::npos ? std::string() : Lower.substr(Dot);
		if (Ext == ".obj") { return ParseObj(std::string(reinterpret_cast<const char*>(Data), Size), Out, Limits); }
		if (Ext == ".gltf" || Ext == ".glb") { return ParseGltf(Data, Size, Resolve, Out, Limits); }
		if (Ext == ".fbx") { return ParseFbx(Data, Size, Out, Limits); }
		ValidationReport R;
		Out = MeshData();
		R.Error("mesh.format", "Supported model formats are Wavefront OBJ (.obj), glTF 2.0 (.gltf, .glb) and binary FBX (.fbx).");
		return R;
	}
}
