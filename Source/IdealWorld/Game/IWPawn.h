#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "IWPawn.generated.h"

class AIWSession;
class UCameraComponent;
class UCapsuleComponent;
class USpringArmComponent;
class UStaticMeshComponent;

/**
 * Walks the pad. The capsule is query-only, so a spawned machine is never
 * shoved by the engine: standing on one blocks your feet, and pushing it
 * with a force in newtons comes in a later build.
 */
UCLASS()
class IDEALWORLD_API AIWPawn : public APawn
{
	GENERATED_BODY()

public:
	AIWPawn();
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Feet on the ground, look set, falling speed cleared. */
	void TeleportFeet(const FVector& FeetCm, const FRotator& Look);

private:
	void FindSession();
	void Look(float DeltaSeconds);
	void Move(float DeltaSeconds);
	bool ProbeGround() const;

	UPROPERTY()
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY()
	TObjectPtr<AIWSession> Session;

	FVector Velocity = FVector::ZeroVector;
	bool bGrounded = false;
};
