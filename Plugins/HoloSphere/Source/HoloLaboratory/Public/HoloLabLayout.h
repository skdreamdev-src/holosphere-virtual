#pragma once

#include "CoreMinimal.h"
#include "SHoloLab.h"
#include "Science/HoloDiagnostics.h"

/** Data description of the laboratory (Resources/Data/lab_layout.json, ADR-014). Unreal units (cm). */
struct HOLOLABORATORY_API FHoloLabLayout
{
	struct FStation
	{
		EHoloStation Station = EHoloStation::Vestibule;
		FString Id;
		FVector Location = FVector::ZeroVector;
		float ScreenYawDeg = 0.0f;
		FString Ambience;
	};
	struct FLight
	{
		FVector Location = FVector::ZeroVector;
		float IntensityLumens = 5000.0f;
		float RadiusCm = 900.0f;
		FLinearColor Color = FLinearColor::White;
		bool bShadows = false;
	};

	FVector RoomSize = FVector(2400, 2400, 450);
	float TileCm = 400.0f;
	FString FloorMesh, WallMesh, CeilingMesh;
	FVector PlayerStart = FVector(-850, 0, 100);
	float PlayerStartYaw = 0.0f;
	FVector BenchSurfaceOrigin = FVector(-50, 650, 95);
	FVector BenchTableSize = FVector(160, 80, 95);
	FString RailMesh;
	FVector RailOffset = FVector(55, 0, 0);
	FVector ChamberLocation = FVector::ZeroVector;
	FString ChamberMesh;
	/** Further chamber meshes sharing the platform pivot (halo ring, projection base, glass sphere). */
	TArray<FString> ChamberExtraMeshes;
	float ChamberDisplayHeight = 150.0f;
	/** Exponential height fog (atmosphere); 0 density disables it. */
	float FogDensity = 0.0f;
	float FogHeightFalloff = 0.2f;
	float FogStartCm = 0.0f;
	float FogMaxOpacity = 1.0f;
	FLinearColor FogColor = FLinearColor(0.02f, 0.05f, 0.1f);
	/** Auto-exposure range (EV100). Station screens are unlit, so the range fixes their brightness; room lighting sets the mood. */
	float ExposureMinEv = -1.0f;
	float ExposureMaxEv = 1.5f;
	FString WorkstationMesh;
	TArray<FStation> Stations;
	TArray<FLight> Lights;

	bool LoadFromJson(const FString& Json, holo::ValidationReport& Report);
	/** Loads the plugin's lab_layout.json; returns defaults plus an error if it is missing or invalid. */
	static FHoloLabLayout LoadDefault(holo::ValidationReport& Report);

	const FStation* FindStation(EHoloStation S) const { return Stations.FindByPredicate([S](const FStation& X) { return X.Station == S; }); }
	static bool StationFromId(const FString& Id, EHoloStation& Out);
};
