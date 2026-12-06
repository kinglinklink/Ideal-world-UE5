#include "IWWorldRig.h"

#include "IdealWorld.h"
#include "IWConv.h"
#include "IWGameMode.h"
#include "IWPartMesh.h"
#include "IWSession.h"
#include "IWSurface.h"
#include "IWUnits.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/PostProcessVolume.h"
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
	PrimaryActorTick.bCanEverTick = true;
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
	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(Root);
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
	auto Paint = [this](UPrimitiveComponent* Mesh, const FLinearColor& Color, float Roughness, float Metallic) {
		if (UMaterialInstanceDynamic* Instance = IWSurface::Make(this, Color, Roughness, Metallic, false))
		{
			Mesh->SetMaterial(0, Instance);
		}
	};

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
	Paint(Ground, FLinearColor(0.05f, 0.06f, 0.07f), 0.9f, 0.0f);
	Paint(Pad, FLinearColor(0.42f, 0.43f, 0.45f), 0.92f, 0.0f);
	if (UMaterialInterface* LakeParent = IWSurface::Water())
	{
		if (UMaterialInstanceDynamic* Lake = UMaterialInstanceDynamic::Create(LakeParent, this))
		{
			Lake->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.18f, 0.28f));
			Lake->SetScalarParameterValue(TEXT("Roughness"), 0.04f);
			Lake->SetScalarParameterValue(TEXT("Metallic"), 0.0f);
			Lake->SetScalarParameterValue(TEXT("Opacity"), 0.72f);
			Lake->SetScalarParameterValue(TEXT("Specular"), 0.9f);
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
	Sun->SetLightSourceAngle(1.2f);
	Sun->SetCastShadows(true);
	Sun->DynamicShadowDistanceMovableLight = 80000.0f;
	Sun->CascadeDistributionExponent = 2.2f;
	Sun->SetWorldRotation(FRotator(-38.0f, 40.0f, 0.0f));

	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;
	SkyLight->bRealTimeCapture = true;
	SkyLight->SetIntensity(1.0f);
	GetWorldTimerManager().SetTimer(SkyTimer, this, &AIWWorldRig::RecaptureSky, 0.5f, false);

	// A light haze, not a white wash. The old density plus a near-white
	// inscattering colour is what turned the ground teal and the sky blank.
	Fog->SetFogDensity(0.0006f);
	Fog->SetFogHeightFalloff(0.4f);
	Fog->SetFogInscatteringColor(FLinearColor(0.55f, 0.68f, 0.82f));

	if (UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
	{
		Clouds->SetMaterial(CloudMat);
	}
	else
	{
		UE_LOG(LogIdealWorld, Warning, TEXT("Engine volumetric cloud material is missing. The sky atmosphere is still on."));
	}

	if (UWorld* World = GetWorld())
	{
		APostProcessVolume* Grade = World->SpawnActor<APostProcessVolume>();
		if (Grade)
		{
			Grade->bUnbound = true;
			FPostProcessSettings& Tone = Grade->Settings;
			Tone.bOverride_AutoExposureMethod = true;
			Tone.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
			Tone.bOverride_AutoExposureBias = true;
			Tone.AutoExposureBias = 0.3f;
			Tone.bOverride_BloomIntensity = true;
			Tone.BloomIntensity = 0.3f;
			Tone.bOverride_VignetteIntensity = true;
			Tone.VignetteIntensity = 0.18f;
			Tone.bOverride_MotionBlurAmount = true;
			Tone.MotionBlurAmount = 0.0f;
		}
	}

	DrawGrid();
}

void AIWWorldRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AIWGameMode* Mode = GetWorld() ? Cast<AIWGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	const bool bBuilding = Mode && Mode->Session && !Mode->Session->bSpawned;
	if (Grid)
	{
		Grid->SetVisibility(bBuilding);
	}
	(void)DeltaSeconds;
}

