// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWTopBar.h"
#include "Progress/StarDraw.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "UI/SXWOraclePanel.h"
#include "UI/SXWPolicyPanel.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/Era.h"
#include "World/Authority.h"
#include "World/Edicts.h"
#include "World/Commands.h"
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
	Out.TurnEra = XWText::Fmt(TEXT("TopBar.TurnEra"), TEXT("Turn"), XWText::Int(World.GetCurrentTurn()), TEXT("Era"), FText::FromString(GetEraName(XWEra::GetEra(World))));
	const FString Reign = XWEdicts::GetReignText(World, CivHandle);   // 年号「某年号 N 年」（第一版落地 L3b-4）
	if (!Reign.IsEmpty()) { Out.TurnEra += TEXT(" · ") + Reign; }
	const FYields PerTurn = World.ComputeCivilizationYields(CivHandle);
	Out.Treasury = XWText::Fmt(TEXT("TopBar.Treasury"),
		TEXT("Gold"), XWText::Num(XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Gold)), TEXT("GoldPerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Gold)),
		TEXT("Faith"), XWText::Num(XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Faith)), TEXT("FaithPerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Faith)),
		TEXT("Divinity"), XWText::Num(XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Divinity)), TEXT("DivinityPerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Divinity)),
		TEXT("Science"), XWText::Signed(PerTurn.Get(EYieldType::Science)), TEXT("Culture"), XWText::Signed(PerTurn.Get(EYieldType::Culture)));
	if (const FPersonHandle King = World.GetRulerOf(CivHandle); King.IsSet())   // 王的内帑：他的个人持有（第一版落地 L4-3）
	{
		Out.Treasury += TEXT(" · ") + XWText::Fmt(TEXT("TopBar.Privy"), TEXT("Gold"), XWText::Num(XWHoldings::Get(World, FHolder::OfPerson(King), EYieldType::Gold)));
	}

	// 三棵树：在研什么、还要几回合（剩余造价 ÷ 每回合燃料，向上取整）
	for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
	{
		const EProgressTree Tree = (EProgressTree)T;
		const FName Current = Civ->Progress.GetCurrentResearch(Tree);
		const FProgressNode* Node = Current.IsNone() ? nullptr : World.GetTrees().FindNode(Current);
		if (!Node) { Out.Research[T] = XWText::Fmt(TEXT("TopBar.ResearchNone"), TEXT("Tree"), FText::FromString(GetProgressTreeName(Tree))); continue; }
		const float Cost = XWStarDraw::GetCost(World, CivHandle, *Node);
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
	Out.Method = XWPolicyPanel::MethodTopBarText(World, CivHandle);   // 玩家介入 E-3c

	// 王的精力与威望（第一版落地 L3a）
	if (const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist()))
	{
		static const TCHAR* TierKeys[] = { nullptr, TEXT("TopBar.StrainTier1"), TEXT("TopBar.StrainTier2"), TEXT("TopBar.StrainTier3") };   // 疲惫、病、累死档
		const int32 Tier = FMath::Clamp(XWAuthority::GetStrainTier(*Hero), 0, 3);
		Out.Energy = XWText::Fmt(TEXT("TopBar.Energy"),
			TEXT("Admin"), XWText::Int(XWAuthority::GetLeft(World, EEnergyKind::Admin)), TEXT("Diplomacy"), XWText::Int(XWAuthority::GetLeft(World, EEnergyKind::Diplomacy)),
			TEXT("Military"), XWText::Int(XWAuthority::GetLeft(World, EEnergyKind::Military)), TEXT("Divine"), XWText::Int(XWAuthority::GetLeft(World, EEnergyKind::Divine)),
			TEXT("Strain"), XWText::Int(FMath::RoundToInt(Hero->Strain)), TEXT("Tier"), FText::FromString(Tier > 0 ? XWText::Str(TierKeys[Tier]) : FString()));
	}
	Out.bAllowOverdraft = World.Authority.bAllowOverdraft;
	const FKingRegard Regard = XWAuthority::GetAverageRegard(World, CivHandle);
	Out.Prestige = XWText::Fmt(TEXT("TopBar.Prestige"), TEXT("Legitimacy"), XWText::Int(FMath::RoundToInt(XWAuthority::GetLegitimacy(World, CivHandle))),
		TEXT("Grace"), XWText::Int(FMath::RoundToInt(Regard.Grace)), TEXT("Dread"), XWText::Int(FMath::RoundToInt(Regard.Dread)), TEXT("Hate"), XWText::Int(FMath::RoundToInt(Regard.Hate)),
		TEXT("Acclaim"), XWText::Int(FMath::FloorToInt(XWAuthority::GetAcclaim(World, CivHandle))));
	FXWCommand Acclaim;
	Acclaim.Verb = ECommandVerb::Acclaim;
	Acclaim.Issuer = World.GetRulerOf(CivHandle);
	Acclaim.Target = Acclaim.Issuer;
	Acclaim.Source = ECommandSource::Player;
	const FCommandResult Check = XWCommand::Check(World, Acclaim);
	Out.bCanAcclaimKing = Check.bOk;
	Out.AcclaimReason = Check.bOk ? FString() : Check.Text;
}

// ---------------------------------------------------------------------------

void SXWTopBar::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnOpenStarChart = InArgs._OnOpenStarChart;
	OnOpenOracle = InArgs._OnOpenOracle;
	OnOpenPolicy = InArgs._OnOpenPolicy;
	OnOpenMethod = InArgs._OnOpenMethod;
	OnToggleOverdraft = InArgs._OnToggleOverdraft;
	OnAcclaimKing = InArgs._OnAcclaimKing;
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
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)   // 王的精力（L3a-1）
			[
				SNew(STextBlock).Text(Text([](const FXWTopBarData& D) { return D.Energy; })).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.FontSize(EXWFontSize::Caption)
				.Text(Text([](const FXWTopBarData& D) { return XWText::Str(D.bAllowOverdraft ? TEXT("TopBar.OverdraftOn") : TEXT("TopBar.OverdraftOff")); }))
				.OnClicked_Lambda([this]() { OnToggleOverdraft.ExecuteIfBound(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)   // 名分、恩威恨、传颂点数（L3a-2、L3a-3）
			[
				SNew(STextBlock).Text(Text([](const FXWTopBarData& D) { return D.Prestige; })).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 18.0f, 0.0f)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.FontSize(EXWFontSize::Caption)
				.Text(XWText::Get(TEXT("TopBar.AcclaimKing")))
				.IsEnabled_Lambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && D->bCanAcclaimKing; })
				.DisabledReason_Lambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return FText::FromString(D ? D->AcclaimReason : FString()); })
				.OnClicked_Lambda([this]() { OnAcclaimKing.ExecuteIfBound(); })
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
				.Text(Text([](const FXWTopBarData& D) { return D.Method; }))
				.OnClicked_Lambda([this]() { OnOpenMethod.ExecuteIfBound(); })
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
		]
	];
}

