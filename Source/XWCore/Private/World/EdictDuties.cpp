// Copyright Epic Games, Inc. All Rights Reserved.

// 敕令：许诺、指派专人与考评、国策的两条（代码规范 B1 从 EdictActions.cpp 拆出）

#include "World/Edicts.h"
#include "World/EdictsShared.h"
#include "World/EdictActionsShared.h"
#include "World/Edicts.h"
#include "World/YogStart.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Diplomacy.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Factions.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Market.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Oracles.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Relations.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Captives.h"
#include "World/Bonds.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/CityPlans.h"
#include "World/Disasters.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "Core/XWDiag.h"

namespace XWEdicts
{
namespace Shared
{
	// --- 许诺（L3b-5）-----------------------------------------------------------

	/** 违约：信任降、怨恨升、名分降（过审许诺过期没赏、保他的人被下了坏事敕令） */
	void BreakPromise(FXWWorld& World, const FEdictPromise& Promise, FName Reason)
	{
		const FEdictParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Promise.Civ);
		if (World.GetEntities().FindPerson(Promise.Person) && King.IsSet())
		{
			const FNetNode Who = FNetNode::Of(Promise.Person);
			XWNetwork::AddCount(World, Who, FNetNode::Of(King), TEXT("PromiseRest"), -XWNetwork::GetCount(World, Who, FNetNode::Of(King), TEXT("PromiseRest")));
			XWNetwork::Add(World, Who, TEXT("Trust"), FNetNode::Of(King), -P.BrokenTrust, Reason);
			XWNetwork::Add(World, Who, TEXT("Hatred"), FNetNode::Of(King), P.BrokenResentment, Reason);
			XWAuthority::AddLegitimacy(World, Promise.Civ, -P.BrokenLegitimacy, Reason);
		}
		if (Promise.Document != INDEX_NONE) { XWDocs::SetPinned(World, Promise.Document, false); }
	}

	/** 对 Subject 下了坏事敕令：保他的承诺全违约（L3d-4） */
	void BreakSpares(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Subject)
	{
		for (int32 I = World.Edicts.Promises.Num() - 1; I >= 0; --I)
		{
			const FEdictPromise Promise = World.Edicts.Promises[I];
			if (Promise.Civ != Civ || !Promise.Spared.IsSet() || Promise.Spared != Subject) { continue; }
			BreakPromise(World, Promise, TEXT("SpareBroken"));
			World.Edicts.Promises.RemoveAt(I);
		}
	}

	/** 赏了他：期限内的许诺兑现 */
	void KeepPromise(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
	{
		const FEdictParams& P = Params();
		const int32 I = World.Edicts.Promises.IndexOfByPredicate([&](const FEdictPromise& X) { return X.Civ == Civ && X.Person == Person && !X.Spared.IsSet(); });
		if (I == INDEX_NONE) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::Of(King), TEXT("PromiseRest"), -1);
		XWNetwork::Add(World, FNetNode::Of(Person), TEXT("Gratitude"), FNetNode::Of(King), P.KeptGratitude, TEXT("PromiseKept"));
		if (World.Edicts.Promises[I].Document != INDEX_NONE) { XWDocs::SetPinned(World, World.Edicts.Promises[I].Document, false); }
		World.Edicts.Promises.RemoveAt(I);
	}

	/** 敕令「营建」要插的那一项 */
	FCityPlanItem PlanItemOf(const FXWCommand& C)
	{
		FCityPlanItem I;
		I.Kind = C.Slot >= 0 && C.Slot < (int32)ECityPlanKind::Num ? (ECityPlanKind)C.Slot : ECityPlanKind::Num;
		I.Id = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;
		I.Tile = I.Kind == ECityPlanKind::Building ? INDEX_NONE : C.Tile;
		return I;
	}

	/** 赏赐、收买的钱从哪出：bFlag = 王的内帑（他的个人持有，第一版落地 L4-3），否则国库 */
	FHolder PayerOf(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& C)
	{
		return C.bFlag ? FHolder::OfPerson(World.GetRulerOf(Civ)) : FHolder::Treasury(Civ);
	}

	// --- 内容审核第 1 批（2026-11-12；方案 DevDocs/5-Flow/Plans/方案草稿/内容审核/批1-敕令.md）-----------------

	/** 指派专人的四件事：关系网络「职守」（人 → 本国，一种一位） */
	const FName DutyKinds[] = { FName(TEXT("Duty.CapitalLabor")), FName(TEXT("Duty.CapitalBuild")), FName(TEXT("Duty.Preach")), FName(TEXT("Duty.Explore")),
		FName(TEXT("Duty.FoundCity")), FName(TEXT("Duty.Trial")), FName(TEXT("Duty.Rescue")) };   // 建城、闯神迹、救人（两个入口梳理 T2，第 172、184 ~ 186 问）

