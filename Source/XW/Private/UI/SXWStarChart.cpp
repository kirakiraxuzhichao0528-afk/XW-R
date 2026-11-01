// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWStarChart.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "World/BuildingModifiers.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/Era.h"
#include "World/Modifiers.h"
#include "Progress/ProgressTree.h"
#include "Progress/StarDraw.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/EquipmentTypes.h"
#include "World/ImprovementTypes.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"
#include "World/YogStart.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


FString FXWStarChartData::Signature() const
{
	FString S = Header;
	for (const FXWStarNode& N : Nodes)
	{
		S += N.Id.ToString() + N.State + FString::Join(N.Lines, TEXT("/")) + (N.bEnabled ? TEXT("1") : TEXT("0")) + (N.bOnPath ? TEXT("@") : TEXT(""))
			+ FString::SanitizeFloat(N.Invested) + FString::FromInt(N.BoostCur);
	}
	return S;
}

namespace
{
	EYieldType StarTreeFuel(EProgressTree Tree)
	{
		return Tree == EProgressTree::Technology ? EYieldType::Science : Tree == EProgressTree::Civic ? EYieldType::Culture : EYieldType::Divinity;
	}

	// ---- 没有自带说明的解锁项：UnlockTexts.csv（E-2） ----
	struct FUnlockText { FString Name; FString Text; };
	TMap<FName, FUnlockText>& UnlockTexts() { static TMap<FName, FUnlockText> Table; return Table; }
	bool& UnlockTextsLoaded() { static bool b = false; return b; }

	void LoadUnlockTexts(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id") };   // 名字与说明在文字表 UnlockTexts.<Id>.Name / Text（日语版 T-7c）
		TMap<FName, FUnlockText> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("UnlockTexts.csv"), Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FName Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (Id.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" missing Id")); continue; }
			Out.Add(Id, { XWData::Text(TEXT("UnlockTexts"), Id.ToString(), TEXT("Name"), &OutErrors), XWData::Text(TEXT("UnlockTexts"), Id.ToString(), TEXT("Text")) });
		}
		UnlockTexts() = MoveTemp(Out);
		UnlockTextsLoaded() = true;
	}

	FXWDataTableRegistrar GUnlockTexts(TEXT("UnlockTexts"), [](TArray<FString>& OutErrors) { LoadUnlockTexts(OutErrors); });
	FXWTextRefreshRegistrar GUnlockText([]() { for (TPair<FName, FUnlockText>& E : UnlockTexts()) { E.Value = { XWData::Text(TEXT("UnlockTexts"), E.Key.ToString(), TEXT("Name")), XWData::Text(TEXT("UnlockTexts"), E.Key.ToString(), TEXT("Text")) }; } });   // 切语言时重填（日语版 T-7）

	const FUnlockText* FindUnlockText(FName Id)
	{
		if (!UnlockTextsLoaded())
		{
			TArray<FString> Errors;
			LoadUnlockTexts(Errors);
			XWData::LogErrors(TEXT("UnlockTexts"), Errors);
		}
		return UnlockTexts().Find(Id);
	}

	FXWStarUnlock DescribeUnlock(const FProgressUnlock& U)
	{
		FXWStarUnlock Out;
		Out.Name = FString::Printf(TEXT("%s %s"), GetUnlockTypeName(U.Type), *U.Id.ToString());
		switch (U.Type)
		{
		case EUnlockType::District:
			for (int32 T = 0; T < (int32)EDistrictType::Num; ++T) { if (U.Id == FName(GetDistrictTypeId((EDistrictType)T))) { Out.Name = GetDistrictTypeName((EDistrictType)T); } }
			Out.Text = XWText::Str(TEXT("StarChart.UnlockDistrict"));
			break;
		case EUnlockType::Building:
			if (const FBuildingDef* D = XWBuilding::Find(U.Id)) { Out.Name = D->DisplayName; Out.Text = XWText::Fmt(TEXT("StarChart.UnlockBuilding"), TEXT("Yields"), FText::FromString(XWData::FormatYields(XWBuildingModifiers::GetOwnYields(D->Id)))); }
			break;
		case EUnlockType::Improvement:
			if (const FImprovementDef* D = XWImprovements::Find(U.Id)) { Out.Name = D->DisplayName; Out.Text = XWText::Fmt(TEXT("StarChart.UnlockImprovement"), TEXT("Yields"), FText::FromString(XWData::FormatYields(D->Yields))); }
			break;
		case EUnlockType::Wonder:
			if (const FWonderDef* D = XWWonder::Find(U.Id)) { Out.Name = D->DisplayName; Out.Text = D->PlacementText; }   // 只有主神是这条途径的文明能建
			break;
		case EUnlockType::Project:
			if (const FProjectDef* D = XWProject::Find(U.Id)) { Out.Name = D->DisplayName; Out.Text = XWText::Str(TEXT("StarChart.UnlockProject")); }
			break;
		case EUnlockType::Regime:   // 体制（5b）
			if (const FRegimeDef* D = XWRegime::Find(U.Id))
			{
				Out.Name = D->DisplayName;
				Out.Text = XWText::Fmt(TEXT("StarChart.UnlockRegime"), TEXT("Kind"), FText::FromString(GetRegimeKindName(D->Kind)), TEXT("Summary"), FText::FromString(D->Summary));
			}
			break;
		case EUnlockType::Equipment:
			if (const FEquipmentDef* D = XWEquipment::Find(U.Id)) { Out.Name = D->Name; Out.Text = XWText::Fmt(TEXT("StarChart.UnlockEquipment"), TEXT("Name"), FText::FromString(D->Name)); }
			break;
		case EUnlockType::Policy:   // 国策（L3d-2）
			if (const FPolicyDef* D = XWPolicies::Find(U.Id)) { Out.Name = D->DisplayName; Out.Text = D->Description; }
			break;
		case EUnlockType::SkillGrade:
			Out.Name = XWText::Fmt(TEXT("StarChart.UnlockSkillGradeName"), TEXT("Grade"), FText::FromName(U.Id));
			Out.Text = XWText::Str(TEXT("StarChart.UnlockSkillGrade"));
			break;
		default:
			break;
		}
		if (const FUnlockText* T = FindUnlockText(U.Id))   // 规则或能力、序列等：说明表（E-2）
		{
			Out.Name = T->Name;
			Out.Text = T->Text;
		}
		if (Out.Text.IsEmpty()) { Out.Text = GetUnlockTypeName(U.Type); }
		return Out;
	}

	// ---- 画布上的颜色 ----
	FLinearColor TreeColor(int32 Tree)
	{
		static const FColor C[3] = { FColor(0x1D, 0x9E, 0x75), FColor(0x7F, 0x77, 0xDD), FColor(0xD8, 0x5A, 0x30) };   // 知识 青 · 社会 紫 · 非凡 赭
		return FLinearColor::FromSRGBColor(C[FMath::Clamp(Tree, 0, 2)]);
	}
}

