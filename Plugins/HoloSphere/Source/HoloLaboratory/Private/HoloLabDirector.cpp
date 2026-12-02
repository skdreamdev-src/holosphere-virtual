#include "HoloLabDirector.h"

#include "Components/BoxComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HoloAudioSubsystem.h"
#include "HoloCoordinates.h"
#include "HoloLabActors.h"
#include "HoloRayOverlayActor.h"
#include "HoloUIStyle.h"

AHoloLabDirector::AHoloLabDirector()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

FVector AHoloLabDirector::BenchToWorld(const FVector3d& P) const
{
	// Bench surface = solver z = 0; instruments carry their optical axis 0.125 m above their base (Blender convention).
	return Layout.BenchSurfaceOrigin + FHoloCoordinates::SolverToUE(P);
}

void AHoloLabDirector::AddMeshComponent(UStaticMesh* Mesh, const FTransform& T, UMaterialInterface* Material)
{
	if (!Mesh) { return; }
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(RootComponent);
	C->SetRelativeTransform(T);
	if (Material) { C->SetMaterial(0, Material); }
	C->RegisterComponent();
	EnvironmentComponents.Add(C);
}

void AHoloLabDirector::BuildEnvironment()
{
	const FVector Room = Layout.RoomSize;
	const float Tile = FMath::Max(100.0f, Layout.TileCm);
	UStaticMesh* Floor = HoloLab::LoadMesh(Layout.FloorMesh);
	UStaticMesh* Wall = HoloLab::LoadMesh(Layout.WallMesh);
	UStaticMesh* Ceiling = HoloLab::LoadMesh(Layout.CeilingMesh);
	UStaticMesh* Cube = HoloLab::BasicShape(TEXT("Cube"));
	const int32 NX = FMath::CeilToInt(Room.X / Tile), NY = FMath::CeilToInt(Room.Y / Tile);
	auto Instanced = [this](UStaticMesh* Mesh) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetMobility(EComponentMobility::Movable);
		I->SetStaticMesh(Mesh);
		I->SetupAttachment(RootComponent);
		I->RegisterComponent();
		EnvironmentComponents.Add(I);
		return I;
	};
	// Floor and ceiling: modular tiles when imported, otherwise single slabs.
	if (Floor)
	{
		UInstancedStaticMeshComponent* I = Instanced(Floor);
		for (int32 X = 0; X < NX; ++X) { for (int32 Y = 0; Y < NY; ++Y) { I->AddInstance(FTransform(FVector(-Room.X * 0.5f + (X + 0.5f) * Tile, -Room.Y * 0.5f + (Y + 0.5f) * Tile, 0))); } }
	}
	else
	{
		AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(0, 0, -5), FVector(Room.X / 100.0f, Room.Y / 100.0f, 0.1f)), HoloLab::Tint(this, FLinearColor(0.025f, 0.035f, 0.045f)));
	}
	if (Ceiling)
	{
		UInstancedStaticMeshComponent* I = Instanced(Ceiling);
		for (int32 X = 0; X < NX; ++X) { for (int32 Y = 0; Y < NY; ++Y) { I->AddInstance(FTransform(FVector(-Room.X * 0.5f + (X + 0.5f) * Tile, -Room.Y * 0.5f + (Y + 0.5f) * Tile, Room.Z))); } }
	}
	else
	{
		AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(0, 0, Room.Z + 5), FVector(Room.X / 100.0f, Room.Y / 100.0f, 0.1f)), HoloLab::Tint(this, FLinearColor(0.06f, 0.07f, 0.08f)));
	}
	// Walls: panels face the room (+X of the panel towards the centre).
	if (Wall)
	{
		UInstancedStaticMeshComponent* I = Instanced(Wall);
		for (int32 K = 0; K < NX; ++K)
		{
			const float X = -Room.X * 0.5f + (K + 0.5f) * Tile;
			I->AddInstance(FTransform(FRotator(0, 90, 0), FVector(X, -Room.Y * 0.5f, 0)));
			I->AddInstance(FTransform(FRotator(0, -90, 0), FVector(X, Room.Y * 0.5f, 0)));
		}
		for (int32 K = 0; K < NY; ++K)
		{
			const float Y = -Room.Y * 0.5f + (K + 0.5f) * Tile;
			I->AddInstance(FTransform(FRotator(0, 0, 0), FVector(-Room.X * 0.5f, Y, 0)));
			I->AddInstance(FTransform(FRotator(0, 180, 0), FVector(Room.X * 0.5f, Y, 0)));
		}
	}
	else
	{
		UMaterialInterface* WallMat = HoloLab::Tint(this, FLinearColor(0.09f, 0.11f, 0.13f));
		AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(0, -Room.Y * 0.5f, Room.Z * 0.5f), FVector(Room.X / 100.0f, 0.2f, Room.Z / 100.0f)), WallMat);
		AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(0, Room.Y * 0.5f, Room.Z * 0.5f), FVector(Room.X / 100.0f, 0.2f, Room.Z / 100.0f)), WallMat);
		AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(-Room.X * 0.5f, 0, Room.Z * 0.5f), FVector(0.2f, Room.Y / 100.0f, Room.Z / 100.0f)), WallMat);
		AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(Room.X * 0.5f, 0, Room.Z * 0.5f), FVector(0.2f, Room.Y / 100.0f, Room.Z / 100.0f)), WallMat);
	}
	// Optical bench: table + rail.
	const FVector B = Layout.BenchSurfaceOrigin;
	const FVector Table = Layout.BenchTableSize;
	// Table body plus a 6 cm breadboard top (M6 holes on a 25 mm grid, world-aligned texture; tinted cube if missing).
	const float TopCm = FMath::Min(6.0f, B.Z * 0.5f);
	AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(B.X + Table.X * 0.5f - 20.0f, B.Y, (B.Z - TopCm) * 0.5f), FVector(Table.X / 100.0f, Table.Y / 100.0f, (B.Z - TopCm) / 100.0f)), HoloLab::Tint(this, FLinearColor(0.03f, 0.04f, 0.05f)));
	UMaterialInterface* Breadboard = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/MI_HV_Breadboard.MI_HV_Breadboard"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	AddMeshComponent(Cube, FTransform(FRotator::ZeroRotator, FVector(B.X + Table.X * 0.5f - 20.0f, B.Y, B.Z - TopCm * 0.5f), FVector(Table.X / 100.0f, Table.Y / 100.0f, TopCm / 100.0f)),
		Breadboard ? Breadboard : HoloLab::Tint(this, FLinearColor(0.35f, 0.38f, 0.41f)));
	if (UStaticMesh* Rail = HoloLab::LoadMesh(Layout.RailMesh))
	{
		AddMeshComponent(Rail, FTransform(FRotator::ZeroRotator, B + Layout.RailOffset - FVector(0, 0, 6.5f)));
	}
	// Central chamber platform.
	if (UStaticMesh* Platform = HoloLab::LoadMesh(Layout.ChamberMesh))
	{
		AddMeshComponent(Platform, FTransform(Layout.ChamberLocation));
	}
	else
	{
		AddMeshComponent(HoloLab::BasicShape(TEXT("Cylinder")), FTransform(FRotator::ZeroRotator, Layout.ChamberLocation + FVector(0, 0, 10), FVector(3.0f, 3.0f, 0.2f)), HoloLab::Tint(this, FLinearColor(0.05f, 0.08f, 0.1f)));
	}
	// Halo ring, projection base and glass presentation sphere (decorative; shared floor-centre pivot).
	for (const FString& Extra : Layout.ChamberExtraMeshes)
	{
		if (UStaticMesh* M = HoloLab::LoadMesh(Extra))
		{
			AddMeshComponent(M, FTransform(Layout.ChamberLocation));
			if (UStaticMeshComponent* C = Cast<UStaticMeshComponent>(EnvironmentComponents.Last()))
			{
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision); // the chamber station's box already blocks walking in
				C->SetCastShadow(!Extra.Contains(TEXT("Sphere")));      // clear glass casts no shadow
			}
		}
	}
	// Atmosphere: a light blue haze for depth (art direction); starts beyond station viewing distance.
	if (Layout.FogDensity > 0.0f)
	{
		UExponentialHeightFogComponent* Fog = NewObject<UExponentialHeightFogComponent>(this);
		Fog->SetupAttachment(RootComponent);
		Fog->SetFogDensity(Layout.FogDensity);
		Fog->SetFogHeightFalloff(Layout.FogHeightFalloff);
		Fog->SetStartDistance(Layout.FogStartCm);
		Fog->SetFogMaxOpacity(Layout.FogMaxOpacity);
		Fog->SetFogInscatteringColor(Layout.FogColor);
		Fog->RegisterComponent();
		EnvironmentComponents.Add(Fog);
	}
	// Unbound post-process: limited auto-exposure range so unlit station screens stay readable next to lit walls;
	// no bloom in the scientific view (cinematic glow is added by the presentation layer only).
	UPostProcessComponent* PP = NewObject<UPostProcessComponent>(this);
	PP->SetupAttachment(RootComponent);
	PP->bUnbound = true;
	PP->Settings.bOverride_AutoExposureMinBrightness = true;
	PP->Settings.AutoExposureMinBrightness = Layout.ExposureMinEv;
	PP->Settings.bOverride_AutoExposureMaxBrightness = true;
	PP->Settings.AutoExposureMaxBrightness = Layout.ExposureMaxEv;
	PP->Settings.bOverride_BloomIntensity = true;
	PP->Settings.BloomIntensity = 0.15f;
	PP->RegisterComponent();
	EnvironmentComponents.Add(PP);
	// Lights (movable; no baked lighting, ADR-002).
	for (const FHoloLabLayout::FLight& L : Layout.Lights)
	{
		UPointLightComponent* P = NewObject<UPointLightComponent>(this);
		P->SetMobility(EComponentMobility::Movable);
		P->SetupAttachment(RootComponent);
		P->SetRelativeLocation(L.Location);
		P->SetIntensityUnits(ELightUnits::Lumens);
		P->SetIntensity(L.IntensityLumens);
		P->SetAttenuationRadius(L.RadiusCm);
		P->SetLightColor(L.Color);
		P->SetCastShadows(L.bShadows);
		P->RegisterComponent();
		EnvironmentComponents.Add(P);
	}
}

