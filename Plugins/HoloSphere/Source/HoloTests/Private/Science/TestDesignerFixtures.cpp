// Real exporter output: Tests/Fixtures/Models (Tools/Blender/make_import_fixtures.py). One asymmetric part exported
// as FBX with three export settings, glTF binary, glTF + external .bin and OBJ must give the same component-frame
// bounds. The directory comes from HOLO_FIXTURE_DIR (set by Tools/Build/run_standalone_tests.ps1); without it the test
// records a note and checks nothing (the Unreal suite covers the same files through FHoloModelImport).
#include "Science/HoloTest.h"

#include "Science/HoloMeshImport.h"

#include <cstdlib>
#include <fstream>
#include <iterator>

namespace
{
	std::string FixtureDir()
	{
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4996) // getenv: read-only use, no buffer involved
#endif
		const char* Env = std::getenv("HOLO_FIXTURE_DIR");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
		return Env ? std::string(Env) + "/Models/" : std::string();
	}

	bool ReadAll(const std::string& Path, std::vector<uint8_t>& Out)
	{
		std::ifstream F(Path, std::ios::binary);
		if (!F) { return false; }
		Out.assign(std::istreambuf_iterator<char>(F), std::istreambuf_iterator<char>());
		return true;
	}
}

HOLO_TEST(Designer, ExporterFixturesAgreeAcrossFormats)
{
	const std::string Dir = FixtureDir();
	if (Dir.empty())
	{
		Ctx.Note("HOLO_FIXTURE_DIR not set: exporter fixtures skipped");
		return;
	}
	const char* Files[] = { "fixture_fbx_default.fbx", "fixture_fbx_zup_scale_all.fbx", "fixture_fbx_baked.fbx", "fixture.glb", "fixture_separate.gltf", "fixture.obj" };
	const holo::Vec3 Min(0.0, -0.010, 0.0), Max(0.040, 0.015, 0.020);
	for (const char* Name : Files)
	{
		std::vector<uint8_t> Bytes;
		if (!ReadAll(Dir + Name, Bytes))
		{
			HOLO_CHECK_MSG(false, "%s: missing fixture", Name);
			continue;
		}
		const holo::mesh::ResourceResolver Resolve = [&](const std::string& Uri, std::vector<uint8_t>& Out, std::string& Err)
		{
			if (Uri.find('/') != std::string::npos || Uri.find('\\') != std::string::npos) { Err = "only files next to the model"; return false; }
			return ReadAll(Dir + Uri, Out);
		};
		holo::mesh::MeshData M;
		const holo::ValidationReport R = holo::mesh::ParseModelFile(Name, Bytes.data(), Bytes.size(), Resolve, M);
		HOLO_CHECK_MSG(!R.HasErrors(), "%s: %s", Name, R.ToText().c_str());
		HOLO_CHECK_MSG(M.NumTriangles() == 36, "%s: %zu triangles", Name, M.NumTriangles());
		const double Tol = 1e-6; // float32 storage in the files
		HOLO_CHECK_MSG(std::fabs(M.BoundsMin.X - Min.X) < Tol && std::fabs(M.BoundsMin.Y - Min.Y) < Tol && std::fabs(M.BoundsMin.Z - Min.Z) < Tol &&
			std::fabs(M.BoundsMax.X - Max.X) < Tol && std::fabs(M.BoundsMax.Y - Max.Y) < Tol && std::fabs(M.BoundsMax.Z - Max.Z) < Tol,
			"%s: bounds (%.6f %.6f %.6f)-(%.6f %.6f %.6f)", Name, M.BoundsMin.X, M.BoundsMin.Y, M.BoundsMin.Z, M.BoundsMax.X, M.BoundsMax.Y, M.BoundsMax.Z);
		// Outward faces: the signed volume of a closed outward-wound mesh is positive (3 boxes: 4.0e-6 + 1.6e-6 + 6.4e-8 m^3).
		double Volume = 0.0;
		for (size_t I = 0; I + 2 < M.Indices.size(); I += 3)
		{
			Volume += M.Positions[M.Indices[I]].Dot(M.Positions[M.Indices[I + 1]].Cross(M.Positions[M.Indices[I + 2]])) / 6.0;
		}
		HOLO_CHECK_MSG(std::fabs(Volume - 5.664e-6) < 1e-9, "%s: signed volume %.4g m^3", Name, Volume);
	}
}
