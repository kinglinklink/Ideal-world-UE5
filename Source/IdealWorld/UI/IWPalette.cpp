#include "IWPalette.h"

#include "IWMaterials.h"
#include "IWParts.h"
#include "IWSession.h"
#include "IWUiTheme.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* ShortCategory(const FString& Name)
	{
		if (Name == TEXT("Structural")) { return TEXT("Struct."); }
		if (Name == TEXT("Advanced")) { return TEXT("Adv."); }
		if (Name == TEXT("Mechanical")) { return TEXT("Mech"); }
		if (Name == TEXT("Fluid and Engine")) { return TEXT("Fluids"); }
		return *Name;
	}
}

void SIWPalette::Construct(const FArguments& InArgs, AIWSession* InSession)
{
	(void)InArgs;
	Session = InSession;
	if (IW::Parts::Categories().size() > 0)
	{
		Category = UTF8_TO_TCHAR(IW::Parts::Categories()[0].c_str());
	}

	TSharedRef<SVerticalBox> Tabs = SNew(SVerticalBox);
	for (const std::string& Name : IW::Parts::Categories())
	{
		const FString Full = UTF8_TO_TCHAR(Name.c_str());
		Tabs->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
			.OnClicked_Lambda([this, Full]()
			{
				Category = Full;
				Search.Reset();
				if (AIWSession* Live = Session.Get()) { Live->ForceTool(1); }
				Refill();
				return FReply::Handled();
			})
			[IWUi::Label(ShortCategory(Full), 12, false, IWUi::Ink())]
		];
	}

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(16, 0, 0, 88)
		[
			SNew(SBox).Visibility_Lambda([this]()
			{
				const AIWSession* Live = Session.Get();
				return Live && Live->Tool == 1 ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(SBorder).BorderImage(IWUi::PanelBrush()).Padding(8)[Tabs]
			]
		]

		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(148, 80, 0, 80)
		[
			SNew(SBox).WidthOverride(240).MaxDesiredHeight(520).Visibility_Lambda([this]()
			{
				const AIWSession* Live = Session.Get();
				return Live && Live->Tool == 1 ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(SBorder).BorderImage(IWUi::PanelBrush()).Padding(10)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[IWUi::Label(TEXT("Parts"), 14, true, IWUi::Ink())]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
					[
						SNew(SEditableTextBox).HintText(FText::FromString(TEXT("Search parts")))
						.OnTextChanged_Lambda([this](const FText& Typed) { Search = Typed.ToString(); Refill(); })
					]
					+ SVerticalBox::Slot().FillHeight(1).Padding(0, 6)
					[
						SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(PartList, SVerticalBox)]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[
						SNew(STextBlock).Font(IWUi::Font(11)).ColorAndOpacity(FSlateColor(IWUi::Muted()))
						.Text_Lambda([this]()
						{
							const AIWSession* Live = Session.Get();
							if (!Live) { return FText::FromString(TEXT("Brush")); }
							FString Name = Live->MaterialLabel;
							const int32 Cut = Name.Find(TEXT("   "));
							if (Cut != INDEX_NONE) { Name = Name.Left(Cut); }
							return FText::FromString(FString::Printf(TEXT("Brush: %s"), *Name));
						})
					]
				]
			]
		]

		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(160, 0, 16, 16)
		[
			SNew(SBorder).BorderImage(IWUi::PanelBrush()).Padding(8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Spawn())
					.OnClicked_Lambda([this]() { if (AIWSession* Live = Session.Get()) { Live->ToggleSpawn(); } return FReply::Handled(); })
					[IWUi::Label(TEXT("Spawn"), 13, true, IWUi::Ink())]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ToolButton(TEXT("1 Place"), 1)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ToolButton(TEXT("2 Delete"), 2)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ToolButton(TEXT("3 Config"), 3)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ToolButton(TEXT("4 Transform"), 4)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ToolButton(TEXT("5 Paint"), 5)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ToolButton(TEXT("6 Scale"), 6)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
					.OnClicked_Lambda([this]() { if (AIWSession* Live = Session.Get()) { Live->Undo(); } return FReply::Handled(); })
					[IWUi::Label(TEXT("Undo"), 12, false, IWUi::Ink())]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
					.OnClicked_Lambda([this]() { if (AIWSession* Live = Session.Get()) { Live->Redo(); } return FReply::Handled(); })
					[IWUi::Label(TEXT("Redo"), 12, false, IWUi::Ink())]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
					.OnClicked_Lambda([this]() { if (AIWSession* Live = Session.Get()) { Live->ToggleModules(); } return FReply::Handled(); })
					[IWUi::Label(TEXT("Sub-assemblies (7)"), 12, false, IWUi::Ink())]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
					.OnClicked_Lambda([this]() { if (AIWSession* Live = Session.Get()) { Live->ToggleSaves(); } return FReply::Handled(); })
					[IWUi::Label(TEXT("Saves"), 12, false, IWUi::Ink())]
				]
			]
		]
	];
	Refill();
}

TSharedRef<SWidget> SIWPalette::ToolButton(const FString& Text, int32 Tool)
{
	return SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
		.OnClicked_Lambda([this, Tool]()
		{
			if (AIWSession* Live = Session.Get()) { Live->SetTool(Tool); }
			return FReply::Handled();
		})
		[IWUi::Label(Text, 12, false, IWUi::Ink())];
}

void SIWPalette::Refill()
{
	if (!PartList.IsValid()) { return; }
	PartList->ClearChildren();
	for (const IW::PartType& Part : IW::Parts::All())
	{
		const FString Name = UTF8_TO_TCHAR(Part.Name.c_str());
		const FString Cat = UTF8_TO_TCHAR(Part.Category.c_str());
		if (!Search.IsEmpty())
		{
			if (!Name.Contains(Search)) { continue; }
		}
		else if (Cat != Category)
		{
			continue;
		}
		const FString Id = UTF8_TO_TCHAR(Part.Id.c_str());
		PartList->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
			.OnClicked_Lambda([this, Id]()
			{
				if (AIWSession* Live = Session.Get()) { Live->SelectPartId(Id); Live->ForceTool(1); }
				return FReply::Handled();
			})
			[IWUi::Label(Name, 12, false, IWUi::Ink())]
		];
	}
}
