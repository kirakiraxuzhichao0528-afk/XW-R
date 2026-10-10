// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWStarChart.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/BuildingTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/BoostDetector.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Rituals.h"
#include "World/ImprovementTypes.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWStarChart"

FString FXWStarChartData::Signature() const
{
	FString S;
	for (const FXWStarNode& N : Nodes) { S += N.Id.ToString() + N.State + FString::Join(N.Lines, TEXT("/")) + (N.bEnabled ? TEXT("1") : TEXT("0")); }
	return S;
}

namespace
{
	EYieldType StarTreeFuel(EProgressTree Tree)
	{
		return Tree == EProgressTree::Technology ? EYieldType::Science : Tree == EProgressTree::Civic ? EYieldType::Culture : EYieldType::Divinity;
	}

	FString StarUnlockName(const FProgressUnlock& U)
	{
		switch (U.Type)
		{
		case EUnlockType::District:
			for (int32 T = 0; T < (int32)EDistrictType::Num; ++T) { if (U.Id == FName(GetDistrictTypeId((EDistrictType)T))) { return GetDistrictTypeName((EDistrictType)T); } }
			break;
		case EUnlockType::Building:    if (const FBuildingDef* D = XWBuilding::Find(U.Id)) { return D->DisplayName; } break;
		case EUnlockType::Improvement: if (const FImprovementDef* D = XWImprovements::Find(U.Id)) { return D->DisplayName; } break;
		case EUnlockType::Wonder:      if (const FWonderDef* D = XWWonder::Find(U.Id)) { return D->DisplayName; } break;
		case EUnlockType::Project:     if (const FProjectDef* D = XWProject::Find(U.Id)) { return D->DisplayName; } break;
		default: break;
		}
		return FString::Printf(TEXT("%s %s"), GetUnlockTypeName(U.Type), *U.Id.ToString());
	}
}

FString XWStarChart::DescribeUnlocks(const FXWWorld& World, FName NodeId)
{
	const FProgressNode* Node = World.GetTrees().FindNode(NodeId);
	TArray<FString> Names;
	if (Node) { for (const FProgressUnlock& U : Node->Unlocks) { Names.Add(StarUnlockName(U)); } }
	TArray<FString> Rituals;   // 仪式在 Rituals.csv 里反过来指向节点（玩家介入 D-6a）
	for (const FRitualDef& R : XWRituals::GetAll()) { if (R.Unlock == NodeId) { Rituals.Add(R.Name); } }
	if (Rituals.Num() > 0) { Names.Add(TEXT("献祭：") + FString::Join(Rituals, TEXT("、"))); }
	if (Names.Num() == 0) { return TEXT("（没有直接解锁的东西）"); }
	return FString::Join(Names, TEXT("、"));
}

