#include "HoloLabActors.h"

#include "Components/StaticMeshComponent.h"
#include "HoloModelImport.h"
#include "ProceduralMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "HoloComponentCatalog.h"
#include "HoloUIStyle.h"
#include "HoloWidgets.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "HoloCoreModule.h"
#include "HoloResults.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"

UStaticMesh* HoloLab::LoadMesh(const FString& PackagePath)
{
	if (PackagePath.IsEmpty()) { return nullptr; }
	const FString Name = FPackageName::GetShortName(PackagePath);
	return LoadObject<UStaticMesh>(nullptr, *(PackagePath + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

UStaticMesh* HoloLab::BasicShape(const TCHAR* Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
}

UMaterialInterface* HoloLab::Tint(UObject* Outer, const FLinearColor& Color)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Base) { return nullptr; }
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
	M->SetVectorParameterValue(TEXT("Color"), Color);
	return M;
}

// --- bench component ---------------------------------------------------------------------------------------------

AHoloBenchComponentActor::AHoloBenchComponentActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	RootComponent = Mesh;
	CustomMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CustomMesh"));
	CustomMesh->SetupAttachment(Mesh);
	CustomMesh->SetVisibility(false);
	CustomMesh->bUseComplexAsSimpleCollision = true;
	Text = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Text->SetupAttachment(Mesh);
	Text->SetRelativeLocation(FVector(0, 0, 26));
	Text->SetHorizontalAlignment(EHTA_Center);
	Text->SetWorldSize(2.2f);
	Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool AHoloBenchComponentActor::ApplyCustomModel(const FString& Path)
{
	if (bCustomModel && Path == CustomModelPath) { return true; }
	const TSharedPtr<const holo::mesh::MeshData> M = FHoloModelImport::LoadCached(Path);
	if (!M.IsValid()) { return false; }
	// OBJ frame = component frame (metres, +X optical axis, +Z up, origin at the mount base) -> UE local cm, Y mirrored;
	// the mirror flips handedness, so triangle winding is reversed.
	TArray<FVector> V;
	TArray<FVector> N;
	TArray<FVector2D> UV;
	TArray<int32> Tri;
	V.Reserve(M->Positions.size());
	for (size_t I = 0; I < M->Positions.size(); ++I)
	{
		V.Add(FVector(M->Positions[I].X, -M->Positions[I].Y, M->Positions[I].Z) * 100.0);
		N.Add(FVector(M->Normals[I].X, -M->Normals[I].Y, M->Normals[I].Z));
		UV.Add(FVector2D(M->U[I], M->V[I]));
	}
	Tri.Reserve(M->Indices.size());
	for (size_t I = 0; I + 2 < M->Indices.size(); I += 3)
	{
		Tri.Add(static_cast<int32>(M->Indices[I]));
		Tri.Add(static_cast<int32>(M->Indices[I + 2]));
		Tri.Add(static_cast<int32>(M->Indices[I + 1]));
	}
	CustomMesh->ClearAllMeshSections();
	CustomMesh->CreateMeshSection(0, V, Tri, N, UV, TArray<FColor>(), TArray<FProcMeshTangent>(), /*bCreateCollision*/ true);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/MI_HV_InstrumentGray.MI_HV_InstrumentGray"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		CustomMesh->SetMaterial(0, Mat);
	}
	CustomModelPath = Path;
	return true;
}

