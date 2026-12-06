// Shared look for the menus. Slate units scale with the monitor DPI.
// Panels are rounded and slightly see-through. One cheap blur is used only
// behind a modal window, not on the HUD.

#pragma once

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace IWUi
{
	inline FLinearColor Ink() { return FLinearColor(0.94f, 0.95f, 0.97f, 1.0f); }
	inline FLinearColor Muted() { return FLinearColor(0.66f, 0.70f, 0.76f, 1.0f); }
	inline FLinearColor Green() { return FLinearColor(0.24f, 0.70f, 0.42f, 1.0f); }
	inline FLinearColor Blue() { return FLinearColor(0.30f, 0.52f, 0.90f, 1.0f); }
	inline FLinearColor Yellow() { return FLinearColor(0.93f, 0.74f, 0.28f, 1.0f); }
	inline FLinearColor Red() { return FLinearColor(0.82f, 0.34f, 0.32f, 1.0f); }
	inline FLinearColor Fill() { return FLinearColor(0.16f, 0.17f, 0.21f, 1.0f); }

	inline FLinearColor Lift(FLinearColor C, float By)
	{
		C.R = FMath::Clamp(C.R + By, 0.0f, 1.0f);
		C.G = FMath::Clamp(C.G + By, 0.0f, 1.0f);
		C.B = FMath::Clamp(C.B + By, 0.0f, 1.0f);
		return C;
	}

	inline const FSlateBrush* PanelBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor(0.07f, 0.08f, 0.11f, 0.90f), 16.0f);
		return &Brush;
	}
	inline const FSlateBrush* DimBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor(0.02f, 0.03f, 0.04f, 0.45f), 0.0f);
		return &Brush;
	}
	inline const FSlateBrush* CardBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor(0.12f, 0.13f, 0.16f, 0.96f), 12.0f);
		return &Brush;
	}

	inline FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	inline FButtonStyle BuildStyle(const FLinearColor& Base, float Radius)
	{
		FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
		Style.SetNormal(FSlateRoundedBoxBrush(Base, Radius));
		Style.SetHovered(FSlateRoundedBoxBrush(Lift(Base, 0.07f), Radius));
		Style.SetPressed(FSlateRoundedBoxBrush(Lift(Base, -0.06f), Radius));
		Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(Base.R, Base.G, Base.B, 0.35f), Radius));
		Style.SetNormalPadding(FMargin(12.0f, 7.0f));
		Style.SetPressedPadding(FMargin(12.0f, 8.0f, 12.0f, 6.0f));
		return Style;
	}

	inline const FButtonStyle* Quiet()
	{
		static const FButtonStyle Style = BuildStyle(Fill(), 8.0f);
		return &Style;
	}
	inline const FButtonStyle* Spawn()
	{
		static const FButtonStyle Style = BuildStyle(FLinearColor(0.16f, 0.48f, 0.30f, 1.0f), 8.0f);
		return &Style;
	}
	inline const FButtonStyle* Danger()
	{
		static const FButtonStyle Style = BuildStyle(FLinearColor(0.45f, 0.18f, 0.18f, 1.0f), 8.0f);
		return &Style;
	}

	inline TSharedRef<STextBlock> Label(const FString& Text, int32 Size, bool bBold, const FLinearColor& Color)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Text))
			.Font(Font(Size, bBold))
			.ColorAndOpacity(FSlateColor(Color));
	}
}
