using UnrealBuildTool;

// HoloOptics: geometric ray optics (CPU reference).
// Engine-agnostic science code lives in Public/Science + Private/Science (ADR-010) and is also compiled by
// Tools/Build/run_standalone_tests.ps1. No CoreUObject/Engine dependency: solvers cannot see actors or widgets.
public class HoloOptics : ModuleRules
{
	public HoloOptics(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		FPSemantics = FPSemanticsMode.Precise; // ADR-011
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "HoloCore" });
	}
}
