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
		// Bundled narration voice (synthetic, Piper + CC0 voice model; provenance in voice_provenance.json), read as plain WAV files.
		RuntimeDependencies.Add("$(ProjectDir)/Art/Audio/Voice/*.wav", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Art/Audio/Voice/voice_provenance.json", StagedFileType.NonUFS);
		// Offline beginner guide and video guide, opened from Help (F1) and the first-start welcome panel.
		RuntimeDependencies.Add("$(ProjectDir)/Documentation/User/Guide/index.html", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Documentation/User/Guide/img/*.jpg", StagedFileType.NonUFS);
		RuntimeDependencies.Add("$(ProjectDir)/Documentation/User/Guide/video/*", StagedFileType.NonUFS);
	}
}
