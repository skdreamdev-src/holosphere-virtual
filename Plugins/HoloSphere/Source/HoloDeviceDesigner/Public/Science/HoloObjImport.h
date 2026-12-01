// HOLOSPHERE VIRTUAL - Wavefront OBJ parser for user-supplied component models (Milestone 08 "model import").
// Engine-agnostic (ADR-010). Geometry only: v / vt / vn / f (polygons fan-triangulated, negative indices supported);
// materials, groups and curves are ignored with an info diagnostic. Units are metres (the project convention).
#pragma once

#include "Science/HoloDiagnostics.h"
#include "Science/HoloScienceTypes.h"

#include <cstdint>
#include <string>
#include <vector>

#ifndef HOLODEVICEDESIGNER_API
#define HOLODEVICEDESIGNER_API
#endif

namespace holo::mesh
{
	struct ObjLimits
	{
		size_t MaxBytes = 64ull * 1024ull * 1024ull;
		size_t MaxTriangles = 500000;
		double MaxExtentM = 2.0;     // larger models are rejected (bench components are centimetre-scale)
		double WarnExtentM = 0.5;    // warn when a component model exceeds this size
	};

	/** Triangle mesh with one vertex per (position, uv, normal) corner combination. */
	struct MeshData
	{
		std::vector<Vec3> Positions;
		std::vector<Vec3> Normals;     // same size as Positions (computed per face when the file has none)
		std::vector<double> U, V;      // same size as Positions (0 when absent)
		std::vector<uint32_t> Indices; // 3 per triangle
		Vec3 BoundsMin, BoundsMax;

		size_t NumTriangles() const { return Indices.size() / 3; }
		Vec3 Extent() const { return BoundsMax - BoundsMin; }
	};

	/** Parses OBJ text. Errors (codes mesh.obj.*) leave Out empty; warnings are reported but the mesh is kept. */
	HOLODEVICEDESIGNER_API ValidationReport ParseObj(const std::string& Text, MeshData& Out, const ObjLimits& Limits = ObjLimits());
}