	static bool IsDutyKind(FName Id) { for (FName D : DutyKinds) { if (D == Id) { return true; } } return false; }
	/** 首都派工、首都营建要人在首都 */
	static bool IsCapitalDuty(FName Id) { return Id == DutyKinds[0] || Id == DutyKinds[1]; }

	/** 能兼的（方案第四节，用户 11-12）：首都派工 + 首都营建；在外的几件（传教、探索、建城、闯神迹、救人）之间 */
	static bool DutiesCompatible(FName A, FName B) { return A != B && IsCapitalDuty(A) == IsCapitalDuty(B); }

	FCommandResult CheckAssignDuty(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& C)
	{
		const FName Duty = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;
		if (!IsDutyKind(Duty)) { return Fail(TEXT("BadDuty"), TEXT("Command.EdictBadDuty")); }
		if (XWInstitutions::IsDutyTakenOver(World, Civ, Duty)) { return Fail(TEXT("DutyTakenOver"), TEXT("Command.EdictDutyTakenOver")); }
		const FPerson* P = OwnPerson(World, Civ, C.Target);
		if (!P || P->bProtagonist || !XWLifeStage::IsAdult(*P) || C.Target == World.GetRulerOf(Civ)) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
		TArray<const FOfficeDef*> Offices;
		XWOffices::GetOffices(World, C.Target, Offices);
		for (const FOfficeDef* O : Offices)
		{
			if (O->Line == EOfficeLine::Military || O->Line == EOfficeLine::Envoy) { return Fail(TEXT("DutyAway"), TEXT("Command.EdictDutyAway")); }   // 武官、使节常年在外
			if (O->Line == EOfficeLine::Governor && IsCapitalDuty(Duty)) { return Fail(TEXT("DutyAway"), TEXT("Command.EdictDutyAway")); }   // 别的城的总督管不了首都
		}
		if (IsCapitalDuty(Duty) && World.GetCities().GetCityOf(C.Target) != World.GetCities().GetCapitalOf(Civ)) { return Fail(TEXT("DutyNotInCapital"), TEXT("Command.EdictDutyNotInCapital")); }
		for (FName Held : DutyKinds)
		{
			if (!XWNetwork::HasLabel(World, FNetNode::Of(C.Target), Held, FNetNode::Of(Civ))) { continue; }
			if (Held == Duty) { return Fail(TEXT("AlreadyDuty"), TEXT("Command.EdictAlreadyDuty")); }
			if (!DutiesCompatible(Held, Duty)) { return Fail(TEXT("DutyClash"), TEXT("Command.EdictDutyClash")); }
		}
		return Ok();
	}

	/** 差事的目标是哪道敕令：密谋丑闻、采买、巡察一事的目标带后缀（Scandal.Expose、Purchase.<货>、InspectCase.<案号>） */
	FName EdictOfGoal(FName Goal)
	{
		const FString G = Goal.ToString();
		if (G.StartsWith(TEXT("Scandal."))) { return TEXT("Scandal"); }
		if (G.StartsWith(TEXT("Purchase."))) { return TEXT("Purchase"); }
		if (G.StartsWith(TEXT("InspectCase."))) { return TEXT("InspectCase"); }
		return Goal;
	}

	/** 本国的故人（故人档案里有、人已经不在了） */
	const FDeceasedRecord* OwnDeceased(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FDeceasedRecord* R = World.Deceased.Find(H);
		return R && R->Civ == Civ && !World.GetEntities().FindPerson(H) ? R : nullptr;
	}

	/** 关在本国（黯影地牢）的本国人 */
	bool IsOwnPrisoner(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FPerson* P = OwnPerson(World, Civ, H);
		return P && XWCaptives::IsCaptive(World, H) && XWCaptives::GetCaptor(World, H) == Civ;
	}

