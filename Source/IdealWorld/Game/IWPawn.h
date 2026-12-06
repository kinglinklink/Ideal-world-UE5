#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "IWPawn.generated.h"

class AIWSession;
class UCameraComponent;
class UCapsuleComponent;
class USkeletalMeshComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UAnimSequence;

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
	float SpeedMs() const { return Velocity.Size() * 0.01f; }
	float FeltG = 1.0f;

private:
	void FindSession();
	void Look(float DeltaSeconds);
	void Move(float DeltaSeconds);
	bool ProbeGround() const;
	void TrySit();
	void StandUp();
	void HoldSeat(APlayerController* PC);
	void PushBody(const FHitResult& Hit, const FVector& Wish, float Dt);
	void BuildFigure();
	void TryManny();
	void PoseFigure(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Skel;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Limbs;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> SitAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Playing;

	UPROPERTY()
	TObjectPtr<AIWSession> Session;

	FVector Velocity = FVector::ZeroVector;
	bool bGrounded = false;
	bool bSeated = false;
	int32 SeatUid = 0;
	FVector LadderNormal = FVector::ZeroVector;
	float ViewYaw0 = 0.0f;
	float ViewPitch0 = 0.0f;
	bool bCameraView = false;
	bool bUseManny = false;
	float WalkPhase = 0.0f;
};
