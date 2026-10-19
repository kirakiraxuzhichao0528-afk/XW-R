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
#include "Progress/BoostDetector.h"
#include "Progress/CivilizationProgress.h"
#include "World/Era.h"
#include "Progress/PolicyContent.h"
#include "Progress/PolicyTypes.h"
#include "Progress/ProgressTree.h"
#include "World/Decrees.h"
#include "World/EquipmentTypes.h"
#include "World/ImprovementTypes.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "World/Rituals.h"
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
			if (const FWonderDef* D = XWWonder::Find(U.Id)) { Out.Name = D->DisplayName; Out.Text = XWText::Fmt(TEXT("StarChart.UnlockWonder"), TEXT("Yields"), FText::FromString(XWData::FormatYields(D->Yields)), TEXT("Placement"), FText::FromString(D->PlacementText.IsEmpty() ? FString() : XWText::Str(TEXT("StarChart.Semicolon")) + D->PlacementText)); }
			break;
		case EUnlockType::Project:
			if (const FProjectDef* D = XWProject::Find(U.Id)) { Out.Name = D->DisplayName; Out.Text = XWText::Str(TEXT("StarChart.UnlockProject")); }
			break;
		case EUnlockType::Government:
			if (const FGovernmentDef* D = XWPolicy::FindGovernment(U.Id))
			{
				Out.Name = D->DisplayName;
				TArray<FString> Slots;
				for (int32 S = 0; S < (int32)EPolicySlotType::Num; ++S) { if (D->SlotCounts[S] > 0) { Slots.Add(FString::Printf(TEXT("%s %d"), GetPolicySlotTypeName((EPolicySlotType)S), D->SlotCounts[S])); } }
				Out.Text = XWText::Fmt(TEXT("StarChart.UnlockGovernment"), TEXT("Slots"), FText::FromString(FString::Join(Slots, TEXT(" · "))));
			}
			break;
		case EUnlockType::PolicyCard:
			if (const FPolicyCardDef* D = XWPolicy::FindCard(U.Id)) { Out.Name = D->DisplayName; Out.Text = XWText::Fmt(TEXT("StarChart.UnlockPolicy"), TEXT("Effect"), FText::FromString(D->Effect)); }
			break;
		case EUnlockType::DivineDecree:   // 神令（E-3a）
			if (const FDecreeDef* D = XWDecrees::Find(U.Id)) { Out.Name = XWText::Fmt(TEXT("StarChart.DecreeName"), TEXT("Name"), FText::FromString(D->Name)); Out.Text = XWText::Fmt(TEXT("StarChart.UnlockDecree"), TEXT("Category"), FText::FromString(GetPolicySlotTypeName(D->Category)), TEXT("By"), FText::FromString(GetDecreeScaleName(D->ScaleBy)), TEXT("Text"), FText::FromString(D->Text)); }
			break;
		case EUnlockType::Equipment:
			if (const FEquipmentDef* D = XWEquipment::Find(U.Id)) { Out.Name = D->Name; Out.Text = XWText::Fmt(TEXT("StarChart.UnlockEquipment"), TEXT("Name"), FText::FromString(D->Name)); }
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
	const bool bPlayer = XWYogStart::FindYogCivilization(World).IsSet();
	if (const FProgressNode* Node = World.GetTrees().FindNode(NodeId))
	{
		for (const FProgressUnlock& U : Node->Unlocks)
		{
			if (U.Type == EUnlockType::PolicyCard && bPlayer) { continue; }   // 犹格文明用神令，AI 的政令对玩家不列（E-3b）
			FXWStarUnlock Item = DescribeUnlock(U);
			if (U.Type == EUnlockType::Government && bPlayer)   // 对玩家写对应的神权政体（E-3b）
			{
				for (const FGovernmentDef& G : XWPolicy::GetGovernments())
				{
					if (G.bTheocracy && G.Counterpart == U.Id)
					{
						Item.Name = G.DisplayName;
						TArray<FString> Slots;
						for (int32 T = 0; T < (int32)EPolicySlotType::Num; ++T) { if (G.SlotCounts[T] > 0) { Slots.Add(FString::Printf(TEXT("%s %d"), GetPolicySlotTypeName((EPolicySlotType)T), G.SlotCounts[T])); } }
						Item.Text = XWText::Fmt(TEXT("StarChart.UnlockTheocracy"), TEXT("Slots"), FText::FromString(FString::Join(Slots, TEXT(" · "))), TEXT("Legacy"), FText::FromString(G.Legacy));
					}
				}
			}
			Out.Add(Item);
		}
	}
	for (const FRitualDef& R : XWRituals::GetAll())   // 仪式在 Rituals.csv 里反过来指向节点（D-6a）
	{
		if (R.Unlock != NodeId) { continue; }
		TArray<FString> Victims;
		for (ERitualVictim V : R.Victims) { Victims.Add(GetRitualVictimName(V)); }
		Out.Add({ XWText::Fmt(TEXT("StarChart.RitualName"), TEXT("Name"), FText::FromString(R.Name)), XWText::Fmt(TEXT("StarChart.UnlockRitual"), TEXT("Victims"), FText::FromString(FString::Join(Victims, *XWText::Str(TEXT("Common.ListSep")))), TEXT("Reward"), FText::FromString(GetRitualRewardName(R.Reward))) });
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
		S.Era = N.Era;
		S.Prereqs = N.Prerequisites;
		Out.MaxDepth = FMath::Max(Out.MaxDepth, S.Depth);
		S.Title = N.DisplayName;
		const bool bQueued = P.ResearchQueue[(int32)N.Tree].Contains(N.Id);
		S.Cost = XWProgress::GetEffectiveCost(N, P, World.ProgressParams, (int32)XWEra::GetEra(World));
		S.Invested = P.GetInvested(N.Id);
		const float Fuel = PerTurn.Get(StarTreeFuel(N.Tree));
		S.Turns = Fuel > 0.0f ? XWText::Fmt(TEXT("CityPanel.Turns"), TEXT("Turns"), XWText::Int(FMath::Max(1, FMath::CeilToInt(FMath::Max(0.0f, S.Cost - S.Invested) / Fuel)))) : XWText::Str(TEXT("StarChart.NoProgress"));
		if (P.HasResearched(N.Id)) { S.State = XWText::Str(TEXT("StarChart.StateDone")); S.Look = 0; S.Button = XWText::Str(TEXT("StarChart.ButtonDone")); }
		else if (P.GetCurrentResearch(N.Tree) == N.Id) { S.State = XWText::Str(TEXT("StarChart.StateCurrent")); S.Look = 1; S.Button = XWText::Str(TEXT("StarChart.ButtonCurrent")); S.bOnPath = true; }
		else
		{
			const EResearchResult R = XWProgress::CanResearch(N.Id, P, Trees);
			if (R == EResearchResult::Ok) { S.State = bQueued ? XWText::Str(TEXT("StarChart.StateQueued")) : XWText::Str(TEXT("StarChart.StateAvailable")); S.Look = bQueued ? 2 : 3; S.Button = XWText::Str(TEXT("StarChart.ButtonResearch")); S.bEnabled = true; }
			else if (R == EResearchResult::MissingPrerequisite) { S.State = bQueued ? XWText::Str(TEXT("StarChart.StateQueued")) : XWText::Str(TEXT("StarChart.StateLocked")); S.Look = bQueued ? 2 : 4; S.Button = XWText::Str(TEXT("StarChart.ButtonRoute")); S.bEnabled = true; }
			else { S.State = XWText::Str(TEXT("StarChart.StateLocked")); S.Look = 4; S.Button = XWText::Str(TEXT("StarChart.ButtonCannot")); }
			S.bOnPath = bQueued;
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
		if (N.Boost.IsSet())
		{
			const FBoostProgress B = XWBoost::Evaluate(N.Boost, CivHandle, World, P, Trees);
			S.bBoost = true;
			S.BoostCur = B.Current;
			S.BoostReq = B.Required;
			S.bBoostDone = P.HasBoost(N.Id);
			S.BoostText = XWText::Fmt(TEXT("StarChart.Boost"), TEXT("Condition"), FText::FromString(GetBoostConditionName(N.Boost.Type)), TEXT("Current"), XWText::Int(B.Current), TEXT("Required"), XWText::Int(B.Required),
				TEXT("State"), FText::FromString(S.bBoostDone ? XWText::Str(TEXT("StarChart.BoostDone")) : !B.bImplemented ? XWText::Str(TEXT("StarChart.BoostUnknown")) : FString()));
			S.Lines.Add(S.BoostText);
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

void SXWStarCanvas::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	SelectedGetter = InArgs._SelectedGetter;
	OnSelect = InArgs._OnSelect;
	SetClipping(EWidgetClipping::ClipToBounds);
}

FVector2D SXWStarCanvas::NodePos(const FXWStarNode& N, const FVector2D& Size) const
{
	return Size * 0.5f + Pan + FVector2D(FMath::Cos(N.Angle), FMath::Sin(N.Angle)) * N.Radius * RingPixels();
}

FName SXWStarCanvas::HitTest(const FVector2D& Local, const FVector2D& Size) const
{
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	if (!D) { return NAME_None; }
	FName Best;
	float BestD = 14.0f;
	for (const FXWStarNode& N : D->Nodes)
	{
		const float Dist = FVector2D::Distance(NodePos(N, Size), Local);
		if (Dist < BestD) { BestD = Dist; Best = N.Id; }
	}
	return Best;
}

void SXWStarCanvas::FocusOn(FName Id)
{
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	const FXWStarNode* N = D ? D->Find(Id) : nullptr;
	if (!N) { return; }
	Pan = -FVector2D(FMath::Cos(N->Angle), FMath::Sin(N->Angle)) * N->Radius * RingPixels() * 0.6f;   // 不完全居中：根也留在画面里
}

int32 SXWStarCanvas::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	if (!D || !D->bValid) { return LayerId; }
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f + Pan;
	const FName Sel = SelectedGetter ? SelectedGetter() : NAME_None;
	const FPaintGeometry Paint = AllottedGeometry.ToPaintGeometry();
	auto Circle = [&](const FVector2D& C, float R, const FLinearColor& Color, float Thick, int32 Layer, float From = 0.0f, float Fraction = 1.0f)
	{
		TArray<FVector2D> Pts;
		const int32 Seg = FMath::Max(8, FMath::CeilToInt(48 * Fraction));
		for (int32 I = 0; I <= Seg; ++I)
		{
			const float A = From + 2.0f * PI * Fraction * I / Seg;
			Pts.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, Paint, Pts, ESlateDrawEffect::None, Color, true, Thick);
	};
	static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 8.0f);
	auto Fill = [&](const FVector2D& C, float R, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(2.0f * R, 2.0f * R), FSlateLayoutTransform(FVector2f(C - FVector2D(R, R)))), &Dot, ESlateDrawEffect::None, Color);
	};
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Small = FXWStyle::Font(EXWFontSize::Caption);
	const FSlateFontInfo Bold = FXWStyle::Font(EXWFontSize::Caption, true);
	auto Text = [&](const FString& S, const FVector2D& At, const FSlateFontInfo& Font, const FLinearColor& Color, int32 Layer, bool bCenter)
	{
		const FVector2D TS = Measure->Measure(S, Font);
		const FVector2D Pos = bCenter ? At - FVector2D(TS.X * 0.5f, 0.0f) : At;
		FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(TS), FSlateLayoutTransform(FVector2f(Pos))), S, Font, ESlateDrawEffect::None, Color);
	};

	// ① 时代分界圈
	for (int32 E = 0; E < D->EraRadii.Num(); ++E)
	{
		const float R = D->EraRadii[E] * RingPixels();
		Circle(Center, R, FLinearColor(0.85f, 0.80f, 0.70f, 0.18f), 1.0f, LayerId);
		Text(D->EraNames[E], Center + FVector2D(0.0f, -R - 18.0f), Small, XWColors::PaperDim, LayerId + 1, true);
	}

	// ② 连线：同树主前置直线，其余前置画弯的淡线；路线上的高亮
	TMap<FName, const FXWStarNode*> ById;
	for (const FXWStarNode& N : D->Nodes) { ById.Add(N.Id, &N); }
	for (const FXWStarNode& N : D->Nodes)
	{
		const FVector2D To = NodePos(N, Size);
		for (const FName& Pre : N.Prereqs)
		{
			const FXWStarNode* const* PN = ById.Find(Pre);
			if (!PN) { continue; }
			const FVector2D From = NodePos(**PN, Size);
			const bool bHot = N.bOnPath && ((*PN)->bOnPath || (*PN)->Look == 0);
			const bool bMain = Pre == N.Parent;
			const FLinearColor Color = bHot ? XWColors::GoldHi : FLinearColor(0.85f, 0.80f, 0.70f, bMain ? 0.40f : 0.22f);
			TArray<FVector2D> Pts;
			if (bMain) { Pts = { From, To }; }
			else   // 跨树或次要前置：往中心弯一点的二次曲线
			{
				const FVector2D Mid = (From + To) * 0.5f;
				const FVector2D Ctrl = Mid + (Center - Mid) * 0.35f;
				for (int32 I = 0; I <= 16; ++I)
				{
					const float T = I / 16.0f;
					Pts.Add((1 - T) * (1 - T) * From + 2 * (1 - T) * T * Ctrl + T * T * To);
				}
			}
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, Paint, Pts, ESlateDrawEffect::None, Color, true, bHot ? 2.0f : 1.0f);
		}
	}

	// ③ 星点、尤里卡小环、名字
	const float R = FMath::Clamp(7.0f * Zoom, 5.0f, 10.0f);
	const bool bNames = Zoom >= 0.75f;
	for (const FXWStarNode& N : D->Nodes)
	{
		const FVector2D P = NodePos(N, Size);
		const bool bRoot = N.Id == XWProgress::GetRootNodeId();
		FLinearColor C = bRoot ? XWColors::GoldHi : TreeColor(N.Tree);
		if (N.Look == 0 || bRoot) { Fill(P, R, C, LayerId + 2); }                                     // 研完：实心
		else if (N.Look == 1) { Fill(P, R * 0.55f, C, LayerId + 2); Circle(P, R, XWColors::GoldHi, 3.0f, LayerId + 2); }   // 在研：粗金圈
		else if (N.Look == 2) { Circle(P, R, XWColors::Gold, 1.6f, LayerId + 2); }                    // 排着：金圈
		else { C.A = N.Look == 3 ? 1.0f : 0.45f; Circle(P, R, C, 1.4f, LayerId + 2); }               // 能研 / 锁着（暗）
		if (N.bBoost && N.BoostReq > 0)   // 尤里卡：进度小环
		{
			const float Frac = N.bBoostDone ? 1.0f : FMath::Clamp((float)N.BoostCur / N.BoostReq, 0.0f, 1.0f);
			if (Frac > 0.0f) { Circle(P, R + 4.0f, XWColors::GoldHi, 1.6f, LayerId + 2, -PI * 0.5f, Frac); }
			else { Circle(P, R + 4.0f, FLinearColor(0.9f, 0.76f, 0.48f, 0.25f), 1.0f, LayerId + 2); }
		}
		if (N.Id == Sel) { Circle(P, R + 8.0f, FLinearColor::White, 1.2f, LayerId + 2); }
		if (bNames || bRoot || N.Id == Sel || N.Id == Hover)
		{
			Text(N.Title, P + FVector2D(0.0f, R + 6.0f), N.Look == 4 ? Small : Bold, N.Look == 4 ? XWColors::PaperDim : XWColors::Paper, LayerId + 3, true);
		}
	}

	// ④ 悬停小卡
	if (const FXWStarNode* const* HN = Hover.IsNone() ? nullptr : ById.Find(Hover))
	{
		const FXWStarNode& N = **HN;
		TArray<FString> Lines = { FString::Printf(TEXT("%s · %s"), *N.Title, *N.State) };
		if (N.Look != 0) { Lines.Add(XWText::Fmt(TEXT("StarChart.Progress"), TEXT("Invested"), XWText::Num(N.Invested), TEXT("Cost"), XWText::Num(N.Cost), TEXT("Turns"), FText::FromString(N.Turns))); }
		if (N.bBoost) { Lines.Add(N.BoostText); }
		if (N.Missing.Num() > 0 && N.Look != 0) { Lines.Add(XWText::Fmt(TEXT("StarChart.Missing"), TEXT("Nodes"), FText::FromString(FString::Join(N.Missing, *XWText::Str(TEXT("Common.ListSep")))))); }
		float W = 0.0f;
		for (const FString& L : Lines) { W = FMath::Max(W, (float)Measure->Measure(L, Small).X); }
		const FVector2D Box(W + 20.0f, Lines.Num() * 18.0f + 14.0f);
		FVector2D At = MouseLocal + FVector2D(16.0f, 16.0f);
		At.X = FMath::Min(At.X, Size.X - Box.X - 4.0f);
		At.Y = FMath::Min(At.Y, Size.Y - Box.Y - 4.0f);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(FVector2f(Box), FSlateLayoutTransform(FVector2f(At))), FXWStyle::Get().GetBrush(FXWStyle::BrushPanel), ESlateDrawEffect::None, FLinearColor::White);
		for (int32 I = 0; I < Lines.Num(); ++I) { Text(Lines[I], At + FVector2D(10.0f, 7.0f + I * 18.0f), I == 0 ? Bold : Small, I == 0 ? XWColors::GoldHi : XWColors::Paper, LayerId + 5, false); }
	}
	return LayerId + 6;
}

