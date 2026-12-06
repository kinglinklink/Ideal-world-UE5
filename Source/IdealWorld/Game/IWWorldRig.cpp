#include "IWWorldRig.h"

#include "IdealWorld.h"
#include "IWConv.h"
#include "IWPartMesh.h"
#include "IWUnits.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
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
	Water = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Water"));
	Water->SetupAttachment(Root);
	Island = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Island"));
	Island->SetupAttachment(Root);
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
		Water->SetStaticMesh(Cube.Object);
	}
}

void AIWWorldRig::BeginPlay()
{
	Super::BeginPlay();

	const float PadMetres = (float)IW::GridSize::CellsX * (float)IW::Units::Cell;
	const FVector PadCentre(PadMetres * 50.0f, PadMetres * 50.0f, 0.0f);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	// Far below the island, so walking off the mesh does not fall forever.
	Ground->SetWorldScale3D(FVector(4000.0f, 4000.0f, 1.0f));
	Ground->SetWorldLocation(FVector(0.0f, 0.0f, -6000.0f));
	Ground->SetMobility(EComponentMobility::Static);
	Ground->SetCollisionProfileName(TEXT("BlockAll"));
	Ground->SetCastShadow(false);
	if (UPhysicalMaterial* Surface = IWPartMesh::MakeFrictionMaterial(this, IW::Units::WorldFriction))
	{
		Surface->Friction = 1.0f;
		Ground->SetPhysMaterialOverride(Surface);
		Pad->SetPhysMaterialOverride(Surface);
	}
	if (Base)
	{
		if (UMaterialInstanceDynamic* Dark = UMaterialInstanceDynamic::Create(Base, this))
		{
			Dark->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.08f, 0.09f, 0.1f));
			Ground->SetMaterial(0, Dark);
		}
		if (UMaterialInstanceDynamic* Concrete = UMaterialInstanceDynamic::Create(Base, this))
		{
			Concrete->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.57f, 0.60f));
			Pad->SetMaterial(0, Concrete);
		}
		if (UMaterialInstanceDynamic* Lake = UMaterialInstanceDynamic::Create(Base, this))
		{
			Lake->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.32f, 0.42f));
			Water->SetMaterial(0, Lake);
		}
	}

	// Lake surface, 20.4 m under the pad (map_info.gd LAKE_Y). Visual only.
	Water->SetMobility(EComponentMobility::Static);
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Water->SetCastShadow(false);
	Water->SetWorldScale3D(FVector(4000.0f, 4000.0f, 0.05f));
	Water->SetWorldLocation(PadCentre + FVector(0.0f, 0.0f, -2040.0f - 2.5f));

	// The pad is solid. Its top sits a few millimetres under Y = 0 so a
	// resting part is not coplanar with the slab.
	Pad->SetWorldScale3D(FVector(PadMetres, PadMetres, 0.2f));
	Pad->SetWorldLocation(PadCentre + FVector(0.0f, 0.0f, -10.3f));
	Pad->SetMobility(EComponentMobility::Static);
	Pad->SetCollisionProfileName(TEXT("BlockAll"));
	Pad->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Pad->SetCastShadow(true);

	BuildIsland();
	BuildHangar();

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

	// 1 m lines, stronger every 4 m, sitting just above the slab. Snapping
	// is still 0.25 m; the ghost and its wire box show that step.
	const float Extent = PadMetres * 100.0f;
	const float Z = 3.0f;
	const FLinearColor Minor(0.72f, 0.78f, 0.84f);
	const FLinearColor Major(0.95f, 0.97f, 1.0f);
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

namespace
{
	// terrain.gd / map_info.gd. Height is metres above the pad.
	constexpr double DetailOriginX = -7636.0;
	constexpr double DetailOriginZ = -3872.0;
	constexpr double DetailSpacing = 4.0;
	constexpr double DetailScale = 100.0;
	constexpr double DetailOffset = 200.0;

	bool LoadHeights(TArray64<uint8>& Raw, int32& Width, int32& Height)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("MapData/terrain_detail.png"));
		TArray<uint8> File;
		if (!FFileHelper::LoadFileToArray(File, *Path)) { return false; }
		IImageWrapperModule& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Wrapper = Images.CreateImageWrapper(EImageFormat::PNG);
		if (!Wrapper.IsValid() || !Wrapper->SetCompressed(File.GetData(), File.Num())) { return false; }
		// RGBA, not RGB: the Windows RGB macro renames the enumerator, and 5.8
		// only has RGBA and BGRA. R and G stay the first two bytes.
		if (!Wrapper->GetRaw(ERGBFormat::RGBA, 8, Raw)) { return false; }
		Width = Wrapper->GetWidth();
		Height = Wrapper->GetHeight();
		return Width > 1 && Height > 1 && Raw.Num() >= (int64)Width * Height * 4;
	}

	float HeightAt(const TArray64<uint8>& Raw, int32 Width, int32 Height, double X, double Z)
	{
		const double Gx = (X - DetailOriginX) / DetailSpacing;
		const double Gz = (Z - DetailOriginZ) / DetailSpacing;
		const int32 Ix = FMath::Clamp((int32)Gx, 0, Width - 1);
		const int32 Iz = FMath::Clamp((int32)Gz, 0, Height - 1);
		const int32 Index = (Iz * Width + Ix) * 4;
		const int32 Value = (int32)Raw[Index] * 256 + (int32)Raw[Index + 1];
		return (float)Value / (float)DetailScale - (float)DetailOffset;
	}

	bool InsidePad(double X, double Z)
	{
		const double Pad = (double)IW::GridSize::CellsX * IW::Units::Cell;
		return X >= 0.0 && Z >= 0.0 && X <= Pad && Z <= Pad;
	}
}

