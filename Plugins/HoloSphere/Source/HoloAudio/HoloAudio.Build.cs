using UnrealBuildTool;

// HoloAudio: cue playback by asset ID, mix buses (master/ambience/equipment/UI/music/voice), master mute, spatial
// ambience zones, music ducking under narration captions. Audio is never required to understand simulation state.
public class HoloAudio : ModuleRules
{
	public HoloAudio(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "HoloServices" });
	}
}