	/** 考绩出档（用户 11-12 定甲：教区署按记录出档，王照准或逐个改）：查出过贪污的罢官；最近几年办的差事办成按评价 1 ~ 4 分、办砸扣分，分够升一品、小于 0 罢官，其余留任 */
	FName ProposeEvaluation(const FXWWorld& World, FPersonHandle Person)
	{
		const FEdictParams& P = Params();
		if (XWRevenue::GetExposed(World, Person) > 0.0f) { return TEXT("Dismiss"); }
		const int32 Since = World.GetCurrentTurn() - FMath::CeilToInt(P.EvaluateYears * TurnsPerYear(World));
		float Score = 0.0f;
		for (const FErrand& E : World.Errands.List)
		{
			if (E.Leader != Person || E.EndTurn < Since || E.Status == EErrandStatus::Active) { continue; }
			Score += E.Status == EErrandStatus::Succeeded ? (float)((int32)E.Grade + 1) : -P.EvaluateFailPenalty;
		}
		return Score >= P.EvaluateUpScore ? FName(TEXT("Up")) : Score < 0.0f ? FName(TEXT("Dismiss")) : FName(TEXT("Keep"));
	}

	/** 升一品：同一个机构里品高一级、还有空位的官（没有就留在原位） */
	bool PromoteOneGrade(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
	{
		const FOfficeDef* Now = XWOffices::GetOffice(World, Person);
		if (!Now) { return false; }
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (O.Institution != Now->Institution || O.Line != Now->Line || O.Grade != Now->Grade - 1) { continue; }
			if (XWOffices::CanAppointOffice(World, Civ, Person, O.Id) != EAppointOfficeResult::Ok) { continue; }
			XWOffices::DismissFrom(World, Person, Now->Id, TEXT("Evaluated"));
			XWOffices::AppointOffice(World, Civ, Person, O.Id);
			return true;
		}
		return false;
	}

	/** 降一品：同一个机构、同一线里品低一级、还有空位的官（没有就留在原位；内容审核第 4 批） */
	static bool DemoteOneGrade(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
	{
		const FOfficeDef* Now = XWOffices::GetOffice(World, Person);
		if (!Now) { return false; }
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (O.Institution != Now->Institution || O.Line != Now->Line || O.Grade != Now->Grade + 1) { continue; }
			if (XWOffices::CanAppointOffice(World, Civ, Person, O.Id) != EAppointOfficeResult::Ok) { continue; }
			XWOffices::DismissFrom(World, Person, Now->Id, TEXT("Evaluated"));
			XWOffices::AppointOffice(World, Civ, Person, O.Id);
			return true;
		}
		return false;
	}

	/** 教区署每年考绩（内容审核第 4 批）：三品以下的官照第 1 批的评分出档，升一品、留、降一品，当场生效；主事对本党宽一档；被降的人记恨主事 */
	static void EvaluateDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		(void)Count;
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		const int32 DoerFaction = XWFactions::FindFactionOf(World, Doer);
		const TArray<FPersonHandle> People = C->People;
		for (FPersonHandle H : People)
		{
			const FOfficeDef* Now = H != Doer ? XWOffices::GetOffice(World, H) : nullptr;
			if (!Now || Now->Grade <= 3) { continue; }   // 三品以上不碰（一品最高）
			FName Verdict = ProposeEvaluation(World, H);
			if (Verdict == TEXT("Dismiss") && DoerFaction != INDEX_NONE && XWFactions::FindFactionOf(World, H) == DoerFaction) { Verdict = TEXT("Keep"); }   // 本党宽一档
			if (Verdict == TEXT("Up")) { PromoteOneGrade(World, Civ, H); XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalGood")); }
			else if (Verdict == TEXT("Dismiss"))
			{
				DemoteOneGrade(World, Civ, H);
				XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalPoor"));
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(Doer), Params().EvaluateDemoteHatred, TEXT("Evaluated"));
			}
			else { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalFair")); }
		}
	}

