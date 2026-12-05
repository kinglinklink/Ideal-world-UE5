#include "IWMachineActor.h"

#include "IWMachineBuild.h"
#include "IWConv.h"
#include "IWPartMesh.h"
#include "IWSpawnPlan.h"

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
