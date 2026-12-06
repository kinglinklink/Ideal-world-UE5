#include "IWPlayerController.h"

#include "IWGameMode.h"
#include "IWPalette.h"
#include "IWPanels.h"
#include "IWPawn.h"
#include "IWSession.h"

#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWidget.h"

struct FIWControllerUi
{
	TSharedPtr<SWidget> Palette;
	TSharedPtr<SWidget> Panels;
};

AIWPlayerController::AIWPlayerController()
	: Ui(new FIWControllerUi())
{
}

AIWPlayerController::~AIWPlayerController()
{
	delete Ui;
	Ui = nullptr;
}

void AIWPlayerController::ApplyCursorMode()
{
	bShowMouseCursor = !bLooking;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	if (bLooking)
	{
		FInputModeGameOnly LookMode;
		SetInputMode(LookMode);
	}
	else
	{
		// GameAndUI, cursor free. Clicks land on the pad and on the part buttons.
		// Capturing and locking the mouse (the previous default) swallowed the
		// click in the editor, which is why placement never fired.
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(true);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
	}
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		// While a look button is already down, "capture during mouse down" does
		// not grab the cursor until the next press. Capture for the drag, then
		// give it back so the next left click hits the pad.
		Viewport->SetMouseCaptureMode(bLooking
			? EMouseCaptureMode::CapturePermanently
			: EMouseCaptureMode::NoCapture);
		Viewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
		Viewport->SetHideCursorDuringCapture(true);
	}
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	bCursorApplied = true;
}

void AIWPlayerController::BeginPlay()
{
	Super::BeginPlay();
	ApplyCursorMode();
	ShowPalette();
}

void AIWPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Ui && Ui->Palette.IsValid())
	{
		if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			Viewport->RemoveViewportWidgetContent(Ui->Palette.ToSharedRef());
			if (Ui->Panels.IsValid()) { Viewport->RemoveViewportWidgetContent(Ui->Panels.ToSharedRef()); }
		}
		Ui->Palette.Reset();
		Ui->Panels.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void AIWPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ApplyCursorMode();
}

void AIWPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent) { return; }
	// Bound here, not polled with WasInputKeyJustPressed. A captured mouse in
	// PIE never delivered that poll, so left click did not place.
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AIWPlayerController::OnPrimary);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AIWPlayerController::OnPrimaryReleased);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AIWPlayerController::OnSecondaryPressed);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &AIWPlayerController::OnSecondaryReleased);
	InputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &AIWPlayerController::OnLookPressed);
	InputComponent->BindKey(EKeys::MiddleMouseButton, IE_Released, this, &AIWPlayerController::OnLookReleased);
}

static AIWSession* FindSession(const UWorld* World)
{
	const AIWGameMode* Mode = World ? Cast<AIWGameMode>(World->GetAuthGameMode()) : nullptr;
	return Mode ? Mode->Session.Get() : nullptr;
}

void AIWPlayerController::OnPrimary()
{
	if (bLooking || IsCursorOverUi()) { return; }
	if (AIWSession* Session = FindSession(GetWorld()))
	{
		const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
		const bool bAlt = IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
		Session->SetPointer(true, bShift, bAlt);
		Session->PrimaryUse();
	}
}

void AIWPlayerController::OnPrimaryReleased()
{
	if (AIWSession* Session = FindSession(GetWorld()))
	{
		Session->SetPointer(false, false, false);
		Session->PrimaryRelease();
	}
}

void AIWPlayerController::OnSecondaryPressed()
{
	bLooking = true;
	LookTravel = 0.0f;
	ApplyCursorMode();
}

void AIWPlayerController::OnSecondaryReleased()
{
	const bool bClick = LookTravel < 8.0f;
	bLooking = false;
	ApplyCursorMode();
	if (bClick && !IsCursorOverUi())
	{
		if (AIWSession* Session = FindSession(GetWorld())) { Session->DeleteHover(); }
	}
}

void AIWPlayerController::OnLookPressed()
{
	bLooking = true;
	LookTravel = 100.0f;
	ApplyCursorMode();
}

void AIWPlayerController::OnLookReleased()
{
	bLooking = false;
	ApplyCursorMode();
}

void AIWPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!bCursorApplied) { ApplyCursorMode(); }
	if (AIWSession* Session = FindSession(GetWorld()))
	{
		const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
		const bool bAlt = IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
		const bool bDown = IsInputKeyDown(EKeys::LeftMouseButton) && !bLooking && !IsCursorOverUi();
		Session->SetPointer(bDown, bShift, bAlt);
	}
	if (bLooking && !IsInputKeyDown(EKeys::RightMouseButton) && !IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		bLooking = false;
		ApplyCursorMode();
	}
	if (!bLooking) { return; }
	float DX = 0.0f;
	float DY = 0.0f;
	GetInputMouseDelta(DX, DY);
	LookTravel += FMath::Abs(DX) + FMath::Abs(DY);
	// Godot uses 0.0025 rad per pixel, about 0.14 degrees.
	FRotator Rot = GetControlRotation();
	Rot.Yaw += DX * 0.14f;
	Rot.Pitch = FMath::Clamp(Rot.Pitch - DY * 0.14f, -85.0f, 85.0f);
	Rot.Roll = 0.0f;
	SetControlRotation(Rot);
	(void)DeltaTime;
}

bool AIWPlayerController::GetAimRay(FVector& Origin, FVector& Direction) const
{
	if (!bLooking && DeprojectMousePositionToWorld(Origin, Direction))
	{
		return true;
	}
	if (const APawn* Owned = GetPawn())
	{
		if (const UCameraComponent* Camera = Owned->FindComponentByClass<UCameraComponent>())
		{
			Origin = Camera->GetComponentLocation();
			Direction = Camera->GetForwardVector();
			return true;
		}
	}
	return false;
}

bool AIWPlayerController::IsCursorOverUi() const
{
	if (!Ui || !Ui->Palette.IsValid() || !FSlateApplication::IsInitialized()) { return false; }
	FSlateApplication& App = FSlateApplication::Get();
	const FWidgetPath Path = App.LocateWindowUnderMouse(App.GetCursorPos(), App.GetInteractiveTopLevelWindows());
	if (!Path.IsValid()) { return false; }
	for (int32 Index = 0; Index < Path.Widgets.Num(); ++Index)
	{
		const TSharedRef<SWidget> Widget = Path.Widgets[Index].Widget;
		if (Widget == Ui->Palette || Widget == Ui->Panels) { return true; }
	}
	return false;
}

void AIWPlayerController::ShowPalette()
{
	if (!Ui || Ui->Palette.IsValid()) { return; }
	AIWSession* Session = FindSession(GetWorld());
	if (!Session) { return; }
	Ui->Palette = SNew(SIWPalette, Session);
	Ui->Panels = SNew(SIWPanels, Session);
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		Viewport->AddViewportWidgetContent(Ui->Palette.ToSharedRef(), 20);
		Viewport->AddViewportWidgetContent(Ui->Panels.ToSharedRef(), 30);
	}
}
