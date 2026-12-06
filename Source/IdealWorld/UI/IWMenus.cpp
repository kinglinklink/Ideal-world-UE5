#include "IWMenus.h"

#include "IWBuild.h"
#include "IWGameMode.h"
#include "IWParts.h"
#include "IWPawn.h"
#include "IWPlayerController.h"
#include "IWSession.h"
#include "IWStart.h"
#include "IWUiTheme.h"

#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Scalability.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	AIWSession* FindSession(const AIWPlayerController* Owner)
	{
		const UWorld* World = Owner ? Owner->GetWorld() : nullptr;
		const AIWGameMode* Mode = World ? Cast<AIWGameMode>(World->GetAuthGameMode()) : nullptr;
		return Mode ? Mode->Session.Get() : nullptr;
	}

	void PauseGame(const AIWPlayerController* Owner, bool bPause)
	{
		if (Owner && Owner->GetWorld())
		{
			UGameplayStatics::SetGamePaused(Owner->GetWorld(), bPause);
		}
	}

	const TCHAR* HowTo[][2] = {
		{TEXT("Getting started"), TEXT("You stand on the apron at Hangar 1. The pad in front of you is the build grid. Press 1 and click the pad to place a part. Enter spawns it. Enter again puts it back.")},
		{TEXT("Spawn and welding"), TEXT("Parts that share a face weld into one body. A motor, hinge or piston comes apart into pieces with a joint between them. Enter reports how many bodies and joints you got.")},
		{TEXT("Signals and logic"), TEXT("Config links an input to another part's output. The lines are not drawn yet. Key inputs only read the keyboard while you sit in the build's seat.")},
		{TEXT("The build tools"), TEXT("1 Place, 2 Delete, 3 Config, 4 Transform, 5 Paint, 6 Scale. Press the same key again to put the tool away. 7 is sub-assemblies. Saves is on the bottom bar.")},
		{TEXT("Sitting and driving"), TEXT("After Enter, walk up to a seat and press E. Space stands you up. Until you sit, WASD walks and the machine holds still.")},
		{TEXT("Save slots"), TEXT("Three slots each remember that you have played. Builds and sub-assemblies are files shared by every slot. Money, races and the bird guide arrive with those systems.")},
		{TEXT("Scale, grab and copy"), TEXT("Scale: pull a handle. Shift snaps to a cell, Alt grows both sides. G grabs a selection. Ctrl+C copies, Ctrl+V pastes where you click, Ctrl+Shift+V pastes in place.")},
		{TEXT("Performance overlay"), TEXT("F3 opens the box in the top-right. It shows frames per second, the frame time, and how many parts and bodies are spawned. The per-system split fills in as those systems land.")},
		{TEXT("Materials"), TEXT("Paint (5) sets the material. Overlapping parts are painted together and must be one material. The brush colour is that material's own colour.")},
	};
	constexpr int32 HowToCount = 9;
}

void SIWShell::Construct(const FArguments& InArgs, AIWPlayerController* InOwner)
{
	(void)InArgs;
	Owner = InOwner;
	LoadPrefs();
	LoadSlots();
	ApplyDisplay();
	SetCanTick(true);
	ChildSlot
	[
		SAssignNew(Host, SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
	];
	OpenTitle();
}

void SIWShell::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	(void)AllottedGeometry;
	(void)InCurrentTime;
	Alpha = FMath::FInterpTo(Alpha, AlphaTarget, InDeltaTime, 14.0f);
	SetRenderOpacity(FMath::Clamp(Alpha, 0.0f, 1.0f));
}

bool SIWShell::BlocksGame() const
{
	return Screen == 1 || Screen == 2 || Screen == 3;
}

