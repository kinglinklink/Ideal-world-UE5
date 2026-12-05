// Where a new game puts you. Matches scripts/main.gd: the pad's near corner
// is the origin, the pad runs 64 m toward +Z, and you stand on the apron
// between the hangar door and the pad, looking across the pad.
//
// Godot yaw PI looks along +Z. That direction is Unreal +Y, which is yaw 90.
// Pitch is shallow enough that the centre of the view lands on the pad,
// not on the apron under your feet.

#pragma once

#include "IWConv.h"
#include "IWMath.h"

namespace IWStart
{
	constexpr double FeetX = 32.0;
	constexpr double FeetY = 0.1;
	constexpr double FeetZ = -6.0;
	constexpr float YawDegrees = 90.0f;
	constexpr float PitchDegrees = -10.0f;

	inline FVector FeetCm()
	{
		return IWConv::ToUE(IW::Vec3(FeetX, FeetY, FeetZ));
	}

	inline FRotator Look()
	{
		return FRotator(PitchDegrees, YawDegrees, 0.0f);
	}
}
