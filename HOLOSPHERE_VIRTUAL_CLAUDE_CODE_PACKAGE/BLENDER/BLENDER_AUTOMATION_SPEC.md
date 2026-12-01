# Blender Automation Specification

Claude Code creates Python scripts using `bpy` to generate procedural models. Each task should be reproducible and idempotent.

## Script inputs
Asset ID, dimensions, variant, material palette, detail level, export path, preview path, Blender version and target UE import convention.

## Script outputs
`.blend` source, export file, preview render, asset metadata JSON, optional collision mesh and validation report.

## Quality gates
Check dimensions, object names, transforms, mesh normals, non-manifold edges where relevant, UV presence, material slots, polygon count, pivot, collision and export existence. Run a small UE import validation before producing a batch.

## Failure behavior
Fail loudly if required Blender version or export operator is unavailable. Never silently omit a mesh or material.
