#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "IWGameInstance.generated.h"

/**
 * Forces Ideal World’s game mode on every map. A map’s World Settings, and
 * the Play dropdown’s game-mode override, would otherwise win, and Play
 * would never run the island spawn.
 */
UCLASS()
class IDEALWORLD_API UIWGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual TSubclassOf<AGameModeBase> OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const override;
};