void SIWShell::OpenTitle() { Screen = 1; bFromPause = false; AlphaTarget = 1.0f; PauseGame(Owner.Get(), true); ++Seen; Rebuild(); }
void SIWShell::OpenSlots() { Screen = 2; AlphaTarget = 1.0f; PauseGame(Owner.Get(), true); ++Seen; Rebuild(); }
void SIWShell::OpenPause() { Screen = 3; AlphaTarget = 1.0f; PauseGame(Owner.Get(), true); ++Seen; Rebuild(); }
void SIWShell::OpenSettings(bool bPause)
{
	bFromPause = bPause;
	ReturnScreen = (Screen == 1 || Screen == 3) ? Screen : 0;
	Screen = 4;
	AlphaTarget = 1.0f;
	++Seen;
	Rebuild();
}
void SIWShell::OpenGuide()
{
	if (Screen == 5) { CloseTop(); return; }
	bFromPause = Screen == 3;
	ReturnScreen = (Screen == 1 || Screen == 3) ? Screen : 0;
	Screen = 5;
	AlphaTarget = 1.0f;
	++Seen;
	Rebuild();
}
void SIWShell::TogglePerf() { bPerf = !bPerf; ++Seen; Rebuild(); }

void SIWShell::CloseTop()
{
	if (Screen == 4 || Screen == 5)
	{
		Screen = ReturnScreen;
		AlphaTarget = Screen == 0 ? 0.0f : 1.0f;
		PauseGame(Owner.Get(), Screen == 1 || Screen == 2 || Screen == 3);
		++Seen;
		Rebuild();
		return;
	}
	if (Screen == 3)
	{
		Screen = 0;
		AlphaTarget = 0.0f;
		PauseGame(Owner.Get(), false);
		++Seen;
		Rebuild();
		return;
	}
	if (Screen == 2) { OpenTitle(); return; }
	if (Screen == 0) { OpenPause(); }
}

void SIWShell::ApplyDisplay() const
{
	auto Set = [](const TCHAR* Name, float Value) {
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByGameSetting);
		}
	};
	Set(TEXT("r.VSync"), FrameMode == 0 ? 1.0f : 0.0f);
	Set(TEXT("t.MaxFPS"), FrameMode == 1 ? (float)FpsCap : 0.0f);
	Set(TEXT("r.ScreenPercentage"), Resolution);
	Set(TEXT("r.AntiAliasingMethod"), (float)Smoothing);
	Set(TEXT("r.ShadowQuality"), bShadows ? 3.0f : 0.0f);
	Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
	Levels.SetFromSingleQualityLevel(bShadows ? 2 : 1);
	Scalability::SetQualityLevels(Levels);
	// Scalability must not turn the software Lumen path back off.
	Set(TEXT("r.DynamicGlobalIlluminationMethod"), 1.0f);
	Set(TEXT("r.ReflectionMethod"), 1.0f);
	Set(TEXT("r.Shadow.Virtual.Enable"), bShadows ? 1.0f : 0.0f);
	Set(TEXT("r.Lumen.HardwareRayTracing"), 0.0f);
}

void SIWShell::LoadPrefs()
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("IdealWorldUi.ini")))) { return; }
		auto Read = [&Text](const TCHAR* Key, float Fallback) {
		const FString Line = FString(Key) + TEXT("=");
		int32 At = Text.Find(Line);
		if (At == INDEX_NONE) { return Fallback; }
		At += Line.Len();
		int32 End = Text.Find(TEXT("\n"), ESearchCase::IgnoreCase, ESearchDir::FromStart, At);
		if (End == INDEX_NONE) { End = Text.Len(); }
		return FCString::Atof(*Text.Mid(At, End - At));
	};
	FrameMode = (int32)Read(TEXT("FrameMode"), 0);
	FpsCap = (int32)Read(TEXT("FpsCap"), 60);
	Resolution = Read(TEXT("Resolution"), 100);
	Smoothing = (int32)Read(TEXT("Smoothing"), 2);
	bShadows = Read(TEXT("Shadows"), 1) > 0.5f;
	for (int32 I = 0; I < 5; ++I)
	{
		Volume[I] = Read(*FString::Printf(TEXT("Vol%d"), I), Volume[I]);
	}
}

