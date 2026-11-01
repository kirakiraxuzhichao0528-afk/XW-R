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
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Edicts.h"
#include "World/Memorials.h"
#include "World/Commands.h"
#include "Progress/ProgressTree.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Core/XWText.h"


namespace
{
	/** 精力菱形格最多画几个（上限再高也只画这么多） */
	constexpr int32 MaxEnergyPips = 6;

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

	// --- 分开的读数（R-9） ---
	Out.Turn = World.GetCurrentTurn();
	const FString EraName = GetEraName(XWEra::GetEra(World));
	Out.EraTitle = Reign.IsEmpty() ? EraName : Reign;
	Out.EraSub = XWText::Fmt(TEXT("TopBar.EraSub"), TEXT("Era"), FText::FromString(EraName), TEXT("Turn"), XWText::Int(Out.Turn));
	{
		EEra Next = EEra::Num;
		int32 Have = 0, Need = 0;
		if (XWEra::GetNextProgress(World, Next, Have, Need))
		{
			Out.EraNext = XWText::Fmt(TEXT("TopBar.EraNext"), TEXT("Era"), FText::FromString(GetEraName(Next)),
				TEXT("Left"), XWText::Int(FMath::Max(0, Need - Have)), TEXT("Rank"), FText::FromString(GetSequenceRankName(XWEra::GetEntryRank(Next))),
				TEXT("Have"), XWText::Int(Have), TEXT("Need"), XWText::Int(Need));
		}
		// 信徒占比（L9c 界面统一更新 B8）：本国信徒及以上几人 / 全国几人，全世界同样一行
		int32 MineUp = 0, MineAll = 0, WorldUp = 0, WorldAll = 0;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
		{
			if (P.IsMonster() || !P.Civilization.IsSet()) { return; }
			const bool bUp = P.Rank >= ESequenceRank::Believer;
			++WorldAll; WorldUp += bUp ? 1 : 0;
			if (P.Civilization == CivHandle) { ++MineAll; MineUp += bUp ? 1 : 0; }
		});
		const FString Share = XWText::Fmt(TEXT("TopBar.BelieverShare"), TEXT("Up"), XWText::Int(MineUp), TEXT("All"), XWText::Int(MineAll), TEXT("Pct"), XWText::Int(MineAll > 0 ? FMath::RoundToInt(100.0f * MineUp / MineAll) : 0),
			TEXT("WorldUp"), XWText::Int(WorldUp), TEXT("WorldAll"), XWText::Int(WorldAll), TEXT("WorldPct"), XWText::Int(WorldAll > 0 ? FMath::RoundToInt(100.0f * WorldUp / WorldAll) : 0));
		Out.EraNext = Out.EraNext.IsEmpty() ? Share : Out.EraNext + TEXT("\n") + Share;
	}
	for (int32 K = 0; K < (int32)EEnergyKind::Num; ++K)
	{
		Out.EnergyLeft[K] = XWAuthority::GetLeft(World, (EEnergyKind)K);
		Out.EnergyMax[K] = XWAuthority::GetMax(World, (EEnergyKind)K);
	}
	if (const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist()))
	{
		static const TCHAR* TierKeys[] = { nullptr, TEXT("TopBar.StrainTier1"), TEXT("TopBar.StrainTier2"), TEXT("TopBar.StrainTier3") };
		const int32 Tier = FMath::Clamp(XWAuthority::GetStrainTier(*Hero), 0, 3);
		const int32 Strain = FMath::RoundToInt(Hero->Strain);
		Out.StrainText = Strain > 0 || Tier > 0
			? XWText::Fmt(TEXT("TopBar.Strain"), TEXT("Strain"), XWText::Int(Strain), TEXT("Tier"), FText::FromString(Tier > 0 ? XWText::Str(TierKeys[Tier]) : FString()))
			: FString();
	}
	Out.Legitimacy = XWAuthority::GetLegitimacy(World, CivHandle);
	Out.Grace = FMath::RoundToInt(Regard.Grace);
	Out.Dread = FMath::RoundToInt(Regard.Dread);
	Out.Hate = FMath::RoundToInt(Regard.Hate);
	Out.AcclaimPoints = FMath::FloorToInt(XWAuthority::GetAcclaim(World, CivHandle));
	Out.Gold = XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Gold);
	Out.GoldPerTurn = PerTurn.Get(EYieldType::Gold);
	Out.Faith = XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Faith);
	Out.FaithPerTurn = PerTurn.Get(EYieldType::Faith);
	Out.Divinity = XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Divinity);
	Out.DivinityPerTurn = PerTurn.Get(EYieldType::Divinity);
	if (const FPersonHandle King = World.GetRulerOf(CivHandle); King.IsSet())
	{
		Out.bHasPrivy = true;
		Out.Privy = XWHoldings::Get(World, FHolder::OfPerson(King), EYieldType::Gold);
	}
	Out.SubLine = XWText::Fmt(TEXT("TopBar.SciCul"), TEXT("Science"), XWText::Signed(PerTurn.Get(EYieldType::Science)), TEXT("Culture"), XWText::Signed(PerTurn.Get(EYieldType::Culture)))
		+ TEXT(" · ") + Out.Resources;
	TArray<const FMemorial*> Pending;
	XWMemorials::GetPending(World, CivHandle, Pending);
	Out.MemorialsPending = Pending.Num();
	for (const FMemorial* M : Pending) { if (M && M->bUrgent) { ++Out.MemorialsUrgent; } }
}

