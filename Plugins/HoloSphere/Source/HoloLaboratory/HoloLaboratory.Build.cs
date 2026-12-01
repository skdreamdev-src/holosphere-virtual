using UnrealBuildTool;

// HoloLaboratory: the immersive desktop first-person research lab (ADR-012 Q2), its procedural construction from
// Resources/Data/lab_layout.json (ADR-014), bench actors synchronised with the project, station screens, the central
// chamber display, the guided demonstration, and the game mode / player controller that switch desktop <-> lab.
public class HoloLaboratory : ModuleRules
{
	public HoloLaboratory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "UMG", "Json",
			"HoloCore", "HoloServices", "HoloVisualization", "HoloUI", "HoloAudio", "ProceduralMeshComponent", "HeadMountedDisplay"
		});
	}
}
