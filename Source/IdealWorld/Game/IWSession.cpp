#include "IWSession.h"

#include "IdealWorld.h"
#include "IWConv.h"
#include "Kismet/GameplayStatics.h"
#include "IWMachineActor.h"
#include "IWMachineBuild.h"
#include "IWMaterials.h"
#include "IWPartMesh.h"
#include "IWParts.h"
#include "IWPawn.h"
#include "IWPlacement.h"
#include "IWSaveFormat.h"
#include "IWSpawnPlan.h"

#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "ProceduralMeshComponent.h"

struct FSessionCore
{
	IW::BuildModel Model;
	IW::Basis PlaceRotation;
	IW::Color Brush;
	IW::AimResult LastAim;
};

namespace
{
	constexpr float SpawnLiftCm = 2.0f;

	FString Signature(const IW::PartRecord& Record, bool bValid)
	{
		return FString::Printf(TEXT("%s|%d|%d|%d|%d|%d|%d|%s|%d"),
			UTF8_TO_TCHAR(Record.Type.c_str()),
			Record.Pos.X, Record.Pos.Y, Record.Pos.Z,
			Record.Size.X, Record.Size.Y, Record.Size.Z,
			UTF8_TO_TCHAR(Record.Material.c_str()),
			bValid ? 1 : 0);
	}
}

AIWSession::AIWSession()
	: Core(new FSessionCore())
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Ghost = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Ghost"));
	Ghost->SetupAttachment(Root);
	Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ghost->SetCastShadow(false);
	Ghost->SetVisibility(false);
	Core->Model.OnChanged = [this]() { SyncVisuals(); };
	RefreshLabels();
}

AIWSession::~AIWSession()
{
	delete Core;
	Core = nullptr;
}

void AIWSession::BeginPlay()
{
	Super::BeginPlay();
	RefreshLabels();
	SyncVisuals();
	Say(TEXT("Build mode. Point at the pad and click to place a block."));
}

void AIWSession::RefreshLabels()
{
	const IW::PartType& Type = IW::Parts::All()[(size_t)PartIndex];
	const IW::MaterialInfo& Material = IW::Materials::All()[(size_t)MaterialIndex];
	PartLabel = FString::Printf(TEXT("%s  (%d / %d)"),
		UTF8_TO_TCHAR(Type.Name.c_str()), PartIndex + 1, (int)IW::Parts::All().size());
	MaterialLabel = FString::Printf(TEXT("%s   %.0f kg/m3   friction %.2f"),
		UTF8_TO_TCHAR(Material.Name.c_str()), Material.Density, Material.Friction);
	Core->Brush = Material.DefaultColor;
}

void AIWSession::Say(const FString& Text)
{
	Status = Text;
	UE_LOG(LogIdealWorld, Display, TEXT("%s"), *Text);
}

void AIWSession::SyncVisuals()
{
	if (!HasActorBegunPlay() || bSpawned) { return; }
	ClearVisuals();
	for (const auto& Pair : Core->Model.All())
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->RegisterComponent();
		IWPartMesh::MakeSolid(Mesh, Pair.second);
		PartMeshes.Add(Pair.first, Mesh);
	}
	PartCount = Core->Model.PartCount();
	MassKg = (float)Core->Model.TotalMass();
}

void AIWSession::ClearVisuals()
{
	for (auto& Pair : PartMeshes)
	{
		if (Pair.Value) { Pair.Value->DestroyComponent(); }
	}
	PartMeshes.Empty();
	if (Ghost) { Ghost->SetVisibility(false); }
}

