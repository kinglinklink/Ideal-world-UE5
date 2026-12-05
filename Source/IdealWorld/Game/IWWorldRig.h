#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IWWorldRig.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class ULineBatchComponent;
class UProceduralMeshComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;

/**
 * Wild Horse Island around the build pad: a slice of the baked height map,
 * the lake, a plain hangar, and the 64 m pad. The full streaming world is
 * still a later build. Parts snap to 0.25 m; the drawn grid is every 1 m.
 */
UCLASS()
class IDEALWORLD_API AIWWorldRig : public AActor
{
	GENERATED_BODY()

public:
	AIWWorldRig();
	virtual void BeginPlay() override;

private:
	void RecaptureSky();
	void BuildIsland();
	void BuildHangar();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Ground;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Pad;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Water;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Island;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Shells;

	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY()
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY()
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY()
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> Grid;

	FTimerHandle SkyTimer;
};
