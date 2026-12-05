#include "IWMachineActor.h"

#include "IWMachineBuild.h"
#include "IWConv.h"
#include "IWPartMesh.h"
#include "IWSpawnPlan.h"

#include "IWParts.h"
#include "IWUnits.h"

#include "PhysicsEngine/BodyInstance.h"
#include "ProceduralMeshComponent.h"

AIWMachineActor::AIWMachineActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Body = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->bUseComplexAsSimpleCollision = false;
	Body->bAffectDynamicIndirectLighting = false;
	Body->bAffectDistanceFieldLighting = false;
	Body->SetVisibleInRayTracing(false);
}

void IWBuildMachine(AIWMachineActor& Actor, const IW::SpawnPlan& Plan, int32 BodyIndex)
{
	UProceduralMeshComponent* Body = Actor.Body;
	if (!Body || BodyIndex < 0 || BodyIndex >= (int32)Plan.Bodies.size()) { return; }
	const IW::BodyPlan& Spec = Plan.Bodies[(size_t)BodyIndex];
	const bool bFixed = Spec.Fixed;
	Actor.bFixed = bFixed;

	Body->ClearAllMeshSections();
	int32 Section = 0;
	TArray<TArray<FVector>> Convexes;
	TSet<int32> Seen;
	for (int PieceId : Spec.Pieces)
	{
		const auto Found = Plan.Pieces.find(PieceId);
		if (Found == Plan.Pieces.end() || !Found->second.Solid) { continue; }
		const IW::PieceInfo& Piece = Found->second;
		const auto Record = Plan.Records.find(Piece.Uid);
		if (Record == Plan.Records.end()) { continue; }
		const bool bMachine = !Piece.Name.empty();
		IWPartMesh::Append(Body, Section, Convexes, Record->second, Piece.Name, Spec.Centre,
			bMachine, Piece.Middle, Piece.CollisionSize, nullptr);
		if (Seen.Contains(Piece.Uid)) { continue; }
		Seen.Add(Piece.Uid);
		const IW::PartRecord& R = Record->second;
		FIWPartMark Mark;
		Mark.Uid = Piece.Uid;
		Mark.Type = UTF8_TO_TCHAR(R.Type.c_str());
		const IW::Vec3 Centre = IW::Units::ToMetres(R.Pos);
		const IW::Vec3 Size = IW::Units::ToMetres(R.Size);
		const FTransform& ActorXf = Actor.GetActorTransform();
		Mark.LocalCentre = ActorXf.InverseTransformPosition(IWConv::ToUE(Centre));
		const IW::Vec3 Cushion = Centre + R.Rot * IW::Vec3(0.0, -0.15 * Size.Y, 0.05 * Size.Z);
		Mark.LocalCushion = ActorXf.InverseTransformPosition(IWConv::ToUE(Cushion));
		const FVector Forward = IWConv::ToUEDir(-R.Rot.Col[2]).GetSafeNormal();
		Mark.LocalForward = ActorXf.InverseTransformVector(Forward.IsNearlyZero() ? FVector::ForwardVector : Forward);
		Mark.Fov = (float)IW::Settings::Num(R.Props, "fov", 75.0);
		const auto Link = R.Links.find("seat");
		if (Link != R.Links.end()) { Mark.SeatLink = Link->second.Uid; }
		Actor.Marks.Add(Mark);
	}
	if (UPhysicalMaterial* Surface = IWPartMesh::MakeFrictionMaterial(&Actor, Spec.Friction))
	{
		Body->SetPhysMaterialOverride(Surface);
	}
	Body->SetCollisionProfileName(TEXT("PhysicsActor"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCastShadow(true);
	// Mobility has to be right before the physics state is built.
	Body->SetMobility(bFixed ? EComponentMobility::Static : EComponentMobility::Movable);
	if (!bFixed)
	{
		// 5.8 keeps the depenetration fields protected. The iteration counts
		// only apply once the override flag is set, which the setters do.
		FBodyInstance& Instance = Body->BodyInstance;
		Instance.SetOverrideIterationCounts(true);
		Instance.SetPositionSolverIterationCount(12);
		Instance.SetVelocitySolverIterationCount(4);
		Instance.SetOverrideMaxDepenetrationVelocity(true);
		Instance.SetMaxDepenetrationVelocity(80.0f);
		Instance.SetUseCCD(true);
		Body->SetLinearDamping(0.01f);
		Body->SetAngularDamping(0.01f);
	}
	IWPartMesh::CommitCollision(Body, Convexes);
	if (bFixed)
	{
		// A static body still collides, and a constraint can hang off it.
		Body->SetSimulatePhysics(false);
		return;
	}
	Body->SetSimulatePhysics(true);
	Body->SetEnableGravity(true);
	const float Mass = (float)FMath::Max(Spec.Mass, 0.05);
	Body->SetMassOverrideInKg(NAME_None, Mass, true);
	// Vertices are already relative to the mass centre.
	Body->SetCenterOfMass(FVector::ZeroVector, NAME_None);
}

bool AIWMachineActor::IsLadderAt(const FVector& Point, const FVector& Normal) const
{
	if (FMath::Abs(Normal.Z) > 0.5f) { return false; }
	const FTransform& Xf = GetActorTransform();
	for (const FIWPartMark& Mark : Marks)
	{
		if (Mark.Type != TEXT("ladder")) { continue; }
		if (FVector::Dist(Point, Xf.TransformPosition(Mark.LocalCentre)) < 80.0f) { return true; }
	}
	return false;
}

bool AIWMachineActor::NearestSeat(const FVector& Chest, float& BestDist, FVector& Cushion, FRotator& Heading, int32& Uid) const
{
	bool bFound = false;
	const FTransform& Xf = GetActorTransform();
	for (const FIWPartMark& Mark : Marks)
	{
		if (Mark.Type != TEXT("seat")) { continue; }
		const FVector Point = Xf.TransformPosition(Mark.LocalCushion);
		const float Dist = FVector::Dist(Chest, Point);
		if (Dist < BestDist && Dist < 250.0f)
		{
			BestDist = Dist;
			Cushion = Point;
			Heading = Xf.TransformVector(Mark.LocalForward).Rotation();
			Uid = Mark.Uid;
			bFound = true;
		}
	}
	return bFound;
}

bool AIWMachineActor::FollowSeat(int32 Uid, FVector& Cushion, FRotator& Heading, FVector& Velocity) const
{
	const FTransform& Xf = GetActorTransform();
	for (const FIWPartMark& Mark : Marks)
	{
		if (Mark.Uid != Uid || Mark.Type != TEXT("seat")) { continue; }
		Cushion = Xf.TransformPosition(Mark.LocalCushion);
		Heading = Xf.TransformVector(Mark.LocalForward).Rotation();
		Velocity = Body ? Body->GetPhysicsLinearVelocity() : FVector::ZeroVector;
		return true;
	}
	return false;
}

bool AIWMachineActor::CameraForSeat(int32 SeatUid, FVector& Eye, FRotator& Look, float& Fov) const
{
	const FTransform& Xf = GetActorTransform();
	for (const FIWPartMark& Mark : Marks)
	{
		if (Mark.Type != TEXT("camera") || Mark.SeatLink != SeatUid) { continue; }
		Eye = Xf.TransformPosition(Mark.LocalCentre);
		Look = Xf.TransformVector(Mark.LocalForward).Rotation();
		Fov = Mark.Fov;
		return true;
	}
	return false;
}
