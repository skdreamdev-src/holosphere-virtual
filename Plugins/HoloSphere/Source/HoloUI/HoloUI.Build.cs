using UnrealBuildTool;

// HoloUI: Slate desktop shell and the in-world station panels (ADR-013). Calls services; owns no canonical data.
public class HoloUI : ModuleRules
{
	public HoloUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "Slate", "SlateCore", "InputCore",
			"HoloCore", "HoloServices", "HoloVisualization", "HoloDeviceDesigner", "HoloExperiments"
		});
	}
}
