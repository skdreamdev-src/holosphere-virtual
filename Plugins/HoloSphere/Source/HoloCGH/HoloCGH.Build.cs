using UnrealBuildTool;

// HoloCGH: computer-generated holography: Fourier/Fresnel holograms, Gerchberg-Saxton, encoding, reconstruction.
// Engine-agnostic science code lives in Public/Science + Private/Science (ADR-010) and is also compiled by
// Tools/Build/run_standalone_tests.ps1. No CoreUObject/Engine dependency: solvers cannot see actors or widgets.
public class HoloCGH : ModuleRules
{
	public HoloCGH(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		FPSemantics = FPSemanticsMode.Precise; // ADR-011
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "HoloCore", "HoloWaveOptics" });
	}
}
