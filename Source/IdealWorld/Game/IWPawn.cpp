#include "IWPawn.h"

#include "IWGameMode.h"
#include "IWPlayerController.h"
#include "IWMachineActor.h"
#include "IWSession.h"
#include "IWStart.h"

#include "Framework/Application/SlateApplication.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float Radius = 30.0f;
	constexpr float HalfHeight = 90.0f;
}

AIWPawn::AIWPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bUseControllerRotationYaw = false;
	bFindCameraComponentWhenViewTarget = true;

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(Radius, HalfHeight);
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Capsule->SetCollisionObjectType(ECC_Pawn);
	Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Capsule->SetGenerateOverlapEvents(false);
	SetRootComponent(Capsule);

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Capsule);
	// Eye at 1.6 m, matching the Godot player. First person until you scroll.
	Arm->SetRelativeLocation(FVector(0.0f, 0.0f, 70.0f));
	Arm->TargetArmLength = 0.0f;
	Arm->bUsePawnControlRotation = true;
	Arm->bDoCollisionTest = true;
	Arm->ProbeSize = 12.0f;
	Arm->bInheritRoll = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(75.0f);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	BodyMesh->SetupAttachment(Capsule);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCastShadow(true);
	BodyMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.8f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded()) { BodyMesh->SetStaticMesh(Cylinder.Object); }
}

void AIWPawn::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (UMaterialInstanceDynamic* Skin = UMaterialInstanceDynamic::Create(Base, this))
		{
			Skin->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.25f, 0.38f, 0.62f));
			BodyMesh->SetMaterial(0, Skin);
		}
	}
	FindSession();
	// Possess may have happened against a Player Start. The apron still wins.
	TeleportFeet(IWStart::FeetCm(), IWStart::Look());
}

void AIWPawn::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	TeleportFeet(IWStart::FeetCm(), IWStart::Look());
}

void AIWPawn::FindSession()
{
	if (Session) { return; }
	const AIWGameMode* Mode = GetWorld() ? Cast<AIWGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	if (Mode) { Session = Mode->Session; }
}

void AIWPawn::TeleportFeet(const FVector& FeetCm, const FRotator& Look)
{
	SetActorLocation(FeetCm + FVector(0.0f, 0.0f, HalfHeight));
	Velocity = FVector::ZeroVector;
	bGrounded = true;
	if (AController* Owned = GetController()) { Owned->SetControlRotation(Look); }
}

bool AIWPawn::ProbeGround() const
{
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(IWGround), false, this);
	FHitResult Hit;
	const FVector Start = GetActorLocation();
	const bool bHit = GetWorld()->SweepSingleByObjectType(
		Hit, Start, Start - FVector(0.0f, 0.0f, 8.0f), FQuat::Identity, Objects,
		FCollisionShape::MakeCapsule(Radius - 1.0f, HalfHeight), Params);
	return bHit && !Hit.bStartPenetrating && Hit.Normal.Z > 0.55f;
}

void AIWPawn::Look(float DeltaSeconds)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) { return; }
	// Looking is the controller's job, and only while a mouse button is held.
	// Turning from every mouse tick locked the cursor and ate the click.
	const FRotator Rot = PC->GetControlRotation();
	if (BodyMesh)
	{
		BodyMesh->SetWorldRotation(FRotator(0.0f, Rot.Yaw, 0.0f));
		BodyMesh->SetVisibility(Arm->TargetArmLength > 50.0f);
	}
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))
	{
		Arm->TargetArmLength = FMath::Max(0.0f, Arm->TargetArmLength - 200.0f);
	}
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))
	{
		Arm->TargetArmLength = FMath::Min(8000.0f, Arm->TargetArmLength + 200.0f);
	}
	(void)DeltaSeconds;
}

