#include "HoloLabLayout.h"

#include "Dom/JsonObject.h"
#include "HoloCoreModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace HoloLabLayoutDetail
{
	static bool Vec(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O.IsValid() || !O->TryGetArrayField(Key, A) || A->Num() != 3) { return false; }
		Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		return Out.ContainsNaN() == false;
	}
}

bool FHoloLabLayout::StationFromId(const FString& Id, EHoloStation& Out)
{
	static const TPair<const TCHAR*, EHoloStation> Map[] = {
		{ TEXT("vestibule"), EHoloStation::Vestibule }, { TEXT("chamber"), EHoloStation::Chamber }, { TEXT("bench"), EHoloStation::Bench },
		{ TEXT("wave"), EHoloStation::WaveStation }, { TEXT("cgh"), EHoloStation::CghStudio }, { TEXT("analysis"), EHoloStation::Analysis },
		{ TEXT("archive"), EHoloStation::Archive }, { TEXT("theatre"), EHoloStation::Theatre } };
	for (const auto& P : Map)
	{
		if (Id == P.Key) { Out = P.Value; return true; }
	}
	return false;
}

bool FHoloLabLayout::LoadFromJson(const FString& Json, holo::ValidationReport& R)
{
	using namespace HoloLabLayoutDetail;
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		R.Error("lab.parse", "lab_layout.json is not valid JSON.");
		return false;
	}
	const TSharedPtr<FJsonObject>* Room = nullptr;
	if (Root->TryGetObjectField(TEXT("room"), Room))
	{
		Vec(*Room, TEXT("size_cm"), RoomSize);
		(*Room)->TryGetNumberField(TEXT("tile_cm"), TileCm);
		(*Room)->TryGetStringField(TEXT("floor_mesh"), FloorMesh);
		(*Room)->TryGetStringField(TEXT("wall_mesh"), WallMesh);
		(*Room)->TryGetStringField(TEXT("ceiling_mesh"), CeilingMesh);
	}
	Vec(Root, TEXT("player_start_cm"), PlayerStart);
	Root->TryGetNumberField(TEXT("player_start_yaw_deg"), PlayerStartYaw);
	const TSharedPtr<FJsonObject>* Bench = nullptr;
	if (Root->TryGetObjectField(TEXT("bench"), Bench))
	{
		Vec(*Bench, TEXT("surface_origin_cm"), BenchSurfaceOrigin);
		Vec(*Bench, TEXT("table_size_cm"), BenchTableSize);
		Vec(*Bench, TEXT("rail_offset_cm"), RailOffset);
		(*Bench)->TryGetStringField(TEXT("rail_mesh"), RailMesh);
	}
	const TSharedPtr<FJsonObject>* Chamber = nullptr;
	if (Root->TryGetObjectField(TEXT("chamber"), Chamber))
	{
		Vec(*Chamber, TEXT("location_cm"), ChamberLocation);
		(*Chamber)->TryGetStringField(TEXT("platform_mesh"), ChamberMesh);
		(*Chamber)->TryGetNumberField(TEXT("display_height_cm"), ChamberDisplayHeight);
		const TArray<TSharedPtr<FJsonValue>>* Extra = nullptr;
		if ((*Chamber)->TryGetArrayField(TEXT("extra_meshes"), Extra))
		{
			ChamberExtraMeshes.Reset();
			for (const TSharedPtr<FJsonValue>& V : *Extra) { if (V.IsValid() && !V->AsString().IsEmpty()) { ChamberExtraMeshes.Add(V->AsString()); } }
		}
	}
	const TSharedPtr<FJsonObject>* Dio = nullptr;
	if (Root->TryGetObjectField(TEXT("hologram_diorama"), Dio))
	{
		(*Dio)->TryGetNumberField(TEXT("scale"), DioramaScale);
		(*Dio)->TryGetNumberField(TEXT("island_offset_cm"), DioramaIslandOffsetCm);
		(*Dio)->TryGetNumberField(TEXT("spin_deg_per_s"), DioramaSpinDegPerSecond);
		(*Dio)->TryGetNumberField(TEXT("orbit_deg_per_s"), DioramaOrbitDegPerSecond);
		if (!(DioramaScale > 0.0f && DioramaScale <= 1.0f))
		{
			R.Warn("lab.diorama", holo::Format("hologram_diorama.scale %.4f outside (0, 1]; 0.03 used.", DioramaScale));
			DioramaScale = 0.03f;
		}
		const TArray<TSharedPtr<FJsonValue>>* Models = nullptr;
		if ((*Dio)->TryGetArrayField(TEXT("models"), Models))
		{
			DioramaModels.Reset();
			for (const TSharedPtr<FJsonValue>& V : *Models)
			{
				const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
				if (!O.IsValid()) { continue; }
				FDioramaModel M;
				O->TryGetStringField(TEXT("mesh"), M.Mesh);
				Vec(O, TEXT("location_m"), M.LocationM);
				O->TryGetNumberField(TEXT("yaw_deg"), M.YawDeg);
				O->TryGetBoolField(TEXT("orbit"), M.bOrbit);
				const TArray<TSharedPtr<FJsonValue>>* Scenes = nullptr;
				if (O->TryGetArrayField(TEXT("scenes"), Scenes))
				{
					for (const TSharedPtr<FJsonValue>& S : *Scenes) { if (S.IsValid() && !S->AsString().IsEmpty()) { M.Scenes.Add(S->AsString()); } }
				}
				if (M.Mesh.IsEmpty() || M.Scenes.Num() == 0)
				{
					R.Warn("lab.diorama", "A hologram_diorama model needs a mesh and at least one scene; skipped.");
					continue;
				}
				DioramaModels.Add(M);
			}
		}
	}
	const TSharedPtr<FJsonObject>* Atmosphere = nullptr;
	if (Root->TryGetObjectField(TEXT("atmosphere"), Atmosphere))
	{
		(*Atmosphere)->TryGetNumberField(TEXT("fog_density"), FogDensity);
		(*Atmosphere)->TryGetNumberField(TEXT("fog_height_falloff"), FogHeightFalloff);
		(*Atmosphere)->TryGetNumberField(TEXT("fog_start_cm"), FogStartCm);
		(*Atmosphere)->TryGetNumberField(TEXT("fog_max_opacity"), FogMaxOpacity);
		(*Atmosphere)->TryGetNumberField(TEXT("exposure_min_ev"), ExposureMinEv);
		(*Atmosphere)->TryGetNumberField(TEXT("exposure_max_ev"), ExposureMaxEv);
		if (ExposureMaxEv < ExposureMinEv) { R.Warn("lab.exposure", "exposure_max_ev < exposure_min_ev; swapped."); Swap(ExposureMinEv, ExposureMaxEv); }
		FVector C(FogColor.R, FogColor.G, FogColor.B);
		Vec(*Atmosphere, TEXT("fog_color"), C);
		FogColor = FLinearColor(C.X, C.Y, C.Z);
		if (FogDensity < 0.0f || FogDensity > 0.05f)
		{
			R.Warn("lab.fog", holo::Format("fog_density %.4f outside 0..0.05; fog disabled.", FogDensity));
			FogDensity = 0.0f;
		}
	}
	Root->TryGetStringField(TEXT("workstation_mesh"), WorkstationMesh);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Root->TryGetArrayField(TEXT("stations"), Arr))
	{
		Stations.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FStation S;
			if (!O.IsValid() || !O->TryGetStringField(TEXT("id"), S.Id) || !StationFromId(S.Id, S.Station))
			{
				R.Error("lab.station", "A station has a missing or unknown id.");
				continue;
			}
			Vec(O, TEXT("location_cm"), S.Location);
			O->TryGetNumberField(TEXT("screen_yaw_deg"), S.ScreenYawDeg);
			O->TryGetStringField(TEXT("ambience"), S.Ambience);
			Stations.Add(S);
		}
	}
	if (Root->TryGetArrayField(TEXT("lights"), Arr))
	{
		Lights.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) { continue; }
			FLight L;
			Vec(O, TEXT("location_cm"), L.Location);
			O->TryGetNumberField(TEXT("intensity"), L.IntensityLumens);
			O->TryGetNumberField(TEXT("radius_cm"), L.RadiusCm);
			FVector C(1, 1, 1);
			Vec(O, TEXT("color"), C);
			L.Color = FLinearColor(C.X, C.Y, C.Z);
			O->TryGetBoolField(TEXT("shadows"), L.bShadows);
			Lights.Add(L);
		}
	}
	if (Stations.Num() != 8)
	{
		R.Warn("lab.stations", holo::Format("Expected 8 stations (LAB_ENVIRONMENT_DESIGN zones), found %d.", Stations.Num()));
	}
	return !R.HasErrors();
}

FHoloLabLayout FHoloLabLayout::LoadDefault(holo::ValidationReport& Report)
{
	FHoloLabLayout L;
	FString Json;
	const FString Path = FPaths::Combine(FHoloCoreModule::GetPluginDataDir(), TEXT("lab_layout.json"));
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		Report.Error("lab.file", "lab_layout.json was not found; built-in defaults are used.");
		return L;
	}
	L.LoadFromJson(Json, Report);
	return L;
}
