using UnrealBuildTool;

public class HoloSphereVirtualEditorTarget : TargetRules
{
	public HoloSphereVirtualEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("HoloSphereVirtual");
	}
}
