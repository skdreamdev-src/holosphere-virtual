using UnrealBuildTool;
public class HoloProbeEditorTarget : TargetRules
{
	public HoloProbeEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("HoloProbe");
	}
}