void XWStarChart::Build(const FXWWorld& World, FCivilizationHandle CivHandle, FXWStarChartData& Out)
{
	Out = FXWStarChartData();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	Out.bValid = true;
	const FCivilizationProgress& P = Civ->Progress;
	const FProgressTreeSet& Trees = World.GetTrees();
	const FYields PerTurn = World.ComputeCivilizationYields(CivHandle);
	Out.Header = FString::Printf(TEXT("星位图 · 每回合 科技 %+.0f · 文化 %+.0f · 神性 %+.0f"), PerTurn.Get(EYieldType::Science), PerTurn.Get(EYieldType::Culture), PerTurn.Get(EYieldType::Divinity));

	// 列 = 最长前置链（跨树也算），记忆化
	TMap<FName, int32> Depth;
	TFunction<int32(FName, int32)> DepthOf = [&](FName Id, int32 Guard) -> int32
	{
		if (const int32* D = Depth.Find(Id)) { return *D; }
		const FProgressNode* N = Trees.FindNode(Id);
		int32 Best = 0;
		if (N && Guard < 64) { for (const FName& Pre : N->Prerequisites) { Best = FMath::Max(Best, DepthOf(Pre, Guard + 1) + 1); } }
		Depth.Add(Id, Best);
		return Best;
	};

	for (const FProgressNode& N : Trees.GetAllNodes())
	{
		FXWStarNode& S = Out.Nodes.AddDefaulted_GetRef();
		S.Id = N.Id;
		S.Tree = (int32)N.Tree;
		S.Depth = DepthOf(N.Id, 0);
		Out.MaxDepth = FMath::Max(Out.MaxDepth, S.Depth);
		S.Title = N.DisplayName;
		const bool bQueued = P.ResearchQueue[(int32)N.Tree].Contains(N.Id);
		const float Cost = XWProgress::GetEffectiveCost(N, P, World.ProgressParams, World.GetWorldEra());
		const float Invested = P.GetInvested(N.Id);
		const float Fuel = PerTurn.Get(StarTreeFuel(N.Tree));
		const FString Turns = Fuel > 0.0f ? FString::Printf(TEXT("%d 回合"), FMath::Max(1, FMath::CeilToInt(FMath::Max(0.0f, Cost - Invested) / Fuel))) : FString(TEXT("没有进度"));
		if (P.HasResearched(N.Id)) { S.State = TEXT("研完"); S.Look = 0; S.Button = TEXT("已研完"); }
		else if (P.GetCurrentResearch(N.Tree) == N.Id) { S.State = TEXT("在研"); S.Look = 1; S.Button = TEXT("正在研究"); }
		else
		{
			const EResearchResult R = XWProgress::CanResearch(N.Id, P, Trees);
			if (R == EResearchResult::Ok) { S.State = bQueued ? TEXT("排着") : TEXT("能研"); S.Look = bQueued ? 2 : 3; S.Button = TEXT("研究这个"); S.bEnabled = true; }
			else if (R == EResearchResult::MissingPrerequisite) { S.State = bQueued ? TEXT("排着") : TEXT("锁着"); S.Look = bQueued ? 2 : 4; S.Button = TEXT("排进路线"); S.bEnabled = true; }
			else { S.State = TEXT("锁着"); S.Look = 4; S.Button = TEXT("现在研不了"); }
		}
		if (!P.HasResearched(N.Id)) { S.Lines.Add(FString::Printf(TEXT("造价 %.0f · 已投 %.0f · %s"), Cost, Invested, *Turns)); }
		TArray<FString> Missing;
		for (const FName& Pre : N.Prerequisites)
		{
			if (P.HasResearched(Pre)) { continue; }
			const FProgressNode* PN = Trees.FindNode(Pre);
			Missing.Add(PN ? PN->DisplayName : Pre.ToString());
		}
		if (Missing.Num() > 0 && !P.HasResearched(N.Id)) { S.Lines.Add(TEXT("缺：") + FString::Join(Missing, TEXT("、"))); }
		S.Lines.Add(TEXT("解锁：") + DescribeUnlocks(World, N.Id));
		if (N.Boost.IsSet())
		{
			const FBoostProgress B = XWBoost::Evaluate(N.Boost, CivHandle, World, P, Trees);
			S.Lines.Add(FString::Printf(TEXT("尤里卡：%s %d / %d%s"), GetBoostConditionName(N.Boost.Type), B.Current, B.Required,
				P.HasBoost(N.Id) ? TEXT("（已达成）") : !B.bImplemented ? TEXT("（还判不了）") : TEXT("")));
		}
	}
}

// ---------------------------------------------------------------------------

void SXWStarChart::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnPick = InArgs._OnPick;
	OnClose = InArgs._OnClose;
	TFunction<const FXWStarChartData*()> Get = DataGetter;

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
						.Text_Lambda([Get]() { const FXWStarChartData* D = Get ? Get() : nullptr; return D ? FText::FromString(D->Header) : FText::GetEmpty(); })
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(LOCTEXT("Close", "关闭（Esc）")).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SScrollBox)
					.Orientation(Orient_Horizontal)
					+ SScrollBox::Slot()
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot() [ SAssignNew(Grid, SGridPanel) ]
					]
				]
			]
		]
	];
	Rebuild();
}

void SXWStarChart::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWStarChart::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWStarChart::Rebuild()
{
	if (!Grid.IsValid()) { return; }
	Grid->ClearChildren();
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	static const FLinearColor Looks[5] = { XWColors::PaperDim, XWColors::GoldHi, XWColors::Gold, XWColors::Paper, XWColors::PaperDim };
	for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
	{
		Grid->AddSlot(0, T).Padding(4.0f, 8.0f).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(56.0f)
			[
				SNew(STextBlock).Text(FText::FromString(GetProgressTreeName((EProgressTree)T))).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Gold)
			]
		];
		for (int32 Col = 0; Col <= D->MaxDepth; ++Col)
		{
			TSharedRef<SVerticalBox> Cell = SNew(SVerticalBox);
			bool bAny = false;
			for (const FXWStarNode& N : D->Nodes)
			{
				if (N.Tree != T || N.Depth != Col) { continue; }
				bAny = true;
				const FName Id = N.Id;
				TSharedRef<SVerticalBox> Card = SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *N.Title, *N.State))).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(Looks[FMath::Clamp(N.Look, 0, 4)])
					];
				for (const FString& L : N.Lines)
				{
					Card->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock).Text(FText::FromString(L)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
					];
				}
				Card->AddSlot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
				[
					SNew(SXWButton).Kind(EXWButtonKind::Secondary).FontSize(EXWFontSize::Caption).Text(FText::FromString(N.Button)).IsEnabled(N.bEnabled)
					.OnClicked_Lambda([this, Id]() { OnPick.ExecuteIfBound(Id); })
				];
				Cell->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					SNew(SBox).WidthOverride(220.0f)
					[
						SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(10.0f, 8.0f)) [ Card ]
					]
				];
			}
			if (bAny) { Grid->AddSlot(Col + 1, T).Padding(4.0f, 8.0f).VAlign(VAlign_Top) [ Cell ]; }
		}
	}
}

#undef LOCTEXT_NAMESPACE
