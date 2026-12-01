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
	float ChamberDisplayHeight = 150.0f;
	FString WorkstationMesh;
	TArray<FStation> Stations;
	TArray<FLight> Lights;

	bool LoadFromJson(const FString& Json, holo::ValidationReport& Report);
	/** Loads the plugin's lab_layout.json; returns defaults plus an error if it is missing or invalid. */
	static FHoloLabLayout LoadDefault(holo::ValidationReport& Report);

	const FStation* FindStation(EHoloStation S) const { return Stations.FindByPredicate([S](const FStation& X) { return X.Station == S; }); }
	static bool StationFromId(const FString& Id, EHoloStation& Out);
};
