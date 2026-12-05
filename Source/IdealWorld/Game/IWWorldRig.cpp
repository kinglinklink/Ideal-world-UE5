#include "IWWorldRig.h"

#include "IWPartMesh.h"
#include "IWUnits.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/World.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AIWWorldRig::AIWWorldRig()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Root);
	Pad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pad"));
	Pad->SetupAttachment(Root);
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(Root);
	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Root);
	Grid = CreateDefaultSubobject<ULineBatchComponent>(TEXT("Grid"));
	Grid->SetupAttachment(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Ground->SetStaticMesh(Cube.Object);
		Pad->SetStaticMesh(Cube.Object);
	}
}

void AIWWorldRig::BeginPlay()
{
	Super::BeginPlay();

	// The engine cube is 1 m. The ground is a 400 m slab whose top is Z = 0,
	// centred on the pad. Collision is the ground only; the pad is a colour.
	const float PadMetres = (float)IW::GridSize::CellsX * (float)IW::Units::Cell;
	const FVector PadCentre(PadMetres * 50.0f, PadMetres * 50.0f, 0.0f);

	Ground->SetWorldScale3D(FVector(400.0f, 400.0f, 0.5f));
	Ground->SetWorldLocation(PadCentre + FVector(0.0f, 0.0f, -25.0f));
	Ground->SetMobility(EComponentMobility::Static);
	Ground->SetCollisionProfileName(TEXT("BlockAll"));
	Ground->SetCastShadow(false);
	if (UPhysicalMaterial* Surface = IWPartMesh::MakeFrictionMaterial(this, IW::Units::WorldFriction))
	{
		// WorldFriction is 1, and sqrt(1) is 1, so the ground contributes 1
		// to the Multiply combine. MakeFrictionMaterial already takes the square root.
		Surface->Friction = 1.0f;
		Ground->SetPhysMaterialOverride(Surface);
	}
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (UMaterialInstanceDynamic* Dirt = UMaterialInstanceDynamic::Create(Base, this))
		{
			Dirt->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.34f, 0.40f, 0.28f));
			Ground->SetMaterial(0, Dirt);
		}
		if (UMaterialInstanceDynamic* Concrete = UMaterialInstanceDynamic::Create(Base, this))
		{
			Concrete->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.45f, 0.46f, 0.48f));
			Pad->SetMaterial(0, Concrete);
		}
	}

	// Visual top sits 3 mm under the grid plane so parts resting on Y = 0
	// are not coplanar with it.
	Pad->SetWorldScale3D(FVector(PadMetres, PadMetres, 0.04f));
	Pad->SetWorldLocation(PadCentre + FVector(0.0f, 0.0f, -2.3f));
	Pad->SetMobility(EComponentMobility::Static);
	Pad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pad->SetCastShadow(false);

	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true);
	Sun->SetIntensity(10.0f);
	Sun->SetCastShadows(true);
	Sun->DynamicShadowDistanceMovableLight = 15000.0f;
	Sun->CascadeDistributionExponent = 2.2f;
	Sun->SetWorldRotation(FRotator(-42.0f, 35.0f, 0.0f));

	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;
	SkyLight->bRealTimeCapture = false;
	SkyLight->SetIntensity(1.0f);
	GetWorldTimerManager().SetTimer(SkyTimer, this, &AIWWorldRig::RecaptureSky, 0.3f, false);

	Fog->SetFogDensity(0.003f);
	Fog->SetFogHeightFalloff(0.2f);
	Fog->SetFogInscatteringColor(FLinearColor(0.72f, 0.80f, 0.88f));

	// 1 m lines, with a stronger line every 4 m. 0.25 m snapping is not drawn.
	const float Extent = PadMetres * 100.0f;
	const float Z = 0.4f;
	const FLinearColor Minor(0.15f, 0.16f, 0.18f);
	const FLinearColor Major(0.55f, 0.58f, 0.62f);
	const int Cells = (int)PadMetres;
	for (int Step = 0; Step <= Cells; ++Step)
	{
		const float At = Step * 100.0f;
		const FLinearColor Color = (Step % 4 == 0) ? Major : Minor;
		const float Thickness = (Step % 4 == 0) ? 1.5f : 0.6f;
		Grid->DrawLine(FVector(At, 0.0f, Z), FVector(At, Extent, Z), Color, SDPG_World, Thickness, 0.0f);
		Grid->DrawLine(FVector(0.0f, At, Z), FVector(Extent, At, Z), Color, SDPG_World, Thickness, 0.0f);
	}
}

void AIWWorldRig::RecaptureSky()
{
	if (SkyLight) { SkyLight->RecaptureSky(); }
}
