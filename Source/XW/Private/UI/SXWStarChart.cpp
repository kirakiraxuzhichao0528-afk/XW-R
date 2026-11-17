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
#include "Algo/Find.h"
#include "World/Modifiers.h"
#include "Progress/ProgressTree.h"
#include "Progress/UnlockTexts.h"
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

	// ---- 画布上的颜色 ----
	FLinearColor TreeColor(int32 Tree)
	{
		static const FColor C[3] = { FColor(0x1D, 0x9E, 0x75), FColor(0x7F, 0x77, 0xDD), FColor(0xD8, 0x5A, 0x30) };   // 知识 青 · 社会 紫 · 非凡 赭
		return FLinearColor::FromSRGBColor(C[FMath::Clamp(Tree, 0, 2)]);
	}
}

void XWStarChart::GetUnlocks(const FXWWorld& World, FName NodeId, TArray<FXWStarUnlock>& Out)
{
	// 名字与说明、UnlockTexts.csv 的读表 C3 第 18 步搬进 XWCore（XWProgress::DescribeUnlocks，18-1 甲）；这里只转一下，第 26 步随旧面板删
	Out.Reset();
	TArray<FUnlockLine> Lines;
	XWProgress::DescribeUnlocks(World, NodeId, Lines);
	for (const FUnlockLine& L : Lines) { Out.Add({ L.Name, L.Text }); }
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
		static const FName EraIds[] = { FName(TEXT("Ancient")), FName(TEXT("Classical")), FName(TEXT("Steam")), FName(TEXT("Forbidden")), FName(TEXT("Gods")) };
		S.Era = FMath::Max(0, (int32)(Algo::Find(EraIds, N.Era) ? Algo::Find(EraIds, N.Era) - EraIds : 0));   // 星表的 era（2.0 落地 B6-15；原来按星座的层）
		S.Prereqs = N.Prerequisites;
		Out.MaxDepth = FMath::Max(Out.MaxDepth, S.Depth);
		S.Title = N.DisplayName;
		S.Cost = N.Cost;   // 灵感、传播 2.0 落地 B6-14 删
		S.Invested = P.GetInvested(N.Id);
		const float Fuel = PerTurn.Get(StarTreeFuel(N.Tree));
		S.Turns = Fuel > 0.0f ? XWText::Fmt(TEXT("CityPanel.Turns"), TEXT("Turns"), XWText::Int(FMath::Max(1, FMath::CeilToInt(FMath::Max(0.0f, S.Cost - S.Invested) / Fuel)))) : XWText::Str(TEXT("StarChart.NoProgress"));
		if (P.HasResearched(N.Id)) { S.State = XWText::Str(TEXT("StarChart.StateDone")); S.Look = 0; S.Button = XWText::Str(TEXT("StarChart.ButtonDone")); }
		else if (P.GetCurrentResearch(N.Tree) == N.Id) { S.State = XWText::Str(TEXT("StarChart.StateCurrent")); S.Look = 1; S.Button = XWText::Str(TEXT("StarChart.ButtonCurrent")); S.bOnPath = true; }
		else
		{
			// 能研的都能点（抽牌 2.0 落地 B6-14 删）
			const EResearchResult R = XWProgress::CanResearch(N.Id, P, Trees);
			if (R == EResearchResult::Ok) { S.State = XWText::Str(TEXT("StarChart.StateOffered")); S.Look = 2; S.Button = XWText::Str(TEXT("StarChart.ButtonResearch")); S.bEnabled = true; S.bOnPath = true; }
			else { S.State = XWText::Str(TEXT("StarChart.StateLocked")); S.Look = 4; S.Button = XWText::Str(TEXT("StarChart.ButtonCannot")); }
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
		if (!N.Description.IsEmpty()) { S.Lines.Add(N.Description); }   // 星的说明（内容审核第 8 批）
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

