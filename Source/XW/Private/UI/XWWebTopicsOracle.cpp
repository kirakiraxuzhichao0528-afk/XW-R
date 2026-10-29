// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 神谕全屏页的话题 `oracle`（第一版落地 L9a-5；数据桥见 `UI/XWWebUI.h`，别的话题在 `XWWebTopics.cpp`）。
 * 只读世界：玩家的国那一座（神、摆着待挑的三条、手上的主线与支线、谎报还在判的那条）、能献上的、能派去办神谕的人。
 * 假神谕不推真假：心声开着时推那句心声（`XWYogAbilities::GetOracleInner`）和「这张在心声下露馅」的标记 `tell`。
 */

#include "UI/XWWebUI.h"

#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/LifeStage.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/Commands.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/Tarot.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

namespace XWWebOracleTopic
{
	FString WebHandle(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	/** 神谕的几个参数（期限几回合、花色要几点）只给界面显示用：规则层没公开 `FOracleParams`，从参数表 Oracle 段读一次 */
	float OracleParam(const TCHAR* Field, float Fallback)
	{
		static TMap<FString, float> Cache;
		if (Cache.Num() == 0)
		{
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("XW/Data/Params.csv")));
			for (const FString& L : Lines)
			{
				TArray<FString> Cells;
				L.ParseIntoArray(Cells, TEXT(","), false);
				if (Cells.Num() >= 3 && Cells[0] == TEXT("Oracle")) { Cache.Add(Cells[1], FCString::Atof(*Cells[2])); }
			}
			Cache.Add(TEXT("_"), 0.0f);   // 读过了（表缺也不再读）
		}
		const float* V = Cache.Find(Field);
		return V ? *V : Fallback;
	}

	int32 TurnsForTier(int32 Tier)
	{
		static const TCHAR* Fields[] = { TEXT("TierTurns1"), TEXT("TierTurns2"), TEXT("TierTurns3"), TEXT("TierTurns4") };
		return FMath::RoundToInt(OracleParam(Fields[FMath::Clamp(Tier, 1, 4) - 1], 8.0f));
	}

	FString TargetName(const FXWWorld& World, const FOracleGoal& G)
	{
		FString Target = G.Target.IsSet() ? XWNetwork::GetNodeName(World, G.Target) : FString();
		if (Target.IsEmpty() && G.People.Num() > 0) { Target = XWNetwork::GetNodeName(World, FNetNode::Of(G.People[0])); }
		return Target;
	}

	/** 一条的名字与神的话（参数填好） */
	void GoalText(const FXWWorld& World, const FOracleTask& Task, const FOracleGoal& G, FString& OutName, FString& OutWords)
	{
		const FOracleTemplate* Def = XWOracles::Find(G.Template);
		OutName = Def ? Def->Name : G.Template.ToString();
		const int32 Turns = Task.Deadline != INDEX_NONE ? FMath::Max(1, Task.Deadline - World.GetCurrentTurn() + 1) : TurnsForTier(Task.Tier);
		OutWords = Def ? FText::FormatNamed(FText::FromString(Def->Words), TEXT("Target"), FText::FromString(TargetName(World, G)), TEXT("Goal"), XWText::Num(G.Goal), TEXT("Turns"), XWText::Int(Turns)).ToString() : FString();
	}

	FString GodNameOf(const FXWWorld& World, FGodHandle H)
	{
		const FGod* God = World.GetGods().Find(H);
		return God ? God->Name : XWText::Str(TEXT("Oracle.God"));
	}

	TSharedRef<FJsonObject> TaskCard(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task, int32 Slot)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const int32 Turn = World.GetCurrentTurn();
		O->SetNumberField(TEXT("slot"), Slot);
		const FOracleTemplate* Def = XWOracles::Find(Task.First.Template);
		if (const FOracleArcanaDef* A = Def ? XWOracles::FindArcana(Def->Arcana) : nullptr)
		{
			O->SetStringField(TEXT("arcana"), A->Id.ToString());
			O->SetNumberField(TEXT("number"), A->Number);
			O->SetStringField(TEXT("arcanaName"), A->Name);
			TArray<TSharedPtr<FJsonValue>> Suits;
			for (ETarotSuit S : A->Suits) { Suits.Add(MakeShared<FJsonValueString>(GetTarotSuitId(S))); }
			O->SetArrayField(TEXT("suits"), Suits);
		}
		FString Name, Words;
		GoalText(World, Task, Task.First, Name, Words);
		O->SetStringField(TEXT("name"), Name);
		O->SetStringField(TEXT("words"), Words);
		O->SetStringField(TEXT("god"), GodNameOf(World, Task.First.God.IsSet() ? Task.First.God : Seat.God));
		if (Task.IsDual())
		{
			GoalText(World, Task, Task.Second, Name, Words);
			const TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
			S->SetStringField(TEXT("name"), Name);
			S->SetStringField(TEXT("words"), Words);
			S->SetStringField(TEXT("god"), GodNameOf(World, Task.Second.God));
			O->SetObjectField(TEXT("second"), S);
		}
		O->SetNumberField(TEXT("tier"), Task.Tier);
		O->SetNumberField(TEXT("goal"), Task.First.Goal);
		O->SetNumberField(TEXT("progress"), XWOracles::GetProgress(World, Seat, Task));
		const int32 Deadline = Task.Deadline != INDEX_NONE ? Task.Deadline : Turn + TurnsForTier(Task.Tier) - 1;
		O->SetNumberField(TEXT("deadline"), Deadline);
		O->SetNumberField(TEXT("turnsLeft"), FMath::Max(0, Deadline - Turn + 1));
		O->SetNumberField(TEXT("pips"), Task.SuitPips);
		O->SetNumberField(TEXT("pipsNeed"), Task.Tier * OracleParam(TEXT("SuitPipsPerTier"), 6.0f));
		O->SetNumberField(TEXT("deceit"), Task.Deceit);
		const FString Inner = XWYogAbilities::GetOracleInner(World, Seat, Task);   // 心声关着是空
		O->SetStringField(TEXT("inner"), Inner);
		O->SetBoolField(TEXT("tell"), !Inner.IsEmpty() && Task.Source == EOracleSource::Fake);
		if (const FErrand* E = Task.Errand != INDEX_NONE ? XWErrands::Find(World, Task.Errand) : nullptr; E && E->Status == EErrandStatus::Active)
		{
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			V->SetStringField(TEXT("leader"), E->Leader.IsSet() ? XWFamily::GetDisplayName(World, E->Leader) : FString());
			V->SetNumberField(TEXT("members"), E->Members.Num());
			V->SetNumberField(TEXT("exposures"), E->Exposures);
			V->SetNumberField(TEXT("progress"), E->Progress);
			V->SetNumberField(TEXT("id"), E->Id);
			V->SetBoolField(TEXT("canNudge"), XWErrands::CanNudge(World, E->Id));
			V->SetBoolField(TEXT("nudged"), XWErrands::IsNudged(World, E->Id));
			O->SetObjectField(TEXT("errand"), V);
		}
		return O;
	}

	TSharedRef<FJsonObject> Probe(const FXWWorld& World, FXWCommand C, FPersonHandle King)
	{
		C.Source = ECommandSource::Player;
		C.Issuer = King;
		const FCommandResult R = XWCommand::Check(World, C);
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetBoolField(TEXT("ok"), R.bOk);
		O->SetStringField(TEXT("why"), R.bOk ? FString() : R.Text);
		return O;
	}

	TSharedPtr<FJsonObject> BuildWebOracle(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FOracleSeat* S = XWOracles::FindCivSeat(World, Civ);
		O->SetBoolField(TEXT("voice"), XWYogAbilities::IsInnerVoiceOn(World));
		if (!S) { return O; }
		const int32 Turn = World.GetCurrentTurn();
		const FGod* God = World.GetGods().Find(S->God);
		O->SetStringField(TEXT("god"), God ? God->Name : FString());
		O->SetStringField(TEXT("path"), God ? God->Pathway.ToString() : FString());
		O->SetStringField(TEXT("opener"), God ? XWText::Str(*(FString(TEXT("Oracle.Opener.")) + God->Pathway.ToString())) : FString());
		O->SetNumberField(TEXT("next"), S->NextMain);
		if (S->Choices.Num() > 0)
		{
			const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
			C->SetStringField(TEXT("line"), GetOracleLineId(S->ChoiceLine));
			C->SetNumberField(TEXT("left"), FMath::Max(0, S->ChoicesTurn + FMath::RoundToInt(OracleParam(TEXT("ChooseTurns"), 2.0f)) - Turn));
			TArray<TSharedPtr<FJsonValue>> List;
			for (int32 I = 0; I < S->Choices.Num(); ++I) { List.Add(MakeShared<FJsonValueObject>(TaskCard(World, *S, S->Choices[I], I))); }
			C->SetArrayField(TEXT("cards"), List);
			O->SetObjectField(TEXT("choosing"), C);
		}
		if (S->Main.IsSet()) { O->SetObjectField(TEXT("main"), TaskCard(World, *S, S->Main, -1)); }
		if (S->Side.IsSet()) { O->SetObjectField(TEXT("side"), TaskCard(World, *S, S->Side, -1)); }
		if (S->Lie.IsSet())
		{
			FString Name, Words;
			GoalText(World, S->Lie, S->Lie.First, Name, Words);
			const TSharedRef<FJsonObject> L = MakeShared<FJsonObject>();
			L->SetStringField(TEXT("name"), Name);
			L->SetNumberField(TEXT("until"), S->Lie.DeceitUntil);
			O->SetObjectField(TEXT("lie"), L);
		}
		// 办神谕、欺瞒（敕令；能不能下按指令层的检查）
		if (S->Main.IsSet())
		{
			FXWCommand C;
			C.Verb = ECommandVerb::IssueEdict;
			C.Id = TEXT("DeceiveOracle");
			O->SetObjectField(TEXT("drag"), Probe(World, C, King));
			C.bFlag = true;
			O->SetObjectField(TEXT("lieCheck"), Probe(World, C, King));
		}
		// 能派去办的人：本国成年、不是主角；在办别的差事的标出来
		TArray<TSharedPtr<FJsonValue>> Team;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.Civilization != Civ || P.bProtagonist || !XWLifeStage::IsAdult(P) || Team.Num() >= 60) { return; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), WebHandle(H.Index, H.Generation));
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, H));
			E->SetBoolField(TEXT("busy"), XWErrands::IsBusy(World, H));
			Team.Add(MakeShared<FJsonValueObject>(E));
		});
		O->SetArrayField(TEXT("team"), Team);
		// 能献上的（倒下的敌人与怪物、首都库里的东西；城里的本国人在城的面板里献）
		TArray<FXWCommand> Candidates;
		XWOracles::GatherOfferCandidates(World, Civ, Candidates);
		TArray<TSharedPtr<FJsonValue>> Offers;
		for (const FXWCommand& C : Candidates)
		{
			const TSharedRef<FJsonObject> E = Probe(World, C, King);
			const bool bItem = C.Item.IsSet();
			E->SetStringField(TEXT("kind"), bItem ? TEXT("item") : TEXT("person"));
			E->SetStringField(TEXT("h"), bItem ? WebHandle(C.Item.Index, C.Item.Generation) : WebHandle(C.Target.Index, C.Target.Generation));
			E->SetStringField(TEXT("name"), bItem ? XWItems::Describe(World, C.Item) : XWFamily::GetDisplayName(World, C.Target));
			Offers.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("offers"), Offers);
		return O;
	}

	FXWWebTopicRegistrar GOracleTopic(TEXT("oracle"), &BuildWebOracle);
}
