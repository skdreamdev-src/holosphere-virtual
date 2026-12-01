// Device designer (Milestone 08) tests: layout validation, wave-chain building, editing operations, presets.
#include "CoreMinimal.h"
#include "HoloComponentCatalog.h"
#include "HoloEditHistory.h"
#include "HoloLayout.h"
#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

namespace HoloDesignerTestUtil
{
	static FHoloProject MakeChain(const FHoloComponentCatalog& Cat, bool bConnect)
	{
		FHoloProject P = FHoloProject::CreateNew(TEXT("chain"));
		FHoloLayoutOps::AddComponent(P, Cat, TEXT("source.plane_wave"), FVector3d(0, 0, 0.125), TEXT("Source"));
		FHoloLayoutOps::AddComponent(P, Cat, TEXT("plane.observation"), FVector3d(0.55, 0, 0.125), TEXT("Screen"));
		FHoloLayoutOps::AddComponent(P, Cat, TEXT("aperture.double_slit"), FVector3d(0.05, 0, 0.125), TEXT("Slits"));
		if (bConnect)
		{
			holo::ValidationReport R;
			FHoloLayoutOps::AutoConnectChain(P, Cat, R);
		}
		return P;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloWaveChainTest, "HoloSphere.DeviceDesigner.WaveChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloWaveChainTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	for (const bool bConnect : { false, true })
	{
		FHoloProject P = HoloDesignerTestUtil::MakeChain(Cat, bConnect);
		FHoloOpticalChain Chain;
		holo::ValidationReport R;
		TestTrue(*FString::Printf(TEXT("chain builds (connected=%d): %s"), bConnect, UTF8_TO_TCHAR(R.ToText().c_str())), FHoloLayoutValidator::BuildWaveChain(P, Cat, Chain, R));
		TestEqual(TEXT("3 elements"), Chain.Elements.Num(), 3);
		if (Chain.Elements.Num() == 3)
		{
			TestEqual(TEXT("order source"), Chain.Elements[0].TypeId, FString(TEXT("source.plane_wave")));
			TestEqual(TEXT("order slit"), Chain.Elements[1].TypeId, FString(TEXT("aperture.double_slit")));
			TestEqual(TEXT("slit distance"), Chain.Elements[1].DistanceFromPreviousM, 0.05, 1e-12);
			TestEqual(TEXT("screen distance"), Chain.Elements[2].DistanceFromPreviousM, 0.5, 1e-12);
		}
		TestEqual(TEXT("inferred flag"), Chain.bInferredFromGeometry, !bConnect);
		TestTrue(TEXT("valid for wave"), FHoloLayoutValidator::Validate(P, Cat, EHoloSolverDomain::Wave).Ok());
	}
	// Off-axis element.
	FHoloProject Off = HoloDesignerTestUtil::MakeChain(Cat, true);
	Off.Components[2].Transform.PositionM.Y = 0.003;
	holo::ValidationReport R1 = FHoloLayoutValidator::Validate(Off, Cat, EHoloSolverDomain::Wave);
	TestTrue(TEXT("off-axis rejected"), R1.HasCode("layout.not_coaxial"));
	// Align fixes it.
	TestEqual(TEXT("align"), FHoloLayoutOps::AlignToAxisOf(Off, { Off.Components[2].Id }, Off.Components[0].Id), 1);
	TestTrue(TEXT("aligned is valid"), FHoloLayoutValidator::Validate(Off, Cat, EHoloSolverDomain::Wave).Ok());
	// Mirror is not a wave component; two sources are rejected; missing detector is rejected.
	FHoloProject Bad = HoloDesignerTestUtil::MakeChain(Cat, false);
	FHoloLayoutOps::AddComponent(Bad, Cat, TEXT("mirror.plane"), FVector3d(0.3, 0, 0.125));
	TestTrue(TEXT("mirror rejected for wave"), FHoloLayoutValidator::Validate(Bad, Cat, EHoloSolverDomain::Wave).HasCode("layout.unsupported_in_domain"));
	FHoloLayoutOps::AddComponent(Bad, Cat, TEXT("source.gaussian"), FVector3d(-0.1, 0, 0.125));
	TestTrue(TEXT("two sources rejected"), FHoloLayoutValidator::Validate(Bad, Cat, EHoloSolverDomain::Wave).HasCode("layout.multiple_sources"));
	FHoloProject NoDet = FHoloProject::CreateNew(TEXT("x"));
	FHoloLayoutOps::AddComponent(NoDet, Cat, TEXT("source.plane_wave"), FVector3d::ZeroVector);
	TestTrue(TEXT("no detector (wave) is an error"), FHoloLayoutValidator::Validate(NoDet, Cat, EHoloSolverDomain::Wave).HasCode("layout.no_detector"));
	TestTrue(TEXT("no detector (ray) is a warning"), FHoloLayoutValidator::Validate(NoDet, Cat, EHoloSolverDomain::Ray).Ok());
	TestTrue(TEXT("empty layout has no source"), FHoloLayoutValidator::Validate(FHoloProject::CreateNew(TEXT("e")), Cat, EHoloSolverDomain::Ray).HasCode("layout.no_source"));
	// Backwards element.
	FHoloProject Back = HoloDesignerTestUtil::MakeChain(Cat, true);
	Back.Components[2].Transform.PositionM.X = 0.6; // slit now behind the screen in connection order
	TestTrue(TEXT("backwards rejected"), FHoloLayoutValidator::Validate(Back, Cat, EHoloSolverDomain::Wave).HasCode("layout.backwards"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloLayoutOpsTest, "HoloSphere.DeviceDesigner.EditingOperations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloLayoutOpsTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	TestEqual(TEXT("snap"), FHoloLayoutOps::Snap(FVector3d(0.1234, -0.0049, 0.126), 0.005), FVector3d(0.125, -0.005, 0.125));
	TestEqual(TEXT("snap disabled"), FHoloLayoutOps::Snap(FVector3d(0.1234, 0, 0), 0.0), FVector3d(0.1234, 0, 0));
	FHoloProject P = HoloDesignerTestUtil::MakeChain(Cat, false);
	TestFalse(TEXT("unknown type"), FHoloLayoutOps::AddComponent(P, Cat, TEXT("nope"), FVector3d::ZeroVector).IsValid());
	const FGuid Dup = FHoloLayoutOps::Duplicate(P, P.Components[2].Id, FVector3d(0.01, 0, 0));
	TestTrue(TEXT("duplicate"), Dup.IsValid() && P.FindComponent(Dup)->Label.EndsWith(TEXT("(copy)")));
	// Ports.
	holo::ValidationReport R;
	TestTrue(TEXT("connect"), FHoloLayoutOps::Connect(P, Cat, P.Components[0].Id, TEXT("beam_out"), P.Components[2].Id, TEXT("beam_in"), R));
	TestFalse(TEXT("input taken"), FHoloLayoutOps::Connect(P, Cat, Dup, TEXT("beam_out"), P.Components[2].Id, TEXT("beam_in"), R));
	TestFalse(TEXT("wrong direction"), FHoloLayoutOps::Connect(P, Cat, P.Components[1].Id, TEXT("beam_in"), Dup, TEXT("beam_in"), R));
	TestFalse(TEXT("sensor has no output"), FHoloLayoutOps::Connect(P, Cat, P.Components[1].Id, TEXT("beam_out"), Dup, TEXT("beam_in"), R));
	TestEqual(TEXT("disconnect"), FHoloLayoutOps::DisconnectAll(P, P.Components[2].Id), 1);
	// Groups and distribution.
	TestEqual(TEXT("group"), FHoloLayoutOps::SetGroup(P, { P.Components[0].Id, Dup }, TEXT("front")), 2);
	TestEqual(TEXT("group tag"), P.Components[0].Metadata[TEXT("group")], FString(TEXT("front")));
	FHoloProject D = FHoloProject::CreateNew(TEXT("d"));
	TArray<FGuid> Ids;
	for (const double X : { 0.0, 0.05, 0.4 }) { Ids.Add(FHoloLayoutOps::AddComponent(D, Cat, TEXT("lens.thin"), FVector3d(X, 0, 0))); }
	TestEqual(TEXT("distribute"), FHoloLayoutOps::DistributeAlongAxis(D, Ids), 1);
	TestEqual(TEXT("middle at 0.2"), D.FindComponent(Ids[1])->Transform.PositionM.X, 0.2, 1e-12);
	// Edits go through undo/redo identically from desktop or lab callers.
	FHoloEditHistory H;
	H.Apply(D, TEXT("Snap"), [&](FHoloProject& X) { X.FindComponent(Ids[2])->Transform.PositionM = FHoloLayoutOps::Snap(FVector3d(0.4012, 0, 0), 0.01); return true; });
	TestEqual(TEXT("snapped"), D.FindComponent(Ids[2])->Transform.PositionM.X, 0.4, 1e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloPresetTest, "HoloSphere.DeviceDesigner.PresetsRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloPresetTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	const FHoloProject Src = HoloDesignerTestUtil::MakeChain(Cat, true);
	TArray<FGuid> Ids;
	for (const FHoloComponent& C : Src.Components) { Ids.Add(C.Id); }
	const FString Json = FHoloPresetLibrary::ToJson(Src, Ids, TEXT("Double slit bench"));
	FHoloProject Dest = FHoloProject::CreateNew(TEXT("dest"));
	TArray<FGuid> NewIds;
	holo::ValidationReport R;
	TestTrue(*FString::Printf(TEXT("insert: %s"), UTF8_TO_TCHAR(R.ToText().c_str())), FHoloPresetLibrary::InsertFromJson(Json, Dest, Cat, FVector3d(1, 2, 0), NewIds, R));
	TestEqual(TEXT("3 components"), Dest.Components.Num(), 3);
	TestEqual(TEXT("2 connections restored"), Dest.Connections.Num(), 2);
	TestTrue(TEXT("fresh ids"), !Ids.Contains(NewIds[0]));
	TestEqual(TEXT("offset applied to first"), Dest.Components[0].Transform.PositionM, FVector3d(1, 2, 0));
	TestTrue(TEXT("inserted layout valid"), FHoloLayoutValidator::Validate(Dest, Cat, EHoloSolverDomain::Wave).Ok());
	holo::ValidationReport Bad;
	TestFalse(TEXT("garbage rejected"), FHoloPresetLibrary::InsertFromJson(TEXT("{\"x\":1}"), Dest, Cat, FVector3d::ZeroVector, NewIds, Bad));
	FHoloProject Invalid = Src;
	Invalid.Components[2].SetNumber(TEXT("slit_width_m"), -1.0);
	const FString BadJson = FHoloPresetLibrary::ToJson(Invalid, Ids, TEXT("bad"));
	holo::ValidationReport BadParam;
	const int32 Before = Dest.Components.Num();
	TestFalse(TEXT("invalid parameter rejected"), FHoloPresetLibrary::InsertFromJson(BadJson, Dest, Cat, FVector3d::ZeroVector, NewIds, BadParam));
	TestTrue(TEXT("reason reported"), BadParam.HasCode("param.out_of_range"));
	TestEqual(TEXT("nothing inserted on failure"), Dest.Components.Num(), Before);
	return true;
}

#endif
