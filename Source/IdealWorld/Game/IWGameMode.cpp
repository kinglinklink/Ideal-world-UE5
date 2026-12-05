#include "IWGameMode.h"

#include "Engine/World.h"
#include "IWConv.h"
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
	// Grid corner is the world origin. Stand a few metres in, looking across the pad.
	// Feet at 8 m, 8 m in Godot X/Z; the capsule centre is 0.9 m up.
	FTransform Start = SpawnTransform;
	const FVector Feet = IWConv::ToUE(IW::Vec3(8.0, 0.0, 8.0));
	Start.SetLocation(Feet + FVector(0.0f, 0.0f, 90.0f));
	Start.SetRotation(FRotator(-12.0f, 40.0f, 0.0f).Quaternion());
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, Start);
}