void XWStarChart::GetUnlocks(const FXWWorld& World, FName NodeId, TArray<FXWStarUnlock>& Out)
{
	Out.Reset();
	if (const FProgressNode* Node = World.GetTrees().FindNode(NodeId))
	{
		for (const FProgressUnlock& U : Node->Unlocks)
		{
			if (U.Type == EUnlockType::Tag)   // 解锁标签：列出带这个标签的区域、建筑、改良（L2a）
			{
				TArray<FProgressUnlock> Tagged;
				XWProgress::GetTaggedContent(U.Id, Tagged);
				for (const FProgressUnlock& T : Tagged) { Out.Add(DescribeUnlock(T)); }
				continue;
			}
			Out.Add(DescribeUnlock(U));
		}
		if (Node->Effects.Num() > 0)   // 星的效果（L2a-3）
		{
			Out.Add({ XWText::Str(TEXT("StarChart.EffectsName")), XWModifiers::DescribeEntries(Node->Effects, XWText::Str(TEXT("StarChart.EffectsSep"))) });
		}
	}
}

FString XWStarChart::DescribeUnlocks(const FXWWorld& World, FName NodeId)
{
	TArray<FXWStarUnlock> Unlocks;
	GetUnlocks(World, NodeId, Unlocks);
	if (Unlocks.Num() == 0) { return XWText::Str(TEXT("StarChart.NoUnlocks")); }
	TArray<FString> Names;
	for (const FXWStarUnlock& U : Unlocks) { Names.Add(U.Name); }
	return FString::Join(Names, *XWText::Str(TEXT("Common.ListSep")));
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
	Out.Header = XWText::Fmt(TEXT("StarChart.Header"), TEXT("Science"), XWText::Signed(PerTurn.Get(EYieldType::Science)), TEXT("Culture"), XWText::Signed(PerTurn.Get(EYieldType::Culture)), TEXT("Divinity"), XWText::Signed(PerTurn.Get(EYieldType::Divinity)));
	const FName Root = XWProgress::GetRootNodeId();

	// 圈数 = 最长前置链（跨树也算），记忆化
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
		S.Era = N.Layer <= 0 ? 0 : (N.Layer - 1) / 3;   // 层 1~3 远古、4~6 古典（L2a；星座版的星空在 L2a-6 重画）
		const FProgressConstellation* Constellation = Trees.FindConstellation(N.Constellation);
		S.Constellation = Constellation ? Constellation->DisplayName : FString();
		S.Prereqs = N.Prerequisites;
		Out.MaxDepth = FMath::Max(Out.MaxDepth, S.Depth);
		S.Title = N.DisplayName;
		const bool bOffered = P.Offer[(int32)N.Tree].Contains(N.Id);   // 这一手（L2a-4）
		S.Cost = XWStarDraw::GetCost(World, CivHandle, N);
		S.Invested = P.GetInvested(N.Id);
		const float Fuel = PerTurn.Get(StarTreeFuel(N.Tree));
		S.Turns = Fuel > 0.0f ? XWText::Fmt(TEXT("CityPanel.Turns"), TEXT("Turns"), XWText::Int(FMath::Max(1, FMath::CeilToInt(FMath::Max(0.0f, S.Cost - S.Invested) / Fuel)))) : XWText::Str(TEXT("StarChart.NoProgress"));
		if (P.HasResearched(N.Id)) { S.State = XWText::Str(TEXT("StarChart.StateDone")); S.Look = 0; S.Button = XWText::Str(TEXT("StarChart.ButtonDone")); }
		else if (P.GetCurrentResearch(N.Tree) == N.Id) { S.State = XWText::Str(TEXT("StarChart.StateCurrent")); S.Look = 1; S.Button = XWText::Str(TEXT("StarChart.ButtonCurrent")); S.bOnPath = true; }
		else
		{
			// 只有这一手里的能点（L2a-4）；能研但这一手没抽到的标出来；三选一的献策面板在 L2a-6
			const EResearchResult R = XWProgress::CanResearch(N.Id, P, Trees);
			if (R == EResearchResult::Ok && bOffered) { S.State = XWText::Str(TEXT("StarChart.StateOffered")); S.Look = 2; S.Button = XWText::Str(TEXT("StarChart.ButtonResearch")); S.bEnabled = true; }
			else if (R == EResearchResult::Ok) { S.State = XWText::Str(TEXT("StarChart.StateNotDrawn")); S.Look = 3; S.Button = XWText::Str(TEXT("StarChart.ButtonCannot")); }
			else { S.State = XWText::Str(TEXT("StarChart.StateLocked")); S.Look = 4; S.Button = XWText::Str(TEXT("StarChart.ButtonCannot")); }
			S.bOnPath = bOffered;
		}
		if (!P.HasResearched(N.Id)) { S.Lines.Add(XWText::Fmt(TEXT("StarChart.CostLine"), TEXT("Cost"), XWText::Num(S.Cost), TEXT("Invested"), XWText::Num(S.Invested), TEXT("Turns"), FText::FromString(S.Turns))); }
		for (const FName& Pre : N.Prerequisites)
		{
			if (P.HasResearched(Pre)) { continue; }
			const FProgressNode* PN = Trees.FindNode(Pre);
			S.Missing.Add(PN ? PN->DisplayName : Pre.ToString());
		}
		if (S.Missing.Num() > 0 && !P.HasResearched(N.Id)) { S.Lines.Add(XWText::Fmt(TEXT("StarChart.Missing"), TEXT("Nodes"), FText::FromString(FString::Join(S.Missing, *XWText::Str(TEXT("Common.ListSep")))))); }
		XWStarChart::GetUnlocks(World, N.Id, S.Unlocks);
		S.Lines.Add(XWText::Fmt(TEXT("StarChart.Unlocks"), TEXT("Items"), FText::FromString(DescribeUnlocks(World, N.Id))));
		if (N.Boost.IsSet())   // 灵感：本国第一次发生某件事（L2a-4 故事流）
		{
			S.bBoost = true;
			S.bBoostDone = P.HasBoost(N.Id);
			S.BoostCur = S.bBoostDone ? 1 : 0;
			S.BoostReq = 1;
			S.BoostText = XWText::Fmt(TEXT("StarChart.Boost"), TEXT("Condition"), FText::FromString(N.Boost.Describe()),
				TEXT("State"), FText::FromString(S.bBoostDone ? XWText::Str(TEXT("StarChart.BoostDone")) : FString()));
			S.Lines.Add(S.BoostText);
		}
		if (!P.HasResearched(N.Id))   // 传播（L2a-4）
		{
			const int32 Spread = XWStarDraw::CountSpread(World, CivHandle, N.Id);
			if (Spread > 0) { S.Lines.Add(XWText::Fmt(TEXT("StarChart.SpreadLine"), TEXT("Count"), XWText::Int(Spread))); }
		}
	}

	// ---- 放射状排布（E-2）：根在中心；三棵树各占一个扇区；每个节点挂在同树里圈数最大的前置下面，叶子在扇区里均分角度，父节点取孩子的中间 ----
	TMap<FName, int32> IndexOf;
	for (int32 I = 0; I < Out.Nodes.Num(); ++I) { IndexOf.Add(Out.Nodes[I].Id, I); }
	TMap<FName, TArray<int32>> Children;
	for (int32 I = 0; I < Out.Nodes.Num(); ++I)
	{
		FXWStarNode& N = Out.Nodes[I];
		if (N.Id == Root) { continue; }
		FName Parent = Root;
		int32 Best = -1;
		for (const FName& Pre : N.Prereqs)
		{
			const int32* PreIdx = IndexOf.Find(Pre);
			if (!PreIdx || Pre == Root || Out.Nodes[*PreIdx].Tree != N.Tree) { continue; }
			if (Out.Nodes[*PreIdx].Depth > Best) { Best = Out.Nodes[*PreIdx].Depth; Parent = Pre; }
		}
		N.Parent = Parent;
		Children.FindOrAdd(Parent).Add(I);
	}
	TFunction<int32(int32)> Leaves = [&](int32 I) -> int32
	{
		const TArray<int32>* C = Children.Find(Out.Nodes[I].Id);
		if (!C || C->Num() == 0) { return 1; }
		int32 Sum = 0;
		for (int32 K : *C) { Sum += Leaves(K); }
		return Sum;
	};
	static const float Centers[3] = { -90.0f, 150.0f, 30.0f };   // 知识朝上、社会左下、非凡右下（屏幕坐标 y 向下）
	const float Span = 110.0f;
	TFunction<float(int32, float&, float, float)> Place = [&](int32 I, float& Slot, float Start, float PerLeaf) -> float
	{
		FXWStarNode& N = Out.Nodes[I];
		N.Radius = (float)N.Depth;
		const TArray<int32>* C = Children.Find(N.Id);
		if (!C || C->Num() == 0)
		{
			N.Angle = FMath::DegreesToRadians(Start + (Slot + 0.5f) * PerLeaf);
			Slot += 1.0f;
			return N.Angle;
		}
		float First = 0.0f, Last = 0.0f;
		for (int32 K = 0; K < C->Num(); ++K)
		{
			const float A = Place((*C)[K], Slot, Start, PerLeaf);
			if (K == 0) { First = A; }
			Last = A;
		}
		N.Angle = (First + Last) * 0.5f;
		return N.Angle;
	};
	if (const TArray<int32>* Tops = Children.Find(Root))
	{
		for (int32 T = 0; T < 3; ++T)
		{
			TArray<int32> Mine;
			int32 Total = 0;
			for (int32 K : *Tops) { if (Out.Nodes[K].Tree == T) { Mine.Add(K); Total += Leaves(K); } }
			if (Total == 0) { continue; }
			float Slot = 0.0f;
			const float PerLeaf = Span / Total;
			for (int32 K : Mine) { Place(K, Slot, Centers[T] - Span * 0.5f, PerLeaf); }
		}
	}

	// 时代分界圈：每个时代里最外一圈再往外半圈
	TMap<int32, int32> EraMax;
	for (const FXWStarNode& N : Out.Nodes) { int32& M = EraMax.FindOrAdd(N.Era, 0); M = FMath::Max(M, N.Depth); }
	TArray<int32> Eras;
	EraMax.GetKeys(Eras);
	Eras.Sort();
	int32 Running = 0;
	for (int32 E : Eras)
	{
		Running = FMath::Max(Running, EraMax[E]);
		Out.EraRadii.Add(Running + 0.5f);
		Out.EraNames.Add(GetEraName((EEra)FMath::Clamp(E, 0, (int32)EEra::Num - 1)));
	}
}

// ---------------------------------------------------------------------------
// 画布
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// 星位图：画布 + 详情卡
// ---------------------------------------------------------------------------

