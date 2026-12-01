using UnrealBuildTool;

// Thin game module: wires the HoloSphere plugin services, desktop shell and laboratory together at startup.
public class HoloSphereVirtual : ModuleRules
{
	public HoloSphereVirtual(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "HoloCore", "HoloLaboratory" });
		// Licence notices and user documentation ship with the package (LICENSES/THIRD_PARTY_ASSET_POLICY.md).
		RuntimeDependencies.Add("$(ProjectDir)/ThirdPartyNotices.md", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Documentation/User/USER_GUIDE.md", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Documentation/User/TROUBLESHOOTING.md", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Documentation/User/NARRATION_SCRIPT.md", StagedFileType.NonUFS);
	}
}
