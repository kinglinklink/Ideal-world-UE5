#include "IWGameInstance.h"

#include "IWBuild.h"
#include "IWGameMode.h"
#include "IdealWorld.h"

void UIWGameInstance::Init()
{
	Super::Init();
	UE_LOG(LogIdealWorld, Display, TEXT("%s — startup"), *IWBuild::Label());
}

TSubclassOf<AGameModeBase> UIWGameInstance::OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const
{
	(void)GameModeClass;
	(void)Options;
	(void)Portal;
	UE_LOG(LogIdealWorld, Display, TEXT("%s — map %s uses IWGameMode"), *IWBuild::Label(), *MapName);
	return AIWGameMode::StaticClass();
}