void AIWWorldRig::DrawGrid()
{
	if (!Grid || bGridDrawn) { return; }
	bGridDrawn = true;
	// Only the 64 m pad. The outer lines fade so the grid does not read as
	// the whole island. Hidden once the build is spawned.
	const float PadMetres = (float)IW::GridSize::CellsX * (float)IW::Units::Cell;
	const float Extent = PadMetres * 100.0f;
	const float Z = 3.0f;
	const int Cells = (int)PadMetres;
	for (int Step = 0; Step <= Cells; ++Step)
	{
		const float At = Step * 100.0f;
		const float Edge = FMath::Min((float)Step, (float)(Cells - Step)) / (float)Cells;
		const float Fade = FMath::Clamp(Edge / 0.12f, 0.0f, 1.0f);
		const bool bMajor = Step % 4 == 0;
		const FLinearColor Color = bMajor
			? FLinearColor(0.92f, 0.95f, 1.0f, 0.85f * Fade)
			: FLinearColor(0.75f, 0.82f, 0.9f, 0.45f * Fade);
		const float Thickness = bMajor ? 1.4f : 0.55f;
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
		IslandNote = TEXT("Island height map did not load. You are seeing the flat pad and the water plane.");
		UE_LOG(LogIdealWorld, Error, TEXT("%s"), *IslandNote);
		return;
	}

	// Looking across the pad (+Z) the ground is flat for about 80 m, then the
	// hills rise. The lake is the other way, past the hangar. The opening
	// shot is the flat pad on purpose; it is not a missing mesh.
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
	TArray<float> Heights;
	Verts.Reserve(Nx * Nz);
	Heights.Reserve(Nx * Nz);
	float HeightMin = 1000.0f;
	float HeightMax = -1000.0f;
	for (int32 Iz = 0; Iz < Nz; ++Iz)
	{
		for (int32 Ix = 0; Ix < Nx; ++Ix)
		{
			const double X = X0 + Ix * Step;
			const double Z = Z0 + Iz * Step;
			const float H = HeightAt(Raw, ImageW, ImageH, X, Z);
			HeightMin = FMath::Min(HeightMin, H);
			HeightMax = FMath::Max(HeightMax, H);
			Heights.Add(H);
			Verts.Add(IWConv::ToUE(IW::Vec3(X, (double)H, Z)));
			Normals.Add(FVector::ZeroVector);
			UV.Add(FVector2D((float)X * 0.02f, (float)Z * 0.02f));
			Colors.Add(FLinearColor::White);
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
			const FVector Face = FVector::CrossProduct(Verts[B] - Verts[A], Verts[D] - Verts[A]);
			Normals[A] += Face;
			Normals[B] += Face;
			Normals[D] += Face;
			Normals[B] += Face;
			Normals[C] += Face;
			Normals[D] += Face;
		}
	}
	for (int32 Index = 0; Index < Verts.Num(); ++Index)
	{
		Normals[Index] = Normals[Index].GetSafeNormal();
		if (Normals[Index].IsNearlyZero()) { Normals[Index] = FVector::UpVector; }
		const float H = Heights[Index];
		const float Slope = 1.0f - FMath::Clamp(Normals[Index].Z, 0.0f, 1.0f);
		FLinearColor Land(0.20f, 0.36f, 0.14f);
		if (H < -16.0f) { Land = FLinearColor(0.40f, 0.36f, 0.26f); }
		else if (H < -1.5f) { Land = FLinearColor(0.62f, 0.54f, 0.36f); }
		else if (Slope > 0.45f || H > 90.0f) { Land = FLinearColor(0.38f, 0.37f, 0.34f); }
		else if (H > 45.0f) { Land = FLinearColor(0.30f, 0.34f, 0.24f); }
		else if (Slope > 0.22f) { Land = FLinearColor(0.28f, 0.32f, 0.18f); }
		Colors[Index] = Land;
	}

	// The engine lit material ignores vertex colour, so sand, grass and rock
	// are separate sections, each with its own tint.
	TArray<int32> SandTris;
	TArray<int32> GrassTris;
	TArray<int32> RockTris;
	for (int32 Index = 0; Index + 2 < Tris.Num(); Index += 3)
	{
		const int32 A = Tris[Index];
		const int32 B = Tris[Index + 1];
		const int32 C = Tris[Index + 2];
		const float H = (Heights[A] + Heights[B] + Heights[C]) / 3.0f;
		const float Slope = 1.0f - FMath::Clamp((Normals[A].Z + Normals[B].Z + Normals[C].Z) / 3.0f, 0.0f, 1.0f);
		TArray<int32>* Dest = &GrassTris;
		if (H < -1.5f) { Dest = &SandTris; }
		else if (Slope > 0.45f || H > 90.0f) { Dest = &RockTris; }
		Dest->Add(A);
		Dest->Add(B);
		Dest->Add(C);
	}

	Island->SetMobility(EComponentMobility::Static);
	Island->bUseComplexAsSimpleCollision = true;
	int32 Section = 0;
	auto AddLand = [&](TArray<int32>& Indices, const FLinearColor& Color, float Roughness) {
		if (Indices.Num() == 0) { return; }
		Island->CreateMeshSection_LinearColor(Section, Verts, Indices, Normals, UV, Colors, Tangents, true);
		if (UMaterialInstanceDynamic* Mat = IWSurface::Make(this, Color, Roughness, 0.0f, false))
		{
			Island->SetMaterial(Section, Mat);
		}
		++Section;
	};
	AddLand(GrassTris, FLinearColor(0.20f, 0.36f, 0.14f), 0.9f);
	AddLand(SandTris, FLinearColor(0.62f, 0.54f, 0.36f), 0.95f);
	AddLand(RockTris, FLinearColor(0.38f, 0.37f, 0.34f), 0.82f);
	Island->SetCollisionProfileName(TEXT("BlockAll"));
	Island->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Island->SetCastShadow(true);
	IslandNote = FString::Printf(
		TEXT("Press 1 to place. Island heights %.0f m to %.0f m. The pad is flat. Hills rise past it. The lake is behind the hangar."),
		HeightMin, HeightMax);
	UE_LOG(LogIdealWorld, Display, TEXT("%s"), *IslandNote);
	if (UPhysicalMaterial* Surface = IWPartMesh::MakeFrictionMaterial(this, IW::Units::WorldFriction))
	{
		Surface->Friction = 1.0f;
		Island->SetPhysMaterialOverride(Surface);
	}
}

void AIWWorldRig::BuildHangar()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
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
		if (UMaterialInstanceDynamic* Instance = IWSurface::Make(this, Color, bSolid ? 0.75f : 0.9f, 0.0f, false))
		{
			Mesh->SetMaterial(0, Instance);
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
	ReportIsland();
}

void AIWWorldRig::ReportIsland()
{
	if (IslandNote.IsEmpty()) { return; }
	const AIWGameMode* Mode = GetWorld() ? Cast<AIWGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	if (Mode && Mode->Session)
	{
		Mode->Session->Say(IslandNote);
	}
}
