#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

class APlayerController;
class AActor;
struct FIWDrive;

namespace IW { class SpawnPlan; }

FIWDrive* IWDriveStart(const IW::SpawnPlan& Plan, const TArray<TObjectPtr<AActor>>& Machines);
void IWDriveTick(FIWDrive* Drive, float DeltaSeconds, int32 OccupiedSeat, APlayerController* Player);
void IWDriveStop(FIWDrive*& Drive);
