// OBJ model import parser (Milestone 08 model import).
#include "Science/HoloTest.h"

#include "Science/HoloObjImport.h"

using holo::mesh::MeshData;
using holo::mesh::ParseObj;

HOLO_TEST(Designer, ObjParsesTrianglesQuadsAndNegativeIndices)
{
	const std::string Obj =
		"# unit quad in the YZ plane + one triangle with relative indices\n"
		"v 0 -0.01 0\nv 0 0.01 0\nv 0 0.01 0.02\nv 0 -0.01 0.02\n"
		"vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
		"vn 1 0 0\n"
		"usemtl Body\ng part\n"
		"f 1/1/1 2/2/1 3/3/1 4/4/1\n"
		"v 0.01 0 0\nv 0.01 0.01 0\nv 0.01 0 0.01\n"
		"f -3 -2 -1\n";
	MeshData M;
	const holo::ValidationReport R = ParseObj(Obj, M);
	HOLO_CHECK_MSG(R.Ok(), "%s", R.ToText().c_str());
	HOLO_CHECK(M.NumTriangles() == 3);                    // quad fan -> 2, plus 1
	HOLO_CHECK(M.Positions.size() == 7);                  // 4 quad corners + 3 triangle corners
	HOLO_CHECK(R.HasCode("mesh.obj.ignored"));            // usemtl / g reported, not silently dropped
	HOLO_CHECK_NEAR(M.Extent().Y, 0.02, 1e-15);
	HOLO_CHECK_NEAR(M.Extent().Z, 0.02, 1e-15);
	HOLO_CHECK_NEAR(M.Normals[0].X, 1.0, 1e-15);          // file normal kept
	HOLO_CHECK_NEAR(M.V[2], 0.0, 1e-15);                  // V flipped to image convention (1 - v)
	// Triangle without normals (in the x = 0.01 plane, edges +Y then +Z) gets the unit face normal +X.
	HOLO_CHECK_NEAR(M.Normals[4].X, 1.0, 1e-12);
}

HOLO_TEST(Designer, ObjRejectsMalformedAndUnsafeInput)
{
	MeshData M;
	HOLO_CHECK(ParseObj("v 0 0\nf 1 1 1\n", M).HasCode("mesh.obj.vertex"));
	HOLO_CHECK(ParseObj("v 0 0 nan\n", M).HasCode("mesh.obj.vertex"));
	HOLO_CHECK(ParseObj("v 0 0 0\nv 1 0 0\nf 1 2 7\n", M).HasCode("mesh.obj.index"));
	HOLO_CHECK(ParseObj("v 0 0 0\nv 1 0 0\nf 1 2\n", M).HasCode("mesh.obj.face"));
	HOLO_CHECK(ParseObj("# nothing\nv 0 0 0\n", M).HasCode("mesh.obj.empty"));
	HOLO_CHECK(ParseObj("v 0 0 0\nv 10 0 0\nv 0 10 0\nf 1 2 3\n", M).HasCode("mesh.obj.too_big")); // 10 m: wrong units
	HOLO_CHECK(M.Indices.empty());                                                                   // nothing kept on error
	holo::mesh::ObjLimits Small;
	Small.MaxTriangles = 1;
	HOLO_CHECK(ParseObj("v 0 0 0\nv 0.1 0 0\nv 0 0.1 0\nv 0.1 0.1 0\nf 1 2 3\nf 2 4 3\n", M, Small).HasCode("mesh.obj.too_many_triangles"));
	const holo::ValidationReport Large = ParseObj("v 0 0 0\nv 0.8 0 0\nv 0 0.8 0\nf 1 2 3\n", M);
	HOLO_CHECK(Large.Ok() && Large.HasCode("mesh.obj.large"));                                       // warning, still usable
}