void AIWSession::Aim(const FVector& CameraCm, const FVector& Direction)
{
	bHaveAim = false;
	HoverLabel.Reset();
	if (bSpawned || !Ghost)
	{
		if (Ghost) { Ghost->SetVisibility(false); }
		return;
	}
	const IW::Vec3 Origin = IWConv::FromUE(CameraCm);
	const IW::Vec3 Dir = IWConv::FromUEDir(Direction);
	Core->LastAim = IW::Placement::Aim(Core->Model, Origin, Dir, 400.0);
	if (!Core->LastAim.bHasTarget)
	{
		Ghost->SetVisibility(false);
		return;
	}
	bHaveAim = true;
	if (Core->LastAim.HitUid != 0)
	{
		const IW::PartRecord Hit = Core->Model.Get(Core->LastAim.HitUid);
		HoverLabel = FString::Printf(TEXT("%s  (%s)"),
			UTF8_TO_TCHAR(IW::Parts::Name(Hit.Type).c_str()),
			UTF8_TO_TCHAR(IW::Materials::Info(Hit.Material).Name.c_str()));
	}
	else
	{
		HoverLabel = TEXT("Pad");
	}
	if (Tool != 1)
	{
		Ghost->SetVisibility(false);
		return;
	}

	const IW::PartType& Type = IW::Parts::All()[(size_t)PartIndex];
	const IW::PartRecord Draft = IW::Placement::MakeRecord(Type.Id, Core->PlaceRotation,
		IW::Materials::All()[(size_t)MaterialIndex].Id, Core->Brush, Core->LastAim);
	const bool bFits = Core->Model.CanPlace(Draft).empty();
	const IW::Basis& Rot = Core->PlaceRotation;
	const FString Key = Signature(Draft, bFits) + FString::Printf(TEXT("|%d,%d,%d|%d,%d,%d|%d,%d,%d"),
		(int)Rot.Col[0].X, (int)Rot.Col[0].Y, (int)Rot.Col[0].Z,
		(int)Rot.Col[1].X, (int)Rot.Col[1].Y, (int)Rot.Col[1].Z,
		(int)Rot.Col[2].X, (int)Rot.Col[2].Y, (int)Rot.Col[2].Z);
	if (Key != GhostKey)
	{
		GhostKey = Key;
		const IW::Color Tint = bFits ? IW::Color(0.25f, 0.85f, 0.35f) : IW::Color(0.90f, 0.22f, 0.16f);
		IWPartMesh::MakeGhost(Ghost, Draft, Tint);
	}
	Ghost->SetRelativeLocation(IWConv::ToUE(Core->LastAim.Normal * 0.004));
	Ghost->SetVisibility(true);
}

void AIWSession::PrimaryUse()
{
	if (bSpawned) { return; }
	if (Tool == 2)
	{
		DeleteHover();
		return;
	}
	if (!bHaveAim)
	{
		Say(TEXT("Point at the pad or a part."));
		return;
	}
	const IW::PartType& Type = IW::Parts::All()[(size_t)PartIndex];
	const std::string Material = IW::Materials::All()[(size_t)MaterialIndex].Id;
	const IW::PartRecord Draft = IW::Placement::MakeRecord(Type.Id, Core->PlaceRotation, Material, Core->Brush, Core->LastAim);
	const std::string Problem = Core->Model.CanPlace(Draft);
	if (!Problem.empty())
	{
		Say(UTF8_TO_TCHAR(Problem.c_str()));
		return;
	}
	Core->Model.AddPart(Draft);
	Say(FString::Printf(TEXT("Placed %s."), UTF8_TO_TCHAR(Type.Name.c_str())));
	GhostKey.Reset();
}

void AIWSession::DeleteHover()
{
	if (bSpawned) { return; }
	if (Core->LastAim.HitUid == 0 || !Core->Model.HasPart(Core->LastAim.HitUid))
	{
		Say(TEXT("Point at a part to delete it."));
		return;
	}
	const FString Name = UTF8_TO_TCHAR(IW::Parts::Name(Core->Model.Get(Core->LastAim.HitUid).Type).c_str());
	Core->Model.RemovePart(Core->LastAim.HitUid);
	Say(FString::Printf(TEXT("Removed %s."), *Name));
	GhostKey.Reset();
}

void AIWSession::SetTool(int32 NewTool)
{
	Tool = NewTool == 2 ? 2 : 1;
	GhostKey.Reset();
	Say(Tool == 1 ? TEXT("Place.") : TEXT("Delete."));
}

void AIWSession::CyclePart(int32 Delta)
{
	const int Count = (int)IW::Parts::All().size();
	PartIndex = (PartIndex + Delta % Count + Count) % Count;
	Core->PlaceRotation = IW::Basis();
	RefreshLabels();
	GhostKey.Reset();
}

void AIWSession::CycleMaterial(int32 Delta)
{
	const int Count = (int)IW::Materials::All().size();
	MaterialIndex = (MaterialIndex + Delta % Count + Count) % Count;
	RefreshLabels();
	GhostKey.Reset();
}

void AIWSession::Turn(int32 Axis)
{
	Core->PlaceRotation = IW::QuarterTurn(Axis) * Core->PlaceRotation;
	GhostKey.Reset();
	const TCHAR* Name = Axis == 0 ? TEXT("X") : (Axis == 1 ? TEXT("Y") : TEXT("Z"));
	Say(FString::Printf(TEXT("Turned 90 degrees about %s."), Name));
}

