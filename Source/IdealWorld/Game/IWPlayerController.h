#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "IWPlayerController.generated.h"

/** Captures the mouse for look. Keys are read directly by the pawn. */
UCLASS()
class IDEALWORLD_API AIWPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
};
