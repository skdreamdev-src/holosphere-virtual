#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HoloLabLayout.h"
#include "HoloUIContext.h"
#include "SHoloLab.h"

#include "HoloLabActors.generated.h"

class UStaticMeshComponent;
class UTextRenderComponent;
class UWidgetComponent;
class UStaticMesh;
class UMaterialInterface;

namespace HoloLab
{
	/** Loads a static mesh by package path ("/Game/.../SM_X"); null if absent. */
	HOLOLABORATORY_API UStaticMesh* LoadMesh(const FString& PackagePath);
	/** Engine basic shape ("Cube", "Cylinder", "Sphere", "Plane", "Cone"). */
	HOLOLABORATORY_API UStaticMesh* BasicShape(const TCHAR* Name);
	/** A tinted dynamic instance of the engine's basic-shape material (fallback look). */
	HOLOLABORATORY_API UMaterialInterface* Tint(UObject* Outer, const FLinearColor& Color);
}

/** One project component on the optical bench (true scale). Synchronised from the project by the director. */
UCLASS()
class HOLOLABORATORY_API AHoloBenchComponentActor : public AActor
{
	GENERATED_BODY()

public:
	AHoloBenchComponentActor();
	void Configure(const FHoloComponent& Component, bool bSelected);

	FGuid ComponentId;
	FString Label;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UProceduralMeshComponent> CustomMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Text;

	/** True when a user-imported OBJ model is displayed instead of the catalogue mesh. */
	bool UsesCustomModel() const { return bCustomModel; }

private:
	bool ApplyCustomModel(const FString& Path);
	bool bCustomModel = false;
	FString CustomModelPath;
};

/** A laboratory station: console (mesh or fallback), in-world screen hosting a HOLOSPHERE panel, name plate. */
UCLASS()
class HOLOLABORATORY_API AHoloStationActor : public AActor
{
	GENERATED_BODY()

public:
	AHoloStationActor();
	void Configure(EHoloStation InStation, FHoloUIContextRef Context, const FString& ConsoleMesh, float ScreenYawDeg, float RedrawSeconds);

	EHoloStation Station = EHoloStation::Vestibule;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Console;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UWidgetComponent> Screen;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> NamePlate;
};

/**
 * Central chamber display. Scientific view: one calibrated panel of the active result's first image.
 * Cinematic view: the same image on stacked translucent slices that rotate slowly (illustrative only; disabled by
 * reduced motion / low effects). Both read the immutable result; neither modifies it.
 */
UCLASS()
class HOLOLABORATORY_API AHoloChamberDisplayActor : public AActor
{
	GENERATED_BODY()

public:
	AHoloChamberDisplayActor();
	void Configure(FHoloUIContextRef Context, float DisplayHeightCm);
	void Refresh();
	virtual void Tick(float DeltaSeconds) override;

	int32 GetNumVisibleSlices() const;

	/** Builds the 3D models of the illustrative hologram display (cinematic view, picture holograms). */
	void ConfigureDiorama(const FHoloLabLayout& Layout, float DisplayHeightCm);
	bool IsDioramaVisible() const { return bDioramaVisible; }
	int32 GetNumVisibleDioramaModels() const;
	int32 GetNumDioramaModels() const { return DioramaMeshes.Num(); }
	const FString& GetDioramaScene() const { return DioramaScene; }
	/** The picture target of a hologram run (e.g. "wild_world"), read from its settings; empty for other runs. */
	static FString PictureTarget(const FHoloRunResult& Result);

private:
	void UpdateDiorama();
	TSharedPtr<FHoloUIContext> Ctx;
	UPROPERTY() TArray<TObjectPtr<UWidgetComponent>> Slices;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Caption;
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	TArray<TSharedPtr<class SHoloImageView>> Views;
	bool bAnimate = false;
	FRotator BaseRotation = FRotator::ZeroRotator; // facing set by the director (Pivot is the root component)

	UPROPERTY() TObjectPtr<USceneComponent> Diorama;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> DioramaMeshes;
	TArray<FHoloLabLayout::FDioramaModel> DioramaModels; // parallel to DioramaMeshes
	float DioramaScale = 0.03f;
	float DioramaSpin = 5.0f;
	float DioramaOrbitSpeed = 25.0f;
	float OrbitAngle = 0.0f;
	bool bDioramaVisible = false;
	bool bAnimateDiorama = false;
	FString DioramaScene;
};