// ---------------------------------------------------------------------------

void SXWTopBar::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnOpenStarChart = InArgs._OnOpenStarChart;
	OnToggleOverdraft = InArgs._OnToggleOverdraft;
	OnAcclaimKing = InArgs._OnAcclaimKing;
	TFunction<const FXWTopBarData*()> Get = DataGetter;
	auto Text = [Get](TFunction<FString(const FXWTopBarData&)> F)
	{
		return TAttribute<FText>::CreateLambda([Get, F]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && D->bValid ? FText::FromString(F(*D)) : FText::GetEmpty(); });
	};
	auto Label = [](const TAttribute<FText>& T, EXWFontSize Size, bool bBold, const FLinearColor& C) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock).Text(T).Font(FXWStyle::Font(Size, bBold)).ColorAndOpacity(C);
	};
	auto Sep = []() -> TSharedRef<SWidget>   // 段与段之间的竖线（原型 border-right 1px bone-faint）
	{
		return SNew(SBox).WidthOverride(1.0f)[ SNew(SImage).Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite)).ColorAndOpacity(XWColors::PaperFaint) ];
	};

	// --- 精力：四类各一组「内政 2/3」+ 菱形格（亮 = 还剩，原型 .pip） ------------------------
	TSharedRef<SHorizontalBox> Energy = SNew(SHorizontalBox);
	for (int32 K = 0; K < (int32)EEnergyKind::Num; ++K)
	{
		TSharedRef<SHorizontalBox> Pips = SNew(SHorizontalBox);
		for (int32 P = 0; P < MaxEnergyPips; ++P)
		{
			Pips->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 3.0f, 0.0f)
			[
				SNew(SBox).WidthOverride(12.0f).HeightOverride(12.0f)
				.Visibility_Lambda([Get, K, P]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && P < FMath::Max(D->EnergyMax[K], D->EnergyLeft[K]) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					SNew(SXWShape)
					.Shape(EXWShape::Diamond)
					.Fill_Lambda([Get, K, P]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && P < D->EnergyLeft[K] ? XWColors::Cinnabar : FLinearColor::Transparent; })
					.Outline_Lambda([Get, K, P]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && P < D->EnergyLeft[K] ? XWColors::Cinnabar : FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0x73)); })
				]
			];
		}
		const FText KindName = XWText::Get(*FString::Printf(TEXT("Enum.EEnergyKind.%s"), GetEnergyKindId((EEnergyKind)K)));
		Energy->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 12.0f, 0.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				Label(Text([K, KindName](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.EnergyKind"), TEXT("Kind"), KindName, TEXT("Left"), XWText::Int(D.EnergyLeft[K]), TEXT("Max"), XWText::Int(D.EnergyMax[K])); }),
					EXWFontSize::Caption, false, XWColors::Paper)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(1.0f, 4.0f, 0.0f, 0.0f) [ Pips ]
		];
	}

	// --- 国库读数：「金币 248 +9」（每回合正数用薄荷绿，原型 .delta） ------------------------
	auto Treasury = [Text, Label](TFunction<FString(const FXWTopBarData&)> Value, TFunction<float(const FXWTopBarData&)> PerTurn, const FLinearColor& Accent) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 0.0f, 0.0f) [ SNew(SBox).WidthOverride(3.0f).HeightOverride(14.0f)[ SNew(SImage).Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite)).ColorAndOpacity(Accent) ] ];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.0f, 0.0f, 0.0f, 0.0f) [ Label(Text(Value), EXWFontSize::Body, false, XWColors::Paper) ];
		if (PerTurn)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(5.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(Text([PerTurn](const FXWTopBarData& D) { return XWText::Signed(PerTurn(D)).ToString(); }))
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::Mint)
			];
		}
		return Row;
	};

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SXWPanel)
			.Padding(FMargin(0.0f))
			.bCorners(false)
			[
				SNew(SBox)
				.HeightOverride(66.0f)
				[
					SNew(SHorizontalBox)
					// 回合块：猩红斜切 + 斜纹，大号回合数（原型 .turn）
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(96.0f)
						[
							SNew(SXWShape)
							.Shape(EXWShape::SlantRight)
							.Fill(XWColors::Cinnabar)
							.bStripes(true)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().FillHeight(1.0f) [ SNew(SBox) ]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 0.0f, 12.0f, 0.0f)
								[
									Label(Text([](const FXWTopBarData& D) { return FString::Printf(TEXT("%02d"), D.Turn); }), EXWFontSize::Display, true, FLinearColor::White)
								]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 0.0f, 12.0f, 0.0f)
								[
									Label(XWText::Get(TEXT("TopBar.TurnEn")), EXWFontSize::Caption, false, XWColors::RoseFaint)
								]
								+ SVerticalBox::Slot().FillHeight(1.0f) [ SNew(SBox) ]
							]
						]
					]
					// 时代 · 年号（原型 .era）
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.0f, 0.0f, 18.0f, 0.0f)
					[
						SNew(SVerticalBox)
						.ToolTipText_Lambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D ? FText::FromString(D->EraNext) : FText::GetEmpty(); })
						+ SVerticalBox::Slot().AutoHeight() [ Label(Text([](const FXWTopBarData& D) { return D.EraTitle; }), EXWFontSize::Title, true, XWColors::Paper) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ Label(Text([](const FXWTopBarData& D) { return D.EraSub; }), EXWFontSize::Caption, false, XWColors::PaperDim) ]
					]
					+ SHorizontalBox::Slot().AutoWidth() [ Sep() ]
					// 精力 + 透支 + 劳累（L3a-1）
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight() [ Label(XWText::Get(TEXT("TopBar.EnergyLabel")), EXWFontSize::Caption, false, XWColors::PaperDim) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ Label(Text([](const FXWTopBarData& D) { return D.StrainText; }), EXWFontSize::Caption, false, XWColors::Rose) ]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.0f, 0.0f, 0.0f, 0.0f) [ Energy ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(SXWButton)
						.Kind(EXWButtonKind::Secondary)
						.FontSize(EXWFontSize::Caption)
						.Text(Text([](const FXWTopBarData& D) { return XWText::Str(D.bAllowOverdraft ? TEXT("TopBar.OverdraftOn") : TEXT("TopBar.OverdraftOff")); }))
						.OnClicked_Lambda([this]() { OnToggleOverdraft.ExecuteIfBound(); })
					]
					+ SHorizontalBox::Slot().AutoWidth() [ Sep() ]
					// 名分条 + 恩 / 威 / 恨 + 传颂（L3a-2、L3a-3）
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.0f, 0.0f, 12.0f, 0.0f)
					[
						SNew(SBox).WidthOverride(132.0f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f) [ Label(XWText::Get(TEXT("TopBar.LegitLabel")), EXWFontSize::Caption, false, XWColors::Paper) ]
								+ SHorizontalBox::Slot().AutoWidth() [ Label(Text([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.LegitValue"), TEXT("Value"), XWText::Int(FMath::RoundToInt(D.Legitimacy))); }), EXWFontSize::Caption, true, XWColors::Gold) ]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f, 0.0f, 0.0f)
							[
								SNew(SBox).HeightOverride(4.0f)
								[
									SNew(SOverlay)
									+ SOverlay::Slot() [ SNew(SImage).Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite)).ColorAndOpacity(XWColors::PaperFaint) ]
									+ SOverlay::Slot()
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D ? FMath::Clamp(D->Legitimacy / 100.0f, 0.001f, 1.0f) : 0.001f; }))
										[ SNew(SImage).Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite)).ColorAndOpacity(XWColors::Gold) ]
										+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D ? FMath::Clamp(1.0f - D->Legitimacy / 100.0f, 0.001f, 1.0f) : 1.0f; }))
										[ SNew(SBox) ]
									]
								]
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 10.0f, 0.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f) [ Label(Text([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.Grace"), TEXT("N"), XWText::Int(D.Grace)); }), EXWFontSize::Caption, false, XWColors::Paper) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f) [ Label(Text([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.Dread"), TEXT("N"), XWText::Int(D.Dread)); }), EXWFontSize::Caption, false, XWColors::Paper) ]
							+ SHorizontalBox::Slot().AutoWidth() [ Label(Text([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.Hate"), TEXT("N"), XWText::Int(D.Hate)); }), EXWFontSize::Caption, false, XWColors::Rose) ]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f, 0.0f, 0.0f)
						[
							Label(Text([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.AcclaimPoints"), TEXT("N"), XWText::Int(D.AcclaimPoints)); }), EXWFontSize::Caption, false, XWColors::PaperDim)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(SXWButton)
						.Kind(EXWButtonKind::Secondary)
						.FontSize(EXWFontSize::Caption)
						.Text(XWText::Get(TEXT("TopBar.AcclaimKing")))
						.IsEnabled_Lambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && D->bCanAcclaimKing; })
						.DisabledReason_Lambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return FText::FromString(D ? D->AcclaimReason : FString()); })
						.OnClicked_Lambda([this]() { OnAcclaimKing.ExecuteIfBound(); })
					]
					+ SHorizontalBox::Slot().AutoWidth() [ Sep() ]
					// 三棵树在研什么（点了开星位图那棵树）：竖着三行
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight() [ ResearchLine(0) ]
						+ SVerticalBox::Slot().AutoHeight() [ ResearchLine(1) ]
						+ SVerticalBox::Slot().AutoHeight() [ ResearchLine(2) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNew(SBox) ]
					// 国库（原型 .res）：金币、信仰、神性带每回合，内帑；下面一行科技文化、奇珍、战略资源
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 18.0f, 0.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 14.0f, 0.0f)
							[ Treasury([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.Gold"), TEXT("N"), XWText::Num(D.Gold)); }, [](const FXWTopBarData& D) { return D.GoldPerTurn; }, XWColors::Gold) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 14.0f, 0.0f)
							[ Treasury([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.Faith"), TEXT("N"), XWText::Num(D.Faith)); }, [](const FXWTopBarData& D) { return D.FaithPerTurn; }, XWColors::Paper) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 14.0f, 0.0f)
							[ Treasury([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.Divinity"), TEXT("N"), XWText::Num(D.Divinity)); }, [](const FXWTopBarData& D) { return D.DivinityPerTurn; }, XWColors::Violet) ]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox)
								.Visibility_Lambda([Get]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && D->bHasPrivy ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
								[ Treasury([](const FXWTopBarData& D) { return XWText::Fmt(TEXT("TopBar.PrivyShort"), TEXT("N"), XWText::Num(D.Privy)); }, nullptr, XWColors::Pink) ]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.0f, 4.0f, 0.0f, 0.0f)
						[
							Label(Text([](const FXWTopBarData& D) { return D.SubLine; }), EXWFontSize::Caption, false, XWColors::PaperDim)
						]
					]
				]
			]
		]
		// 下沿一道金线（原型 border-bottom 1px rgba(233,185,73,.35)）
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(1.0f)[ SNew(SImage).Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite)).ColorAndOpacity(XWColors::GoldDim) ]
		]
	];
}

TSharedRef<SWidget> SXWTopBar::ResearchLine(int32 Tree)
{
	// 一行一棵树，点了开星位图那棵；悬停铺一层骨白（按钮的内边距放不下三行，所以不用 SXWButton）
	TFunction<const FXWTopBarData*()> Get = DataGetter;
	return SNew(SXWShapeButton)
		.Fill(FLinearColor::Transparent)
		.FillHover(FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0x1A)))
		.Padding(FMargin(6.0f, 1.0f))
		.OnClicked_Lambda([this, Tree]() { OnOpenStarChart.ExecuteIfBound(Tree); })
		[
			SNew(STextBlock)
			.Text_Lambda([Get, Tree]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && D->bValid ? FText::FromString(D->Research[Tree]) : FText::GetEmpty(); })
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::Paper)
		];
}
