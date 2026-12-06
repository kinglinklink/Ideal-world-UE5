#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "IWPlayerController.generated.h"

struct FIWControllerUi;

/**
 * Build mode keeps the cursor on screen and aims with it, the way Godot does.
 * Holding the right button and dragging looks around; a right click deletes.
 * The mouse is not captured when Play starts, so the first click reaches the game.
 */
UCLASS()
class IDEALWORLD_API AIWPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AIWPlayerController();
	virtual ~AIWPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void PlayerTick(float DeltaTime) override;

	/** Where the build tool should look this frame. */
	bool GetAimRay(FVector& Origin, FVector& Direction) const;
	void NotifyEscape();
	void NotifyGuide();
	void NotifyPerf();
	void NotifyRespawn();
	void TogglePlaceDebug();
	bool IsUiBlocking() const;

	/** F4. Live reason the last click did or did not place. */
	bool bPlaceDebug = false;
	FString PlaceDebug;

private:
	void ApplyCursorMode();
	void ShowPalette();
	bool IsCursorOverUi(FString* LeafType = nullptr) const;
	void NotePlace(const FString& Reason);

	void OnPrimary();
	void OnPrimaryReleased();
	void OnSecondaryPressed();
	void OnSecondaryReleased();
	void OnLookPressed();
	void OnLookReleased();

	FIWControllerUi* Ui = nullptr;
	bool bLooking = false;
	float LookTravel = 0.0f;
	bool bCursorApplied = false;
};
