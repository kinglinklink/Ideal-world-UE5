#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "IWGameMode.generated.h"

class AIWSession;
class AIWWorldRig;

UCLASS()
class IDEALWORLD_API AIWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AIWGameMode();
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

	UPROPERTY()
	TObjectPtr<AIWSession> Session;

	UPROPERTY()
	TObjectPtr<AIWWorldRig> WorldRig;
};
