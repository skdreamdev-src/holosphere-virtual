using UnrealBuildTool;

// HoloTests: developer-only automation tests (never shipped). Science tests in Private/Science are shared with the
// standalone runner; integration tests (persistence, services, UI/lab parity) are UE automation tests.
public class HoloTests : ModuleRules
{
	public HoloTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		FPSemantics = FPSemanticsMode.Precise; // ADR-011
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "Json",
			"HoloCore", "HoloOptics", "HoloWaveOptics", "HoloCGH", "HoloDisplayResearch", "HoloDeviceDesigner", "HoloServices", "HoloVisualization", "HoloExperiments", "HoloUI", "HoloAudio", "HoloLaboratory", "HoloCompute", "Slate", "SlateCore", "RHI"
		});
	}
}
