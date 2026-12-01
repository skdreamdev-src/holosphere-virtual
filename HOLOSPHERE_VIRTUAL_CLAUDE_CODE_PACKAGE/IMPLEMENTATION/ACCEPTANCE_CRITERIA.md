# Product Acceptance Criteria

## Application
- Opens into a stable project workspace.
- Desktop and laboratory modes operate on the same project data.
- User can create, save, close and reopen a project.
- Long-running tasks do not freeze the game thread.
- Errors and warnings are actionable.

## Scientific
- Units, sampling and solver assumptions are visible.
- CPU reference tests cover each implemented algorithm.
- Invalid inputs are rejected with useful messages.
- Scientific outputs are immutable snapshots.
- Cinematic presentation does not modify data.
- GPU results are compared against CPU reference.

## Assets
- Every custom model has a source Blender file and export.
- Every external model has verified license metadata.
- Models pass scale, pivot, normals, collision, LOD and import checks.
- No unlicensed or branded copy assets.

## Audio
- Separate mix controls and master mute.
- Narration has captions/text equivalent.
- No sudden excessive peaks or intrusive loops.
- Spatial zones transition smoothly.

## Release
- Clean machine/package test.
- Versioned project schema.
- User guide and troubleshooting guide.
- License and third-party notices included.
