#include "IWPanels.h"

#include "IWConv.h"
#include "IWMaterials.h"
#include "IWSession.h"
#include "IWUiTheme.h"

#include "Misc/Paths.h"

#include "HAL/PlatformProcess.h"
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
	TSharedRef<SWidget> Heading(const FString& Text)
	{
		return IWUi::Label(Text, 16, true, IWUi::Ink());
	}

	TSharedRef<SBorder> Card(TSharedRef<SWidget> Content)
	{
		return SNew(SBorder).BorderImage(IWUi::PanelBrush()).Padding(14)[Content];
	}
}

void SIWPanels::Construct(const FArguments& InArgs, AIWSession* InSession)
{
	(void)InArgs;
	Session = InSession;
	ChildSlot
	[
		SAssignNew(Host, SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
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
	if (Live->bSpawned) { return; }

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const int32 Tool = Live->Tool;
	if (Tool == 2)
	{
		Box->AddSlot().AutoHeight()[Heading(TEXT("Delete"))];
		Box->AddSlot().AutoHeight().Padding(0, 6)[IWUi::Label(TEXT("Click a part to remove it."), 13, false, IWUi::Muted())];
	}
	else if (Tool == 3)
	{
		Box->AddSlot().AutoHeight()[Heading(FString::Printf(TEXT("Config: %s"), *Live->SelectedTitle()))];
		if (Live->SelectedUid() == 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 6)[IWUi::Label(TEXT("Click a part."), 13, false, IWUi::Muted())];
		}
		else
		{
			Box->AddSlot().AutoHeight().Padding(0, 8)[IWUi::Label(TEXT("Size (blocks)"), 12, true, IWUi::Muted())];
			const FLinearColor Axis[] = {IWUi::Red(), IWUi::Green(), IWUi::Blue()};
			const TCHAR* AxisName[] = {TEXT("X"), TEXT("Y"), TEXT("Z")};
			for (int32 AxisIndex = 0; AxisIndex < 3; ++AxisIndex)
			{
				Box->AddSlot().AutoHeight().Padding(0, 2)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
						.OnClicked_Lambda([Live, AxisIndex]() { Live->StepSize(AxisIndex, -1); return FReply::Handled(); })
						[IWUi::Label(FString::Printf(TEXT("%s −"), AxisName[AxisIndex]), 12, true, Axis[AxisIndex])]]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
						.OnClicked_Lambda([Live, AxisIndex]() { Live->StepSize(AxisIndex, 1); return FReply::Handled(); })
						[IWUi::Label(FString::Printf(TEXT("%s +"), AxisName[AxisIndex]), 12, true, Axis[AxisIndex])]]
				];
			}
			Box->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(Live->MaterialLabel, 12, false, IWUi::Ink())];
			Box->AddSlot().AutoHeight().Padding(0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
					.OnClicked_Lambda([Live]() { Live->CopyConfig(); return FReply::Handled(); })
					[IWUi::Label(TEXT("Copy config"), 12, false, IWUi::Ink())]]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
					.OnClicked_Lambda([Live]() { Live->PasteConfig(); return FReply::Handled(); })
					[IWUi::Label(TEXT("Paste config"), 12, false, IWUi::Ink())]]
			];
			Box->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(TEXT("Settings (take effect after Spawn)"), 12, true, IWUi::Muted())];
			for (int32 Index = 0; Index < Live->SettingCount(); ++Index)
			{
				const FString Label = Live->SettingLabel(Index);
				const bool bText = Label.StartsWith(TEXT("Key")) || Label.StartsWith(TEXT("Second key")) || Label.StartsWith(TEXT("Name"));
				if (bText)
				{
					Box->AddSlot().AutoHeight().Padding(0, 2)
					[
						SNew(SEditableTextBox).Text(FText::FromString(Label))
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
					Box->AddSlot().AutoHeight().Padding(0, 2)
					[
						SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet()).Text(FText::FromString(Label))
						.OnClicked_Lambda([Live, Index]() { Live->StepSetting(Index, 1); return FReply::Handled(); })
					];
				}
			}
			Box->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(TEXT("Signals"), 12, true, IWUi::Green())];
			for (int32 Index = 0; Index < Live->InputCount(); ++Index)
			{
				Box->AddSlot().AutoHeight().Padding(0, 2)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)[IWUi::Label(Live->InputLabel(Index), 11, false, IWUi::Ink())]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
						.OnClicked_Lambda([Live, Index]() { Live->BeginLink(Index); return FReply::Handled(); })
						[IWUi::Label(TEXT("Link"), 11, false, IWUi::Ink())]]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
						.OnClicked_Lambda([Live, Index]() { Live->ClearLink(Index); return FReply::Handled(); })
						[IWUi::Label(TEXT("Clear"), 11, false, IWUi::Ink())]]
				];
			}
			for (int32 Index = 0; Index < Live->LinkChoiceCount(); ++Index)
			{
				Box->AddSlot().AutoHeight().Padding(0, 2)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Spawn())
					.OnClicked_Lambda([Live, Index]() { Live->ChooseLink(Index); return FReply::Handled(); })
					[IWUi::Label(Live->LinkChoiceLabel(Index), 12, false, IWUi::Ink())]
				];
			}
			Box->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(
				FString::Printf(TEXT("Build: %d part(s), %.2f kg"), Live->PartCount, Live->MassKg), 12, false, IWUi::Muted())];
		}
	}
	else if (Tool == 4)
	{
		Box->AddSlot().AutoHeight()[Heading(FString::Printf(TEXT("Transform  ·  %d selected"), Live->SelectedCount()))];
		Box->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(TEXT("Step size 1 block"), 12, false, IWUi::Muted())];
		auto Move = [&](const TCHAR* Text, int32 Axis, int32 Sign, const FLinearColor& Color) {
			Box->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
				.OnClicked_Lambda([Live, Axis, Sign]() { Live->MoveSelectionAxis(Axis, Sign); return FReply::Handled(); })
				[IWUi::Label(Text, 12, false, Color)]
			];
		};
		Move(TEXT("Move X−"), 0, -1, IWUi::Red());
		Move(TEXT("Move X+"), 0, 1, IWUi::Red());
		Move(TEXT("Move Y−"), 1, -1, IWUi::Green());
		Move(TEXT("Move Y+"), 1, 1, IWUi::Green());
		Move(TEXT("Move Z−"), 2, -1, IWUi::Blue());
		Move(TEXT("Move Z+"), 2, 1, IWUi::Blue());
		auto Act = [&](const FString& Text, TFunction<void()> Click) {
			Box->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
				.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
				[IWUi::Label(Text, 12, false, IWUi::Ink())]
			];
		};
		Act(TEXT("Turn X"), [Live]() { Live->Turn(0); });
		Act(TEXT("Turn Y"), [Live]() { Live->Turn(1); });
		Act(TEXT("Turn Z"), [Live]() { Live->Turn(2); });
		Act(TEXT("Copy"), [Live]() { Live->CopySelection(); });
		Act(TEXT("Cut"), [Live]() { Live->CutSelection(); });
		Act(TEXT("Paste"), [Live]() { Live->Paste(false); });
		Act(TEXT("Paste in place"), [Live]() { Live->Paste(true); });
		Act(TEXT("Delete"), [Live]() { Live->DeleteSelection(); });
		Act(TEXT("Select all"), [Live]() { Live->SelectAll(); });
		Box->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[IWUi::Label(TEXT("Shift+click adds. Arrows and Page Up/Down move. R T Y turn. Ctrl+C X V copy, cut, paste. Ctrl+Shift+V pastes in place. G grabs."), 11, false, IWUi::Muted())];
	}
	else if (Tool == 5)
	{
		Box->AddSlot().AutoHeight()[Heading(TEXT("Paint"))];
		Box->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(TEXT("Click a part to paint it. Parts that overlap are painted together."), 12, false, IWUi::Muted())];
		TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
		for (const IW::MaterialInfo& Material : IW::Materials::All())
		{
			const FString Id = UTF8_TO_TCHAR(Material.Id.c_str());
			const FString Name = UTF8_TO_TCHAR(Material.Name.c_str());
			const FLinearColor Swatch = IWConv::ToLinear(Material.DefaultColor);
			Grid->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
				.OnClicked_Lambda([Live, Id]() { Live->SelectMaterialId(Id); return FReply::Handled(); })
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
					[
						SNew(SBorder).BorderImage(IWUi::CardBrush()).Padding(0)
						[SNew(SBox).WidthOverride(14).HeightOverride(14)[SNew(SBorder).BorderBackgroundColor(Swatch).Padding(0)[SNew(SBox).WidthOverride(14).HeightOverride(14)]]]
					]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[IWUi::Label(Name, 12, false, IWUi::Ink())]
				]
			];
		}
		Box->AddSlot().AutoHeight().Padding(0, 6)[SNew(SBox).MaxDesiredHeight(360)[SNew(SScrollBox) + SScrollBox::Slot()[Grid]]];
		Box->AddSlot().AutoHeight().Padding(0, 6)[IWUi::Label(TEXT("Alt-click a part to pick its material. The brush colour is that material's colour."), 11, false, IWUi::Muted())];
	}
	else if (Tool == 6)
	{
		Box->AddSlot().AutoHeight()[Heading(TEXT("Scale"))];
		Box->AddSlot().AutoHeight().Padding(0, 6)[IWUi::Label(TEXT("Click a part to select it. Shift+click adds more. Pull one of the six handles. The far side stays put."), 13, false, IWUi::Ink())];
		Box->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(TEXT("Shift snaps to whole blocks. Alt pulls both sides. A group keeps its parts in proportion. Exact sizes are typed in Config. Ctrl+Z undoes."), 12, false, IWUi::Muted())];
	}

	if (Tool >= 2 && Tool <= 6)
	{
		Host->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(16)
		[
			SNew(SBox).WidthOverride(380).MaxDesiredHeight(560)
			[
				Card(SNew(SScrollBox) + SScrollBox::Slot()[Box])
			]
		];
	}

	if (Live->bSavesOpen || Live->bModulesOpen)
	{
		const bool bModules = Live->bModulesOpen;
		TArray<FString> Files;
		if (bModules) { Live->FillModules(Files); }
		else { Live->FillSaves(Files); }
		TSharedRef<SVerticalBox> Window = SNew(SVerticalBox);
		Window->AddSlot().AutoHeight()[Heading(bModules ? TEXT("Sub-assemblies") : TEXT("Saves"))];
		Window->AddSlot().AutoHeight().Padding(0, 4)[IWUi::Label(
			bModules ? TEXT("Click a card, then click the pad. R T Y turn it first. Close with 7.")
				: FPaths::Combine(FPaths::ProjectDir(), TEXT("saves")),
			11, false, IWUi::Muted())];
		TSharedPtr<SEditableTextBox> NameBox;
		Window->AddSlot().AutoHeight().Padding(0, 6)
		[
			SAssignNew(NameBox, SEditableTextBox).Text(FText::FromString(bModules ? TEXT("wing") : TEXT("my-build")))
		];
		Window->AddSlot().AutoHeight().Padding(0, 4)
		[
			SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Spawn())
			.OnClicked_Lambda([Live, NameBox, bModules]()
			{
				const FString Typed = NameBox.IsValid() ? NameBox->GetText().ToString() : TEXT("build");
				if (bModules) { Live->SaveModuleNamed(Typed); }
				else { Live->SaveNamed(Typed); }
				return FReply::Handled();
			})
			[IWUi::Label(bModules ? TEXT("Save selection as sub-assembly") : TEXT("Save"), 13, false, IWUi::Ink())]
		];
		for (const FString& Path : Files)
		{
			Window->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
					.OnClicked_Lambda([Live, Path, bModules]()
					{
						if (bModules) { Live->ArmModule(Path); }
						else { Live->LoadFile(Path); }
						return FReply::Handled();
					})
					[IWUi::Label(FPaths::GetBaseFilename(Path), 12, false, IWUi::Ink())]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Danger())
					.OnClicked_Lambda([Live, Path]() { Live->DeleteSaveFile(Path); return FReply::Handled(); })
					[IWUi::Label(TEXT("×"), 12, true, IWUi::Ink())]
				]
			];
		}
		if (Files.Num() == 0)
		{
			Window->AddSlot().AutoHeight().Padding(0, 6)[IWUi::Label(bModules ? TEXT("No sub-assemblies yet.") : TEXT("No saves yet."), 12, false, IWUi::Muted())];
		}
		Window->AddSlot().AutoHeight().Padding(0, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
				.OnClicked_Lambda([Live]() { ++Live->EditSerial; return FReply::Handled(); })
				[IWUi::Label(TEXT("Refresh"), 12, false, IWUi::Ink())]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
				.OnClicked_Lambda([bModules]() {
					const FString Dir = bModules
						? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Modules"))
						: FPaths::Combine(FPaths::ProjectDir(), TEXT("saves"));
					FPlatformProcess::ExploreFolder(*Dir);
					return FReply::Handled();
				})
				[IWUi::Label(TEXT("Open folder"), 12, false, IWUi::Ink())]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(SButton).IsFocusable(false).ButtonStyle(IWUi::Quiet())
				.OnClicked_Lambda([Live, bModules]() { if (bModules) { Live->ToggleModules(); } else { Live->ToggleSaves(); } return FReply::Handled(); })
				[IWUi::Label(TEXT("Close"), 12, false, IWUi::Ink())]]
		];
		if (!bModules)
		{
			Window->AddSlot().AutoHeight().Padding(0, 6)[IWUi::Label(TEXT("Files in this folder can be copied, shared and edited."), 11, false, IWUi::Muted())];
		}
		Host->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(460).MaxDesiredHeight(520)[Card(SNew(SScrollBox) + SScrollBox::Slot()[Window])]
		];
	}
}
