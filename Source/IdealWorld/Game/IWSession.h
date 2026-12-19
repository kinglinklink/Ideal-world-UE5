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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	void Aim(const FVector& CameraCm, const FVector& Direction);
	void SetPointer(bool bDown, bool bShift, bool bAlt);
	void PrimaryUse();
	void PrimaryRelease();
	void DeleteHover();
	void SetTool(int32 NewTool);
	void ForceTool(int32 NewTool);
	void MoveSelectionAxis(int32 Axis, int32 Sign);
	void SaveNamed(const FString& Name);
	void DeleteSaveFile(const FString& Path);
	void CyclePart(int32 Delta);
	void CycleMaterial(int32 Delta);
	void SelectPartId(const FString& Id);
	void SelectMaterialId(const FString& Id);
	void Turn(int32 Axis);
	void Nudge(const FVector& CamForward, const FVector& CamRight, int32 Which);
	void CopySelection();
	void CutSelection();
	void Paste(bool bInPlace);
	void SelectAll();
	void DeleteSelection();
	void Grab();
	void CancelGrab();
	/** True if Esc was used to close a build window or put a grab back. */
	bool ConsumeEscape();
	void CopyConfig();
	void PasteConfig();
	void Undo();
	void Redo();
	void ToggleSpawn();
	void QuickSave();
	void LoadNamed(const FString& FileName);
	void LoadFile(const FString& Path);
	void ToggleSaves();
	void ToggleModules();
	void SaveModuleNamed(const FString& Name);
	void ArmModule(const FString& Name);

	int32 SelectedUid() const;
	int32 SelectedCount() const;
	FString SelectedTitle() const;
	void StepSize(int32 Axis, int32 Delta);
	int32 SettingCount() const;
	FString SettingLabel(int32 Index) const;
	void StepSetting(int32 Index, int32 Dir);
	void SetSettingText(int32 Index, const FString& Text);
	int32 InputCount() const;
	FString InputLabel(int32 Index) const;
	void BeginLink(int32 Index);
	void ClearLink(int32 Index);
	int32 LinkChoiceCount() const;
	FString LinkChoiceLabel(int32 Index) const;
	void ChooseLink(int32 Index);
	void FillSaves(TArray<FString>& Out) const;
	void FillModules(TArray<FString>& Out) const;

	bool FindSeat(const FVector& ChestCm, FVector& CushionCm, FRotator& Heading, int32& Uid) const;
	bool FollowSeat(int32 Uid, FVector& CushionCm, FRotator& Heading, FVector& VelocityCm) const;
	bool CameraForSeat(int32 SeatUid, FVector& EyeCm, FRotator& Look, float& Fov) const;
	void Say(const FString& Text);

	int32 Tool = 0;
	/** The seat the player is sitting in, or 0. Key inputs read this. */
	int32 OccupiedSeat = 0;
	int32 EditSerial = 0;
	bool bSavesOpen = false;
	bool bModulesOpen = false;
	bool bSpawned = false;
	int32 PartCount = 0;
	int32 BodyCount = 0;
	float MassKg = 0.0f;
	FString Status;
	FString PartLabel;
	FString MaterialLabel;
	FString HoverLabel;

private:
	void PlaceAtCursor();
	void DrawEdit();
	void UpdateScale();
	bool BeginScale();
	void PickLink();
	void CommitSetting(int32 Index, int32 Kind, double Number, bool bFlag, const FString& Text);
	void SyncVisuals();
	void ClearVisuals();
	void RefreshLabels();
	void FrameBuild();
	bool ReadTextFile(const FString& Path, FString& Out) const;
	int32 SpawnBodies();

	struct FIWDrive* Drive = nullptr;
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
