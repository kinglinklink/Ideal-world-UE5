// The stamp on the HUD and in the log. Bump Number and Date when a milestone
// build is cut, so a running editor can be told apart from the last one.

#pragma once

#include "CoreMinimal.h"

namespace IWBuild
{
	constexpr int Number = 5;
	/** On-screen stamp. Build 6 in the parity plan stays the aero milestone. */
	inline const TCHAR* Stamp() { return TEXT("5.3.2"); }
	inline const TCHAR* Date() { return TEXT("2026-12-19"); }

	/** "Ideal World UE5 - Build 2 (2026-12-05 abc1234)" */
	FString Label();
}