	/** 戒律署审案（内容审核第 4 批）：黯影地牢里三品以下的本国人自己判——主事恨他的续关一年，其余放出，查出过贪的罚俸；三品以上留给王 */
	static void TrialsDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		(void)Count;
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		TArray<FPersonHandle> Held;
		for (FPersonHandle H : C->People) { if (IsOwnPrisoner(World, Civ, H)) { Held.Add(H); } }
		for (FPersonHandle H : Held)
		{
			const FOfficeDef* O = XWOffices::GetOffice(World, H);
			if (O && O->Grade <= 3) { continue; }   // 死刑和三品以上拟罪进案卷等临世（用户 11-08）：案的事由随第 2 批
			if (XWNetwork::Get(World, FNetNode::Of(Doer), TEXT("Hatred"), FNetNode::Of(H)) >= Params().TrialGrudgeLine) { continue; }   // 主事恨他：判重一档，续关
			XWCaptives::Free(World, H, TEXT("Tried"), XWCaptives::GetPrison(World, H));
			if (XWRevenue::GetExposed(World, H) > 0.0f && !XWRevenue::IsDocked(World, H)) { XWRevenue::DockPay(World, H); }
		}
	}

	/** 黯影圣典每年监视（内容审核第 4 批）：对王恨最高的几个本国人（朋党头领先），照敕令「监视」派人。
	 *  走职守的同一条路（两个入口梳理 T8）：王授权、主事经手（Delegate），不占临世次数；照常过检查与听令，不施压、不强行，被拒了今年就少办一件 */
	static void WatchDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!C || !King.IsSet()) { return; }
		TArray<TPair<FPersonHandle, float>> Suspects;
		for (FPersonHandle H : C->People)
		{
			if (H == King || H == Doer || !World.GetEntities().FindPerson(H)) { continue; }
			const float Hate = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(King));
			const int32 Faction = XWFactions::FindFactionOf(World, H);
			const bool bHead = Faction != INDEX_NONE && XWFactions::GetHead(World, Faction) == H;
			if (Hate > 0.0f || bHead) { Suspects.Emplace(H, Hate + (bHead ? 100.0f : 0.0f)); }
		}
		Algo::StableSortBy(Suspects, [](const TPair<FPersonHandle, float>& X) { return -X.Value; });
		int32 Sent = 0;
		for (const TPair<FPersonHandle, float>& S : Suspects)
		{
			if (Sent >= FMath::Max(1, Count)) { break; }
			FXWCommand W;
			W.Verb = ECommandVerb::IssueEdict;
			W.Id = TEXT("Watch");
			W.Issuer = King;
			W.Actor = Doer;
			W.Delegate = Doer;   // 经手人：不占临世的次数（XWEdicts::UsesCourt）
			W.Target = S.Key;
			W.Source = World.IsPlayerControlled(Civ) ? ECommandSource::Player : ECommandSource::Rule;
			if (!XWEdicts::Check(World, W).bOk) { continue; }   // 过不了检查、听令没过：这一个今年不监视
			if (XWEdicts::Execute(World, W).bOk) { ++Sent; }
		}
	}

	namespace
	{
	struct FDutyRegistrarK4Edicts
	{
		FDutyRegistrarK4Edicts()
		{
			XWInstitutions::RegisterDuty(TEXT("Duty.Evaluate"), &EvaluateDuty);
			XWInstitutions::RegisterDuty(TEXT("Duty.Trials"), &TrialsDuty);
			XWInstitutions::RegisterDuty(TEXT("Duty.Watch"), &WatchDuty);
		}
	} GDutyRegistrarK4Edicts;
	}

	/**
	 * 国策的两条（内容审核第 5 批）：一族连罪制——下狱、处死、罢官的人，家里的成年人对王怕 +、恨 +，一起罚俸一年；
	 * 勤务考核制——差事过了期限没办成，承办的人罚俸一年
	 */
	void OnPolicyEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::EdictIssued && (Event.Id == TEXT("Imprison") || Event.Id == TEXT("Execute") || Event.Id == TEXT("Dismiss")) && Event.Person.IsSet()
			&& XWModifiers::Apply(World, FModifierTarget::OfCiv(Event.Civ), TEXT("GuiltByAssociation"), 0.0f) > 0.0f)
		{
			const FPersonHandle King = World.GetRulerOf(Event.Civ);
			TArray<FPersonHandle> Kin;
			XWFamily::GetFamilyMembers(World, XWFamily::GetFamily(World, Event.Person), Kin);
			for (FPersonHandle H : Kin)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || H == Event.Person || H == King || P->Civilization != Event.Civ || !XWLifeStage::IsAdult(*P)) { continue; }
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Fear"), FNetNode::Of(King), Params().GuiltFear, TEXT("GuiltByAssociation"));
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(King), Params().GuiltHatred, TEXT("GuiltByAssociation"));
				if (!XWRevenue::IsDocked(World, H)) { XWRevenue::DockPay(World, H); }
			}
		}
		else if (Event.Kind == EWorldEventKind::ErrandEnded && Event.Amount < 0.0f)
		{
			const FErrand* E = World.Errands.List.FindByPredicate([&Event](const FErrand& X) { return X.Id == Event.Count; });
			const FPerson* Leader = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
			if (!E || !Leader || E->Status != EErrandStatus::Failed || World.GetCurrentTurn() < E->Deadline) { return; }   // 只认到期没办成的
			if (XWModifiers::Apply(World, FModifierTarget::OfCiv(Leader->Civilization), TEXT("OverduePenalty"), 0.0f) > 0.0f && !XWRevenue::IsDocked(World, E->Leader)) { XWRevenue::DockPay(World, E->Leader); }
		}
	}
}
} // namespace XWEdicts
