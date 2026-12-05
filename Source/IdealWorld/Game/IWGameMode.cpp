#include "IWGameMode.h"

#include "Engine/World.h"
#include "IWStart.h"
#include "IWPawn.h"
#include "IWPlayerController.h"
#include "IWSession.h"
#include "IWWorldRig.h"
#include "IWHUD.h"

AIWGameMode::AIWGameMode()
{
	DefaultPawnClass = AIWPawn::StaticClass();
	PlayerControllerClass = AIWPlayerController::StaticClass();
	HUDClass = AIWHUD::StaticClass();
}

void AIWGameMode::StartPlay()
{
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.Name = TEXT("WorldRig");
		WorldRig = World->SpawnActor<AIWWorldRig>(AIWWorldRig::StaticClass(), FTransform::Identity, Params);
		Params.Name = TEXT("BuildSession");
		Session = World->SpawnActor<AIWSession>(AIWSession::StaticClass(), FTransform::Identity, Params);
	}
	Super::StartPlay();
}

APawn* AIWGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	FTransform Start = SpawnTransform;
	Start.SetLocation(IWStart::FeetCm() + FVector(0.0f, 0.0f, 90.0f));
	Start.SetRotation(IWStart::Look().Quaternion());
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, Start);
}
