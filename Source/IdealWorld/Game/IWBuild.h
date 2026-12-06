// The stamp on the HUD and in the log. Bump Number and Date when a milestone
// build is cut, so a running editor can be told apart from the last one.

#pragma once

#include "CoreMinimal.h"

namespace IWBuild
{
	constexpr int Number = 4;
	inline const TCHAR* Date() { return TEXT("2026-12-05"); }

	/** "Ideal World UE5 - Build 2 (2026-12-05 abc1234)" */
	FString Label();
}
