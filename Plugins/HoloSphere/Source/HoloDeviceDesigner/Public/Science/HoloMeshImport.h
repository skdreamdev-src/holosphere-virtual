// HOLOSPHERE VIRTUAL - user model import beyond OBJ: glTF 2.0 (.gltf / .glb) and binary FBX (.fbx).
// Engine-agnostic (ADR-010). Geometry only: positions, normals and the first UV set of triangle meshes, with the node
// hierarchy applied. Materials, textures, cameras, lights, animation and skinning are ignored (info diagnostic).
//
// Frames. Every format is converted to the component frame used by OBJ: metres, right-handed, +Z up, +X along the
// optical axis, origin at the base of the mount.
//  * glTF: metres, +Y up, the asset's front faces +Z (glTF 2.0 spec section 3.4) -> (x, -z, y).
//  * FBX: the axis system and unit stored in GlobalSettings (UpAxis/FrontAxis/CoordAxis with signs, UnitScaleFactor in
//    centimetres per unit). Up -> +Z, front (towards the viewer) -> -Y, coord (right) -> +X; so a model exported from
//    a Z-up tool with its optical axis along +X arrives unchanged whatever export axis setting was used.
#pragma once

#include "Science/HoloObjImport.h"

#include <functional>

namespace holo::mesh
{
	/** Loads an external resource referenced by a model file (glTF buffer URI). Returns false with Error set when refused. */
	using ResourceResolver = std::function<bool(const std::string& Uri, std::vector<uint8_t>& Out, std::string& Error)>;

	/**
	 * Shared post-processing: normals for corners without one, bounds, size limits. Diagnostic codes are
	 * <Prefix>.empty / .too_big / .large / .tiny. Clears Out on error.
	 */
	HOLODEVICEDESIGNER_API void FinalizeMesh(MeshData& Out, const ObjLimits& Limits, ValidationReport& R, const std::string& Prefix, const char* UnitsHint);

	/** glTF 2.0, either JSON (.gltf) or binary container (.glb, detected by its magic). Codes mesh.gltf.*. */
	HOLODEVICEDESIGNER_API ValidationReport ParseGltf(const uint8_t* Data, size_t Size, const ResourceResolver& Resolve, MeshData& Out, const ObjLimits& Limits = ObjLimits());

	/** Binary FBX (7.x, 32- and 64-bit node records, zlib-compressed arrays). ASCII FBX is refused. Codes mesh.fbx.*. */
	HOLODEVICEDESIGNER_API ValidationReport ParseFbx(const uint8_t* Data, size_t Size, MeshData& Out, const ObjLimits& Limits = ObjLimits());

	/** File extensions accepted by ParseModelFile, lower case with the dot. */
	HOLODEVICEDESIGNER_API const std::vector<std::string>& SupportedModelExtensions();

	/** Picks the parser from the file name's extension (case-insensitive). Unknown extensions give mesh.format. */
	HOLODEVICEDESIGNER_API ValidationReport ParseModelFile(const std::string& FileName, const uint8_t* Data, size_t Size, const ResourceResolver& Resolve, MeshData& Out, const ObjLimits& Limits = ObjLimits());
}
