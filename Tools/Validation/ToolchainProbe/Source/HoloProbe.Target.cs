using UnrealBuildTool;
public class HoloProbeTarget : TargetRules
{
	public HoloProbeTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("HoloProbe");
	}
}