void AIWSession::Undo()
{
	if (bSpawned) { return; }
	Say(Core->Model.Undo() ? TEXT("Undone.") : TEXT("Nothing to undo."));
	GhostKey.Reset();
}

void AIWSession::Redo()
{
	if (bSpawned) { return; }
	Say(Core->Model.Redo() ? TEXT("Redone.") : TEXT("Nothing to redo."));
	GhostKey.Reset();
}

static void CreateJoint(const IW::SpawnPlan& Plan, int32 JointIndex, const TArray<TObjectPtr<AActor>>& Machines)
{
	const IW::JointPlan& Joint = Plan.Joints[(size_t)JointIndex];
	if (!Machines.IsValidIndex(Joint.BodyA) || !Machines.IsValidIndex(Joint.BodyB)) { return; }
	AIWMachineActor* ActorA = Cast<AIWMachineActor>(Machines[Joint.BodyA].Get());
	AIWMachineActor* ActorB = Cast<AIWMachineActor>(Machines[Joint.BodyB].Get());
	if (!ActorA || !ActorB || ActorA == ActorB || !ActorA->Body || !ActorB->Body) { return; }

	UPhysicsConstraintComponent* Constraint = NewObject<UPhysicsConstraintComponent>(ActorA);
	Constraint->SetupAttachment(ActorA->Body);
	Constraint->RegisterComponent();

	const FVector Pri = IWConv::ToUEDir(Joint.Axis).GetSafeNormal();
	FVector Sec = IWConv::ToUEDir(Joint.Across).GetSafeNormal();
	if (FMath::Abs(FVector::DotProduct(Pri, Sec)) > 0.99f)
	{
		Sec = FVector::CrossProduct(Pri, FVector::UpVector).GetSafeNormal();
		if (Sec.IsNearlyZero()) { Sec = FVector::CrossProduct(Pri, FVector::ForwardVector).GetSafeNormal(); }
	}
	const IW::Vec3 CentreA = Plan.Bodies[(size_t)Joint.BodyA].Centre;
	const IW::Vec3 CentreB = Plan.Bodies[(size_t)Joint.BodyB].Centre;
	Constraint->SetConstraintReferencePosition(EConstraintFrame::Frame1, IWConv::ToUE(Joint.Pivot - CentreA));
	Constraint->SetConstraintReferenceOrientation(EConstraintFrame::Frame1, Pri, Sec);
	Constraint->SetConstraintReferencePosition(EConstraintFrame::Frame2, IWConv::ToUE(Joint.Pivot - CentreB));
	Constraint->SetConstraintReferenceOrientation(EConstraintFrame::Frame2, Pri, Sec);

	const bool bSlide = Joint.Kind == "slide";
	const bool bHinge = Joint.Kind == "hinge";
	float SlideCm = 25.0f;
	const auto Record = Plan.Records.find(Joint.Uid);
	if (Record != Plan.Records.end())
	{
		const IW::Vec3 Size = IW::Units::ToMetres(Record->second.Size);
		SlideCm = (float)(FMath::Max3(Size.X, Size.Y, Size.Z) * 100.0);
	}
	Constraint->SetLinearXLimit(bSlide ? ELinearConstraintMotion::LCM_Limited : ELinearConstraintMotion::LCM_Locked, bSlide ? SlideCm : 0.0f);
	Constraint->SetLinearYLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	Constraint->SetLinearZLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
	if (bHinge)
	{
		Constraint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Locked, 0.0f);
		Constraint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Locked, 0.0f);
		Constraint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.0f);
	}
	else if (bSlide)
	{
		Constraint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Locked, 0.0f);
		Constraint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Locked, 0.0f);
		Constraint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Locked, 0.0f);
	}
	else
	{
		Constraint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Constraint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Constraint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.0f);
	}
	Constraint->SetDisableCollision(true);
	Constraint->SetConstrainedComponents(ActorA->Body, NAME_None, ActorB->Body, NAME_None);
}