FReply SXWStarCanvas::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bPressed = true;
	bDragged = false;
	PressAt = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SXWStarCanvas::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bPressed) { return FReply::Unhandled(); }
	bPressed = false;
	if (!bDragged && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const FName Id = HitTest(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()), MyGeometry.GetLocalSize());
		if (!Id.IsNone()) { OnSelect.ExecuteIfBound(Id); }
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SXWStarCanvas::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	MouseLocal = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	if (bPressed && HasMouseCapture())
	{
		if (FVector2D::Distance(MouseLocal, PressAt) > 4.0f) { bDragged = true; }
		if (bDragged) { Pan += MouseEvent.GetCursorDelta() / FMath::Max(0.01f, MyGeometry.Scale); }
		return FReply::Handled();
	}
	Hover = HitTest(MouseLocal, MyGeometry.GetLocalSize());
	return FReply::Unhandled();
}

FReply SXWStarCanvas::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	const FVector2D Size = MyGeometry.GetLocalSize();
	const float Old = RingPixels();
	Zoom = FMath::Clamp(Zoom * (1.0f + 0.12f * MouseEvent.GetWheelDelta()), 0.4f, 2.5f);
	const FVector2D World = (Local - Size * 0.5f - Pan) / Old;   // 缩放时光标下那一点不动
	Pan = Local - Size * 0.5f - World * RingPixels();
	return FReply::Handled();
}

