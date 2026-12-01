using UnrealBuildTool;

// HoloServices: application services shared by the desktop shell and the laboratory (SYSTEM_ARCHITECTURE layer 2):
// project lifecycle + autosave + undo/redo + selection, experiment orchestration (async), user settings, asset registry.
public class HoloServices : ModuleRules
{
	public HoloServices(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Json", "HoloCore", "HoloDeviceDesigner", "HoloExperiments", "HoloCompute" });
	}
}