void SIWShell::SavePrefs() const
{
	FString Text;
	Text += FString::Printf(TEXT("FrameMode=%d\nFpsCap=%d\nResolution=%.0f\nSmoothing=%d\nShadows=%d\n"),
		FrameMode, FpsCap, Resolution, Smoothing, bShadows ? 1 : 0);
	for (int32 I = 0; I < 5; ++I) { Text += FString::Printf(TEXT("Vol%d=%.0f\n"), I, Volume[I]); }
	Text += FString::Printf(TEXT("TimeMode=%d\nCrash=%d\nStress=%d\nHurt=%d\nDisasters=%d\nTraffic=%d\nBlimps=%d\nEventKm=%d\n"),
		TimeMode, bCrash ? 1 : 0, bStress ? 1 : 0, bHurt ? 1 : 0, bDisasters ? 1 : 0, bTraffic ? 1 : 0, bBlimps ? 1 : 0, EventKm);
	FFileHelper::SaveStringToFile(Text, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("IdealWorldUi.ini")));
}

void SIWShell::LoadSlots()
{
	for (int32 I = 0; I < 3; ++I)
	{
		FString Text;
		Slots[I].bEmpty = true;
		Slots[I].When.Reset();
		if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Slots"), FString::Printf(TEXT("%d.txt"), I + 1))))
		{
			Slots[I].bEmpty = Text.Contains(TEXT("empty=1"));
			int32 At = Text.Find(TEXT("when="));
			if (At != INDEX_NONE)
			{
				At += 5;
				int32 End = Text.Find(TEXT("\n"), ESearchCase::IgnoreCase, ESearchDir::FromStart, At);
				Slots[I].When = Text.Mid(At, (End == INDEX_NONE ? Text.Len() : End) - At);
			}
		}
	}
}

void SIWShell::WriteSlot(int32 Index, bool bEmpty)
{
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Slots"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString When = FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"));
	const FString Body = FString::Printf(TEXT("empty=%d\nwhen=%s\n"), bEmpty ? 1 : 0, *When);
	FFileHelper::SaveStringToFile(Body, *FPaths::Combine(Dir, FString::Printf(TEXT("%d.txt"), Index + 1)));
	Slots[Index].bEmpty = bEmpty;
	Slots[Index].When = bEmpty ? FString() : When;
}

void SIWShell::BeginPlayFromSlot(int32 Index)
{
	WriteSlot(Index, false);
	Screen = 0;
	AlphaTarget = 0.0f;
	PauseGame(Owner.Get(), false);
	++Seen;
	Rebuild();
}