void AIWWorldRig::BuildIsland()
{
	if (!Island) { return; }
	TArray64<uint8> Raw;
	int32 ImageW = 0;
	int32 ImageH = 0;
	if (!LoadHeights(Raw, ImageW, ImageH))
	{
		UE_LOG(LogIdealWorld, Warning, TEXT("terrain_detail.png did not load. The pad still has a floor."));
		return;
	}

	// A kilometre-scale patch around the pad: lake to the north, hills south.
	constexpr double X0 = -512.0;
	constexpr double X1 = 768.0;
	constexpr double Z0 = -768.0;
	constexpr double Z1 = 1024.0;
	constexpr double Step = 8.0;
	const int32 Nx = (int32)((X1 - X0) / Step) + 1;
	const int32 Nz = (int32)((Z1 - Z0) / Step) + 1;

	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	Verts.Reserve(Nx * Nz);
	for (int32 Iz = 0; Iz < Nz; ++Iz)
	{
		for (int32 Ix = 0; Ix < Nx; ++Ix)
		{
			const double X = X0 + Ix * Step;
			const double Z = Z0 + Iz * Step;
			const float H = HeightAt(Raw, ImageW, ImageH, X, Z);
			Verts.Add(IWConv::ToUE(IW::Vec3(X, (double)H, Z)));
			Normals.Add(FVector::UpVector);
			UV.Add(FVector2D((float)Ix, (float)Iz));
			const float Grass = FMath::Clamp(0.55f - H * 0.004f, 0.25f, 0.7f);
			Colors.Add(H < -16.0f ? FLinearColor(0.55f, 0.5f, 0.35f) : FLinearColor(0.28f, Grass, 0.22f));
		}
	}
	for (int32 Iz = 0; Iz < Nz - 1; ++Iz)
	{
		for (int32 Ix = 0; Ix < Nx - 1; ++Ix)
		{
			const double X = X0 + Ix * Step;
			const double Z = Z0 + Iz * Step;
			if (InsidePad(X, Z) && InsidePad(X + Step, Z) && InsidePad(X, Z + Step) && InsidePad(X + Step, Z + Step))
			{
				continue;
			}
			const int32 A = Iz * Nx + Ix;
			const int32 B = A + 1;
			const int32 D = A + Nx;
			const int32 C = D + 1;
			Tris.Add(A); Tris.Add(B); Tris.Add(D);
			Tris.Add(B); Tris.Add(C); Tris.Add(D);
		}
	}

	Island->SetMobility(EComponentMobility::Static);
	Island->bUseComplexAsSimpleCollision = true;
	Island->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV, Colors, Tangents, true);
	Island->SetCollisionProfileName(TEXT("BlockAll"));
	Island->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Island->SetCastShadow(true);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (UMaterialInstanceDynamic* Grass = UMaterialInstanceDynamic::Create(Base, this))
		{
			Grass->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.34f, 0.46f, 0.26f));
			Island->SetMaterial(0, Grass);
		}
	}
	if (UPhysicalMaterial* Surface = IWPartMesh::MakeFrictionMaterial(this, IW::Units::WorldFriction))
	{
		Surface->Friction = 1.0f;
		Island->SetPhysMaterialOverride(Surface);
	}
}

void AIWWorldRig::BuildHangar()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Cube) { return; }
	const FLinearColor Wall(0.62f, 0.64f, 0.67f);
	const FLinearColor Roof(0.28f, 0.31f, 0.35f);
	const FLinearColor Apron(0.48f, 0.49f, 0.51f);
	// Godot main.gd: hangar centre (32, 0, -32), 56 x 15 x 40 m, door toward +Z.
	auto Box = [&](const IW::Vec3& Center, const IW::Vec3& Size, const FLinearColor& Color, bool bSolid)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->RegisterComponent();
		Mesh->SetMobility(EComponentMobility::Static);
		Mesh->SetWorldLocation(IWConv::ToUE(Center));
		Mesh->SetWorldScale3D(FVector(Size.X, Size.Z, Size.Y));
		Mesh->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bSolid) { Mesh->SetCollisionProfileName(TEXT("BlockAll")); }
		Mesh->SetCastShadow(bSolid);
		if (Base)
		{
			if (UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Base, this))
			{
				Instance->SetVectorParameterValue(TEXT("Color"), Color);
				Mesh->SetMaterial(0, Instance);
			}
		}
		Shells.Add(Mesh);
	};
	Box(IW::Vec3(4.25, 7.5, -32.0), IW::Vec3(0.5, 15.0, 40.0), Wall, true);
	Box(IW::Vec3(59.75, 7.5, -32.0), IW::Vec3(0.5, 15.0, 40.0), Wall, true);
	Box(IW::Vec3(32.0, 7.5, -51.75), IW::Vec3(56.0, 15.0, 0.5), Wall, true);
	Box(IW::Vec3(7.0, 7.5, -12.25), IW::Vec3(6.0, 15.0, 0.5), Wall, true);
	Box(IW::Vec3(57.0, 7.5, -12.25), IW::Vec3(6.0, 15.0, 0.5), Wall, true);
	Box(IW::Vec3(32.0, 13.75, -12.25), IW::Vec3(44.0, 2.5, 0.5), Wall, true);
	Box(IW::Vec3(32.0, 15.4, -32.0), IW::Vec3(58.0, 0.5, 42.0), Roof, true);
	// Apron from the door to the pad. The height map is already flat here.
	Box(IW::Vec3(32.0, 0.03, -6.0), IW::Vec3(56.0, 0.04, 12.0), Apron, false);
}

void AIWWorldRig::RecaptureSky()
{
	if (SkyLight) { SkyLight->RecaptureSky(); }
}