void AHoloLabDirector::Build(FHoloUIContextRef InContext)
{
	Ctx = InContext;
	holo::ValidationReport R;
	Layout = FHoloLabLayout::LoadDefault(R);
	if (Ctx->Log.IsValid()) { Ctx->Log->AddReport(R, TEXT("Laboratory layout")); }
	BuildEnvironment();
	UWorld* W = GetWorld();
	const UHoloUserSettings* S = Ctx->GetSettings();
	const float Redraw = (S && S->bLowEffects) ? 1.0f : 0.5f;
	for (const FHoloLabLayout::FStation& St : Layout.Stations)
	{
		AHoloStationActor* A = W->SpawnActor<AHoloStationActor>(St.Location, FRotator::ZeroRotator);
		if (!A) { continue; }
		if (St.Station == EHoloStation::Chamber)
		{
			A->Configure(St.Station, Ctx.ToSharedRef(), FString(), St.ScreenYawDeg, Redraw);
			A->Console->SetVisibility(false);
			A->Console->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			A->Screen->SetVisibility(false); // the chamber display is the screen here
			A->Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			A->NamePlate->SetRelativeLocation(FVector(-160, 0, 290));
			UBoxComponent* Box = NewObject<UBoxComponent>(A);
			Box->SetBoxExtent(FVector(120, 120, 140));
			Box->SetRelativeLocation(FVector(0, 0, 160));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Box->SetupAttachment(A->GetRootComponent());
			Box->RegisterComponent();
		}
		else
		{
			A->Configure(St.Station, Ctx.ToSharedRef(), Layout.WorkstationMesh, St.ScreenYawDeg, Redraw);
		}
		Stations.Add(A);
		if (UHoloAudioSubsystem* Audio = UHoloAudioSubsystem::Get(this))
		{
			if (!St.Ambience.IsEmpty()) { Audio->AddAmbienceZone(St.Ambience, St.Location + FVector(0, 0, 200), 250.0f, 900.0f); }
		}
	}
	Chamber = W->SpawnActor<AHoloChamberDisplayActor>(Layout.ChamberLocation, FRotator(0, 180, 0));
	if (Chamber)
	{
		Chamber->Configure(Ctx.ToSharedRef(), Layout.ChamberDisplayHeight);
		Chamber->ConfigureDiorama(Layout, Layout.ChamberDisplayHeight);
	}
	Rays = W->SpawnActor<AHoloRayOverlayActor>(FVector::ZeroVector, FRotator::ZeroRotator);
	Ctx->Project->OnChanged.AddWeakLambda(this, [this](EHoloProjectChange) { SyncBench(); });
	Ctx->Project->OnSelectionChanged.AddWeakLambda(this, [this](const FGuid&) { SyncBench(); });
	Ctx->Experiments->OnActiveResultChanged.AddUObject(this, &AHoloLabDirector::SyncRays);
	Ctx->Presentation->OnChanged.AddUObject(this, &AHoloLabDirector::SyncRays);
	if (UHoloAudioSubsystem* Audio = UHoloAudioSubsystem::Get(this)) { Audio->PlayMusic(TEXT("HV_AUD_MUS_ResearchThemeA")); }
	SyncBench();
	SyncRays();
}

