#include "IWPanels.h"

#include "IWSession.h"

#include "Misc/Paths.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SIWPanels::Construct(const FArguments& InArgs, AIWSession* InSession)
{
	(void)InArgs;
	Session = InSession;
	ChildSlot
	[
		SAssignNew(Host, SOverlay)
	];
	SetVisibility(EVisibility::SelfHitTestInvisible);
	RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
	{
		const AIWSession* Live = Session.Get();
		if (Live && Live->EditSerial != SeenSerial) { Rebuild(); }
		return EActiveTimerReturnType::Continue;
	}));
}

void SIWPanels::Rebuild()
{
	AIWSession* Live = Session.Get();
	if (!Host || !Live) { return; }
	SeenSerial = Live->EditSerial;
	Host->ClearChildren();

	if (Live->Tool == 3 && Live->SelectedUid() != 0 && !Live->bSpawned)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight().Padding(4)[SNew(STextBlock).Text(FText::FromString(Live->SelectedTitle()))];
		auto SizeRow = [Live, Box](const TCHAR* Label, int32 Axis) {
			Box->AddSlot().AutoHeight().Padding(2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).Text(FText::FromString(FString(TEXT("- ")) + Label))
					.OnClicked_Lambda([Live, Axis]() { Live->StepSize(Axis, -1); return FReply::Handled(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).IsFocusable(false).Text(FText::FromString(FString(TEXT("+ ")) + Label))
					.OnClicked_Lambda([Live, Axis]() { Live->StepSize(Axis, 1); return FReply::Handled(); })]
			];
		};
		SizeRow(TEXT("X"), 0);
		SizeRow(TEXT("Y"), 1);
		SizeRow(TEXT("Z"), 2);
		const int32 Settings = Live->SettingCount();
		for (int32 Index = 0; Index < Settings; ++Index)
		{
			const FString Label = Live->SettingLabel(Index);
			const bool bText = Label.StartsWith(TEXT("Key")) || Label.StartsWith(TEXT("Second key")) || Label.StartsWith(TEXT("Name"));
			if (bText)
			{
				Box->AddSlot().AutoHeight().Padding(2)
				[
					SNew(SEditableTextBox)
					.Text(FText::FromString(Label))
					.OnTextCommitted_Lambda([Live, Index](const FText& Typed, ETextCommit::Type)
					{
						FString Value = Typed.ToString();
						const int32 Colon = Value.Find(TEXT(": "));
						if (Colon != INDEX_NONE) { Value = Value.Mid(Colon + 2); }
						Live->SetSettingText(Index, Value);
					})
				];
			}
			else
			{
				Box->AddSlot().AutoHeight().Padding(2)
				[
					SNew(SButton).IsFocusable(false).Text(FText::FromString(Label))
					.OnClicked_Lambda([Live, Index]() { Live->StepSetting(Index, 1); return FReply::Handled(); })
				];
			}
		}
		const int32 Inputs = Live->InputCount();
		for (int32 Index = 0; Index < Inputs; ++Index)
		{
			Box->AddSlot().AutoHeight().Padding(2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(Live->InputLabel(Index)))]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).Text(FText::FromString(TEXT("Link")))
					.OnClicked_Lambda([Live, Index]() { Live->BeginLink(Index); return FReply::Handled(); })]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).Text(FText::FromString(TEXT("Clear")))
					.OnClicked_Lambda([Live, Index]() { Live->ClearLink(Index); return FReply::Handled(); })]
			];
		}
		const int32 Choices = Live->LinkChoiceCount();
		for (int32 Index = 0; Index < Choices; ++Index)
		{
			Box->AddSlot().AutoHeight().Padding(2)
			[
				SNew(SButton).IsFocusable(false).Text(FText::FromString(Live->LinkChoiceLabel(Index)))
				.OnClicked_Lambda([Live, Index]() { Live->ChooseLink(Index); return FReply::Handled(); })
			];
		}
		Host->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(16)
		[
			SNew(SBox).MaxDesiredWidth(360).MaxDesiredHeight(520)
			[
				SNew(SBorder).Padding(8)
				[SNew(SScrollBox) + SScrollBox::Slot()[Box]]
			]
		];
	}

	if (Live->bSavesOpen || Live->bModulesOpen)
	{
		const bool bModules = Live->bModulesOpen;
		TArray<FString> Files;
		if (bModules) { Live->FillModules(Files); }
		else { Live->FillSaves(Files); }
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight().Padding(4)
		[
			SNew(STextBlock).Text(FText::FromString(bModules ? TEXT("Sub-assemblies") : TEXT("Saves")))
		];
		if (bModules)
		{
			TSharedPtr<SEditableTextBox> NameBox;
			Box->AddSlot().AutoHeight().Padding(2)
			[
				SAssignNew(NameBox, SEditableTextBox).Text(FText::FromString(TEXT("wing")))
			];
			Box->AddSlot().AutoHeight().Padding(2)
			[
				SNew(SButton).Text(FText::FromString(TEXT("Save selection")))
				.OnClicked_Lambda([Live, NameBox]()
				{
					Live->SaveModuleNamed(NameBox.IsValid() ? NameBox->GetText().ToString() : TEXT("wing"));
					return FReply::Handled();
				})
			];
		}
		for (const FString& Path : Files)
		{
			Box->AddSlot().AutoHeight().Padding(2)
			[
				SNew(SButton).IsFocusable(false).Text(FText::FromString(FPaths::GetBaseFilename(Path)))
				.OnClicked_Lambda([Live, Path, bModules]()
				{
					if (bModules) { Live->ArmModule(Path); }
					else { Live->LoadFile(Path); }
					return FReply::Handled();
				})
			];
		}
		Box->AddSlot().AutoHeight().Padding(6)
		[
			SNew(SButton).IsFocusable(false).Text(FText::FromString(TEXT("Close")))
			.OnClicked_Lambda([Live, bModules]()
			{
				if (bModules) { Live->ToggleModules(); }
				else { Live->ToggleSaves(); }
				return FReply::Handled();
			})
		];
		Host->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).MinDesiredWidth(280).MaxDesiredHeight(480)
			[
				SNew(SBorder).Padding(8)
				[SNew(SScrollBox) + SScrollBox::Slot()[Box]]
			]
		];
	}
}
