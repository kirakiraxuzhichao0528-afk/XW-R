// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWOraclePanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/AppeasementTypes.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/ResourceTypes.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"
#include "World/Family.h"


FString FXWOraclePanelData::Signature() const
{
	FString S = Header + Notice + FString::Join(OracleLines, TEXT("/")) + FString::Join(RunLines, TEXT("/"));
	for (const FXWOracleVictim& V : Victims)
	{
		S += V.Title + FString::Join(V.HostNames, TEXT(",")) + FString::FromInt(V.HostIndex);
		for (const FXWOracleOption& O : V.Options) { S += O.Label + O.Detail + O.Why + (O.bEnabled ? TEXT("1") : TEXT("0")) + (O.bOracle ? TEXT("@") : TEXT("")); }
	}
	for (const FXWOracleLuxury& L : Luxuries) { S += L.Id.ToString() + FString::FromInt(L.Count) + (L.bChecked ? TEXT("+") : TEXT("-")) + (L.bEnabled ? TEXT("1") : TEXT("0")); }
	return S;
}

namespace
{
	FString ItemNameOf(const FXWWorld& World, FItemHandle H)
	{
		const FItemInstance* It = World.Items.Find(H);
		if (!It) { return TEXT("?"); }
		const FItemDef* Def = XWItems::FindDef(It->DefId);
		const FString Name = Def ? Def->DisplayName : It->DefId.ToString();
		if (Def && Def->Category == XWItems::GetAppeasementCategory()) { return XWText::Fmt(TEXT("OraclePanel.ItemTier"), TEXT("Name"), FText::FromString(Name), TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)It->Tier))); }
		return Name;
	}

	const FName ChooseAction(TEXT("Choose"));
	const FName OfferAction(TEXT("Offer"));
}

// 第一版落地 L5b 起：面板只是最小改动（左栏手上的神谕、右栏「摆着的三条」与「能献上的」两种行，各一个按钮）；
// 三选一与神谕面板的样子以后照界面卡重做（神谕卡「呈现需求」），这里不再加东西

FString XWOraclePanel::TopBarText(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleSeat* S = XWOracles::FindCivSeat(World, Civ);
	if (S && S->Choices.Num() > 0) { return XWText::Str(TEXT("OraclePanel.TopChoices")); }
	if (!S || !S->Main.IsSet()) { return XWText::Str(TEXT("OraclePanel.TopOracle")); }
	const FOracleTemplate* Def = XWOracles::Find(S->Main.First.Template);
	return XWText::Fmt(TEXT("OraclePanel.TopOracleCard"), TEXT("Card"), FText::FromString(Def ? Def->Name : FString()), TEXT("Turns"), XWText::Int(FMath::Max(0, S->Main.Deadline - World.GetCurrentTurn() + 1)));
}

FXWCommand XWOraclePanel::MakeCommand(const FXWWorld& World, const FXWOracleVictim& Victim, const FXWOracleOption& Option, const TArray<FName>& Luxuries)
{
	FXWCommand C;
	C.Source = ECommandSource::Player;
	C.Issuer = World.GetProtagonist();
	if (Option.Ritual == ChooseAction)
	{
		C.Verb = ECommandVerb::ChooseOracle;
		C.Slot = Option.Slot;
		return C;
	}
	C.Verb = ECommandVerb::Sacrifice;
	C.Target = Victim.Target;
	C.Item = Victim.Item;
	return C;
}

