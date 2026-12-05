// The one place grid space becomes Unreal's space.
//
// The core is Godot's convention: metres, Y up, right-handed, a part's
// forward is -Z. Unreal is centimetres, Z up, left-handed, forward +X.
// Swapping Y and Z flips the handedness, which is what we want, and one
// metre is 100 centimetres. Positions and directions both go through here
// so a rotation baked into mesh vertices matches a direction converted for
// a constraint.

#pragma once

#include "CoreMinimal.h"
#include "IWMath.h"

namespace IWConv
{
	inline FVector ToUE(const IW::Vec3& Metres)
	{
		return FVector(Metres.X * 100.0, Metres.Z * 100.0, Metres.Y * 100.0);
	}

	inline FVector ToUEDir(const IW::Vec3& Direction)
	{
		return FVector(Direction.X, Direction.Z, Direction.Y);
	}

	inline IW::Vec3 FromUE(const FVector& Centimetres)
	{
		return IW::Vec3(Centimetres.X / 100.0, Centimetres.Z / 100.0, Centimetres.Y / 100.0);
	}

	inline IW::Vec3 FromUEDir(const FVector& Direction)
	{
		return IW::Vec3(Direction.X, Direction.Z, Direction.Y);
	}

	/** Core colours are the sRGB values a person picked. */
	inline FLinearColor ToLinear(const IW::Color& C)
	{
		const FColor Srgb(
			(uint8)FMath::Clamp(FMath::RoundToInt(C.R * 255.0f), 0, 255),
			(uint8)FMath::Clamp(FMath::RoundToInt(C.G * 255.0f), 0, 255),
			(uint8)FMath::Clamp(FMath::RoundToInt(C.B * 255.0f), 0, 255),
			(uint8)FMath::Clamp(FMath::RoundToInt(C.A * 255.0f), 0, 255));
		return FLinearColor::FromSRGBColor(Srgb);
	}
}
