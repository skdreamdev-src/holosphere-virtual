using UnrealBuildTool;

// HoloCompute: GPU backend (Milestone 06). Implements holo::wave's GPU propagator contract with UE Render Dependency
// Graph compute passes (float32 Stockham FFT). Registered at PostConfigInit so the global shaders are discovered.
public class HoloCompute : ModuleRules
{
	public HoloCompute(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "HoloCore", "HoloWaveOptics" });
		PrivateDependencyModuleNames.AddRange(new string[] { "CoreUObject", "Engine", "RenderCore", "RHI", "Projects" });
	}
}
