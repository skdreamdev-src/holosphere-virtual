using UnrealBuildTool;

// HoloVisualization: scientific colour maps, legends, texture products, the single solver<->UE coordinate boundary
// (ADR-003), ray overlays and cinematic presentation layers. Reads immutable result snapshots; never modifies them.
public class HoloVisualization : ModuleRules
{
	public HoloVisualization(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		FPSemantics = FPSemanticsMode.Precise; // ADR-011
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "HoloCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ImageWrapper" });
	}
}