void AHoloBenchComponentActor::Configure(const FHoloComponent& Component, bool bSelected)
{
	ComponentId = Component.Id;
	Label = Component.Label;
	const FString* Custom = Component.Metadata.Find(FHoloModelImport::MetadataKey());
	bCustomModel = Custom && ApplyCustomModel(*Custom);
	CustomMesh->SetVisibility(bCustomModel);
	CustomMesh->SetCollisionEnabled(bCustomModel ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	const FHoloComponentType* T = FHoloComponentCatalog::Get().Find(Component.TypeId);
	UStaticMesh* M = T ? HoloLab::LoadMesh(T->Mesh) : nullptr;
	if (M)
	{
		Mesh->SetStaticMesh(M);
		Mesh->SetRelativeScale3D(FVector::OneVector);
	}
	else
	{
		// Fallback: a 4 x 6 x 17 cm block tinted by category (asset pipeline not imported yet).
		Mesh->SetStaticMesh(HoloLab::BasicShape(TEXT("Cube")));
		Mesh->SetRelativeScale3D(FVector(0.04, 0.06, 0.17));
		const FString Cat = T ? T->Category : FString();
		const FLinearColor C = Cat == TEXT("Source") ? FHoloUIStyle::Amber : Cat == TEXT("Sensor") ? FHoloUIStyle::Teal : FHoloUIStyle::InstrumentGray;
		Mesh->SetMaterial(0, HoloLab::Tint(this, C));
	}
	if (bCustomModel)
	{
		// The catalogue mesh stays as the (invisible) root; the custom model is shown at unit scale.
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CustomMesh->SetWorldScale3D(FVector::OneVector);
	}
	else
	{
		Mesh->SetVisibility(true);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	Text->SetText(FText::FromString(Component.Label + (Component.bEnabled ? TEXT("") : TEXT(" (off)"))));
	Text->SetTextRenderColor(bSelected ? FColor(0x48, 0xD8, 0xE8) : FColor(0xEA, 0xF2, 0xF5));
	Text->SetWorldSize(bSelected ? 2.8f : 2.2f);
	SetActorHiddenInGame(false);
}

// --- station ----------------------------------------------------------------------------------------------------

AHoloStationActor::AHoloStationActor()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Console = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Console"));
	Console->SetupAttachment(Root);
	Console->SetMobility(EComponentMobility::Movable);
	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	Screen->SetupAttachment(Root);
	Screen->SetWidgetSpace(EWidgetSpace::World);
	Screen->SetDrawSize(FVector2D(1600, 1000));
	Screen->SetPivot(FVector2D(0.5, 0.5));
	Screen->SetTwoSided(true);
	Screen->SetBlendMode(EWidgetBlendMode::Opaque);
	Screen->SetCollisionProfileName(TEXT("BlockAll"));
	NamePlate = CreateDefaultSubobject<UTextRenderComponent>(TEXT("NamePlate"));
	NamePlate->SetupAttachment(Root);
	NamePlate->SetHorizontalAlignment(EHTA_Center);
	NamePlate->SetWorldSize(9.0f);
	NamePlate->SetTextRenderColor(FColor(0x48, 0xD8, 0xE8));
}

void AHoloStationActor::Configure(EHoloStation InStation, FHoloUIContextRef Context, const FString& ConsoleMesh, float ScreenYawDeg, float RedrawSeconds)
{
	Station = InStation;
	const FRotator Facing(0, ScreenYawDeg, 0);
	if (UStaticMesh* M = HoloLab::LoadMesh(ConsoleMesh))
	{
		Console->SetStaticMesh(M);
		Console->SetRelativeRotation(Facing + FRotator(0, 180, 0));
	}
	else
	{
		Console->SetStaticMesh(HoloLab::BasicShape(TEXT("Cube")));
		Console->SetRelativeScale3D(FVector(0.7, 1.6, 0.9));
		Console->SetRelativeLocation(FVector(0, 0, 45));
		Console->SetRelativeRotation(Facing);
		Console->SetMaterial(0, HoloLab::Tint(this, FHoloUIStyle::Graphite));
	}
	// Screen 2.0 m x 1.25 m, 1.65 m above the floor, facing ScreenYawDeg.
	Screen->SetRelativeLocation(FVector(0, 0, 175) - Facing.Vector() * 20.0f);
	Screen->SetRelativeRotation(Facing);
	Screen->SetRelativeScale3D(FVector(1.0, 0.125, 0.125));
	Screen->SetSlateWidget(MakeStationWidget(Station, Context, false));
	Screen->SetRedrawTime(RedrawSeconds);
	NamePlate->SetText(FText::FromString(GetStationName(Station)));
	NamePlate->SetRelativeLocation(FVector(0, 0, 262) - Facing.Vector() * 20.0f);
	NamePlate->SetRelativeRotation(Facing);
}

// --- chamber display ----------------------------------------------------------------------------------------------

AHoloChamberDisplayActor::AHoloChamberDisplayActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.0f / 30.0f;
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	RootComponent = Pivot;
	Caption = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Caption"));
	Caption->SetupAttachment(Pivot);
	Caption->SetHorizontalAlignment(EHTA_Center);
	Caption->SetWorldSize(6.0f);
	Caption->SetTextRenderColor(FColor(0xFF, 0xB4, 0x54));
	// Unlit, so the disclaimer stays readable in the dimmed laboratory (a constructor reference also cooks it).
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> UnlitText(TEXT("/Engine/EngineMaterials/UnlitText.UnlitText"));
	if (UnlitText.Succeeded()) { Caption->SetTextMaterial(UnlitText.Object); }
	// Slices are default subobjects (runtime-created widget components did not render their Slate content).
	for (int32 I = 0; I < 6; ++I)
	{
		UWidgetComponent* W = CreateDefaultSubobject<UWidgetComponent>(*FString::Printf(TEXT("Slice%d"), I));
		W->SetupAttachment(Pivot);
		W->SetWidgetSpace(EWidgetSpace::World);
		W->SetDrawSize(FVector2D(512, 560));
		W->SetPivot(FVector2D(0.5, 0.5));
		W->SetTwoSided(true);
		W->SetBlendMode(I == 0 ? EWidgetBlendMode::Opaque : EWidgetBlendMode::Transparent);
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->SetRelativeScale3D(FVector(1.0, 0.25, 0.25));
		Slices.Add(W);
	}
	Diorama = CreateDefaultSubobject<USceneComponent>(TEXT("Diorama"));
	Diorama->SetupAttachment(Pivot);
	Diorama->SetVisibility(false, true);
}

