// Copyright Epic Games, Inc. All Rights Reserved.

// 一颗星点亮后解锁什么（C3 第 18 步 18-1 甲）：原样搬自 XW/Private/UI/SXWStarChart.cpp 的 DescribeUnlock / GetUnlocks / UnlockTexts.csv 读表。

#include "Progress/UnlockTexts.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/BuildingTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/BuildingModifiers.h"
#include "World/EquipmentTypes.h"
#include "World/ImprovementTypes.h"
#include "World/Modifiers.h"
#include "World/Policies.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "World/Regime.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"

namespace
{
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

	FUnlockLine DescribeUnlock(const FProgressUnlock& U)
	{
		FUnlockLine Out;
		Out.Name = FString::Printf(TEXT("%s %s"), GetUnlockTypeName(U.Type), *U.Id.ToString());
		switch (U.Type)
		{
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
}

namespace XWProgress
{
	void DescribeUnlocks(const FXWWorld& World, FName NodeId, TArray<FUnlockLine>& Out)
	{
		Out.Reset();
		const FProgressNode* Node = World.GetTrees().FindNode(NodeId);
		if (!Node) { return; }
		for (const FProgressUnlock& U : Node->Unlocks)
		{
			if (U.Type == EUnlockType::Tag)   // 解锁标签：列出带这个标签的区域、建筑、改良（L2a）
			{
				TArray<FProgressUnlock> Tagged;
				GetTaggedContent(U.Id, Tagged);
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

	FString DescribeUnlocksLine(const FXWWorld& World, FName NodeId)
	{
		TArray<FUnlockLine> Lines;
		DescribeUnlocks(World, NodeId, Lines);
		if (Lines.Num() == 0) { return XWText::Str(TEXT("StarChart.NoUnlocks")); }
		TArray<FString> Names;
		for (const FUnlockLine& L : Lines) { Names.Add(L.Name); }
		return FString::Join(Names, *XWText::Str(TEXT("Common.ListSep")));
	}
}
