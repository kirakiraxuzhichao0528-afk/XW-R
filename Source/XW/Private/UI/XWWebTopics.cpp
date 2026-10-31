// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 网页界面的话题（第一版落地 L9a-1 起；数据桥见 `UI/XWWebUI.h`）。一个话题一个函数：只读世界，拼成网页要的 JSON。
 * 以后每做一块面板（L9a-2 ~ L9a-15）就在这里加它的话题；字段名用英文，给玩家看的字一律是渲染好的文字（照当前语言）。
 *
 * | 话题 | 内容 | 谁用 |
 * | --- | --- | --- |
 * | meta | 回合、语言、心声开关 | 所有面板 |
 * | edicts | 敕令表（类、塔罗花色点数、要不要过审、解锁、冷却、花哪类精力几点）、对象候选（本国成年人、本国城、认识的文明）、谋划、本国办着的差事（能不能拨动命运） | L9a-4 敕令页 |
 * | edictDraft | 网页报的拟令（参数 edictDraft）：能不能下、为什么，过审怎么投（每票谁、赞成反对、意愿） | L9a-4 敕令页 |
 * | memorials | 王手里没批完的奏章（照政令面板奏章页的口径）；L9a-3 加批法能不能下、形态、期限、精力、层层上递的一串、实不实 | L9a-1 试样面板；L9a-3 奏章全屏页 |
 */

#include "UI/XWWebUI.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "Core/XWText.h"
#include "World/Commands.h"
#include "World/Authority.h"
#include "World/Diplomacy.h"
#include "World/Edicts.h"
#include "World/Errands.h"
#include "Entity/SequenceTable.h"
#include "Entity/LifeStage.h"
#include "World/Bonds.h"
#include "World/ErrandPlans.h"
#include "World/Network.h"
#include "World/Tarot.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "World/Documents.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