// ---------------------------------------------------------------------------
// 星位图：画布 + 详情卡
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
		+ SOverlay::Slot().Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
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
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(STextBlock).Text(XWText::Get(TEXT("StarChart.Hint"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("StarChart.Close"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)
					[
						SAssignNew(Canvas, SXWStarCanvas)
						.DataGetter(DataGetter)
						.SelectedGetter([this]() { return Selected; })
						.OnSelect_Lambda([this](FName Id) { Select(Id); })
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(16.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SBox).WidthOverride(340.0f)
						[
							SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Detail, SVerticalBox) ]
						]
					]
				]
			]
		]
	];

	// 默认选中、镜头对准：指定那棵树的在研节点，没有就任意一棵在研的，再没有就根
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	FName Pick = XWProgress::GetRootNodeId();
	if (D)
	{
		const FXWStarNode* Cur = D->Nodes.FindByPredicate([&InArgs](const FXWStarNode& N) { return N.Look == 1 && N.Tree == InArgs._FocusTree; });
		if (!Cur) { Cur = D->Nodes.FindByPredicate([](const FXWStarNode& N) { return N.Look == 1; }); }
		if (Cur) { Pick = Cur->Id; }
	}
	Selected = Pick;
	Canvas->FocusOn(Pick);
	RebuildDetail();
}