void SIWShell::Rebuild()
{
	if (!Host) { return; }
	Host->ClearChildren();
	SetVisibility(EVisibility::SelfHitTestInvisible);
	if (Screen != 0)
	{
		Host->AddSlot()
		[
			SNew(SBorder).BorderImage(IWUi::DimBrush())
		];
	}
	TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
	auto BarButton = [&](const FString& Text, TFunction<void()> Click) {
		Bar->AddSlot().AutoWidth().Padding(4, 0)
		[
			SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[IWUi::Label(Text, 12, false, IWUi::Ink())]
		];
	};
	// The top bar is not part of the play view. It only rides along with a
	// window that is already open. Play is the bottom tool bar and the HUD.
	if (Screen == 4 || Screen == 5)
	{
		BarButton(TEXT("Respawn (P)"), [this]() {
			if (AIWPawn* Pawn = Owner.IsValid() ? Cast<AIWPawn>(Owner->GetPawn()) : nullptr)
			{
				Pawn->TeleportFeet(IWStart::FeetCm(), IWStart::Look());
			}
		});
		BarButton(TEXT("Settings"), [this]() { OpenSettings(false); });
		BarButton(TEXT("Guide (F1)"), [this]() { OpenGuide(); });
		BarButton(TEXT("Fleet"), [this]() { if (AIWSession* S = FindSession(Owner.Get())) S->Say(TEXT("Fleet is a later build.")); });
		BarButton(TEXT("Weather"), [this]() { if (AIWSession* S = FindSession(Owner.Get())) S->Say(TEXT("Weather is a later build.")); });
		BarButton(TEXT("Missions (J)"), [this]() { if (AIWSession* S = FindSession(Owner.Get())) S->Say(TEXT("Missions are a later build.")); });
		BarButton(TEXT("Birds (B)"), [this]() { if (AIWSession* S = FindSession(Owner.Get())) S->Say(TEXT("The bird guide is a later build.")); });
		BarButton(TEXT("Photos"), [this]() { if (AIWSession* S = FindSession(Owner.Get())) S->Say(TEXT("The photo camera is a later build.")); });
		Host->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 12, 0, 0)[Bar];
	}

	if (bPerf)
	{
		const float Dt = Owner.IsValid() && Owner->GetWorld() ? Owner->GetWorld()->GetDeltaSeconds() : 0.016f;
		const float Fps = Dt > 0.0001f ? 1.0f / Dt : 0.0f;
		const AIWSession* Session = FindSession(Owner.Get());
		TSharedRef<SVerticalBox> Perf = SNew(SVerticalBox);
		Perf->AddSlot().AutoHeight()[IWUi::Label(FString::Printf(TEXT("%.0f fps   %.1f ms"), Fps, Dt * 1000.0f), 14, true, IWUi::Ink())];
		Perf->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[IWUi::Label(TEXT("Frame"), 11, true, IWUi::Muted())];
		Perf->AddSlot().AutoHeight()[IWUi::Label(FString::Printf(TEXT("Game thread   %.1f ms"), Dt * 1000.0f), 11, false, IWUi::Ink())];
		Perf->AddSlot().AutoHeight()[IWUi::Label(TEXT("Chaos physics   240 Hz"), 11, false, IWUi::Muted())];
		Perf->AddSlot().AutoHeight()[IWUi::Label(TEXT("Drivetrain, fluids, aero, logic"), 11, false, IWUi::Muted())];
		Perf->AddSlot().AutoHeight()[IWUi::Label(TEXT("Those splits are filled in with their builds."), 10, false, IWUi::Muted())];
		Perf->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[IWUi::Label(
			FString::Printf(TEXT("Parts %d    Bodies %d"), Session ? Session->PartCount : 0, Session ? Session->BodyCount : 0),
			11, false, IWUi::Ink())];
		const bool bHeavy = Fps > 1.0f && Fps < 50.0f;
		Perf->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[IWUi::Label(
			bHeavy ? TEXT("Heaviest: frame time. Drop the resolution in Settings.") : TEXT("Heaviest: nothing is over budget."),
			11, false, bHeavy ? IWUi::Yellow() : IWUi::Green())];
		Host->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(16)
		[
			SNew(SBox).WidthOverride(280)
			[
				SNew(SBorder).BorderImage(IWUi::PanelBrush()).Padding(14)[Perf]
			]
		];
	}

	if (Screen == 0) { return; }

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	auto Button = [&](const FString& Text, TFunction<void()> Click, const FButtonStyle* Style) {
		Body->AddSlot().AutoHeight().Padding(0, 4)
		[
			SNew(SButton).IsFocusable(false).ButtonStyle(Style)
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[IWUi::Label(Text, 14, false, IWUi::Ink())]
		];
	};

	if (Screen == 1)
	{
		Body->AddSlot().AutoHeight().Padding(0, 8)[IWUi::Label(TEXT("IDEAL WORLD"), 32, true, IWUi::Ink())];
		Body->AddSlot().AutoHeight().Padding(0, 4, 0, 16)[IWUi::Label(TEXT("Build it. Spawn it. Fly it over Flathead Lake."), 13, false, IWUi::Muted())];
		Button(TEXT("Play"), [this]() { OpenSlots(); }, IWUi::Spawn());
		Button(TEXT("Parts guide"), [this]() { OpenGuide(); }, IWUi::Quiet());
		Button(TEXT("Settings"), [this]() { OpenSettings(false); }, IWUi::Quiet());
		Button(TEXT("Quit"), [this]() {
			if (AIWPlayerController* PC = Owner.Get()) { UKismetSystemLibrary::QuitGame(PC, PC, EQuitPreference::Quit, false); }
		}, IWUi::Danger());
		Body->AddSlot().AutoHeight().Padding(0, 18, 0, 0)[IWUi::Label(IWBuild::Label(), 11, false, IWUi::Muted())];
		Body->AddSlot().AutoHeight()[IWUi::Label(TEXT("Elevation: AWS Terrain Tiles (Mapzen). Towns: OpenStreetMap (ODbL)."), 10, false, IWUi::Muted())];
	}
	else if (Screen == 2)
	{
		Body->AddSlot().AutoHeight()[IWUi::Label(TEXT("Choose a save slot"), 22, true, IWUi::Ink())];
		Body->AddSlot().AutoHeight().Padding(0, 4, 0, 10)[IWUi::Label(TEXT("Each slot keeps its own progress. Builds and sub-assemblies are shared."), 12, false, IWUi::Muted())];
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const FSlot& Slot = Slots[Index];
			TSharedRef<SVerticalBox> Card = SNew(SVerticalBox);
			Card->AddSlot().AutoHeight()[IWUi::Label(FString::Printf(TEXT("Slot %d"), Index + 1), 16, true, IWUi::Ink())];
			Card->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[IWUi::Label(Slot.bEmpty ? TEXT("Empty") : FString::Printf(TEXT("Last played %s"), *Slot.When), 12, false, IWUi::Muted())];
			if (!Slot.bEmpty)
			{
				Card->AddSlot().AutoHeight().Padding(0, 2)[SNew(SButton).ButtonStyle(IWUi::Spawn()).IsFocusable(false)
					.OnClicked_Lambda([this, Index]() { BeginPlayFromSlot(Index); return FReply::Handled(); })
					[IWUi::Label(TEXT("Continue"), 13, false, IWUi::Ink())]];
			}
			const bool bAsk = StartOverSlot == Index;
			Card->AddSlot().AutoHeight().Padding(0, 2)[SNew(SButton).ButtonStyle(IWUi::Quiet()).IsFocusable(false)
				.OnClicked_Lambda([this, Index, bAsk, Slot]() {
					if (!Slot.bEmpty && !bAsk) { StartOverSlot = Index; ++Seen; Rebuild(); return FReply::Handled(); }
					StartOverSlot = -1;
					BeginPlayFromSlot(Index);
					return FReply::Handled();
				})
				[IWUi::Label(bAsk ? TEXT("Start over?") : TEXT("New game"), 13, false, IWUi::Ink())]];
			if (!Slot.bEmpty)
			{
				const bool bSure = ConfirmSlot == Index;
				Card->AddSlot().AutoHeight().Padding(0, 2)[SNew(SButton).ButtonStyle(IWUi::Danger()).IsFocusable(false)
					.OnClicked_Lambda([this, Index, bSure]() {
						if (!bSure) { ConfirmSlot = Index; ++Seen; Rebuild(); return FReply::Handled(); }
						ConfirmSlot = -1;
						WriteSlot(Index, true);
						++Seen;
						Rebuild();
						return FReply::Handled();
					})
					[IWUi::Label(bSure ? TEXT("Sure?") : TEXT("Delete"), 13, false, IWUi::Ink())]];
			}
			Body->AddSlot().AutoHeight().Padding(0, 6)
			[
				SNew(SBorder).BorderImage(IWUi::CardBrush()).Padding(12)[Card]
			];
		}
		Button(TEXT("Back"), [this]() { OpenTitle(); }, IWUi::Quiet());
	}
	else if (Screen == 3)
	{
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[IWUi::Label(TEXT("Paused"), 22, true, IWUi::Ink())];
		Button(TEXT("Resume"), [this]() { CloseTop(); }, IWUi::Spawn());
		Button(TEXT("Parts guide"), [this]() { OpenGuide(); }, IWUi::Quiet());
		Button(TEXT("Settings"), [this]() { OpenSettings(true); }, IWUi::Quiet());
		Button(TEXT("Back to the build pad"), [this]() {
			if (AIWPawn* Pawn = Owner.IsValid() ? Cast<AIWPawn>(Owner->GetPawn()) : nullptr)
			{
				Pawn->TeleportFeet(IWStart::FeetCm(), IWStart::Look());
			}
			CloseTop();
		}, IWUi::Quiet());
		Button(TEXT("Take the build to a runway"), [this]() {
			if (AIWSession* S = FindSession(Owner.Get())) { S->Say(TEXT("Runways arrive with the rest of the map.")); }
		}, IWUi::Quiet());
		Button(TEXT("Switch save slot"), [this]() { OpenSlots(); }, IWUi::Quiet());
		Button(TEXT("Title screen"), [this]() { OpenTitle(); }, IWUi::Quiet());
		Button(TEXT("Quit game"), [this]() {
			if (AIWPlayerController* PC = Owner.Get()) { UKismetSystemLibrary::QuitGame(PC, PC, EQuitPreference::Quit, false); }
		}, IWUi::Danger());
	}
	else if (Screen == 4)
	{
		Body->AddSlot().AutoHeight()[IWUi::Label(TEXT("Settings"), 22, true, IWUi::Ink())];
		TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
		auto Tab = [&](const FString& Name, int32 Index) {
			Tabs->AddSlot().AutoWidth().Padding(4, 8, 4, 8)
			[
				SNew(SButton).IsFocusable(false).ButtonStyle(SettingsTab == Index ? IWUi::Spawn() : IWUi::Quiet())
				.OnClicked_Lambda([this, Index]() { SettingsTab = Index; ++Seen; Rebuild(); return FReply::Handled(); })
				[IWUi::Label(Name, 13, false, IWUi::Ink())]
			];
		};
		Tab(TEXT("Display"), 0);
		Tab(TEXT("Sound"), 1);
		Tab(TEXT("World"), 2);
		Tab(TEXT("Controls"), 3);
		Body->AddSlot().AutoHeight()[Tabs];
		if (SettingsTab == 0)
		{
			Button(FrameMode == 0 ? TEXT("Frame rate: VSync") : (FrameMode == 1 ? TEXT("Frame rate: Limited") : TEXT("Frame rate: Unlimited")),
				[this]() { FrameMode = (FrameMode + 1) % 3; ApplyDisplay(); SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			if (FrameMode == 1)
			{
				Button(FString::Printf(TEXT("Limit %d fps"), FpsCap), [this]() {
					FpsCap = FpsCap >= 120 ? 30 : FpsCap + 30;
					ApplyDisplay(); SavePrefs(); ++Seen; Rebuild();
				}, IWUi::Quiet());
			}
			Body->AddSlot().AutoHeight().Padding(0, 6)[IWUi::Label(FString::Printf(TEXT("Resolution %.0f%%"), Resolution), 12, false, IWUi::Muted())];
			Body->AddSlot().AutoHeight()[SNew(SSlider).MinValue(50).MaxValue(100).StepSize(5).Value(Resolution)
				.OnValueChanged_Lambda([this](float V) { Resolution = FMath::GridSnap(V, 5.0f); ApplyDisplay(); SavePrefs(); })];
			Button(Smoothing == 0 ? TEXT("Edge smoothing: Off") : (Smoothing == 2 ? TEXT("Edge smoothing: TAA") : TEXT("Edge smoothing: TSR")),
				[this]() { Smoothing = Smoothing == 0 ? 2 : (Smoothing == 2 ? 4 : 0); ApplyDisplay(); SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(bShadows ? TEXT("Shadows: on") : TEXT("Shadows: off"), [this]() {
				bShadows = !bShadows; ApplyDisplay(); SavePrefs(); ++Seen; Rebuild();
			}, IWUi::Quiet());
			Button(TEXT("Laptop (fast)"), [this]() {
				FrameMode = 1; FpsCap = 60; Resolution = 70; Smoothing = 0; bShadows = false;
				ApplyDisplay(); SavePrefs(); ++Seen; Rebuild();
			}, IWUi::Quiet());
			Button(TEXT("Desktop (best)"), [this]() {
				FrameMode = 0; Resolution = 100; Smoothing = 2; bShadows = true;
				ApplyDisplay(); SavePrefs(); ++Seen; Rebuild();
			}, IWUi::Spawn());
			Body->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(TEXT("Physics always runs 240 steps a second. Desktop is High quality, sized for a 3070 Ti. TAA stands in for Godot's 4× smoothing; this renderer does not use MSAA."), 11, false, IWUi::Muted())];
		}
		else if (SettingsTab == 1)
		{
			const TCHAR* Names[] = {TEXT("Master"), TEXT("Effects"), TEXT("Machines"), TEXT("Wind and nature"), TEXT("Clicks")};
			for (int32 I = 0; I < 5; ++I)
			{
				Body->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(FString::Printf(TEXT("%s  %.0f%%"), Names[I], Volume[I]), 12, false, IWUi::Ink())];
				Body->AddSlot().AutoHeight()[SNew(SSlider).Value(Volume[I] / 100.0f)
					.OnValueChanged_Lambda([this, I](float V) { Volume[I] = V * 100.0f; SavePrefs(); })];
			}
			Body->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(TEXT("Machines are motors, jets and propellers. Effects are guns, blasts and impacts. The sliders are kept; sound itself is a later build."), 11, false, IWUi::Muted())];
		}
		else if (SettingsTab == 2)
		{
			Button(TimeMode == 0 ? TEXT("Time of day: Day and night") : (TimeMode == 1 ? TEXT("Time of day: Always day") : TEXT("Time of day: Always night")),
				[this]() { TimeMode = (TimeMode + 1) % 3; SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(bCrash ? TEXT("Crash damage: on") : TEXT("Crash damage: off"), [this]() { bCrash = !bCrash; SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(bStress ? TEXT("Structural failure: on") : TEXT("Structural failure: off"), [this]() { bStress = !bStress; SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(bHurt ? TEXT("You can be hurt: on") : TEXT("You can be hurt: off"), [this]() { bHurt = !bHurt; SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(bDisasters ? TEXT("Random disasters: on") : TEXT("Random disasters: off"), [this]() { bDisasters = !bDisasters; SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(bTraffic ? TEXT("Traffic: on") : TEXT("Traffic: off"), [this]() { bTraffic = !bTraffic; SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(bBlimps ? TEXT("Blimps: on") : TEXT("Blimps: off"), [this]() { bBlimps = !bBlimps; SavePrefs(); ++Seen; Rebuild(); }, IWUi::Quiet());
			Button(FString::Printf(TEXT("Event distance: %d km"), EventKm), [this]() {
				EventKm = EventKm == 5 ? 15 : (EventKm == 15 ? 30 : (EventKm == 30 ? 50 : 5));
				SavePrefs(); ++Seen; Rebuild();
			}, IWUi::Quiet());
			Body->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(TEXT("These are remembered. Weather, traffic, blimps and damage use them when those builds arrive."), 11, false, IWUi::Muted())];
		}
		else
		{
			Body->AddSlot().AutoHeight()[IWUi::Label(TEXT("Walking: WASD, Shift run, Space jump or stand, E sit, wheel zoom, right mouse look, Esc pause, P hangar."), 12, false, IWUi::Ink())];
			Body->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(TEXT("Building: 1–6 tools (again puts the tool away), 7 sub-assemblies, G grab, R T Y turn, Ctrl+Z / Ctrl+Y, Enter spawn."), 12, false, IWUi::Ink())];
			Body->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(TEXT("Transform: Shift+click, arrows, Page Up/Down, Ctrl+C X V, Ctrl+Shift+V, Ctrl+A, Delete."), 12, false, IWUi::Ink())];
			Body->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(TEXT("Seated: the build's own keys. Anywhere: F1 guide, F3 performance, F8 was the old save key; Saves is on the bottom bar."), 12, false, IWUi::Ink())];
		}
		Button(TEXT("Close"), [this]() { CloseTop(); }, IWUi::Quiet());
	}
	else if (Screen == 5)
	{
		Body->AddSlot().AutoHeight()[IWUi::Label(TEXT("Parts guide"), 22, true, IWUi::Ink())];
		Body->AddSlot().AutoHeight().Padding(0, 6)
		[
			SNew(SEditableTextBox).HintText(FText::FromString(TEXT("Search, then Enter")))
			.Text(FText::FromString(GuideSearch))
			.OnTextCommitted_Lambda([this](const FText& Typed, ETextCommit::Type) { GuideSearch = Typed.ToString(); ++Seen; Rebuild(); })
		];
		TSharedRef<SHorizontalBox> Split = SNew(SHorizontalBox);
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		auto AddPage = [&](int32 Index, const FString& Title) {
			if (!GuideSearch.IsEmpty() && !Title.Contains(GuideSearch)) { return; }
			List->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SButton).IsFocusable(false).ButtonStyle(GuidePage == Index ? IWUi::Spawn() : IWUi::Quiet())
				.OnClicked_Lambda([this, Index]() { GuidePage = Index; ++Seen; Rebuild(); return FReply::Handled(); })
				[IWUi::Label(Title, 12, false, IWUi::Ink())]
			];
		};
		for (int32 I = 0; I < HowToCount; ++I) { AddPage(I, HowTo[I][0]); }
		int32 PartIndex = HowToCount;
		for (const IW::PartType& Part : IW::Parts::All())
		{
			AddPage(PartIndex, FString::Printf(TEXT("%s  ·  %s"), UTF8_TO_TCHAR(Part.Name.c_str()), UTF8_TO_TCHAR(Part.Category.c_str())));
			++PartIndex;
		}
		FString PageTitle = TEXT("Getting started");
		FString PageBody = HowTo[0][1];
		if (GuidePage >= 0 && GuidePage < HowToCount)
		{
			PageTitle = HowTo[GuidePage][0];
			PageBody = HowTo[GuidePage][1];
		}
		else if (GuidePage >= HowToCount && GuidePage < HowToCount + (int32)IW::Parts::All().size())
		{
			const IW::PartType& Part = IW::Parts::All()[(size_t)(GuidePage - HowToCount)];
			PageTitle = UTF8_TO_TCHAR(Part.Name.c_str());
			PageBody = FString::Printf(TEXT("%s, in %s. Place it from that category. Size, settings and signal links are in Config (3)."),
				UTF8_TO_TCHAR(Part.Name.c_str()), UTF8_TO_TCHAR(Part.Category.c_str()));
		}
		TSharedRef<SVerticalBox> Page = SNew(SVerticalBox);
		Page->AddSlot().AutoHeight()[IWUi::Label(PageTitle, 18, true, IWUi::Ink())];
		Page->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(PageBody, 13, false, IWUi::Ink())];
		Split->AddSlot().FillWidth(0.42f).Padding(0, 0, 8, 0)
		[
			SNew(SBox).MaxDesiredHeight(420)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
		];
		Split->AddSlot().FillWidth(0.58f)[Page];
		Body->AddSlot().AutoHeight().Padding(0, 8)[Split];
		Button(TEXT("Close (Esc)"), [this]() { CloseTop(); }, IWUi::Quiet());
	}

	const bool bLeft = Screen == 1;
	Host->AddSlot().HAlign(bLeft ? HAlign_Left : HAlign_Center).VAlign(bLeft ? VAlign_Fill : VAlign_Center).Padding(bLeft ? FMargin(28, 36) : FMargin(24))
	[
		SNew(SBox).WidthOverride(bLeft ? 460.0f : 640.0f)
		[
			SNew(SBackgroundBlur).BlurStrength(5.0f).bApplyAlphaToBlur(true)
			[
				SNew(SBorder).BorderImage(IWUi::PanelBrush()).Padding(22)
				[
					SNew(SScrollBox) + SScrollBox::Slot()[Body]
				]
			]
		]
	];
}