namespace
{
	TSharedPtr<FJsonObject> BuildWebMeta(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("turn"), World.GetCurrentTurn());
		O->SetStringField(TEXT("lang"), XWText::GetLanguage());
		O->SetBoolField(TEXT("voice"), XWYogAbilities::IsInnerVoiceOn(World));
		return O;
	}

	TSharedPtr<FJsonObject> BuildWebMemorials(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const bool bVoice = XWYogAbilities::IsInnerVoiceOn(World);
		TArray<const FMemorial*> Pending;
		XWMemorials::GetPending(World, Civ, Pending);
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FMemorial* M : Pending)
		{
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			const FPerson* Author = World.GetEntities().FindPerson(M->Author);
			const FPerson* Delegate = World.GetEntities().FindPerson(XWMemorials::GetDelegateFor(World, *M));
			const FMemorialCauseDef* Cause = XWMemorials::FindCause(M->Cause);
			const bool bReadOnly = Cause && Cause->bReadOnly;
			V->SetNumberField(TEXT("id"), M->Id);
			V->SetStringField(TEXT("form"), GetMemorialFormName(M->Form));
			V->SetStringField(TEXT("author"), Author ? Author->Name : FString());
			V->SetBoolField(TEXT("urgent"), M->bUrgent);
			V->SetBoolField(TEXT("secret"), M->bSecret);
			V->SetBoolField(TEXT("held"), M->Status == EMemorialStatus::Held);
			V->SetStringField(TEXT("delegate"), Delegate ? Delegate->Name : FString());
			V->SetStringField(TEXT("said"), XWMemorials::RenderSaid(World, *M));
			V->SetBoolField(TEXT("innerRead"), M->bInnerRead);
			// 心声：开着、读过才给（读一本心声走指令 ReadInner）
			V->SetStringField(TEXT("inner"), bVoice && M->bInnerRead ? XWMemorials::RenderInner(World, *M) : FString());
			V->SetBoolField(TEXT("readOnly"), bReadOnly);
			// 每种批法现在能不能下（不能的写原因）：准 / 阅、驳、留中
			auto CheckVerdict = [&](const TCHAR* Verdict, const TCHAR* OkField, const TCHAR* WhyField)
			{
				FXWCommand C;
				C.Verb = ECommandVerb::Rescript;
				C.Issuer = World.GetRulerOf(Civ);
				C.Source = ECommandSource::Player;
				C.Slot = M->Id;
				C.Id = FName(Verdict);
				const FCommandResult R = XWCommand::Check(World, C);
				V->SetBoolField(OkField, R.bOk);
				V->SetStringField(WhyField, R.bOk ? FString() : R.Text);
			};
			CheckVerdict(bReadOnly ? TEXT("Read") : TEXT("Approve"), TEXT("canApprove"), TEXT("why"));
			CheckVerdict(TEXT("Reject"), TEXT("canReject"), TEXT("whyReject"));
			CheckVerdict(TEXT("Hold"), TEXT("canHold"), TEXT("whyHold"));
			// 全屏奏章页（L9a-3）：形态 Id（选图标）、回合与期限、读批花哪类精力、层层上递的那一串（最初写的人 → 改过它的人）
			V->SetStringField(TEXT("formId"), GetMemorialFormId(M->Form));
			V->SetNumberField(TEXT("turn"), M->Turn);
			V->SetNumberField(TEXT("deadline"), M->Deadline);
			V->SetStringField(TEXT("energy"), GetEnergyKindName(XWMemorials::GetEnergyKind(World, M->Id)));
			TArray<TSharedPtr<FJsonValue>> Chain;
			{
				TArray<FString> Names;
				const FDocument* D = XWDocs::Find(World, M->Document);
				for (int32 Guard = 0; D && Guard < 8; ++Guard)
				{
					if (D->Parent == INDEX_NONE) { Names.Insert(XWFamily::GetDisplayName(World, D->Speaker.AsPerson()), 0); break; }
					Names.Insert(XWFamily::GetDisplayName(World, D->Editor), 0);
					D = XWDocs::Find(World, D->Parent);
				}
				for (const FString& N : Names) { if (!N.IsEmpty()) { Chain.Add(MakeShared<FJsonValueString>(N)); } }
			}
			V->SetArrayField(TEXT("chain"), Chain);
			// 心声开着、读过了才说实不实
			V->SetStringField(TEXT("truth"), bVoice && M->bInnerRead ? (XWMemorials::IsTruthful(World, *M) ? TEXT("true") : TEXT("false")) : TEXT(""));
			List.Add(MakeShared<FJsonValueObject>(V));
		}
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetArrayField(TEXT("list"), List);
		return O;
	}

	FString WebHandle(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	/** 谋划的目标种类（`SchemeGoals.csv`：Id、对象是国还是人、几年）。规则层没公开列表，界面读一次表 */
	struct FWebSchemeGoal { FString Id; FString Target; int32 Years = 0; };
	const TArray<FWebSchemeGoal>& WebSchemeGoals()
	{
		static TArray<FWebSchemeGoal> Goals;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("XW/Data/SchemeGoals.csv")));
			for (const FString& L : Lines)
			{
				TArray<FString> Cells;
				L.ParseIntoArray(Cells, TEXT(","), false);
				if (Cells.Num() < 3 || Cells[0].IsEmpty() || Cells[0].StartsWith(TEXT("#")) || Cells[0].Contains(TEXT("#")) || Cells[0] == TEXT("Id")) { continue; }
				Goals.Add({ Cells[0].TrimStartAndEnd(), Cells[1].TrimStartAndEnd(), FCString::Atoi(*Cells[2]) });
			}
		}
		return Goals;
	}

	/** 敕令面板（L9a-4）：敕令表、各道现在能不能下、对象候选、谋划、办着的差事 */
	/** 派遣挑承办人的推荐（L9c，用户定「自动填推荐的承办人」）：本国成年、没在办差事、不是主角也没神授的人里，（对王的恩 + 这类差事看的四维平均）最高的 */
	TSharedPtr<FJsonObject> SuggestLeader(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FEdictDef& D)
	{
		const FErrandKindDef* Kind = XWErrands::FindKind(D.PlanKind.IsNone() ? D.ErrandKind : D.PlanKind);
		const TArray<EAttribute> Attrs = Kind && Kind->Attributes.Num() > 0 ? Kind->Attributes : TArray<EAttribute>{ EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
		FPersonHandle Best;
		float BestScore = -1.0f, BestGrace = 0.0f, BestAttr = 0.0f;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.Civilization != Civ || P.bProtagonist || P.bGranted || P.IsMonster() || !P.IsStanding() || !XWLifeStage::IsAdult(P) || H == King || XWErrands::IsBusy(World, H)) { return; }
			float Sum = 0.0f;
			for (EAttribute A : Attrs) { Sum += P.GetEffectiveAttribute(A); }
			const float Attr = Sum / Attrs.Num();
			const float Grace = XWAuthority::GetRegard(World, H, King).Grace;
			if (Grace + Attr > BestScore) { Best = H; BestScore = Grace + Attr; BestGrace = Grace; BestAttr = Attr; }
		});
		if (!Best.IsSet()) { return nullptr; }
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("h"), WebHandle(Best.Index, Best.Generation));
		O->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, Best));
		O->SetStringField(TEXT("why"), XWText::Fmt(TEXT("Web.Edict.SuggestWhy"), TEXT("Attr"), XWText::Int(FMath::RoundToInt(BestAttr)), TEXT("Grace"), XWText::Int(FMath::RoundToInt(BestGrace))));
		return O;
	}

	TSharedPtr<FJsonObject> BuildWebEdicts(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		// 各类精力还剩几点
		TArray<TSharedPtr<FJsonValue>> Energy;
		for (int32 K = 0; K < (int32)EEnergyKind::Num; ++K)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("kind"), GetEnergyKindName((EEnergyKind)K));
			E->SetNumberField(TEXT("left"), XWAuthority::GetLeft(World, (EEnergyKind)K));
			E->SetNumberField(TEXT("max"), XWAuthority::GetMax(World, (EEnergyKind)K));
			Energy.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("energy"), Energy);
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FEdictDef& D : XWEdicts::GetAll())
		{
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			V->SetStringField(TEXT("id"), D.Id.ToString());
			V->SetStringField(TEXT("name"), D.DisplayName);
			const FString DescKey = FString::Printf(TEXT("Edicts.%s.Desc"), *D.Id.ToString());   // 一句说明（占位文字，2026-10-29）
			V->SetStringField(TEXT("desc"), XWText::Has(*DescKey) ? XWText::Str(*DescKey) : FString());
			V->SetStringField(TEXT("cls"), GetEdictClassId(D.Class));
			V->SetStringField(TEXT("settle"), GetEdictSettleId(D.Settle));
			V->SetStringField(TEXT("verb"), D.Verb != ECommandVerb::Num ? GetCommandVerbId(D.Verb) : TEXT("IssueEdict"));
			V->SetStringField(TEXT("target"), GetEdictTargetId(D.Target));
			V->SetBoolField(TEXT("review"), D.Review != EEdictReview::No);
			V->SetStringField(TEXT("suit"), GetTarotSuitId(XWEdicts::GetSuit(World, D)));
			V->SetStringField(TEXT("rank"), D.Rank != ETarotRank::Num ? GetTarotRankId(D.Rank) : TEXT(""));
			V->SetNumberField(TEXT("pips"), XWEdicts::GetPips(D));
			V->SetBoolField(TEXT("unlocked"), XWEdicts::IsUnlocked(World, Civ, D));
			V->SetNumberField(TEXT("cooldown"), XWEdicts::GetCooldownLeft(World, Civ, D));
			V->SetNumberField(TEXT("gold"), D.Gold);
			V->SetStringField(TEXT("group"), D.Group.ToString());   // 派遣树小类（L9c 第 11 行界面）
			V->SetBoolField(TEXT("secret"), D.bSecret);
			V->SetBoolField(TEXT("solo"), D.bSolo);   // 一个人的事（神授的人在人物卡上做），不进派遣页签
			if (D.Class == EEdictClass::Dispatch && !D.bSolo) { if (const TSharedPtr<FJsonObject> S = SuggestLeader(World, Civ, King, D)) { V->SetObjectField(TEXT("suggest"), S); } }
			if (const FErrandPlanDef* Plan = D.PlanKind.IsNone() ? nullptr : XWErrandPlans::Find(D.PlanKind); Plan && Plan->Nodes.Num() > 0)   // 能挑的做法：规划网第一段
			{
				TArray<TSharedPtr<FJsonValue>> Methods;
				for (const FErrandMethodDef& M : Plan->Nodes[0].Methods)
				{
					const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
					E->SetStringField(TEXT("id"), M.Id.ToString());
					E->SetStringField(TEXT("name"), M.DisplayName);
					E->SetNumberField(TEXT("gold"), M.Gold);
					Methods.Add(MakeShared<FJsonValueObject>(E));
				}
				V->SetArrayField(TEXT("methods"), Methods);
			}
			FXWCommand Probe;
			Probe.Verb = D.Verb != ECommandVerb::Num ? D.Verb : ECommandVerb::IssueEdict;
			Probe.Id = D.Verb != ECommandVerb::Num ? FName() : D.Id;
			Probe.Issuer = King;
			EEnergyKind Kind = EEnergyKind::Num;
			int32 Cost = 0;
			if (XWAuthority::GetCost(World, Probe, Kind, Cost) && Kind != EEnergyKind::Num) { V->SetStringField(TEXT("energy"), GetEnergyKindName(Kind)); V->SetNumberField(TEXT("cost"), Cost); }
			List.Add(MakeShared<FJsonValueObject>(V));
		}
		O->SetArrayField(TEXT("list"), List);
		// 对象候选：本国成年的人、本国的城、认识的文明
		TArray<TSharedPtr<FJsonValue>> People, Cities, Civs;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.Civilization != Civ || P.Age < 16 || People.Num() >= 60) { return; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), WebHandle(H.Index, H.Generation));
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, H));
			E->SetBoolField(TEXT("busy"), XWErrands::IsBusy(World, H));   // 差事的承办人与队员挑不了在办别的差事的、主角
			E->SetBoolField(TEXT("hero"), P.bProtagonist);
			E->SetBoolField(TEXT("granted"), P.bGranted);
			E->SetStringField(TEXT("rank"), GetSequenceRankName(P.Rank));
			E->SetNumberField(TEXT("fond"), XWBonds::GetEffective(World, King, TEXT("Affection"), H));   // 王对他好感（对人页签挑人用）
			E->SetNumberField(TEXT("grace"), XWAuthority::GetRegard(World, H, King).Grace);   // 他对王的恩
			People.Add(MakeShared<FJsonValueObject>(E));
		});
		TArray<FCityHandle> Own;
		World.GetCities().GetCitiesOf(Civ, Own);
		for (FCityHandle H : Own)
		{
			const FCity* C = World.GetCities().Find(H);
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), WebHandle(H.Index, H.Generation));
			E->SetStringField(TEXT("name"), C ? C->Name : FString());
			Cities.Add(MakeShared<FJsonValueObject>(E));
		}
		TArray<FCivilizationHandle> Known;
		XWDiplomacy::GetKnownCivilizations(World, Civ, Known);
		for (FCivilizationHandle H : Known)
		{
			if (H == Civ) { continue; }
			const FCivilization* C = World.GetEntities().FindCivilization(H);
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), WebHandle(H.Index, H.Generation));
			E->SetStringField(TEXT("name"), C ? C->Name : FString());
			Civs.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("people"), People);
		O->SetArrayField(TEXT("cities"), Cities);
		O->SetArrayField(TEXT("civs"), Civs);
		// 谋划
		const TSharedRef<FJsonObject> Sch = MakeShared<FJsonObject>();
		Sch->SetNumberField(TEXT("active"), XWEdicts::CountActiveSchemes(World, Civ));
		Sch->SetNumberField(TEXT("limit"), XWEdicts::GetSchemeLimit(World, Civ));
		TArray<TSharedPtr<FJsonValue>> SchList;
		for (const FScheme& S : World.Edicts.Schemes)
		{
			if (S.Civ != Civ || S.Status != ESchemeStatus::Active) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetNumberField(TEXT("id"), S.Id);
			E->SetStringField(TEXT("goal"), XWText::Str(*FString::Printf(TEXT("SchemeGoals.%s.Name"), *S.Goal.ToString())));
			E->SetStringField(TEXT("target"), XWNetwork::GetNodeName(World, S.Target));
			E->SetNumberField(TEXT("deadline"), S.Deadline);
			E->SetNumberField(TEXT("years"), FMath::Max(0, FMath::CeilToInt((float)(S.Deadline - World.GetCurrentTurn()) / FMath::Max(1, World.AgingParams.TurnsPerYear))));
			E->SetNumberField(TEXT("edicts"), S.EdictCount);
			SchList.Add(MakeShared<FJsonValueObject>(E));
		}
		Sch->SetArrayField(TEXT("list"), SchList);
		TArray<TSharedPtr<FJsonValue>> Goals;   // 能开的目标种类（L9a-5 补谋划开关）
		for (const FWebSchemeGoal& G : WebSchemeGoals())
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("id"), G.Id);
			E->SetStringField(TEXT("name"), XWText::Str(*FString::Printf(TEXT("SchemeGoals.%s.Name"), *G.Id)));
			E->SetStringField(TEXT("target"), G.Target);
			E->SetNumberField(TEXT("years"), G.Years);
			Goals.Add(MakeShared<FJsonValueObject>(E));
		}
		Sch->SetArrayField(TEXT("goals"), Goals);
		O->SetObjectField(TEXT("schemes"), Sch);
		// 办着的差事（本国派的）
		TArray<TSharedPtr<FJsonValue>> Errands;
		for (const FErrand& E : World.Errands.List)
		{
			const FPerson* Lead = World.GetEntities().FindPerson(E.Leader);
			if (E.Status != EErrandStatus::Active || (E.Issuer != FNetNode::Of(Civ) && !(Lead && Lead->Civilization == Civ))) { continue; }   // 本国派的，或本国的人领头（派遣记在王名下，L9c 派遣树）
			const FErrandKindDef* K = XWErrands::FindKind(E.Kind);
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			V->SetNumberField(TEXT("id"), E.Id);
			V->SetStringField(TEXT("kind"), K ? K->DisplayName : E.Kind.ToString());
			V->SetStringField(TEXT("kindId"), E.Kind.ToString());   // 探索的差事在敕令页给「看探索」（L9a-11）
			V->SetStringField(TEXT("leader"), E.Leader.IsSet() ? XWFamily::GetDisplayName(World, E.Leader) : FString());
			V->SetNumberField(TEXT("members"), E.Members.Num());
			V->SetStringField(TEXT("target"), E.Target.IsSet() ? XWNetwork::GetNodeName(World, E.Target) : FString());
			V->SetNumberField(TEXT("progress"), E.Progress);
			V->SetNumberField(TEXT("deadline"), K && K->bOngoing ? -1 : E.Deadline);   // 一直做的没有期限（L9c 派遣树）
			V->SetBoolField(TEXT("ongoing"), K && K->bOngoing);
			V->SetStringField(TEXT("leaderH"), E.Leader.IsSet() ? WebHandle(E.Leader.Index, E.Leader.Generation) : FString());   // 召回要用
			if (const FErrandMethodDef* M = E.PlanMethod.IsNone() ? nullptr : XWErrandPlans::FindMethod(E.Kind, E.PlanNode, E.PlanMethod)) { V->SetStringField(TEXT("method"), M->DisplayName); }
			V->SetNumberField(TEXT("exposures"), E.Exposures);
			V->SetBoolField(TEXT("secret"), K && K->bSecret);
			V->SetBoolField(TEXT("canNudge"), XWErrands::CanNudge(World, E.Id));
			V->SetBoolField(TEXT("nudged"), XWErrands::IsNudged(World, E.Id));
			Errands.Add(MakeShared<FJsonValueObject>(V));
		}
		O->SetArrayField(TEXT("errands"), Errands);
		return O;
	}

	/** 拟着的那道敕令（网页报的参数 edictDraft）：现在能不能下、过审怎么投 */
	TSharedPtr<FJsonObject> BuildWebEdictDraft(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FString Json = FXWWebUI::GetParam(TEXT("edictDraft"));
		TSharedPtr<FJsonObject> Draft;
		const TSharedRef<TJsonReader<>> R = TJsonReaderFactory<>::Create(Json);
		if (Json.IsEmpty() || !FJsonSerializer::Deserialize(R, Draft) || !Draft.IsValid()) { return O; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		Draft->SetStringField(TEXT("Issuer"), WebHandle(King.Index, King.Generation));
		FString Text;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Draft.ToSharedRef(), W);
		FXWCommand C;
		FString Error;
		O->SetStringField(TEXT("key"), Json);
		if (!XWCommand::FromJson(World, Text, C, Error)) { O->SetBoolField(TEXT("ok"), false); O->SetStringField(TEXT("why"), Error); return O; }
		C.Source = ECommandSource::Player;
		const FEdictDef* Def = C.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(C.Id) : XWEdicts::FindByVerb(C.Verb);
		const FCommandResult Res = XWCommand::Check(World, C);
		O->SetBoolField(TEXT("ok"), Res.bOk);
		O->SetStringField(TEXT("why"), Res.bOk ? FString() : Res.Text);
		if (Def && XWEdicts::NeedsReview(World, *Def, C))
		{
			const FEdictReviewResult Rv = XWEdicts::Review(World, Civ, *Def, C);
			const TSharedRef<FJsonObject> Vo = MakeShared<FJsonObject>();
			Vo->SetStringField(TEXT("kind"), GetRegimeReviewId(Rv.Kind));
			Vo->SetNumberField(TEXT("yes"), Rv.Yes);
			Vo->SetNumberField(TEXT("no"), Rv.No);
			Vo->SetBoolField(TEXT("passed"), Rv.bPassed);
			Vo->SetNumberField(TEXT("force"), Rv.ForcePenalty);
			TArray<TSharedPtr<FJsonValue>> Votes;
			for (const FEdictVote& V : Rv.Votes)
			{
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("h"), WebHandle(V.Person.Index, V.Person.Generation));
				E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, V.Person));
				E->SetBoolField(TEXT("yes"), V.bYes);
				E->SetNumberField(TEXT("will"), V.Will);
				Votes.Add(MakeShared<FJsonValueObject>(E));
			}
			Vo->SetArrayField(TEXT("votes"), Votes);
			O->SetObjectField(TEXT("review"), Vo);
		}
		return O;
	}

	FXWWebTopicRegistrar GMetaTopic(TEXT("meta"), &BuildWebMeta);
	FXWWebTopicRegistrar GEdictsTopic(TEXT("edicts"), &BuildWebEdicts);
	FXWWebTopicRegistrar GEdictDraftTopic(TEXT("edictDraft"), &BuildWebEdictDraft);
	FXWWebTopicRegistrar GMemorialsTopic(TEXT("memorials"), &BuildWebMemorials);
}
