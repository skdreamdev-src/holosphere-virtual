using UnrealBuildTool;

// Thin game module: wires the HoloSphere plugin services, desktop shell and laboratory together at startup.
public class HoloSphereVirtual : ModuleRules
{
	public HoloSphereVirtual(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "HoloCore", "HoloLaboratory" });
	}
}
