// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWTopBar.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "UI/SXWOraclePanel.h"
#include "UI/SXWPolicyPanel.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/EraTypes.h"
#include "Progress/ProgressTree.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Core/XWText.h"


namespace
{
	/** 这棵树吃哪种产出（知识 科技 · 社会 文化 · 非凡 神性） */
	EYieldType TopBarTreeFuel(EProgressTree Tree)
	{
		switch (Tree)
		{
		case EProgressTree::Technology: return EYieldType::Science;
		case EProgressTree::Civic:      return EYieldType::Culture;
		default:                        return EYieldType::Divinity;
		}
	}
}

void XWTopBar::Build(const FXWWorld& World, FCivilizationHandle CivHandle, FXWTopBarData& Out)
{
	Out = FXWTopBarData();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	Out.bValid = true;
	Out.TurnEra = XWText::Fmt(TEXT("TopBar.TurnEra"), TEXT("Turn"), XWText::Int(World.GetCurrentTurn()), TEXT("Era"), FText::FromString(GetEraName((EEra)FMath::Clamp(Civ->Progress.Era, 0, 255))));
	const FYields PerTurn = World.ComputeCivilizationYields(CivHandle);
	Out.Treasury = XWText::Fmt(TEXT("TopBar.Treasury"),
		TEXT("Gold"), XWText::Num(Civ->GetTreasury(EYieldType::Gold)), TEXT("GoldPerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Gold)),
		TEXT("Faith"), XWText::Num(Civ->GetTreasury(EYieldType::Faith)), TEXT("FaithPerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Faith)),
		TEXT("Divinity"), XWText::Num(Civ->GetTreasury(EYieldType::Divinity)), TEXT("DivinityPerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Divinity)),
		TEXT("Science"), XWText::Signed(PerTurn.Get(EYieldType::Science)), TEXT("Culture"), XWText::Signed(PerTurn.Get(EYieldType::Culture)));

	// 三棵树：在研什么、还要几回合（剩余造价 ÷ 每回合燃料，向上取整）
	for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
	{
		const EProgressTree Tree = (EProgressTree)T;
		const FName Current = Civ->Progress.GetCurrentResearch(Tree);
		const FProgressNode* Node = Current.IsNone() ? nullptr : World.GetTrees().FindNode(Current);
		if (!Node) { Out.Research[T] = XWText::Fmt(TEXT("TopBar.ResearchNone"), TEXT("Tree"), FText::FromString(GetProgressTreeName(Tree))); continue; }
		const float Cost = XWProgress::GetEffectiveCost(*Node, Civ->Progress, World.ProgressParams, World.GetWorldEra());
		const float Left = FMath::Max(0.0f, Cost - Civ->Progress.GetInvested(Current));
		const float Fuel = PerTurn.Get(TopBarTreeFuel(Tree));
		Out.Research[T] = Fuel > 0.0f
			? XWText::Fmt(TEXT("TopBar.ResearchTurns"), TEXT("Tree"), FText::FromString(GetProgressTreeName(Tree)), TEXT("Node"), FText::FromString(Node->DisplayName), TEXT("Turns"), XWText::Int(FMath::Max(1, FMath::CeilToInt(Left / Fuel))))
			: XWText::Fmt(TEXT("TopBar.ResearchStalled"), TEXT("Tree"), FText::FromString(GetProgressTreeName(Tree)), TEXT("Node"), FText::FromString(Node->DisplayName));
	}

	// 资源：奇珍几种（有存量的种数）、战略资源各存多少
	int32 Luxuries = 0;
	FString Strategic;
	TArray<FName> Ids;
	Civ->ResourceStockpile.GetKeys(Ids);
	Ids.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
	for (const FName& Id : Ids)
	{
		const float Amount = Civ->GetStockpile(Id);
		const FResourceDefinition* Def = XWResources::Find(Id);
		if (!Def || Amount <= 0.0f) { continue; }
		if (Def->Class == EResourceClass::Luxury) { ++Luxuries; }
		else if (Def->Class == EResourceClass::Strategic) { Strategic += FString::Printf(TEXT(" · %s %.0f"), *Def->DisplayName, Amount); }
	}
	Out.Resources = XWText::Fmt(TEXT("TopBar.Luxuries"), TEXT("Count"), XWText::Int(Luxuries)) + Strategic;
	Out.Oracle = XWOraclePanel::TopBarText(World, CivHandle);   // 玩家介入 D-6b
	Out.Policy = XWPolicyPanel::TopBarText(World, CivHandle);   // 玩家介入 E-3b
	Out.Creed = XWPolicyPanel::CreedTopBarText(World, CivHandle);   // 玩家介入 E-3c
}

// ---------------------------------------------------------------------------

void SXWTopBar::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnOpenStarChart = InArgs._OnOpenStarChart;
	OnOpenOracle = InArgs._OnOpenOracle;
	OnOpenPolicy = InArgs._OnOpenPolicy;
	OnOpenCreed = InArgs._OnOpenCreed;
	OnOpenNewspaper = InArgs._OnOpenNewspaper;
	TFunction<const FXWTopBarData*()> Get = DataGetter;
	auto Text = [Get](TFunction<FString(const FXWTopBarData&)> F)
	{
		return TAttribute<FText>::CreateLambda([Get, F]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && D->bValid ? FText::FromString(F(*D)) : FText::GetEmpty(); });
	};
	auto ResearchButton = [this, Text](int32 Tree) -> TSharedRef<SWidget>
	{
		return SNew(SXWButton)
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.Text(Text([Tree](const FXWTopBarData& D) { return D.Research[Tree]; }))
			.OnClicked_Lambda([this, Tree]() { OnOpenStarChart.ExecuteIfBound(Tree); });
	};

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
		.Padding(FMargin(16.0f, 4.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 18.0f, 0.0f)
			[
				SNew(STextBlock).Text(Text([](const FXWTopBarData& D) { return D.TurnEra; })).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(XWColors::GoldHi)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 18.0f, 0.0f)
			[
				SNew(STextBlock).Text(Text([](const FXWTopBarData& D) { return D.Treasury; })).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ ResearchButton(0) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ ResearchButton(1) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ ResearchButton(2) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNew(SBox) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 14.0f, 0.0f)
			[
				SNew(STextBlock).Text(Text([](const FXWTopBarData& D) { return D.Resources; })).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.FontSize(EXWFontSize::Caption)
				.Text(Text([](const FXWTopBarData& D) { return D.Policy; }))
				.OnClicked_Lambda([this]() { OnOpenPolicy.ExecuteIfBound(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.FontSize(EXWFontSize::Caption)
				.Text(Text([](const FXWTopBarData& D) { return D.Creed; }))
				.OnClicked_Lambda([this]() { OnOpenCreed.ExecuteIfBound(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.FontSize(EXWFontSize::Caption)
				.Text(Text([](const FXWTopBarData& D) { return D.Oracle; }))
				.OnClicked_Lambda([this]() { OnOpenOracle.ExecuteIfBound(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.FontSize(EXWFontSize::Caption)
				.Text(XWText::Get(TEXT("TopBar.StarChart")))
				.OnClicked_Lambda([this]() { OnOpenStarChart.ExecuteIfBound((int32)EProgressTree::Num); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.FontSize(EXWFontSize::Caption)
				.Text(XWText::Get(TEXT("Newspaper.TopBar")))
				.OnClicked_Lambda([this]() { OnOpenNewspaper.ExecuteIfBound(); })
			]
		]
	];
}

