#include "IWPalette.h"

#include "IWConv.h"
#include "IWMaterials.h"
#include "IWParts.h"
#include "IWSession.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

void SIWPalette::Construct(const FArguments& InArgs, AIWSession* InSession)
{
	Session = InSession;

	// The parts a first build actually wants. [ and ] still walk the full list.
	static const char* Hotbar[] = {
		"block", "wedge", "cylinder", "sphere", "slab", "plate", "post",
		"aero_panel", "wheel", "thruster", "seat", "motor", "hinge", "gear",
		"ladder", "curved_wedge", "rounded_wedge", "half_cone", "half_frustum",
		"camera", "reload_gate", "seeker", "gamepad_input", "input_block", "servo",
	};

	TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox);
	for (const char* Id : Hotbar)
	{
		const FString Name = UTF8_TO_TCHAR(IW::Parts::Name(Id).c_str());
		const FString PartId = UTF8_TO_TCHAR(Id);
		Parts->AddSlot()
			.AutoWidth()
			.Padding(2.0f, 0.0f)
			[
				SNew(SButton)
				.IsFocusable(false)
				.OnClicked_Lambda([this, PartId]()
				{
					if (AIWSession* Live = Session.Get()) { Live->SelectPartId(PartId); }
					return FReply::Handled();
				})
				[
					SNew(SBox)
					.MinDesiredWidth(72.0f)
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(Name))
					]
				]
			];
	}

	TSharedRef<SVerticalBox> Materials = SNew(SVerticalBox);
	for (const IW::MaterialInfo& Material : IW::Materials::All())
	{
		const FString Name = UTF8_TO_TCHAR(Material.Name.c_str());
		const FString MaterialId = UTF8_TO_TCHAR(Material.Id.c_str());
		const FLinearColor Swatch = IWConv::ToLinear(Material.DefaultColor);
		Materials->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 1.0f)
			[
				SNew(SButton)
				.IsFocusable(false)
				.OnClicked_Lambda([this, MaterialId]()
				{
					if (AIWSession* Live = Session.Get()) { Live->SelectMaterialId(MaterialId); }
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(Name))
					.ColorAndOpacity(FSlateColor(Swatch))
				]
			];
	}

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(FMargin(12.0f, 80.0f, 0.0f, 80.0f))
		[
			SNew(SBox)
			.WidthOverride(168.0f)
			.MaxDesiredHeight(520.0f)
			[
				SNew(SBorder)
				.Padding(6.0f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						Materials
					]
				]
			]
		]

		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(180.0f, 0.0f, 16.0f, 78.0f))
		[
			SNew(SBorder)
			.Padding(4.0f)
			[
				SNew(SScrollBox)
				.Orientation(Orient_Horizontal)
				+ SScrollBox::Slot()
				[
					Parts
				]
			]
		]
	];
}