void SXWStarChart::Select(FName Id)
{
	Selected = Id;
	RebuildDetail();
}

void SXWStarChart::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	if (D && (D->Signature() != BuiltSignature || Selected != BuiltSelected)) { RebuildDetail(); }
}

FReply SXWStarChart::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWStarChart::RebuildDetail()
{
	if (!Detail.IsValid()) { return; }
	Detail->ClearChildren();
	const FXWStarChartData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	BuiltSelected = Selected;
	const FXWStarNode* N = D ? D->Find(Selected) : nullptr;
	if (!N) { return; }
	static const FLinearColor Looks[5] = { XWColors::PaperDim, XWColors::GoldHi, XWColors::Gold, XWColors::Paper, XWColors::PaperDim };
	auto Line = [this](const FString& S, const FLinearColor& Color)
	{
		Detail->AddSlot().AutoHeight().Padding(0.0f, 3.0f)
		[
			SNew(STextBlock).Text(FText::FromString(S)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	Detail->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *N->Title, *N->State))).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(Looks[FMath::Clamp(N->Look, 0, 4)])
	];
	Line(FString::Printf(TEXT("%s · %s"), GetProgressTreeName((EProgressTree)N->Tree), GetEraName((EEra)FMath::Clamp(N->Era, 0, (int32)EEra::Num - 1))), XWColors::PaperDim);
	if (N->Look != 0)
	{
		const float Frac = N->Cost > 0.0f ? FMath::Clamp(N->Invested / N->Cost, 0.0f, 1.0f) : 0.0f;
		Detail->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 2.0f)
		[
			SNew(SBox).HeightOverride(8.0f) [ SNew(SProgressBar).Percent(Frac).FillColorAndOpacity(XWColors::GoldHi) ]
		];
		Line(XWText::Fmt(TEXT("StarChart.CostLine"), TEXT("Cost"), XWText::Num(N->Cost), TEXT("Invested"), XWText::Num(N->Invested), TEXT("Turns"), FText::FromString(N->Turns)), XWColors::Paper);
	}
	if (N->Missing.Num() > 0 && N->Look != 0) { Line(XWText::Fmt(TEXT("StarChart.Missing"), TEXT("Nodes"), FText::FromString(FString::Join(N->Missing, *XWText::Str(TEXT("Common.ListSep"))))), XWColors::Paper); }
	if (N->bBoost) { Line(N->BoostText, N->bBoostDone ? XWColors::GoldHi : XWColors::Paper); }
	if (N->Unlocks.Num() > 0)
	{
		Line(XWText::Str(TEXT("StarChart.UnlocksHover")), XWColors::Gold);
		TSharedRef<SWrapBox> Chips = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.0f, 6.0f));
		for (const FXWStarUnlock& U : N->Unlocks)
		{
			Chips->AddSlot()
			[
				SNew(SBorder)
				.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
				.Padding(FMargin(8.0f, 3.0f))
				.ToolTipText(FText::FromString(U.Text))
				[
					SNew(STextBlock).Text(FText::FromString(U.Name)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper)
				]
			];
		}
		Detail->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 6.0f) [ Chips ];
	}
	const FName Id = N->Id;
	Detail->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
	[
		SNew(SXWButton).Kind(EXWButtonKind::Primary).Text(FText::FromString(N->Button)).IsEnabled(N->bEnabled)
		.OnClicked_Lambda([this, Id]() { OnPick.ExecuteIfBound(Id); })
	];
}

