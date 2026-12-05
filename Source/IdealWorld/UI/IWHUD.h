#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "IWHUD.generated.h"

UCLASS()
class IDEALWORLD_API AIWHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
