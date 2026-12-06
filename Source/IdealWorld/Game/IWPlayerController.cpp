#include "IWPlayerController.h"

#include "IWGameMode.h"
#include "IdealWorld.h"
#include "IWMenus.h"
#include "IWPalette.h"
#include "IWPanels.h"
#include "IWStart.h"
#include "IWPawn.h"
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
	TSharedPtr<SIWShell> Shell;
};

AIWPlayerController::AIWPlayerController()
	: Ui(new FIWControllerUi())
{
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bShouldPerformFullTickWhenPaused = true;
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
	if (FSlateApplication::IsInitialized() && !(Ui && Ui->Shell.IsValid() && Ui->Shell->BlocksGame()))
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
			if (Ui->Shell.IsValid()) { Viewport->RemoveViewportWidgetContent(Ui->Shell.ToSharedRef()); }
		}
		Ui->Palette.Reset();
		Ui->Panels.Reset();
		Ui->Shell.Reset();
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
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AIWPlayerController::NotifyEscape);
	InputComponent->BindKey(EKeys::F1, IE_Pressed, this, &AIWPlayerController::NotifyGuide);
	InputComponent->BindKey(EKeys::F3, IE_Pressed, this, &AIWPlayerController::NotifyPerf);
	InputComponent->BindKey(EKeys::F4, IE_Pressed, this, &AIWPlayerController::TogglePlaceDebug);
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &AIWPlayerController::NotifyRespawn);
}

static AIWSession* FindSession(const UWorld* World)
{
	const AIWGameMode* Mode = World ? Cast<AIWGameMode>(World->GetAuthGameMode()) : nullptr;
	return Mode ? Mode->Session.Get() : nullptr;
}

void AIWPlayerController::OnPrimary()
{
	AIWSession* Session = FindSession(GetWorld());
	if (bLooking)
	{
		NotePlace(TEXT("click ignored: right or middle mouse is looking"));
		return;
	}
	if (IsUiBlocking())
	{
		NotePlace(TEXT("click ignored: a menu is open"));
		return;
	}
	FString Leaf;
	if (IsCursorOverUi(&Leaf))
	{
		NotePlace(FString::Printf(TEXT("click ignored: cursor on a button (%s)"), *Leaf));
		return;
	}
	if (Session)
	{
		const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
		const bool bAlt = IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
		Session->SetPointer(true, bShift, bAlt);
		Session->PrimaryUse();
		NotePlace(FString::Printf(TEXT("click reached tool %d. %s"), Session->Tool, *Session->Status));
	}
	else
	{
		NotePlace(TEXT("click ignored: no build session"));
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
	if (bClick && !IsUiBlocking() && !IsCursorOverUi())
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
	if (Ui && Ui->Palette.IsValid() && Ui->Shell.IsValid())
	{
		const EVisibility Tools = Ui->Shell->BlocksGame() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;
		Ui->Palette->SetVisibility(Tools);
		if (Ui->Panels.IsValid()) { Ui->Panels->SetVisibility(Tools); }
	}
	if (AIWSession* Session = FindSession(GetWorld()))
	{
		const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
		const bool bAlt = IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
		const bool bDown = IsInputKeyDown(EKeys::LeftMouseButton) && !bLooking && !IsUiBlocking() && !IsCursorOverUi();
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

bool AIWPlayerController::IsCursorOverUi(FString* LeafType) const
{
	if (LeafType) { LeafType->Reset(); }
	if (!FSlateApplication::IsInitialized()) { return false; }
	FSlateApplication& App = FSlateApplication::Get();
	// The game viewport is itself a Slate window. A full-screen overlay that
	// does not accept clicks must not count, or every click looks like UI.
	const FWidgetPath Path = App.LocateWindowUnderMouse(App.GetCursorPos(), App.GetInteractiveTopLevelWindows());
	if (!Path.IsValid() || Path.Widgets.Num() == 0) { return false; }
	const TSharedRef<SWidget> Leaf = Path.Widgets.Last().Widget;
	const FString Type = Leaf->GetTypeAsString();
	if (LeafType) { *LeafType = Type; }
	if (!Leaf->GetVisibility().IsHitTestVisible()) { return false; }
	if (Type.Contains(TEXT("Viewport")) || Type.Contains(TEXT("GameLayer")) || Type == TEXT("SOverlay"))
	{
		return false;
	}
	if (!Ui) { return false; }
	for (int32 Index = 0; Index < Path.Widgets.Num(); ++Index)
	{
		const TSharedRef<SWidget> Widget = Path.Widgets[Index].Widget;
		if (Widget == Ui->Palette || Widget == Ui->Panels || Widget == Ui->Shell) { return true; }
	}
	return false;
}

void AIWPlayerController::NotePlace(const FString& Reason)
{
	PlaceDebug = Reason;
	if (bPlaceDebug)
	{
		UE_LOG(LogIdealWorld, Display, TEXT("Place: %s"), *Reason);
	}
}

void AIWPlayerController::TogglePlaceDebug()
{
	bPlaceDebug = !bPlaceDebug;
	if (!bPlaceDebug) { PlaceDebug.Reset(); }
	else { NotePlace(TEXT("place debug on. Click the pad.")); }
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
		Ui->Shell = SNew(SIWShell, this);
		Viewport->AddViewportWidgetContent(Ui->Shell.ToSharedRef(), 80);
		if (Ui->Shell->BlocksGame())
		{
			Ui->Palette->SetVisibility(EVisibility::Collapsed);
			Ui->Panels->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void AIWPlayerController::NotifyEscape()
{
	if (AIWSession* Session = FindSession(GetWorld()))
	{
		if (Session->ConsumeEscape()) { return; }
	}
	if (Ui && Ui->Shell.IsValid()) { Ui->Shell->CloseTop(); }
}

void AIWPlayerController::NotifyGuide()
{
	if (Ui && Ui->Shell.IsValid()) { Ui->Shell->OpenGuide(); }
}

void AIWPlayerController::NotifyPerf()
{
	if (Ui && Ui->Shell.IsValid()) { Ui->Shell->TogglePerf(); }
}

void AIWPlayerController::NotifyRespawn()
{
	if (IsUiBlocking()) { return; }
	if (AIWPawn* Walker = Cast<AIWPawn>(GetPawn()))
	{
		Walker->TeleportFeet(IWStart::FeetCm(), IWStart::Look());
	}
}

bool AIWPlayerController::IsUiBlocking() const
{
	return Ui && Ui->Shell.IsValid() && Ui->Shell->BlocksGame();
}
