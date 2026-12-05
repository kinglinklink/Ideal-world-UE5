#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IWMachineActor.generated.h"

class UPhysicalMaterial;
class UProceduralMeshComponent;

USTRUCT()
struct FIWPartMark
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Uid = 0;

	UPROPERTY()
	FName Type;

	/** Part centre, cushion point and forward, in the actor's local space (cm). */
	UPROPERTY()
	FVector LocalCentre = FVector::ZeroVector;

	UPROPERTY()
	FVector LocalCushion = FVector::ZeroVector;

	UPROPERTY()
	FVector LocalForward = FVector::ForwardVector;

	UPROPERTY()
	float Fov = 75.0f;

	/** For a camera: the seat uid its Seat input is linked to. */
	UPROPERTY()
	int32 SeatLink = 0;
};

/**
 * One spawned rigid body: every piece the weld plan put in it, drawn and
 * collided as a single Chaos body. The actor sits at the body's centre of
 * mass. Fixed bodies (an anchor, or anything frictionless) do not simulate.
 */
UCLASS()
class IDEALWORLD_API AIWMachineActor : public AActor
{
	GENERATED_BODY()

public:
	AIWMachineActor();

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Body;

	UPROPERTY()
	TArray<FIWPartMark> Marks;

	bool bFixed = false;

	bool IsLadderAt(const FVector& Point, const FVector& Normal) const;
	bool NearestSeat(const FVector& Chest, float& BestDist, FVector& Cushion, FRotator& Heading, int32& Uid) const;
	bool FollowSeat(int32 Uid, FVector& Cushion, FRotator& Heading, FVector& Velocity) const;
	bool CameraForSeat(int32 SeatUid, FVector& Eye, FRotator& Look, float& Fov) const;
};
