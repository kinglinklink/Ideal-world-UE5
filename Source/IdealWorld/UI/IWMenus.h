#pragma once

#include "Widgets/SCompoundWidget.h"

class AIWPlayerController;

/** Title, save slots, pause, settings, parts guide and the performance overlay. */
class SIWShell : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SIWShell) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, AIWPlayerController* InOwner);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void OpenTitle();
	void OpenSlots();
	void OpenPause();
	void OpenSettings(bool bFromPause);
	void OpenGuide();
	void TogglePerf();
	/** Esc: close the top window, or open pause if nothing is open. */
	void CloseTop();
	bool BlocksGame() const;
	bool IsPerfOn() const { return bPerf; }

private:
	void Rebuild();
	void ApplyDisplay() const;
	void LoadPrefs();
	void SavePrefs() const;
	void LoadSlots();
	void WriteSlot(int32 Index, bool bEmpty);
	void BeginPlayFromSlot(int32 Index);

	TWeakObjectPtr<AIWPlayerController> Owner;
	TSharedPtr<class SOverlay> Host;
	int32 Screen = 0;
	int32 SettingsTab = 0;
	bool bFromPause = false;
	int32 ReturnScreen = 0;
	bool bPerf = false;
	float Alpha = 0.0f;
	float AlphaTarget = 1.0f;
	int32 Seen = -1;
	int32 ConfirmSlot = -1;
	int32 StartOverSlot = -1;
	FString GuideSearch;
	int32 GuidePage = 0;

	int32 FrameMode = 0;
	int32 FpsCap = 60;
	float Resolution = 100.0f;
	int32 Smoothing = 2;
	bool bShadows = true;
	float Volume[5] = {80.0f, 80.0f, 80.0f, 80.0f, 60.0f};
	int32 TimeMode = 0;
	bool bCrash = true;
	bool bStress = true;
	bool bHurt = false;
	bool bDisasters = false;
	bool bTraffic = true;
	bool bBlimps = true;
	int32 EventKm = 15;

	struct FSlot
	{
		bool bEmpty = true;
		FString When;
	};
	FSlot Slots[3];
};
