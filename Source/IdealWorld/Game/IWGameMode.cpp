#include "IWGameMode.h"

#include "Engine/World.h"
#include "IWBuild.h"
#include "IdealWorld.h"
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
	UE_LOG(LogIdealWorld, Display, TEXT("%s — play started, apron spawn"), *IWBuild::Label());
}

void AIWGameMode::RestartPlayer(AController* NewPlayer)
{
	if (NewPlayer == nullptr || !IsValid(NewPlayer)) { return; }
	// Ignore every Player Start. The map that happens to be open must not
	// decide where Ideal World begins.
	const FVector Location = IWStart::FeetCm() + FVector(0.0f, 0.0f, 90.0f);
	RestartPlayerAtTransform(NewPlayer, FTransform(IWStart::Look(), Location));
}

APawn* AIWGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	(void)SpawnTransform;
	const FVector Location = IWStart::FeetCm() + FVector(0.0f, 0.0f, 90.0f);
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, FTransform(IWStart::Look(), Location));
}
