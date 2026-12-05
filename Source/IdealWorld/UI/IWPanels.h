#pragma once

#include "Widgets/SCompoundWidget.h"

class AIWSession;

/** Config, save list and sub-assemblies. Empty space does not take clicks. */
class SIWPanels : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SIWPanels) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, AIWSession* InSession);

private:
	void Rebuild();

	TWeakObjectPtr<AIWSession> Session;
	int32 SeenSerial = -1;
	TSharedPtr<class SOverlay> Host;
};
