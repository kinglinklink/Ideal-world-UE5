#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IWMachineActor.generated.h"

class UPhysicalMaterial;
class UProceduralMeshComponent;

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

	bool bFixed = false;
};