int32 AIWSession::SpawnBodies()
{
	const IW::SpawnPlan Plan = IW::SpawnPlan::Make(Core->Model);
	UWorld* World = GetWorld();
	if (!World) { return 0; }
	for (int32 Index = 0; Index < (int32)Plan.Bodies.size(); ++Index)
	{
		const IW::BodyPlan& Spec = Plan.Bodies[(size_t)Index];
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Location = IWConv::ToUE(Spec.Centre) + FVector(0.0f, 0.0f, SpawnLiftCm);
		AIWMachineActor* Actor = World->SpawnActor<AIWMachineActor>(AIWMachineActor::StaticClass(), FTransform(Location), Params);
		Machines.Add(Actor);
		if (Actor) { IWBuildMachine(*Actor, Plan, Index); }
	}
	for (int32 Index = 0; Index < (int32)Plan.Joints.size(); ++Index)
	{
		CreateJoint(Plan, Index, Machines);
	}
	BodyCount = 0;
	for (const AActor* Actor : Machines) { if (Actor) { ++BodyCount; } }
	return (int32)Plan.Joints.size();
}

void AIWSession::ToggleSpawn()
{
	if (bSpawned)
	{
		for (AActor* Actor : Machines)
		{
			if (Actor) { Actor->Destroy(); }
		}
		Machines.Empty();
		BodyCount = 0;
		bSpawned = false;
		SyncVisuals();
		Say(TEXT("Back to build. The parts are where you left them."));
		return;
	}
	if (Core->Model.PartCount() == 0)
	{
		Say(TEXT("Nothing to spawn."));
		return;
	}
	bSpawned = true;
	ClearVisuals();
	MassKg = (float)Core->Model.TotalMass();
	const int32 Joints = SpawnBodies();
	if (BodyCount == 0)
	{
		Say(TEXT("Spawned, but nothing here has mass. Logic parts stay hidden until a later build."));
		return;
	}
	Say(FString::Printf(TEXT("Spawned %d %s, %.1f kg. They drop onto the ground. Enter builds again."),
		BodyCount, BodyCount == 1 ? TEXT("body") : TEXT("bodies"), MassKg));
	if (Joints > 0)
	{
		Status += FString::Printf(TEXT(" %d joint%s can hinge, slide or flop; nothing drives them yet."),
			Joints, Joints == 1 ? TEXT("") : TEXT("s"));
	}
}

void AIWSession::QuickSave()
{
	if (bSpawned)
	{
		Say(TEXT("Go back to build before saving."));
		return;
	}
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Builds"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Path = FPaths::Combine(Dir, TEXT("quicksave.json"));
	const std::string Body = IW::SaveFormat::SaveBuild(Core->Model, "quicksave");
	TArray<uint8> Bytes;
	Bytes.Append(reinterpret_cast<const uint8*>(Body.data()), (int32)Body.size());
	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		Say(TEXT("Could not write the quick save."));
		return;
	}
	Say(FString::Printf(TEXT("Saved %d parts to Saved/Builds/quicksave.json"), Core->Model.PartCount()));
}

bool AIWSession::ReadFile(const FString& Path, std::string& Out) const
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() == 0) { return false; }
	Out.assign(reinterpret_cast<const char*>(Bytes.GetData()), (size_t)Bytes.Num());
	return true;
}

void AIWSession::FrameBuild()
{
	if (Core->Model.PartCount() == 0) { return; }
	const IW::Vec3 Com = Core->Model.CenterOfMass();
	const IW::Vec3 Feet(Com.X + 8.0, 0.0, Com.Z + 4.0);
	const FVector FeetUE = IWConv::ToUE(Feet);
	const FVector LookAt = IWConv::ToUE(Com);
	AIWPawn* Pawn = Cast<AIWPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Pawn) { return; }
	const FVector Eye = FeetUE + FVector(0.0f, 0.0f, 160.0f);
	Pawn->TeleportFeet(FeetUE, (LookAt - Eye).Rotation());
}

void AIWSession::LoadNamed(const FString& FileName)
{
	if (bSpawned)
	{
		Say(TEXT("Go back to build before loading."));
		return;
	}
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("saves"), FileName);
	std::string Text;
	if (!ReadFile(Path, Text))
	{
		Say(FString::Printf(TEXT("Could not read saves/%s"), *FileName));
		return;
	}
	const IW::SaveFormat::LoadResult Result = IW::SaveFormat::LoadBuild(Core->Model, Text, TCHAR_TO_UTF8(*FPaths::GetBaseFilename(FileName)));
	if (!Result.Error.empty())
	{
		Say(UTF8_TO_TCHAR(Result.Error.c_str()));
		return;
	}
	GhostKey.Reset();
	FrameBuild();
	Say(FString::Printf(TEXT("Loaded %s: %d parts, %d skipped."), *FPaths::GetBaseFilename(FileName), Result.Loaded, Result.Skipped));
}
