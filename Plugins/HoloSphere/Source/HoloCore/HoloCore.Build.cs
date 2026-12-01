using UnrealBuildTool;

// HoloCore: units, stable IDs, project model, JSON persistence, schema migration, component catalogue,
// undo/redo and the engine-agnostic science foundation (Public/Science, ADR-010).
// Core-only by design (no CoreUObject/Engine): numerical truth cannot depend on actors, widgets or materials.
public class HoloCore : ModuleRules
{
	public HoloCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		FPSemantics = FPSemanticsMode.Precise; // ADR-011: reproducible IEEE semantics in every target
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "Json" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Projects" });
		// Canonical data files are read at runtime: stage them with packaged builds.
		RuntimeDependencies.Add(System.IO.Path.Combine(PluginDirectory, "Resources", "Data", "*.json"));
	}
}
