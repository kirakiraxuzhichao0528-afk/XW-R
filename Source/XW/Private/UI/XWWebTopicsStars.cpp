// Copyright Epic Games, Inc. All Rights Reserved.

// 三维星位图的话题 `stars`（L9c 界面统一更新 U7），说明见头文件

#include "UI/XWWebTopicsStars.h"

#include "UI/SXWStarChart.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/ProgressTree.h"
#include "Progress/ProgressTypes.h"
#include "Progress/StarDraw.h"
#include "World/Era.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

namespace XWWebStarsTopicImpl
{
	const TCHAR* TreeLetter(EProgressTree Tree)
	{
		switch (Tree)
		{
		case EProgressTree::Technology: return TEXT("T");
		case EProgressTree::Civic:      return TEXT("C");
		default:                        return TEXT("E");
		}
	}

	/** 八芒大星：解锁政体、术式品级、序列或构筑神迹的星 */
	bool IsMajor(const FProgressNode& Node)
	{
		return Node.Unlocks.ContainsByPredicate([](const FProgressUnlock& U)
			{ return U.Type == EUnlockType::Regime || U.Type == EUnlockType::Wonder || U.Type == EUnlockType::SkillGrade || U.Type == EUnlockType::SequenceRank; });
	}

	TArray<TSharedPtr<FJsonValue>> Names(const TArray<FName>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (FName N : In) { Out.Add(MakeShared<FJsonValueString>(N.ToString())); }
		return Out;
	}
}

TSharedPtr<FJsonObject> XWWebStarsTopic::Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWStarChartData& Data, bool bOpen)
{
	using namespace XWWebStarsTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	O->SetBoolField(TEXT("valid"), bOpen && Data.bValid && C);
	if (!bOpen || !Data.bValid || !C) { return O; }
	const FProgressTreeSet& Trees = World.GetTrees();
	O->SetStringField(TEXT("header"), Data.Header);
	O->SetNumberField(TEXT("turn"), World.GetCurrentTurn());
	O->SetStringField(TEXT("era"), GetEraId(XWEra::GetEra(World)));

	// 星
	TArray<TSharedPtr<FJsonValue>> Stars;
	for (const FXWStarNode& N : Data.Nodes)
	{
		const FProgressNode* Node = Trees.FindNode(N.Id);
		if (!Node) { continue; }
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("id"), N.Id.ToString());
		E->SetStringField(TEXT("n"), N.Title);
		E->SetStringField(TEXT("g"), Node->Constellation.IsNone() && Node->Prerequisites.Num() == 0 ? TEXT("F") : TreeLetter(Node->Tree));
		E->SetStringField(TEXT("c"), Node->Constellation.ToString());
		E->SetNumberField(TEXT("l"), Node->Layer);
		E->SetNumberField(TEXT("cost"), FMath::RoundToFloat(N.Cost));
		E->SetNumberField(TEXT("base"), FMath::RoundToFloat(Node->Cost));
		E->SetNumberField(TEXT("inv"), FMath::FloorToFloat(N.Invested));
		E->SetStringField(TEXT("turns"), N.Turns);
		E->SetArrayField(TEXT("pre"), Names(Node->Prerequisites));
		E->SetNumberField(TEXT("look"), N.Look);   // 0 研完 · 1 在研 · 2 这一手 · 3 能研 · 4 锁着
		E->SetStringField(TEXT("state"), N.State);
		E->SetBoolField(TEXT("enabled"), N.bEnabled);
		E->SetStringField(TEXT("button"), N.Button);
		E->SetBoolField(TEXT("major"), IsMajor(*Node));
		E->SetStringField(TEXT("effects"), Node->EffectsText);
		TArray<TSharedPtr<FJsonValue>> Unlocks;
		for (const FXWStarUnlock& U : N.Unlocks)
		{
			const TSharedRef<FJsonObject> UJ = MakeShared<FJsonObject>();
			UJ->SetStringField(TEXT("n"), U.Name);
			UJ->SetStringField(TEXT("t"), U.Text);
			Unlocks.Add(MakeShared<FJsonValueObject>(UJ));
		}
		E->SetArrayField(TEXT("unlocks"), Unlocks);
		TArray<TSharedPtr<FJsonValue>> Lines, Missing;
		for (const FString& L : N.Lines) { Lines.Add(MakeShared<FJsonValueString>(L)); }
		for (const FString& L : N.Missing) { Missing.Add(MakeShared<FJsonValueString>(L)); }
		E->SetArrayField(TEXT("lines"), Lines);
		E->SetArrayField(TEXT("missing"), Missing);
		if (N.bBoost)
		{
			E->SetStringField(TEXT("boost"), N.BoostText);
			E->SetBoolField(TEXT("boostDone"), N.bBoostDone);
		}
		E->SetNumberField(TEXT("spread"), XWStarDraw::CountSpread(World, Civ, N.Id));
		Stars.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("stars"), Stars);

	// 星座
	TArray<TSharedPtr<FJsonValue>> Cons;
	for (const FProgressConstellation& K : Trees.GetConstellations())
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("id"), K.Id.ToString());
		E->SetStringField(TEXT("g"), TreeLetter(K.Tree));
		E->SetStringField(TEXT("n"), K.DisplayName);
		Cons.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("cons"), Cons);

	// 每片星河：这一手、在研、志向、每回合产出（科技 / 文化 / 神性）
	const FYields Y = World.ComputeCivilizationYields(Civ);
	const EYieldType Fuel[] = { EYieldType::Science, EYieldType::Culture, EYieldType::Divinity };
	const TSharedRef<FJsonObject> G = MakeShared<FJsonObject>();
	for (int32 T = 0; T < (int32)EProgressTree::Num && T < 3; ++T)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetArrayField(TEXT("offer"), Names(C->Progress.Offer[T]));
		E->SetStringField(TEXT("res"), C->Progress.CurrentResearch[T].IsNone() ? FString() : C->Progress.CurrentResearch[T].ToString());
		E->SetStringField(TEXT("dir"), C->Progress.Direction[T].IsNone() ? FString() : C->Progress.Direction[T].ToString());
		E->SetNumberField(TEXT("out"), FMath::RoundToFloat(Y.Get(Fuel[T]) * 10.0f) / 10.0f);
		E->SetNumberField(TEXT("slot"), T);
		G->SetObjectField(TreeLetter((EProgressTree)T), E);
	}
	O->SetObjectField(TEXT("gal"), G);
	return O;
}