void AHoloLabDirector::SyncBench()
{
	if (!Ctx.IsValid()) { return; }
	const FHoloProject& P = Ctx->Project->GetProject();
	TSet<FGuid> Alive;
	for (const FHoloComponent& C : P.Components)
	{
		Alive.Add(C.Id);
		TObjectPtr<AHoloBenchComponentActor>* Found = BenchActors.Find(C.Id);
		AHoloBenchComponentActor* A = Found ? Found->Get() : nullptr;
		if (!A)
		{
			A = GetWorld()->SpawnActor<AHoloBenchComponentActor>(FVector::ZeroVector, FRotator::ZeroRotator);
			if (!A) { continue; }
			BenchActors.Add(C.Id, A);
		}
		// Instrument pivot = base; its optical axis is 0.125 m above the base, i.e. at the component's solver Z.
		FHoloTransform T = C.Transform;
		T.PositionM.Z -= 0.125;
		FTransform UE = FHoloCoordinates::ToUETransform(T);
		UE.SetLocation(Layout.BenchSurfaceOrigin + UE.GetLocation());
		A->SetActorTransform(UE);
		A->Configure(C, Ctx->Project->GetSelection() == C.Id);
	}
	for (auto It = BenchActors.CreateIterator(); It; ++It)
	{
		if (!Alive.Contains(It.Key()))
		{
			if (It.Value()) { It.Value()->Destroy(); }
			It.RemoveCurrent();
		}
	}
}