void AIWPawn::TrySit()
{
	if (!Session || bSeated) { return; }
	FVector Cushion;
	FRotator Heading;
	int32 Uid = 0;
	const FVector Chest = GetActorLocation();
	if (!Session->FindSeat(Chest, Cushion, Heading, Uid))
	{
		Session->Say(TEXT("No seat within reach. Stand next to one and press E."));
		return;
	}
	bSeated = true;
	SeatUid = Uid;
	Session->OccupiedSeat = Uid;
	LadderNormal = FVector::ZeroVector;
	Velocity = FVector::ZeroVector;
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorLocation(Cushion);
	Session->Say(TEXT("Seated. Space stands up. Keys on this build work only while you sit here."));
}

void AIWPawn::StandUp()
{
	if (!bSeated) { return; }
	FVector Cushion = GetActorLocation();
	FRotator Heading = GetControlRotation();
	FVector SeatVelocity = FVector::ZeroVector;
	if (Session) { Session->FollowSeat(SeatUid, Cushion, Heading, SeatVelocity); }
	const FVector Forward = FRotationMatrix(Heading).GetUnitAxis(EAxis::X);
	const FVector Feet = Cushion + Forward * 80.0f - FVector(0.0f, 0.0f, 90.0f);
	bSeated = false;
	SeatUid = 0;
	if (Session) { Session->OccupiedSeat = 0; }
	bCameraView = false;
	if (Camera)
	{
		Camera->SetUsingAbsoluteLocation(false);
		Camera->SetUsingAbsoluteRotation(false);
		Camera->SetFieldOfView(75.0f);
	}
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TeleportFeet(Feet, Heading);
	Velocity = SeatVelocity;
	if (Session) { Session->Say(TEXT("Standing. WASD walks again.")); }
}

void AIWPawn::HoldSeat(APlayerController* PC)
{
	if (!Session || Session->OccupiedSeat == 0 || !Session->bSpawned)
	{
		StandUp();
		return;
	}
	FVector Cushion;
	FRotator Heading;
	FVector SeatVelocity;
	if (!Session->FollowSeat(SeatUid, Cushion, Heading, SeatVelocity))
	{
		StandUp();
		return;
	}
	SetActorLocation(Cushion);
	Velocity = SeatVelocity;
	FeltG = 1.0f;
	if (BodyMesh) { BodyMesh->SetVisibility(false); }
	FVector Eye;
	FRotator Look;
	float Fov = 75.0f;
	const bool bFirst = Arm && Arm->TargetArmLength < 30.0f;
	const bool bView = bFirst && Session->CameraForSeat(SeatUid, Eye, Look, Fov);
	if (bView && Camera)
	{
		if (!bCameraView)
		{
			bCameraView = true;
			const FRotator Control = PC->GetControlRotation();
			ViewYaw0 = Control.Yaw;
			ViewPitch0 = Control.Pitch;
		}
		const FRotator Control = PC->GetControlRotation();
		Look.Yaw += Control.Yaw - ViewYaw0;
		Look.Pitch = FMath::Clamp(Look.Pitch + Control.Pitch - ViewPitch0, -85.0f, 85.0f);
		Camera->SetUsingAbsoluteLocation(true);
		Camera->SetUsingAbsoluteRotation(true);
		Camera->SetWorldLocation(Eye);
		Camera->SetWorldRotation(Look);
		Camera->SetFieldOfView(Fov);
	}
	else if (Camera && bCameraView)
	{
		bCameraView = false;
		Camera->SetUsingAbsoluteLocation(false);
		Camera->SetUsingAbsoluteRotation(false);
		Camera->SetFieldOfView(75.0f);
	}
}

