// Visualisation boundary tests: coordinate conversion, image products, scientific/cinematic separation.
#include "CoreMinimal.h"
#include "HoloCoordinates.h"
#include "HoloImageProduct.h"
#include "HoloProjectSerializer.h"
#include "Misc/AutomationTest.h"
#include "Science/HoloRandom.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloCoordinatesTest, "HoloSphere.Visualization.CoordinateBoundaryRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloCoordinatesTest::RunTest(const FString&)
{
	// Positions: metres -> centimetres with the Y mirror.
	TestEqual(TEXT("position"), FHoloCoordinates::SolverToUE(holo::Vec3(1.0, 0.25, -0.5)), FVector(100.0, -25.0, -50.0));
	// The optical axis of an unrotated component is UE forward.
	FHoloTransform T0;
	TestTrue(TEXT("identity forward"), FHoloCoordinates::OrientationToUE(T0).GetForwardVector().Equals(FVector(1, 0, 0), 1e-9));
	// Solver yaw +90 (axis -> +Y solver) is UE -Y (left).
	FHoloTransform T1;
	T1.RotationDeg = FVector3d(0, 0, 90);
	TestTrue(TEXT("yaw maps to UE -Y"), FHoloCoordinates::OrientationToUE(T1).GetForwardVector().Equals(FVector(0, -1, 0), 1e-9));
	// Random round trips solver -> UE -> solver preserve position, axis and up.
	holo::Rng Rng(2026);
	int32 Failures = 0;
	for (int32 I = 0; I < 200; ++I)
	{
		FHoloTransform T;
		T.PositionM = FVector3d(Rng.NextUniform() * 4 - 2, Rng.NextUniform() * 4 - 2, Rng.NextUniform() * 2);
		T.RotationDeg = FVector3d(Rng.NextUniform() * 360 - 180, Rng.NextUniform() * 170 - 85, Rng.NextUniform() * 360 - 180);
		const FHoloTransform Back = FHoloCoordinates::FromUETransform(FHoloCoordinates::ToUETransform(T));
		const holo::Vec3 A0 = T.GetAxis(), A1 = Back.GetAxis(), U0 = T.GetUp(), U1 = Back.GetUp();
		const bool bOk = FVector3d::Dist(T.PositionM, Back.PositionM) < 1e-9 && (A0 - A1).Length() < 1e-6 && (U0 - U1).Length() < 1e-6;
		Failures += bOk ? 0 : 1;
	}
	TestEqual(TEXT("200 random round trips"), Failures, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloImageProductTest, "HoloSphere.Visualization.ImageProductAndPresentationSeparation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloImageProductTest::RunTest(const FString&)
{
	FHoloImageProduct P;
	P.Width = 4;
	P.Height = 2;
	P.PitchXM = P.PitchYM = 1e-5;
	P.Values = { 0, 1, 2, 3,  4, 5, 6, 7 }; // row 0 = lowest y
	const FString HashBefore = FHoloProjectSerializer::Sha256Hex(FString::JoinBy(P.Values, TEXT(","), [](double V) { return FString::Printf(TEXT("%.17g"), V); }));
	holo::viz::ValueRange Range;
	int32 W = 0, H = 0;
	FString Note;
	const TArray<uint8> Px = FHoloTextureUtil::RenderPixels(P, holo::viz::EColormap::Grayscale, holo::viz::EScale::Linear, 1024, Range, W, H, Note);
	TestTrue(TEXT("size"), W == 4 && H == 2 && Px.Num() == 32);
	TestTrue(TEXT("range"), Range.bValid && Range.Min == 0.0 && Range.Max == 7.0);
	// Top display row shows the highest-y data row (+y up): first pixel is value 4 -> 4/7 gray.
	TestEqual(TEXT("row flip"), (int32)Px[0], (int32)FMath::RoundToInt(4.0 / 7.0 * 255.0));
	TestEqual(TEXT("bottom-left is value 0"), (int32)Px[4 * 4], 0);
	TestTrue(TEXT("no resampling note"), Note.IsEmpty());
	// Large products are resampled for display only, and say so.
	FHoloImageProduct Big;
	Big.Width = Big.Height = 2048;
	Big.PitchXM = Big.PitchYM = 1e-6;
	Big.Values.Init(1.0, 2048 * 2048);
	FHoloTextureUtil::RenderPixels(Big, holo::viz::EColormap::Viridis, holo::viz::EScale::Linear, 512, Range, W, H, Note);
	TestTrue(TEXT("display resampled and labelled"), W == 512 && H == 512 && Note.Contains(TEXT("simulation data unchanged")));
	TestEqual(TEXT("big product untouched"), Big.Values.Num(), 2048 * 2048);
	// Phase products always use the cyclic map and a fixed (-pi, pi] range, whatever map the user picked.
	FHoloImageProduct Phase = P;
	Phase.bIsPhase = true;
	FHoloTextureUtil::RenderPixels(Phase, holo::viz::EColormap::Inferno, holo::viz::EScale::Log10, 1024, Range, W, H, Note);
	TestTrue(TEXT("phase range fixed"), FMath::IsNearlyEqual(Range.Min, -UE_DOUBLE_PI, 1e-12) && FMath::IsNearlyEqual(Range.Max, UE_DOUBLE_PI, 1e-12));
	// Rendering never modifies the product (scientific/cinematic separation, PROJECT_RULES #4).
	const FString HashAfter = FHoloProjectSerializer::Sha256Hex(FString::JoinBy(P.Values, TEXT(","), [](double V) { return FString::Printf(TEXT("%.17g"), V); }));
	TestEqual(TEXT("product unchanged by rendering"), HashAfter, HashBefore);
	return true;
}

#endif