void AHoloLabDirector::SyncRays()
{
	if (!Ctx.IsValid() || !Rays) { return; }
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetActiveResult();
	if (!R.IsValid() || R->Rays.Num() == 0)
	{
		Rays->ClearRays();
		return;
	}
	const UHoloUserSettings* S = Ctx->GetSettings();
	const EHoloPresentation Mode = (S && S->bLowEffects) ? EHoloPresentation::Scientific : Ctx->Presentation->Mode;
	Rays->ShowRays(R->Rays, Mode, Ctx->GetColormap(), S && S->bReducedMotion, Layout.BenchSurfaceOrigin);
}

const FHoloLabLayout::FStation* AHoloLabDirector::NearestStation(const FVector& WorldLocation, float MaxDistanceCm) const
{
	const FHoloLabLayout::FStation* Best = nullptr;
	float BestD = MaxDistanceCm;
	for (const FHoloLabLayout::FStation& S : Layout.Stations)
	{
		const float D = FVector::Dist2D(S.Location, WorldLocation);
		if (D < BestD) { BestD = D; Best = &S; }
	}
	return Best;
}

AHoloStationActor* AHoloLabDirector::FindStationActor(EHoloStation Station) const
{
	for (const TObjectPtr<AHoloStationActor>& A : Stations) { if (A && A->Station == Station) { return A; } }
	return nullptr;
}

const AHoloBenchComponentActor* AHoloLabDirector::FindBenchActor(const FGuid& Id) const
{
	const TObjectPtr<AHoloBenchComponentActor>* A = BenchActors.Find(Id);
	return A ? A->Get() : nullptr;
}

int32 AHoloLabDirector::GetNumDrawnRaySegments() const
{
	return Rays ? Rays->GetNumDrawnSegments() : 0;
}