void AIWPawn::PushBody(const FHitResult& Hit, const FVector& Wish, float Dt)
{
	UPrimitiveComponent* Body = Hit.GetComponent();
	if (!Body || !Body->IsSimulatingPhysics() || Dt <= 0.0f) { return; }
	if (Hit.Normal.Z > 0.7f) { return; }
	FVector Into(-Hit.Normal.X, -Hit.Normal.Y, 0.0f);
	if (!Into.Normalize()) { return; }
	const FVector BodyVel = Body->GetPhysicsLinearVelocityAtPoint(Hit.ImpactPoint);
	const float Closing = FVector::DotProduct(Wish - BodyVel, Into);
	if (Closing <= 0.0f) { return; }
	constexpr float Mass = 70.0f;
	constexpr float PushTime = 0.25f;
	const float BodyMass = FMath::Max(Body->GetMass(), 0.05f);
	const float ClosingMs = Closing / 100.0f;
	float Force = Mass * ClosingMs / PushTime;
	const float Shared = Mass * BodyMass / (Mass + BodyMass);
	Force = FMath::Min(Force, 0.5f * Shared * ClosingMs / Dt);
	Force = FMath::Min(Force, 687.0f);
	Body->AddForceAtLocation(Into * Force * 100.0f, Hit.ImpactPoint, NAME_None);
}

void AIWPawn::Move(float DeltaSeconds)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) { return; }
	if (bSeated)
	{
		HoldSeat(PC);
		if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) { StandUp(); }
		return;
	}
	if (Session && Session->bSpawned && PC->WasInputKeyJustPressed(EKeys::E)) { TrySit(); }
	const float Dt = FMath::Clamp(DeltaSeconds, 0.0f, 0.05f);
	const FRotator Yaw(0.0f, PC->GetControlRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	FVector Wish = FVector::ZeroVector;
	if (PC->IsInputKeyDown(EKeys::W)) { Wish += Forward; }
	if (PC->IsInputKeyDown(EKeys::S)) { Wish -= Forward; }
	if (PC->IsInputKeyDown(EKeys::D)) { Wish += Right; }
	if (PC->IsInputKeyDown(EKeys::A)) { Wish -= Right; }
	const bool bRun = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
	Wish = Wish.GetClampedToMaxSize(1.0f) * (bRun ? 750.0f : 400.0f);
	Velocity.X = Wish.X;
	Velocity.Y = Wish.Y;

	if (bGrounded && PC->WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		Velocity.Z = 400.0f;
		bGrounded = false;
	}
	else
	{
		Velocity.Z += -981.0f * Dt;
		if (bGrounded && Velocity.Z < 0.0f) { Velocity.Z = -40.0f; }
	}

	const FVector Delta = Velocity * Dt;
	FHitResult VerticalHit;
	Capsule->MoveComponent(FVector(0.0f, 0.0f, Delta.Z), GetActorQuat(), true, &VerticalHit);
	if (VerticalHit.bStartPenetrating)
	{
		Capsule->MoveComponent(VerticalHit.Normal * (VerticalHit.PenetrationDepth + 1.0f), GetActorQuat(), false);
	}
	else if (VerticalHit.bBlockingHit)
	{
		if (VerticalHit.Normal.Z > 0.55f) { Velocity.Z = 0.0f; bGrounded = true; }
		else if (Velocity.Z > 0.0f) { Velocity.Z = 0.0f; }
	}

	const FVector Horizontal(Delta.X, Delta.Y, 0.0f);
	if (!Horizontal.IsNearlyZero())
	{
		FHitResult SideHit;
		Capsule->MoveComponent(Horizontal, GetActorQuat(), true, &SideHit);
		if (SideHit.bBlockingHit && !SideHit.bStartPenetrating)
		{
			if (const AIWMachineActor* Machine = Cast<AIWMachineActor>(SideHit.GetActor()))
			{
				if (Machine->IsLadderAt(SideHit.ImpactPoint, SideHit.Normal))
				{
					LadderNormal = FVector(SideHit.Normal.X, SideHit.Normal.Y, 0.0f).GetSafeNormal();
				}
			}
			PushBody(SideHit, FVector(Wish.X, Wish.Y, 0.0f), Dt);
			const FVector Remaining = Horizontal * (1.0f - SideHit.Time);
			const FVector Before = GetActorLocation();
			FHitResult UpHit;
			Capsule->MoveComponent(FVector(0.0f, 0.0f, 55.0f), GetActorQuat(), true, &UpHit);
			FHitResult StepHit;
			Capsule->MoveComponent(Remaining, GetActorQuat(), true, &StepHit);
			const bool bStepped = !StepHit.bStartPenetrating && (!StepHit.bBlockingHit || StepHit.Time > 0.5f);
			if (!bStepped)
			{
				SetActorLocation(Before);
				const FVector Slide = FVector::VectorPlaneProject(Remaining, SideHit.Normal);
				Capsule->MoveComponent(Slide, GetActorQuat(), true, nullptr);
			}
			else
			{
				FHitResult DownHit;
				Capsule->MoveComponent(FVector(0.0f, 0.0f, -55.0f), GetActorQuat(), true, &DownHit);
				if (DownHit.bBlockingHit && DownHit.Normal.Z > 0.55f)
				{
					bGrounded = true;
					if (Velocity.Z < 0.0f) { Velocity.Z = 0.0f; }
				}
			}
		}
	}

	bGrounded = ProbeGround();
	if (bGrounded && Velocity.Z < 0.0f) { Velocity.Z = 0.0f; }
	FeltG = bGrounded ? 1.0f : FMath::Clamp(FMath::Abs(Velocity.Z) / 981.0f, 0.0f, 20.0f);
	if (bGrounded)
	{
		FHitResult FloorHit;
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(IWWeight), false, this);
		const FVector Start = GetActorLocation();
		if (GetWorld()->SweepSingleByObjectType(FloorHit, Start, Start - FVector(0.0f, 0.0f, 12.0f), FQuat::Identity,
			Objects, FCollisionShape::MakeCapsule(Radius - 1.0f, HalfHeight), Params))
		{
			if (UPrimitiveComponent* Floor = FloorHit.GetComponent(); Floor && Floor->IsSimulatingPhysics())
			{
				Floor->AddForceAtLocation(FVector(0.0f, 0.0f, -70.0f * 981.0f), FloorHit.ImpactPoint, NAME_None);
			}
		}
	}
	if (!LadderNormal.IsNearlyZero())
	{
		const FVector WishDir = FVector(Wish.X, Wish.Y, 0.0f);
		const float Into = WishDir.IsNearlyZero() ? 0.0f : -FVector::DotProduct(WishDir.GetSafeNormal(), LadderNormal);
		if (Into < -0.3f && bGrounded)
		{
			LadderNormal = FVector::ZeroVector;
		}
		else if (Into < -0.3f && PC->IsInputKeyDown(EKeys::SpaceBar))
		{
			Velocity = LadderNormal * 200.0f + FVector(0.0f, 0.0f, 200.0f);
			LadderNormal = FVector::ZeroVector;
		}
		else
		{
			const float Rise = (Into > 0.3f || PC->IsInputKeyDown(EKeys::SpaceBar)) ? 200.0f : (Into < -0.3f ? -200.0f : 0.0f);
			const FVector Across = WishDir - LadderNormal * FVector::DotProduct(WishDir, LadderNormal);
			Velocity = Across * 0.5f - LadderNormal * 200.0f + FVector(0.0f, 0.0f, Rise);
		}
	}

	// Below the island mesh. Back to the apron in front of the hangar.
	if (GetActorLocation().Z < -8000.0f)
	{
		TeleportFeet(IWStart::FeetCm(), IWStart::Look());
	}
}

void AIWPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !IsLocallyControlled()) { return; }
	Look(DeltaSeconds);
	Move(DeltaSeconds);
	FindSession();
	if (!Session) { return; }
	if (const AIWPlayerController* Owned = Cast<AIWPlayerController>(PC))
	{
		FVector Origin;
		FVector Direction;
		if (Owned->GetAimRay(Origin, Direction)) { Session->Aim(Origin, Direction); }
	}

	bool bTyping = false;
	if (FSlateApplication::IsInitialized())
	{
		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
		bTyping = Focused.IsValid() && Focused->GetTypeAsString().Contains(TEXT("Editable"));
	}
	const bool bCtrl = PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl);
	const bool bShift = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::One)) { Session->SetTool(1); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::Two)) { Session->SetTool(2); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::Three)) { Session->SetTool(3); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::Four)) { Session->SetTool(4); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::Five)) { Session->SetTool(5); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::Six)) { Session->SetTool(6); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::Seven)) { Session->ToggleModules(); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::F8)) { Session->ToggleSaves(); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::G)) { Session->Grab(); }
	if (!bTyping && bCtrl && PC->WasInputKeyJustPressed(EKeys::C)) { Session->CopySelection(); }
	if (!bTyping && bCtrl && PC->WasInputKeyJustPressed(EKeys::X)) { Session->CutSelection(); }
	if (!bTyping && bCtrl && PC->WasInputKeyJustPressed(EKeys::V)) { Session->Paste(bShift); }
	if (!bTyping && bCtrl && PC->WasInputKeyJustPressed(EKeys::A)) { Session->SelectAll(); }
	if (!bTyping && bShift && !bCtrl && PC->WasInputKeyJustPressed(EKeys::C)) { Session->CopyConfig(); }
	if (!bTyping && bShift && !bCtrl && PC->WasInputKeyJustPressed(EKeys::V)) { Session->PasteConfig(); }
	if (!bTyping && !bCtrl && Session->Tool == 4 && (PC->WasInputKeyJustPressed(EKeys::Delete) || PC->WasInputKeyJustPressed(EKeys::BackSpace)))
	{
		Session->DeleteSelection();
	}
	if (!bTyping && Session->Tool == 4)
	{
		const FRotator Yaw(0.0f, PC->GetControlRotation().Yaw, 0.0f);
		const FVector Forward = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X);
		const FVector Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
		if (PC->WasInputKeyJustPressed(EKeys::Up)) { Session->Nudge(Forward, Right, 0); }
		if (PC->WasInputKeyJustPressed(EKeys::Down)) { Session->Nudge(Forward, Right, 1); }
		if (PC->WasInputKeyJustPressed(EKeys::Right)) { Session->Nudge(Forward, Right, 2); }
		if (PC->WasInputKeyJustPressed(EKeys::Left)) { Session->Nudge(Forward, Right, 3); }
		if (PC->WasInputKeyJustPressed(EKeys::PageUp)) { Session->Nudge(Forward, Right, 4); }
		if (PC->WasInputKeyJustPressed(EKeys::PageDown)) { Session->Nudge(Forward, Right, 5); }
	}
	if (!bCtrl && PC->WasInputKeyJustPressed(EKeys::R)) { Session->Turn(0); }
	if (!bCtrl && PC->WasInputKeyJustPressed(EKeys::T)) { Session->Turn(1); }
	if (!bCtrl && PC->WasInputKeyJustPressed(EKeys::Y)) { Session->Turn(2); }
	if (PC->WasInputKeyJustPressed(EKeys::LeftBracket)) { Session->CyclePart(-1); }
	if (PC->WasInputKeyJustPressed(EKeys::RightBracket)) { Session->CyclePart(1); }
	if (PC->WasInputKeyJustPressed(EKeys::Hyphen)) { Session->CycleMaterial(-1); }
	if (PC->WasInputKeyJustPressed(EKeys::Equals)) { Session->CycleMaterial(1); }
	if (bCtrl && PC->WasInputKeyJustPressed(EKeys::Z)) { Session->Undo(); }
	if (bCtrl && PC->WasInputKeyJustPressed(EKeys::Y)) { Session->Redo(); }
	if (PC->WasInputKeyJustPressed(EKeys::Enter)) { Session->ToggleSpawn(); }
	if (PC->WasInputKeyJustPressed(EKeys::F5)) { Session->QuickSave(); }
	if (PC->WasInputKeyJustPressed(EKeys::F9)) { Session->LoadNamed(TEXT("example-gate.json")); }
	if (PC->WasInputKeyJustPressed(EKeys::F10)) { Session->LoadNamed(TEXT("ring-test.json")); }
	if (!bTyping && PC->WasInputKeyJustPressed(EKeys::F11)) { Session->LoadNamed(TEXT("example-car.json")); }
}