void AHoloChamberDisplayActor::ConfigureDiorama(const FHoloLabLayout& L, float DisplayHeightCm)
{
	DioramaScale = L.DioramaScale;
	DioramaSpin = L.DioramaSpinDegPerSecond;
	DioramaOrbitSpeed = L.DioramaOrbitDegPerSecond;
	Diorama->SetRelativeLocation(FVector(0, 0, DisplayHeightCm + L.DioramaIslandOffsetCm));
	for (const FHoloLabLayout::FDioramaModel& M : L.DioramaModels)
	{
		UStaticMesh* Mesh = HoloLab::LoadMesh(M.Mesh);
		if (!Mesh)
		{
			UE_LOG(LogHoloCore, Warning, TEXT("Hologram display: model %s not found (run the content import)."), *M.Mesh);
			continue;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetupAttachment(Diorama);
		C->RegisterComponent();
		C->SetVisibility(false);
		DioramaMeshes.Add(C);
		DioramaModels.Add(M);
	}
	Refresh();
}

int32 AHoloChamberDisplayActor::GetNumVisibleDioramaModels() const
{
	int32 N = 0;
	for (const TObjectPtr<UStaticMeshComponent>& C : DioramaMeshes) { N += (C && C->IsVisible() && bDioramaVisible) ? 1 : 0; }
	return N;
}

FString AHoloChamberDisplayActor::PictureTarget(const FHoloRunResult& R)
{
	if (R.Kind != EHoloRunKind::CghGeneration || R.Record.SettingsJson.IsEmpty()) { return FString(); }
	TSharedPtr<FJsonObject> O;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(R.Record.SettingsJson);
	FString Target;
	if (FJsonSerializer::Deserialize(Reader, O) && O.IsValid()) { O->TryGetStringField(TEXT("cgh_target"), Target); }
	return Target;
}

void AHoloChamberDisplayActor::UpdateDiorama()
{
	Diorama->SetVisibility(bDioramaVisible, false);
	TArray<int32> Shown;
	for (int32 I = 0; I < DioramaMeshes.Num(); ++I)
	{
		const bool bShow = bDioramaVisible && DioramaModels[I].Scenes.Contains(DioramaScene);
		DioramaMeshes[I]->SetVisibility(bShow);
		if (bShow) { Shown.Add(I); }
	}
	// A single-model scene (the T. rex) is centred and shown larger.
	const float S = Shown.Num() == 1 ? DioramaScale * 2.2f : DioramaScale;
	for (int32 I : Shown)
	{
		const FHoloLabLayout::FDioramaModel& M = DioramaModels[I];
		UStaticMeshComponent* C = DioramaMeshes[I];
		C->SetRelativeLocation(Shown.Num() == 1 ? FVector::ZeroVector : M.LocationM * 100.0f * S);
		C->SetRelativeRotation(FRotator(0, M.YawDeg, 0));
		C->SetRelativeScale3D(FVector(S));
		for (int32 K = 0; K < C->GetNumMaterials(); ++K)
		{
			UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(C->GetMaterial(K));
			if (!Mid) { Mid = C->CreateDynamicMaterialInstance(K); }
			if (Mid) { Mid->SetScalarParameterValue(TEXT("Motion"), bAnimateDiorama ? 1.0f : 0.0f); } // scan lines and flicker
		}
	}
	if (!bAnimateDiorama) { Diorama->SetRelativeRotation(FRotator::ZeroRotator); }
}

void AHoloChamberDisplayActor::Configure(FHoloUIContextRef Context, float DisplayHeightCm)
{
	Ctx = Context;
	BaseRotation = GetActorRotation();
	for (int32 I = 0; I < Slices.Num(); ++I)
	{
		UWidgetComponent* W = Slices[I];
		// Slices are stacked in depth (towards the viewer along local +X), not vertically.
		// Centred on the pivot so the stack (and its cinematic rotation) stays inside the 1 m glass sphere.
		W->SetRelativeLocation(FVector((I - 2.5f) * 9.0f, 0, DisplayHeightCm));
		W->SetRedrawTime(0.5f);
		TSharedPtr<SHoloImageView> View;
		W->SetSlateWidget(SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor(FLinearColor(0.02f, 0.05f, 0.08f, I == 0 ? 1.0f : 0.0f)).ColorAndOpacity(FLinearColor(1, 1, 1, I == 0 ? 1.0f : 0.35f))[SAssignNew(View, SHoloImageView).ImageSize(440.0f).MaxDisplaySize(256)]);
		Views.Add(View);
	}
	Caption->SetRelativeLocation(FVector(0, 0, DisplayHeightCm + 135.0f)); // above the sphere and halo ring
	Ctx->Experiments->OnActiveResultChanged.AddUObject(this, &AHoloChamberDisplayActor::Refresh);
	Ctx->Presentation->OnChanged.AddUObject(this, &AHoloChamberDisplayActor::Refresh);
	Refresh();
}

int32 AHoloChamberDisplayActor::GetNumVisibleSlices() const
{
	int32 N = 0;
	for (const TObjectPtr<UWidgetComponent>& W : Slices) { N += (W && W->IsVisible()) ? 1 : 0; }
	return N;
}

void AHoloChamberDisplayActor::Refresh()
{
	if (!Ctx.IsValid()) { return; }
	// Prefer the newest hologram reconstruction (the chamber's purpose); otherwise the active result's first image.
	TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetLatestOfKind(EHoloRunKind::CghGeneration);
	if (!R.IsValid()) { R = Ctx->Experiments->GetLatestOfKind(EHoloRunKind::MultiPlaneCgh); }
	if (!R.IsValid()) { R = Ctx->Experiments->GetActiveResult(); }
	const FHoloImageProduct* P = R.IsValid() ? (R->FindImage(TEXT("reconstruction")) ? R->FindImage(TEXT("reconstruction")) : (R->Images.Num() > 0 ? &R->Images[0] : nullptr)) : nullptr;
	const UHoloUserSettings* S = Ctx->GetSettings();
	const bool bCinematic = Ctx->Presentation->Mode == EHoloPresentation::Cinematic && !(S && S->bLowEffects);
	// Picture holograms (wild world, T. rex, savanna) are shown as 3D models in the cinematic view; low effects keeps
	// the models but stops their motion. The scientific view always shows the numerical reconstruction.
	DioramaScene = R.IsValid() ? PictureTarget(*R) : FString();
	const bool bHasScene = DioramaModels.ContainsByPredicate([this](const FHoloLabLayout::FDioramaModel& M) { return M.Scenes.Contains(DioramaScene); });
	bDioramaVisible = Ctx->Presentation->Mode == EHoloPresentation::Cinematic && !DioramaScene.IsEmpty() && bHasScene;
	bAnimateDiorama = bDioramaVisible && !(S && (S->bReducedMotion || S->bLowEffects));
	bAnimate = bCinematic && !bDioramaVisible && !(S && S->bReducedMotion);
	UpdateDiorama();
	for (int32 I = 0; I < Slices.Num(); ++I)
	{
		const bool bVisible = !bDioramaVisible && (I == 0 || bCinematic);
		Slices[I]->SetVisibility(bVisible);
		if (bVisible) { Views[I]->SetProduct(P, Ctx->GetColormap(), holo::viz::EScale::Linear); }
	}
	if (!bAnimate) { Pivot->SetRelativeRotation(BaseRotation); }
	Caption->SetText(FText::FromString(bDioramaVisible
		? TEXT("3D models of the picture (cinematic): an illustrative hologram display, not computed light. Data unchanged.")
		: bCinematic
		? TEXT("Illustrative view of the numerical result (cinematic). Not a physical hologram; data unchanged.")
		: (P ? FString::Printf(TEXT("%s - scientific view"), *P->Title) : FString(TEXT("Run a simulation to display its result here")))));
}

void AHoloChamberDisplayActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bAnimate)
	{
		Pivot->AddRelativeRotation(FRotator(0, 8.0f * DeltaSeconds, 0));
	}
	if (bAnimateDiorama)
	{
		Diorama->AddRelativeRotation(FRotator(0, DioramaSpin * DeltaSeconds, 0));
		OrbitAngle = FMath::Fmod(OrbitAngle + DioramaOrbitSpeed * DeltaSeconds, 360.0f);
		for (int32 I = 0; I < DioramaMeshes.Num(); ++I)
		{
			const FHoloLabLayout::FDioramaModel& M = DioramaModels[I];
			if (!M.bOrbit || !DioramaMeshes[I]->IsVisible()) { continue; }
			const float Radius = FMath::Max(6.0f, FVector2D(M.LocationM.X, M.LocationM.Y).Size());
			const float A = FMath::DegreesToRadians(OrbitAngle);
			DioramaMeshes[I]->SetRelativeLocation(FVector(Radius * FMath::Cos(A), Radius * FMath::Sin(A), M.LocationM.Z) * 100.0f * DioramaScale);
			DioramaMeshes[I]->SetRelativeRotation(FRotator(0, OrbitAngle + 90.0f, 0)); // flies along its circle
		}
	}
}
