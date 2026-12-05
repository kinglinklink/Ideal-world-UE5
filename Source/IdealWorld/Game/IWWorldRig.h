#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IWWorldRig.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class ULineBatchComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;

/**
 * The Build 1 world, all from code: a sun and sky, a large ground plane, and
 * the 64 m build pad with a 1 m grid. Parts snap to 0.25 m; the drawn grid is
 * coarser so the whole pad stays cheap to draw.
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

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Ground;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Pad;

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
