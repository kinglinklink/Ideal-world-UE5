#pragma once

#include "Widgets/SCompoundWidget.h"

class AIWSession;

/** On-screen part and material buttons. Empty space does not take clicks. */
class SIWPalette : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SIWPalette) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, AIWSession* InSession);

private:
	TWeakObjectPtr<AIWSession> Session;
};
