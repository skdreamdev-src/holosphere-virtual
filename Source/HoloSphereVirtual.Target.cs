using UnrealBuildTool;

public class HoloSphereVirtualTarget : TargetRules
{
	public HoloSphereVirtualTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("HoloSphereVirtual");
	}
}
