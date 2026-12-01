using UnrealBuildTool;

// HoloDeviceDesigner: virtual component placement rules, ports/connections, layout validation, snapping/alignment,
// duplication, groups and presets. Operates on the HoloCore project model; no Engine dependency (testable headless).
public class HoloDeviceDesigner : ModuleRules
{
	public HoloDeviceDesigner(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		FPSemantics = FPSemanticsMode.Precise; // ADR-011
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "Json", "HoloCore" });
	}
}
