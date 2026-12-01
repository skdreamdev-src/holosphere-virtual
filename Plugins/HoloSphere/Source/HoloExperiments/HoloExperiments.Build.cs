using UnrealBuildTool;

// HoloExperiments: turns a design snapshot + run request into solver inputs, runs the CPU reference solvers,
// builds immutable result snapshots and experiment records (hashes, metrics, validation state), parameter sweeps,
// run comparison and report export (Markdown / CSV / JSON). No Engine dependency: testable headless.
public class HoloExperiments : ModuleRules
{
	public HoloExperiments(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		FPSemantics = FPSemanticsMode.Precise; // ADR-011
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "Json", "HoloCore", "HoloDeviceDesigner",
			"HoloOptics", "HoloWaveOptics", "HoloCGH", "HoloDisplayResearch"
		});
	}
}
