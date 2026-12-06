#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IWSession.generated.h"

class ULineBatchComponent;
class UProceduralMeshComponent;
struct FSessionCore;

/**
 * The build on the pad and the bodies it becomes when spawned.
 * Place and Delete are the Build 1 tools. Enter spawns; Enter again restores
 * the build. The part list itself lives in the engine-free core, behind
 * FSessionCore, so this header stays something Unreal's header tool can parse.
 */
UCLASS()
class IDEALWORLD_API AIWSession : public AActor
{
	GENERATED_BODY()

public:
	AIWSession();
	virtual ~AIWSession();
	virtual void BeginPlay() override;

	void Aim(const FVector& CameraCm, const FVector& Direction);
	void PrimaryUse();
	void DeleteHover();
	void SetTool(int32 NewTool);
	void CyclePart(int32 Delta);
	void CycleMaterial(int32 Delta);
	void SelectPartId(const FString& Id);
	void SelectMaterialId(const FString& Id);
	void Turn(int32 Axis);
	void Undo();
	void Redo();
	void ToggleSpawn();
	void QuickSave();
	void LoadNamed(const FString& FileName);

	int32 Tool = 1;
	bool bSpawned = false;
	int32 PartCount = 0;
	int32 BodyCount = 0;
	float MassKg = 0.0f;
	FString Status;
	FString PartLabel;
	FString MaterialLabel;
	FString HoverLabel;

private:
	void SyncVisuals();
	void ClearVisuals();
	void RefreshLabels();
	void Say(const FString& Text);
	void FrameBuild();
	bool ReadTextFile(const FString& Path, FString& Out) const;
	int32 SpawnBodies();

	FSessionCore* Core = nullptr;
	int32 PartIndex = 0;
	int32 MaterialIndex = 0;
	bool bHaveAim = false;
	FString GhostKey;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Ghost;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> Marker;

	TMap<int32, TObjectPtr<UProceduralMeshComponent>> PartMeshes;

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Machines;
};
