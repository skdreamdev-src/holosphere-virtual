// Device-designer model import (licence-checked OBJ / glTF / FBX visuals) and user narration WAV parsing.
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HoloAudioSubsystem.h"
#include "HoloComponentCatalog.h"
#include "HoloExperimentService.h"
#include "HoloLabActors.h"
#include "HoloLabDirector.h"
#include "HoloModelImport.h"
#include "HoloProjectSerializer.h"
#include "HoloProjectService.h"
#include "HoloUIContext.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Science/HoloSha256.h"

#if WITH_AUTOMATION_TESTS

namespace HoloModelImportTestDetail
{
	FHoloModelLicence Own0()
	{
		FHoloModelLicence L;
		L.bOwnWork = true;
		L.Creator = TEXT("Test author");
		return L;
	}
}
using HoloModelImportTestDetail::Own0;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloModelImportTest, "HoloSphere.DeviceDesigner.ModelImportLicenceAndLab",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloModelImportTest::RunTest(const FString&)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AutomationTests/Models"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Obj = Dir / TEXT("prism.obj");
	// A 6 cm triangular prism standing on its base (metres, +X optical axis, +Z up).
	FFileHelper::SaveStringToFile(TEXT("v -0.02 -0.03 0\nv -0.02 0.03 0\nv -0.02 0 0.06\nv 0.02 -0.03 0\nv 0.02 0.03 0\nv 0.02 0 0.06\n")
		TEXT("f 1 3 2\nf 4 5 6\nf 1 2 5 4\nf 2 3 6 5\nf 3 1 4 6\n"), *Obj);

	TSharedRef<FHoloUIContext> Ctx = MakeShared<FHoloUIContext>();
	Ctx->Project = MakeShared<FHoloProjectService>();
	Ctx->Experiments = MakeShared<FHoloExperimentService>(Ctx->Project.ToSharedRef());
	Ctx->Presentation = MakeShared<FHoloPresentationState>();
	Ctx->Log = MakeShared<FHoloUILog>();
	holo::ValidationReport R0;
	Ctx->Project->NewFromTemplate(TEXT("exp_lens_focus"), R0);
	const FGuid Lens = Ctx->Project->GetProject().Components[1].Id;

	// Licence policy is enforced before anything changes.
	FHoloModelLicence NC;
	NC.LicenseId = TEXT("CC-BY-NC-4.0");
	NC.Creator = TEXT("Someone");
	NC.SourceUrl = TEXT("https://example.org/m");
	holo::ValidationReport R1;
	TestFalse(TEXT("NonCommercial refused"), FHoloModelImport::AttachObj(*Ctx->Project, Lens, Obj, NC, R1));
	TestTrue(TEXT("reason"), R1.HasCode("asset.license"));
	FHoloModelLicence By = NC;
	By.LicenseId = TEXT("CC-BY-4.0");
	holo::ValidationReport R2;
	TestFalse(TEXT("CC BY without attribution refused"), FHoloModelImport::AttachObj(*Ctx->Project, Lens, Obj, By, R2));
	TestTrue(TEXT("attribution reason"), R2.HasCode("asset.attribution"));
	FHoloModelLicence Ext;
	Ext.LicenseId = TEXT("CC0-1.0");
	Ext.Creator = TEXT("Someone");
	holo::ValidationReport R3;
	TestFalse(TEXT("external model without source URL refused"), FHoloModelImport::AttachObj(*Ctx->Project, Lens, Obj, Ext, R3));
	holo::ValidationReport R4;
	TestFalse(TEXT("unsupported format refused"), FHoloModelImport::AttachModel(*Ctx->Project, Lens, Dir / TEXT("prism.stl"), Own0(), R4));
	TestTrue(TEXT("format reason"), R4.HasCode("model.format"));
	TestFalse(TEXT("nothing attached after refusals"), Ctx->Project->GetProject().FindComponent(Lens)->Metadata.Contains(FHoloModelImport::MetadataKey()));

	FHoloModelLicence Own;
	Own.bOwnWork = true;
	Own.Creator = TEXT("Test author");
	holo::ValidationReport R5;
	TestTrue(*FString::Printf(TEXT("own work accepted: %s"), UTF8_TO_TCHAR(R5.ToText().c_str())), FHoloModelImport::AttachObj(*Ctx->Project, Lens, Obj, Own, R5));
	const FHoloProject& P = Ctx->Project->GetProject();
	TestEqual(TEXT("metadata path"), P.FindComponent(Lens)->Metadata.FindRef(FHoloModelImport::MetadataKey()), Obj);
	const FHoloAssetRef* Ref = P.AssetRefs.FindByPredicate([](const FHoloAssetRef& A) { return A.AssetId.StartsWith(TEXT("USER_MODEL_")); });
	TestTrue(TEXT("provenance recorded"), Ref && Ref->LicenseId == TEXT("Project-Original") && Ref->Sha256.Len() == 64 && Ref->Creator == TEXT("Test author"));
	// Provenance survives save/load.
	FHoloProject Loaded;
	const FHoloLoadResult LR = FHoloProjectSerializer::FromJsonString(FHoloProjectSerializer::ToJsonString(P), Loaded, FHoloComponentCatalog::Get());
	TestTrue(TEXT("asset ref persists"), LR.bSuccess && Loaded.AssetRefs.Num() == P.AssetRefs.Num() && Loaded.AssetRefs.Last().Sha256 == P.AssetRefs.Last().Sha256);

	// The laboratory bench shows the custom model; undo restores the catalogue mesh.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HoloModelWorld"));
	FWorldContext& WC = GEngine->CreateNewWorldContext(EWorldType::Game);
	WC.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	AHoloLabDirector* Director = World->SpawnActor<AHoloLabDirector>();
	Director->Build(Ctx);
	const AHoloBenchComponentActor* A = Director->FindBenchActor(Lens);
	TestTrue(TEXT("bench uses the custom model"), A && A->UsesCustomModel());
	Ctx->Project->Undo();
	A = Director->FindBenchActor(Lens);
	TestTrue(TEXT("undo restores the catalogue mesh"), A && !A->UsesCustomModel());
	TestTrue(TEXT("redo"), Ctx->Project->Redo());
	A = Director->FindBenchActor(Lens);
	TestTrue(TEXT("redo shows the custom model again"), A && A->UsesCustomModel());

	// Project opened where the model file is missing (e.g. another machine): catalogue mesh, no crash.
	IFileManager::Get().Delete(*Obj);
	holo::ValidationReport Missing;
	TestFalse(TEXT("missing file not loadable"), FHoloModelImport::LoadCached(Obj, &Missing).IsValid());
	TestTrue(TEXT("missing reported"), Missing.HasCode("model.missing"));
	AHoloLabDirector* Fresh = World->SpawnActor<AHoloLabDirector>();
	Fresh->Build(Ctx);
	A = Fresh->FindBenchActor(Lens);
	TestTrue(TEXT("missing file falls back to the catalogue mesh"), A && !A->UsesCustomModel());
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloNarrationWavTest, "HoloSphere.Audio.UserNarrationWavParsing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloNarrationWavTest::RunTest(const FString&)
{
	auto Wav = [](uint16 Format, uint16 Channels, uint32 Rate, uint16 Bits, int32 Samples)
	{
		TArray<uint8> B;
		auto Put32 = [&B](uint32 V) { for (int32 I = 0; I < 4; ++I) { B.Add(static_cast<uint8>(V >> (8 * I))); } };
		auto Put16 = [&B](uint16 V) { B.Add(static_cast<uint8>(V)); B.Add(static_cast<uint8>(V >> 8)); };
		const uint32 DataBytes = static_cast<uint32>(Samples) * Channels * (Bits / 8);
		B.Append(reinterpret_cast<const uint8*>("RIFF"), 4); Put32(36 + DataBytes); B.Append(reinterpret_cast<const uint8*>("WAVE"), 4);
		B.Append(reinterpret_cast<const uint8*>("fmt "), 4); Put32(16); Put16(Format); Put16(Channels); Put32(Rate); Put32(Rate * Channels * (Bits / 8)); Put16(Channels * (Bits / 8)); Put16(Bits);
		B.Append(reinterpret_cast<const uint8*>("data"), 4); Put32(DataBytes);
		for (uint32 I = 0; I < DataBytes; ++I) { B.Add(static_cast<uint8>(I)); }
		return B;
	};
	int32 Ch = 0, Rate = 0;
	TArray<uint8> Pcm;
	FString Err;
	TestTrue(TEXT("mono 48 kHz 16-bit"), UHoloAudioSubsystem::ParseWavPcm16(Wav(1, 1, 48000, 16, 480), Ch, Rate, Pcm, Err) && Ch == 1 && Rate == 48000 && Pcm.Num() == 960);
	TestTrue(TEXT("stereo"), UHoloAudioSubsystem::ParseWavPcm16(Wav(1, 2, 44100, 16, 100), Ch, Rate, Pcm, Err) && Ch == 2 && Pcm.Num() == 400);
	TestFalse(TEXT("24-bit refused"), UHoloAudioSubsystem::ParseWavPcm16(Wav(1, 1, 48000, 24, 10), Ch, Rate, Pcm, Err));
	TestFalse(TEXT("float format refused"), UHoloAudioSubsystem::ParseWavPcm16(Wav(3, 1, 48000, 16, 10), Ch, Rate, Pcm, Err));
	TArray<uint8> Truncated = Wav(1, 1, 48000, 16, 100);
	Truncated.SetNum(60);
	TestFalse(TEXT("truncated refused"), UHoloAudioSubsystem::ParseWavPcm16(Truncated, Ch, Rate, Pcm, Err));
	TArray<uint8> Garbage;
	Garbage.Init(7, 100);
	TestFalse(TEXT("non-RIFF refused"), UHoloAudioSubsystem::ParseWavPcm16(Garbage, Ch, Rate, Pcm, Err));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloModelFormatsTest, "HoloSphere.DeviceDesigner.ModelImportGltfAndFbx",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloModelFormatsTest::RunTest(const FString&)
{
	// Real exporter output (Tools/Blender/make_import_fixtures.py): the same part as FBX, glTF and OBJ.
	const FString Src = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Tests/Fixtures/Models"));
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AutomationTests/ModelFormats"));
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	const TCHAR* Files[] = { TEXT("fixture_fbx_default.fbx"), TEXT("fixture_fbx_zup_scale_all.fbx"), TEXT("fixture.glb"), TEXT("fixture_separate.gltf"), TEXT("fixture_separate.bin"), TEXT("fixture.obj") };
	for (const TCHAR* F : Files)
	{
		if (!TestEqual(*FString::Printf(TEXT("copy %s"), F), IFileManager::Get().Copy(*(Dir / F), *(Src / F)), static_cast<uint32>(COPY_OK))) { return false; }
	}

	TSharedRef<FHoloProjectService> Service = MakeShared<FHoloProjectService>();
	holo::ValidationReport R0;
	Service->NewFromTemplate(TEXT("exp_lens_focus"), R0);
	const FGuid Lens = Service->GetProject().Components[1].Id;
	TMap<FString, FString> Sha;
	for (const TCHAR* F : { TEXT("fixture_fbx_default.fbx"), TEXT("fixture_fbx_zup_scale_all.fbx"), TEXT("fixture.glb"), TEXT("fixture_separate.gltf"), TEXT("fixture.obj") })
	{
		holo::ValidationReport R;
		const FString Path = Dir / F;
		const bool bOk = FHoloModelImport::AttachModel(*Service, Lens, Path, Own0(), R);
		TestTrue(*FString::Printf(TEXT("%s attached: %s"), F, UTF8_TO_TCHAR(R.ToText().c_str())), bOk);
		const TSharedPtr<const holo::mesh::MeshData> M = FHoloModelImport::LoadCached(Path);
		if (!TestTrue(*FString::Printf(TEXT("%s loads"), F), M.IsValid())) { continue; }
		TestEqual(*FString::Printf(TEXT("%s triangles"), F), static_cast<int32>(M->NumTriangles()), 36);
		TestTrue(*FString::Printf(TEXT("%s bounds in the component frame"), F),
			FMath::IsNearlyEqual(M->BoundsMax.X, 0.040, 1e-6) && FMath::IsNearlyEqual(M->BoundsMin.Y, -0.010, 1e-6) &&
			FMath::IsNearlyEqual(M->BoundsMax.Y, 0.015, 1e-6) && FMath::IsNearlyEqual(M->BoundsMax.Z, 0.020, 1e-6) && FMath::IsNearlyEqual(M->BoundsMin.Z, 0.0, 1e-6));
		const FHoloAssetRef* Ref = Service->GetProject().AssetRefs.FindByPredicate([&Path](const FHoloAssetRef& A) { return A.UePath == Path; });
		TestTrue(*FString::Printf(TEXT("%s provenance"), F), Ref && Ref->Sha256.Len() == 64);
		if (Ref) { Sha.Add(F, Ref->Sha256); }
	}

	// The glTF fingerprint covers the external buffer, not only the JSON file.
	TArray<uint8> GltfBytes;
	FFileHelper::LoadFileToArray(GltfBytes, *(Dir / TEXT("fixture_separate.gltf")));
	const FString JsonOnly = HoloToFString(holo::Sha256::HexDigest(GltfBytes.GetData(), static_cast<size_t>(GltfBytes.Num())));
	TestTrue(TEXT("glTF fingerprint includes its .bin"), Sha.Contains(TEXT("fixture_separate.gltf")) && Sha[TEXT("fixture_separate.gltf")] != JsonOnly);

	// Buffer files outside the model's folder are never read.
	FString Json;
	FFileHelper::LoadFileToString(Json, *(Dir / TEXT("fixture_separate.gltf")));
	FFileHelper::SaveStringToFile(Json.Replace(TEXT("\"fixture_separate.bin\""), TEXT("\"../fixture_separate.bin\"")), *(Dir / TEXT("escape.gltf")));
	holo::ValidationReport Escape;
	TestFalse(TEXT("'..' buffer refused"), FHoloModelImport::AttachModel(*Service, Lens, Dir / TEXT("escape.gltf"), Own0(), Escape));
	TestTrue(TEXT("'..' reason"), Escape.HasCode("mesh.gltf.external"));

	// Removing the buffer file invalidates the cached mesh (the laboratory then falls back to the catalogue mesh).
	IFileManager::Get().Delete(*(Dir / TEXT("fixture_separate.bin")));
	holo::ValidationReport Gone;
	TestFalse(TEXT("cache notices the missing buffer"), FHoloModelImport::LoadCached(Dir / TEXT("fixture_separate.gltf"), &Gone).IsValid());
	TestTrue(TEXT("missing buffer reported"), Gone.HasCode("mesh.gltf.external"));

	// An ASCII FBX is refused with a clear reason and nothing changes.
	FFileHelper::SaveStringToFile(TEXT("; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n}\n"), *(Dir / TEXT("ascii.fbx")));
	const FString Before = Service->GetProject().FindComponent(Lens)->Metadata.FindRef(FHoloModelImport::MetadataKey());
	holo::ValidationReport Ascii;
	TestFalse(TEXT("ASCII FBX refused"), FHoloModelImport::AttachModel(*Service, Lens, Dir / TEXT("ascii.fbx"), Own0(), Ascii));
	TestTrue(TEXT("ASCII reason"), Ascii.HasCode("mesh.fbx.ascii"));
	TestEqual(TEXT("previous model kept"), Service->GetProject().FindComponent(Lens)->Metadata.FindRef(FHoloModelImport::MetadataKey()), Before);
	return true;
}

#endif