void XWOraclePanel::Build(const FXWWorld& World, FCivilizationHandle CivHandle, const FXWOracleSelection& Sel, FXWOraclePanelData& Out)
{
	Out = FXWOraclePanelData();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	Out.bValid = true;
	const FYields PerTurn = World.ComputeCivilizationYields(CivHandle);
	Out.Header = XWText::Fmt(TEXT("OraclePanel.Header"), TEXT("Divinity"), XWText::Num(XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Divinity)), TEXT("PerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Divinity)));
	Out.TopBarText = TopBarText(World, CivHandle);

	// --- 左栏：手上的神谕 ---
	const FOracleSeat* S = XWOracles::FindCivSeat(World, CivHandle);
	if (S && S->Main.IsSet()) { Out.OracleLines.Add(XWText::Fmt(TEXT("Oracle.HandMain"), TEXT("Text"), FText::FromString(XWOracles::DescribeTask(World, *S, S->Main)))); }
	if (S && S->Side.IsSet()) { Out.OracleLines.Add(XWText::Fmt(TEXT("Oracle.HandSide"), TEXT("Text"), FText::FromString(XWOracles::DescribeTask(World, *S, S->Side)))); }
	if (Out.OracleLines.Num() == 0) { Out.OracleLines.Add(XWText::Fmt(TEXT("OraclePanel.NoOracle"), TEXT("Turn"), XWText::Int(S ? S->NextMain : 0))); }
	Out.OracleLines.Add(XWText::Fmt(TEXT("OraclePanel.Defiance"), TEXT("Count"), XWText::Int(S ? S->Defiance : 0)));

	// --- 右栏 ①：摆着的三条（领受） ---
	for (int32 I = 0; S && I < S->Choices.Num(); ++I)
	{
		FXWOracleVictim V;
		V.Key = FString::Printf(TEXT("C%d"), I);
		V.Title = XWOracles::DescribeTask(World, *S, S->Choices[I]);
		FXWOracleOption O;
		O.Ritual = ChooseAction;
		O.Slot = I;
		O.Label = XWText::Str(TEXT("OraclePanel.Choose"));
		O.bEnabled = true;
		V.Options.Add(O);
		Out.Victims.Add(MoveTemp(V));
	}

	// --- 右栏 ②：能献上的（倒下的敌人与怪物、首都库里的东西；城里的本国人在城的面板里献） ---
	TArray<FXWCommand> Candidates;
	XWOracles::GatherOfferCandidates(World, CivHandle, Candidates);
	for (const FXWCommand& C : Candidates)
	{
		FXWOracleVictim V;
		V.Target = C.Target;
		V.Item = C.Item;
		V.Key = C.Item.IsSet() ? FString::Printf(TEXT("I%d.%d"), C.Item.Index, C.Item.Generation) : FString::Printf(TEXT("P%d.%d"), C.Target.Index, C.Target.Generation);
		V.Title = C.Item.IsSet() ? ItemNameOf(World, C.Item) : (World.GetEntities().FindPerson(C.Target) ? World.GetEntities().FindPerson(C.Target)->Name : FString(TEXT("?")));
		FXWOracleOption O;
		O.Ritual = OfferAction;
		O.Label = XWText::Str(TEXT("OraclePanel.Offer"));
		O.bEnabled = true;
		V.Options.Add(O);
		Out.Victims.Add(MoveTemp(V));
	}
	if (Out.Victims.Num() == 0) { Out.Notice = XWText::Str(TEXT("OraclePanel.NoVictim")); }
}

void SXWOraclePanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnClose = InArgs._OnClose;
	OnHost = InArgs._OnHost;
	OnLuxury = InArgs._OnLuxury;
	OnIssue = InArgs._OnIssue;
	TFunction<const FXWOraclePanelData*()> Get = DataGetter;
	auto Column = [](const FText& Title, TSharedPtr<SVerticalBox>& Box, float Width) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(Width)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(STextBlock).Text(Title).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Gold)
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Box, SVerticalBox) ]
			]
		];
	};

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(20.0f, 14.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([Get]() { const FXWOraclePanelData* D = Get ? Get() : nullptr; return D ? FText::FromString(D->Header) : FText::GetEmpty(); })
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("OraclePanel.Close"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 16.0f, 0.0f) [ Column(XWText::Get(TEXT("OraclePanel.Oracle")), OracleBox, 300.0f) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 16.0f, 0.0f) [ Column(XWText::Get(TEXT("OraclePanel.Runs")), RunBox, 280.0f) ]
					+ SHorizontalBox::Slot().AutoWidth() [ Column(XWText::Get(TEXT("OraclePanel.Victims")), VictimBox, 520.0f) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f) [ SAssignNew(LuxuryBox, SVerticalBox) ]
			]
		]
	];
	Rebuild();
}

void SXWOraclePanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWOraclePanelData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWOraclePanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWOraclePanel::Rebuild()
{
	if (!OracleBox.IsValid() || !RunBox.IsValid() || !VictimBox.IsValid() || !LuxuryBox.IsValid()) { return; }
	LuxuryBox->ClearChildren();
	OracleBox->ClearChildren();
	RunBox->ClearChildren();
	VictimBox->ClearChildren();
	const FXWOraclePanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	auto Line = [](TSharedPtr<SVerticalBox>& Box, const FString& Text, const FLinearColor& Color, bool bBold = false)
	{
		Box->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(EXWFontSize::Caption, bBold)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	for (int32 I = 0; I < D->OracleLines.Num(); ++I) { Line(OracleBox, D->OracleLines[I], I == 0 ? XWColors::GoldHi : XWColors::Paper, I == 0); }
	for (const FString& L : D->RunLines) { Line(RunBox, L, XWColors::Paper); }
	if (!D->Notice.IsEmpty()) { Line(VictimBox, D->Notice, XWColors::PaperDim); }
	for (int32 VI = 0; VI < D->Victims.Num(); ++VI)
	{
		const FXWOracleVictim& V = D->Victims[VI];
		TSharedRef<SWrapBox> HostRow = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 2.0f));
		HostRow->AddSlot().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(V.HostNames.Num() > 0 ? XWText::Str(TEXT("OraclePanel.HostLabel")) : XWText::Str(TEXT("OraclePanel.HostNone")))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
		];
		for (int32 HI = 0; HI < V.HostNames.Num(); ++HI)   // 玩家选主持者（D-6c）：一人一个按钮，选中的高亮
		{
			const FString Key = V.Key;
			HostRow->AddSlot()
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(FText::FromString(V.HostNames[HI])).bSelected(HI == V.HostIndex)
				.OnClicked_Lambda([this, Key, HI]() { OnHost.ExecuteIfBound(Key, HI); })
			];
		}
		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::FromString(V.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f) [ HostRow ];
		for (int32 OI = 0; OI < V.Options.Num(); ++OI)
		{
			const FXWOracleOption& O = V.Options[OI];
			const FString Text = O.Label + TEXT(" · ") + O.Detail + (O.bOracle ? TEXT(" · ") + XWText::Str(TEXT("OraclePanel.MatchesOracle")) : FString());
			Card->AddSlot().AutoHeight().Padding(0.0f, 3.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
			[
				SNew(SXWButton).Kind(EXWButtonKind::Secondary).FontSize(EXWFontSize::Caption).Text(FText::FromString(Text)).IsEnabled(O.bEnabled)
				.DisabledReason(FText::FromString(O.Why))
				.OnClicked_Lambda([this, VI, OI]() { OnIssue.ExecuteIfBound(VI, OI); })
			];
			if (!O.Why.IsEmpty())
			{
				Card->AddSlot().AutoHeight().Padding(8.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock).Text(FText::FromString(O.Why)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
				];
			}
		}
		VictimBox->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(10.0f, 8.0f)) [ Card ]
		];
	}

	// 奇珍（D-6c）：勾了的随下一次献祭一起献上
	if (D->Luxuries.Num() > 0)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.0f, 4.0f));
		Row->AddSlot().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(XWText::Get(TEXT("OraclePanel.LuxHint"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
		];
		for (const FXWOracleLuxury& L : D->Luxuries)
		{
			const FName Id = L.Id;
			Row->AddSlot()
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption)
				.Text(FText::FromString((L.bChecked ? XWText::Str(TEXT("OraclePanel.CheckedPrefix")) + TEXT(" · ") : FString()) + FString::Printf(TEXT("%s ×%d"), *L.Name, L.Count)))
				.bSelected(L.bChecked).IsEnabled(L.bEnabled)
				.OnClicked_Lambda([this, Id]() { OnLuxury.ExecuteIfBound(Id); })
			];
		}
		LuxuryBox->AddSlot().AutoHeight() [ Row ];
	}
}

