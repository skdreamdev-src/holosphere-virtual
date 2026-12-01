// HOLOSPHERE VIRTUAL - picture targets for the hologram studio: original vector artwork (Project-Original).
// Engine-agnostic (ADR-010). Scenes are drawn from simple primitives (ellipses, tapered curved tubes, polygons) at any
// resolution with anti-aliasing, so the same picture is available for every hologram size. Brightness encodes depth:
// far scenery is dim, the nearest animals are brightest, and dark outlines keep overlapping animals apart.
#pragma once

#include <string>
#include <vector>

#ifndef HOLOCGH_API
#define HOLOCGH_API
#endif

namespace holo::cgh
{
	struct SceneTargetInfo
	{
		std::string Id;          // request id, e.g. "wild_world"
		std::string DisplayName; // UI label
		std::string Description;
	};

	/** The built-in picture targets: wild_world (dinosaurs), t_rex, savanna (wild animals). */
	HOLOCGH_API const std::vector<SceneTargetInfo>& SceneTargets();

	/**
	 * Renders a picture target into an N x N intensity image in [0, 1] (row-major; row 0 is the bottom, +y up, the
	 * convention of the other targets). Returns false (Out untouched) for an unknown id or N < 16.
	 */
	HOLOCGH_API bool RenderSceneTarget(const std::string& Id, int N, std::vector<double>& Out);
}
