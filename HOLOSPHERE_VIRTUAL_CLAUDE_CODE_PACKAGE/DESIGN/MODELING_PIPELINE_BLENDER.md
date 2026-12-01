# Blender Procedural Modeling Pipeline

## Automation
Claude Code should create and run Blender Python (`bpy`) scripts to build original models, assign materials, generate UVs where required, create LOD variants where practical, configure pivots and export assets.

## Standards
- Units: metric; agree scale with UE import convention during audit.
- Naming: `SM_HV_<Category>_<AssetName>_01`, `M_HV_<Name>`, `MI_HV_<Name>`, `T_HV_<Name>`.
- Apply transforms before export unless animation requires otherwise.
- Clean topology; no accidental non-manifold geometry on closed assets.
- Consistent normals, bevel widths and realistic material roughness.
- UVs for textured assets; sensible texel density.
- Collision meshes for interactive props.
- Pivots at functional attachment points.
- LODs and texture sizes matched to screen size.
- Export a preview render and metadata record for every custom asset.

## Export and validation
Use FBX or glTF according to the tested UE pipeline. Validate scale, orientation, materials, pivots, collision, naming and LODs in a small import test before batch production.
