// Copyright Epic Games, Inc. All Rights Reserved.

// 敕令：立刻结算的敕令、开差事、差事办完的结算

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
	/** 立刻结算的敕令分几组：没认出这道令 / 结算完由调用方记「办成」/ 已经自己收尾（调用方直接返回） */
	enum class EInstantEdictOutcome : uint8 { NotMine, Handled, Finished };

	/** 赏罚与恩宠：赏赐、赐安抚物、宠信、调解、爵位与封地、罚俸、追缴 */
	static EInstantEdictOutcome ExecuteRewardEdicts(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, FCivilizationHandle Civ, FPersonHandle King, int32& Count)
	{
		const FEdictParams& P = Params();
		const FName Id = Def.Id;
		if (Id == TEXT("Reward"))   // 赏赐金币：国库 → 他的个人持有；重赏发第二档
		{
			const bool bLarge = C.Slot == 1;
			XWHoldings::Transfer(World, PayerOf(World, Civ, C), FHolder::OfPerson(C.Target), EYieldType::Gold, bLarge ? P.RewardLarge : P.RewardSmall, TEXT("Reward"), King);
			Count = bLarge ? 2 : 1;
			KeepPromise(World, Civ, C.Target);
			if (bLarge) { TArray<FPersonHandle> Peers; Officials(World, Civ, C.Target, Peers); AddFrom(World, Peers, TEXT("Hatred"), C.Target, P.RewardEnvy, TEXT("RewardEnvy")); }   // 同僚嫉妒
		}
		else if (Id == TEXT("GrantAppeasement"))   // 赐安抚物：首都国库 → 带在他身上
		{
			if (!XWItems::MoveTo(World, C.Item, FItemLocation::HeldBy(C.Target))) { XWItems::MoveTo(World, C.Item, FItemLocation::InCity(World.GetCities().GetCapitalOf(Civ))); }
		}
		else if (Id == TEXT("Favor"))
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target), true, TEXT("Favor"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Hatred"), C.Target, P.FavorEnvy, TEXT("FavorEnvy"));   // 同僚嫉妒宠臣
		}
		else if (Id == TEXT("Mediate"))   // 调解：双方对对方仇恨、怨恨各 −MediateRelief，对王感恩 +MediateGratitude
		{
			const FPersonHandle B = C.People.Num() > 0 ? C.People[0] : FPersonHandle();
			for (const TPair<FPersonHandle, FPersonHandle>& Pair : { TPair<FPersonHandle, FPersonHandle>(C.Target, B), TPair<FPersonHandle, FPersonHandle>(B, C.Target) })
			{
				const FNetNode From = FNetNode::Of(Pair.Key), To = FNetNode::Of(Pair.Value);
				for (const TCHAR* Kind : { TEXT("Hatred") })   // 怨恨并进恨
				{
					const float Now = XWNetwork::Get(World, From, Kind, To);
					if (Now > 0.0f) { XWNetwork::Add(World, From, Kind, To, -FMath::Min(Now, P.MediateRelief), TEXT("Mediated")); }
				}
				XWNetwork::Add(World, From, TEXT("Gratitude"), FNetNode::Of(King), P.MediateGratitude, TEXT("Mediated"));
			}
		}
		else if (Id == TEXT("PromotePeer") || Id == TEXT("DemotePeer"))   // 晋爵、削爵
		{
			XWOffices::ChangePeerage(World, Civ, C.Target, Id == TEXT("PromotePeer") ? 1 : -1);
			if (Id == TEXT("PromotePeer") && C.bFlag) { XWOffices::SetHereditary(World, C.Target, true); }   // 晋爵时勾了世袭
		}
		else if (Id == TEXT("GrantHereditary"))   // 准世袭：只改世袭，不升爵
		{
			XWOffices::SetHereditary(World, C.Target, true);
		}
		else if (Id == TEXT("Enfeoff"))   // 分封：他当诸侯王、建诸侯国，迁进去当城主；已经有封地的并进去
		{
			XWOffices::EnfeoffTo(World, C.TargetCity, C.Target);
			if (C.bFlag || C.Source == ECommandSource::Rule) { XWOffices::SetHereditary(World, C.Target, true); }   // 封爵时勾了世袭；规则兜底的王封的都世袭
		}
		else if (Id == TEXT("ConfirmFiefHeir") || Id == TEXT("ReassignFief"))   // 准袭爵（只在案里准，不占次数）、改立袭爵（占一道）
		{
			XWOffices::InheritFief(World, C.TargetCity, C.Target);
		}
		else if (Id == TEXT("DockPay"))   // 罚俸：几年不领俸，他怨恨王
		{
			XWRevenue::DockPay(World, C.Target);
		}
		else if (Id == TEXT("Recover"))   // 追缴：查出的数里能追回多少追多少，他怨恨王
		{
			Count = FMath::RoundToInt(XWRevenue::Recover(World, C.Target));
		}
		else { return EInstantEdictOutcome::NotMine; }
		return EInstantEdictOutcome::Handled;
	}

	/** 城与婚事：拨款、营建、减免、内帑、准婚禁婚拆散、人质、密折 */
	static EInstantEdictOutcome ExecuteCityAndMarriageEdicts(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, FCivilizationHandle Civ, FPersonHandle King, int32& Count)
	{
		const FName Id = Def.Id;
		if (Id == TEXT("Subsidize"))   // 拨款：国库 → 那座城的库
		{
			XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfCity(C.TargetCity), EYieldType::Gold, C.Amount, TEXT("Subsidy"), King);
			XWRevenue::NoteSubsidy(World, C.TargetCity);
		}
		else if (Id == TEXT("AdoptPlan"))   // 采纳营建献策：献策那一份换成这座城的规划
		{
			XWCityPlans::AdoptProposed(World, C.TargetCity);
		}
		else if (Id == TEXT("Construct"))   // 营建：插到规划最前
		{
			XWCityPlans::Insert(World, C.TargetCity, PlanItemOf(C), 0);
		}
		else if (Id == TEXT("Remission"))   // 减免：这座城上交降一档几年（准了请示少交）
		{
			XWRevenue::GrantRemission(World, Civ, C.TargetCity);
		}
		else if (Id == TEXT("PrivyGrant"))   // 拨内帑：国库 → 王的个人持有
		{
			XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfPerson(King), EYieldType::Gold, C.Amount, TEXT("PrivyGrant"), King);
		}
		else if (Id == TEXT("PermitMarriage"))   // 准婚：婚俗挡着的恋人特许结婚；信禁止那位神的本国人看轻王
		{
			const FPersonHandle B = C.People[0];
			XWFamily::Wed(World, C.Target, B, true, TEXT("Permitted"));
			if (const FCivilization* CivData = World.GetEntities().FindCivilization(Civ))
			{
				for (FPersonHandle H : CivData->People)
				{
					const FPerson* Q = World.GetEntities().FindPerson(H);
					if (!Q || Q->IsMonster() || H == King || H == C.Target || H == B || !XWRomance::GodForbidsSameSex(World, Q->MainGod)) { continue; }
					XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(King), XWParams::Get<FRomanceParams>().PermitContempt, TEXT("PermitMarriage"));
				}
			}
		}
		else if (Id == TEXT("ForbidMarriage"))   // 禁婚：两人不能结婚
		{
			XWNetwork::SetLabel(World, FNetNode::Of(C.Target), TEXT("MarriageBanned"), FNetNode::Of(C.People[0]), true, TEXT("ForbidMarriage"));
		}
		else if (Id == TEXT("Separate"))   // 拆散：不拆身份，流放（Slot 0：迁到离另一方最远的本国城）或贬斥（Slot 1：撤职位）对象；两人照常怨恨王（挚爱更恨，走关系事件表）
		{
			const FPersonHandle B = C.People[0];
			if (C.Slot == 1) { XWOffices::Dismiss(World, C.Target, TEXT("Separated")); Count = 2; }
			else if (const FCityHandle Exile = ExileCity(World, Civ, C.Target, B); Exile.IsSet())
			{
				if (const FPerson* Exiled = World.GetEntities().FindPerson(C.Target); Exiled && Exiled->IsOnMap()) { XWMovement::TakePersonOffMap(World, C.Target); }
				World.GetCities().AddCitizen(Exile, C.Target, World.GetEntities());
				World.Errands.Walks.Remove(C.Target);
			}
		}
		else if (Id == TEXT("ReleaseHostage"))   // 放了人质：意愿那一项没了，畏惧退回去
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Hostage"), FNetNode::Of(C.Target), false, TEXT("ReleaseHostage"));
			XWNetwork::Add(World, FNetNode::Of(C.Target), TEXT("Fear"), FNetNode::Of(King), -XWParams::Get<FRomanceParams>().HostageFear, TEXT("ReleaseHostage"));
		}
		else if (Id == TEXT("GrantSecretMemorial"))   // 特许密折：他成了王的耳目，奏章直达
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Eyes"), FNetNode::Of(C.Target), true, TEXT("GrantSecretMemorial"));
		}
		else { return EInstantEdictOutcome::NotMine; }
		return EInstantEdictOutcome::Handled;
	}

	/** 处分与名分：失宠、降职、处死（自己记「办成」）、罢官、庆功、改元 */
	static EInstantEdictOutcome ExecuteDisciplineEdicts(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, FCivilizationHandle Civ, FPersonHandle King, int32& Count)
	{
		const FEdictParams& P = Params();
		const FName Id = Def.Id;
		if (Id == TEXT("Unfavor"))
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target), false, TEXT("Unfavor"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Contempt"), C.Target, P.DisgraceContempt, TEXT("Disgraced"));   // 失宠：同僚看轻他
		}
		else if (Id == TEXT("Demote"))
		{
			XWOffices::Demote(World, C.Target, TEXT("Demoted"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Fear"), King, P.DemoteFear, TEXT("Demoted"));   // 同僚怕王
			AddFrom(World, Peers, TEXT("Contempt"), C.Target, P.DisgraceContempt, TEXT("Disgraced"));   // 失宠：同僚看轻他
		}
		else if (Id == TEXT("Execute"))
		{
			TArray<FPersonHandle> Witness;   // 同僚与他城里的人怕王；吊唁的人恨王走死亡通知（凶手 = 王）
			Officials(World, Civ, C.Target, Witness);
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			for (FCityHandle CH : Cities)
			{
				const FCity* City = World.GetCities().Find(CH);
				if (City && City->Citizens.Contains(C.Target)) { for (FPersonHandle H : City->Citizens) { if (H != C.Target) { Witness.AddUnique(H); } } }
			}
			AddFrom(World, Witness, TEXT("Fear"), King, P.ExecuteFear, TEXT("Executed"));
			if (const FPeerageDef* Peer = XWOffices::FindPeerage(XWOffices::GetPeerRank(World, C.Target)); Peer && Peer->ExecuteRespect > 0.0f)   // 处死公、侯：本国人对王的尊敬额外 −
			{
				if (const FCivilization* CivData = World.GetEntities().FindCivilization(Civ))
				{
					const TArray<FPersonHandle> All = CivData->People;
					for (FPersonHandle H : All) { if (H != C.Target && H != King) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(King), -Peer->ExecuteRespect, TEXT("ExecutedPeer")); } }
				}
			}
			NoteDone(World, Def, C, 1);   // 先发（他还在注册表里）
			World.KillPerson(C.Target, King, TEXT("Executed"));
			return EInstantEdictOutcome::Finished;
		}
		else if (Id == TEXT("Dismiss"))   // 罢官（归判罪）：撤掉他所有的官，位子空出来；同僚怕王、看轻他
		{
			XWOffices::Dismiss(World, C.Target, TEXT("Dismissed"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Fear"), King, P.DemoteFear, TEXT("Dismissed"));
			AddFrom(World, Peers, TEXT("Contempt"), C.Target, P.DisgraceContempt, TEXT("Disgraced"));
		}
		else if (Id == TEXT("Celebrate"))   // 庆功：国库出钱办一场，本国人对王尊敬 +
		{
			XWAuthority::AddLegitimacy(World, Civ, P.CelebrateRespect, TEXT("Celebrate"));
		}
		else if (Id == TEXT("ChangeEra"))   // 改元：另起年号、名分 +
		{
			FCivEdictState& S = World.Edicts.Civs.FindOrAdd(Civ);
			S.ReignCount += 1;
			S.ReignStartTurn = World.GetCurrentTurn();
			S.ReignKing = King;
			XWAuthority::AddLegitimacy(World, Civ, P.ChangeEraLegitimacy, TEXT("ChangeEra"));
		}
		else { return EInstantEdictOutcome::NotMine; }
		return EInstantEdictOutcome::Handled;
	}

	/** 职守、改封、追授、考绩（自己记「办成」）、葬礼、释放、特赦、复爵、大赦 */
	static EInstantEdictOutcome ExecuteCourtEdicts(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, FCivilizationHandle Civ, FPersonHandle King, int32& Count)
	{
		const FEdictParams& P = Params();
		const FName Id = Def.Id;
		if (Id == TEXT("AssignDuty"))   // 指派专人：写职守（一种一位，前任自动撤）
		{
			XWNetwork::SetLabel(World, FNetNode::Of(C.Target), C.Ids[0], FNetNode::Of(Civ), true, TEXT("AssignDuty"));
		}
		else if (Id == TEXT("MoveFief"))   // 改封：按两城产出差感恩或记恨
		{
			float Diff = 0.0f;
			XWOffices::MoveFief(World, Civ, C.Target, C.TargetCity, Diff);
			const float Amount = FMath::Min(FMath::Abs(Diff) * P.MoveFiefScale, P.MoveFiefCap);
			if (Amount > 0.0f) { XWNetwork::Add(World, FNetNode::Of(C.Target), Diff >= 0.0f ? TEXT("Gratitude") : TEXT("Hatred"), FNetNode::Of(King), Amount, TEXT("MoveFief")); }
			Count = Diff >= 0.0f ? 1 : 2;
		}
		else if (Id == TEXT("PosthumousPeer"))   // 追授爵位：写故人档案；勾了世袭，长子女袭这一爵（没有封地；同封爵、晋爵的勾世袭）
		{
			if (FDeceasedRecord* R = World.Deceased.Find(C.Target)) { R->PosthumousRank = static_cast<uint8>(C.Slot); }
			if (C.bFlag)
			{
				if (const FPersonHandle Heir = XWOffices::GetEldestChild(World, C.Target, Civ); Heir.IsSet()) { XWOffices::GrantTitle(World, Civ, Heir, C.Slot); }
			}
		}
		else if (Id == TEXT("PromoteFirst"))   // 优先晋升：点名，首都库的叶子先给他（规则兜底的晋升挑人读）
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), PromoteFirstKind, FNetNode::Of(C.Target), true, TEXT("PromoteFirst"));
		}
		else if (Id == TEXT("Evaluate"))   // 考绩：每人出档（王改了的照王的），升一品、留任或罢官；记考评；每人各发一条「办成」（Count 1 上 · 0 中 · 2 下）
		{
			for (int32 I = 0; I < C.People.Num(); ++I)
			{
				const FPersonHandle H = C.People[I];
				const FName Verdict = C.Ids.IsValidIndex(I) && !C.Ids[I].IsNone() ? C.Ids[I] : ProposeEvaluation(World, H);
				int32 Mark = 0;
				if (Verdict == TEXT("Up")) { PromoteOneGrade(World, Civ, H); Mark = 1; XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalGood")); }
				else if (Verdict == TEXT("Dismiss")) { XWOffices::Dismiss(World, H, TEXT("Evaluated")); Mark = 2; XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalPoor")); }
				else { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalFair")); }
				Note(World, EWorldEventKind::EdictDone, Civ, Id, H, FPersonHandle(), FCivilizationHandle(), FCityHandle(), Mark);
			}
			return EInstantEdictOutcome::Finished;
		}
		else if (Id == TEXT("Funeral"))   // 赐葬礼：写故人档案（金币照表扣）；家族与生前好友的感念走事件表
		{
			if (FDeceasedRecord* R = World.Deceased.Find(C.Target)) { R->bFuneral = true; }
		}
		else if (Id == TEXT("Release"))   // 释放：照「释放囚徒」本国人那一支（他仍记着下狱那回）
		{
			Count = XWCaptives::Execute(World, TEXT("ReleaseCaptive"), C, Civ);
		}
		else if (Id == TEXT("Pardon"))   // 特赦：放出、罚俸停、追缴的数清掉；感恩与「蒙赦」走事件表
		{
			if (IsOwnPrisoner(World, Civ, C.Target)) { XWCaptives::Free(World, C.Target, TEXT("Pardoned"), XWCaptives::GetPrison(World, C.Target)); }
			XWRevenue::Pardon(World, C.Target, true);
		}
		else if (Id == TEXT("RestorePeer"))   // 恢复爵位：还一等；封地另走封赏
		{
			XWOffices::RestorePeerage(World, Civ, C.Target);
		}
		else if (Id == TEXT("Amnesty"))   // 大赦（补结算）：一座城（TargetCity）或全国，黯影地牢里的本国人放出、罚俸停；关系照旧走事件表
		{
			TArray<FCityHandle> Cities;
			if (C.TargetCity.IsSet()) { Cities.Add(C.TargetCity); } else { World.GetCities().GetCitiesOf(Civ, Cities); }
			for (FCityHandle City : Cities)
			{
				TArray<FPersonHandle> Held;
				XWCaptives::GetCaptivesIn(World, City, Held);
				for (FPersonHandle H : Held) { if (IsOwnPrisoner(World, Civ, H)) { XWCaptives::Free(World, H, TEXT("Amnesty"), City); ++Count; } }
				XWRevenue::NoteAmnesty(World, City, World.GetCurrentTurn() + FMath::CeilToInt(Params().AmnestyYears * TurnsPerYear(World)));   // 民心回暖
			}
			if (const FCivilization* CivData = World.GetEntities().FindCivilization(Civ))
			{
				const TArray<FPersonHandle> All = CivData->People;
				for (FPersonHandle H : All)
				{
					if (!XWRevenue::IsDocked(World, H)) { continue; }
					if (C.TargetCity.IsSet() && World.GetCities().GetCityOf(H) != C.TargetCity) { continue; }
					XWRevenue::Pardon(World, H, false);
				}
			}
		}
		else { return EInstantEdictOutcome::NotMine; }
		return EInstantEdictOutcome::Handled;
	}

	/** 差事办成的结算（一）：历练、收买、监视、扶植代理人、谣言、私情、美人计 */
	static EInstantEdictOutcome SettleIntrigueErrand(FXWWorld& World, const FErrand* E, FName Id, int32 Grade, int32& Count, FPersonHandle Target, const FPerson* TargetP, FCivilizationHandle TargetCiv,
		FPersonHandle KingH, FCivilizationHandle Civ, const FEdictParams& P, bool bExpose)
	{
		if (Id == TEXT("Training"))   // 历练：最高的两项四维按评价 +1 / +2 / +3
		{
			if (FPerson* L = World.GetEntities().FindPerson(E->Leader))
			{
				TArray<EAttribute> Order = { EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
				Order.StableSort([L](EAttribute A, EAttribute B) { return L->Attributes.Get(A) > L->Attributes.Get(B); });
				const float Raw = static_cast<float>(FMath::Clamp(Grade, 1, 3));
				L->Attributes.AddBonus(Order[0], Raw);
				L->Attributes.AddBonus(Order[1], Raw);
			}
		}
		else if (Id == TEXT("Bribe") && TargetP)   // 收买：钱到他手里、王握他把柄
		{
			XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfPerson(Target), EYieldType::Gold, E->GrantGold, TEXT("Bribe"), E->Leader, true);
		}
		else if (Id == TEXT("Watch") && TargetP)   // 监视：他的私情、派系成员身份成了王的把柄（他瞒过的奏章由巡查查）
		{
			const bool bAffair = XWRomance::HasSecretRomance(World, Target);   // 私情：婚外情、露水情缘、禁忌之恋
			const bool bFaction = XWFactions::FindFactionOf(World, Target) != INDEX_NONE;
			if (bAffair || bFaction) { XWNetwork::SetLabel(World, FNetNode::Of(KingH), TEXT("Leverage"), FNetNode::Of(Target), true, TEXT("Watch")); }
			Count = (bAffair || bFaction) ? 2 : 1;
		}
		else if (Id == TEXT("Proxy") && TargetP)   // 扶植代理人：他感恩王；在他国里以他为头领起一个拥立派系，亲友里对他们王不满的入
		{
			XWNetwork::Add(World, FNetNode::Of(Target), TEXT("Gratitude"), FNetNode::Of(KingH), XWParams::Get<FFactionParams>().ProxyGratitude, TEXT("Proxy"));
			if (const int32 Org = XWFactions::Found(World, TargetP->Civilization, Target, Target, TEXT("Proxy")); Org != INDEX_NONE) { XWFactions::RecruitAround(World, Org, Target); }
		}
		else if (Id == TEXT("Rumor") && !TargetP && TargetCiv.IsSet())   // 散布谣言抹黑一国：认识它的国家对它关系值降
		{
			TArray<FCivilizationHandle> Civs;
			World.GetEntities().GetAllCivilizations(Civs);
			for (FCivilizationHandle Other : Civs)
			{
				if (Other == TargetCiv || !XWNetwork::HasLabel(World, FNetNode::Of(Other), TEXT("Met"), FNetNode::Of(TargetCiv))) { continue; }
				XWRelations::AddOpinion(World, Other, TargetCiv, EOpinionSource::Slandered, -P.ExposedRelation * 0.5f);
			}
		}
		else if (Id == TEXT("Scandal"))   // 有私情才有结果（婚外情、露水情缘、禁忌之恋）：揭发 = 配偶发现、禁忌之恋败露；压下 = 王握把柄
		{
			if (!TargetP || !XWRomance::HasSecretRomance(World, Target)) { return EInstantEdictOutcome::Finished; }
			Count = bExpose ? 1 : 2;
			if (bExpose) { XWRomance::ExposeSecretRomance(World, Target); }
		}
		else if (Id == TEXT("Honeytrap") && TargetP)   // 美人计：对象爱上承办人、王握他把柄、那国的情报层 +1
		{
			const FRomanceParams& RP = XWParams::Get<FRomanceParams>();
			XWNetwork::Add(World, FNetNode::Of(Target), TEXT("Love"), FNetNode::Of(E->Leader), RP.HoneytrapLove, TEXT("Honeytrap"), FNetNode::Of(E->Leader));
			XWNetwork::SetLabel(World, FNetNode::Of(KingH), TEXT("Leverage"), FNetNode::Of(Target), true, TEXT("Honeytrap"));
			if (FCivilizationKnowledge* Knowledge = World.GetKnowledgeSystemMutable().Find(Civ); Knowledge && TargetCiv.IsSet())
			{
				const int32 Now = FMath::Max(static_cast<int32>(Knowledge->GetIntelGrant(TargetCiv)), static_cast<int32>(XWDiplomacy::GetIntelLevel(World, Civ, TargetCiv)));
				Knowledge->SetIntelGrant(TargetCiv, static_cast<EIntelLayer>(FMath::Min(Now + 1, static_cast<int32>(EIntelLayer::Num) - 1)));
			}
		}
		else { return EInstantEdictOutcome::NotMine; }
		return EInstantEdictOutcome::Handled;
	}

	/** 差事办成的结算（二）：赈灾、采买、巡察一事（自己记「办成」）、以情为质 */
	static EInstantEdictOutcome SettleSupplyErrand(FXWWorld& World, const FErrand* E, FName Id, int32& Count, FPersonHandle Target, const FPerson* TargetP, FCivilizationHandle TargetCiv, FCityHandle TargetCity,
		FPersonHandle KingH, FCivilizationHandle Civ, const FEdictParams& P, FName Goods, int32 CaseThread)
	{
		if (Id == TEXT("Relief"))   // 赈灾：退回国库的那一份交给那座城，那座城几年里安宁加一些；队长扣下的记进那座城今年的年账（巡察照年账查）
		{
			const float Rate = FMath::Clamp(XWRevenue::GetGraftRate(World, E->Leader), 0.0f, 1.0f);
			const float Graft = E->GrantGold * Rate;
			const float Arrived = FMath::Min(E->GrantGold - Graft, XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold));
			if (Arrived > 0.0f) { XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfCity(TargetCity), EYieldType::Gold, Arrived, TEXT("Relief"), E->Leader); }
			XWRevenue::NoteGraft(World, TargetCity, E->Leader, Graft);
			XWRevenue::NoteRelief(World, TargetCity, World.GetCurrentTurn() + FMath::CeilToInt(P.ReliefYears * TurnsPerYear(World)));
		}
		else if (Id == TEXT("Purchase"))   // 采买：王用国库在那座城的集市买，花到预算为止（预算 = 退回国库的那一份）；那座城开拍卖会的话代出价；队长扣下的同赈灾
		{
			const float Rate = FMath::Clamp(XWRevenue::GetGraftRate(World, E->Leader), 0.0f, 1.0f);
			const float Graft = E->GrantGold * Rate;
			XWRevenue::NoteGraft(World, TargetCity, E->Leader, Graft);
			Count = XWMarket::BuyFor(World, KingH, TargetCity, Goods, E->GrantGold - Graft);
		}
		else if (Id == TEXT("InspectCase"))   // 巡察一事：文书骨架对事实走案卷那边（Amount = 案号）
		{
			Note(World, EWorldEventKind::EdictDone, Civ, Id, E->Leader, FPersonHandle(), FCivilizationHandle(), FCityHandle(), Count, static_cast<float>(CaseThread));
			return EInstantEdictOutcome::Finished;
		}
		else if (Id == TEXT("Hostage") && TargetP)   // 以情为质：扣住他最在乎的人（还在本国城里才扣得住）
		{
			const FPersonHandle Held = XWRomance::GetMostCherished(World, Target);
			const FCity* Where = World.GetCities().Find(World.GetCities().GetCityOf(Held));
			if (!Held.IsSet() || !Where || Where->Civilization != Civ) { return EInstantEdictOutcome::Finished; }
			XWNetwork::SetLabel(World, FNetNode::Of(KingH), TEXT("Hostage"), FNetNode::Of(Target), true, TEXT("Hostage"));
			Note(World, EWorldEventKind::EdictDone, Civ, Id, Target, Held, TargetCiv, TargetCity, Count);
			return EInstantEdictOutcome::Finished;
		}
		else { return EInstantEdictOutcome::NotMine; }
		return EInstantEdictOutcome::Handled;
	}

	// --- 立刻结算的敕令 -----------------------------------------------------------

	void ExecuteInstant(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FName Id = Def.Id;
		int32 Count = 1;
		if (XWPacts::Handles(Id)) { Count = XWPacts::Execute(World, Id, C, Civ); }   // 外交的盟约
		else if (XWCaptives::Handles(Id)) { Count = XWCaptives::Execute(World, Id, C, Civ); }   // 囚的处置、下狱、劫掠、屠城
		else
		{
			EInstantEdictOutcome Outcome = ExecuteRewardEdicts(World, Def, C, Civ, King, Count);
			if (Outcome == EInstantEdictOutcome::NotMine) { Outcome = ExecuteCityAndMarriageEdicts(World, Def, C, Civ, King, Count); }
			if (Outcome == EInstantEdictOutcome::NotMine) { Outcome = ExecuteDisciplineEdicts(World, Def, C, Civ, King, Count); }
			if (Outcome == EInstantEdictOutcome::NotMine) { Outcome = ExecuteCourtEdicts(World, Def, C, Civ, King, Count); }
			if (Outcome == EInstantEdictOutcome::Finished) { return; }
		}
		NoteDone(World, Def, C, Count);
	}

	// --- 差事结算的敕令------------------------------------------------

	int32 StartErrand(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		FErrandOrder Order;
		Order.Kind = Def.ErrandKind;
		Order.Issuer = FNetNode::Of(World.GetRulerOf(Civ));
		Order.Beneficiary = FHolder::Treasury(Civ);
		Order.Leader = C.Actor;
		Order.Members = C.People;
		Order.Goal = Def.Id;
		Order.Delegate = C.Delegate;   // 经手人
		if (Def.Id == TEXT("Scandal")) { Order.Goal = C.bFlag ? FName(TEXT("Scandal.Expose")) : FName(TEXT("Scandal.Suppress")); }
		if (C.TargetCity.IsSet())
		{
			Order.Target = FNetNode::Of(C.TargetCity);
			if (const FCity* City = World.GetCities().Find(C.TargetCity)) { Order.TargetTile = City->CenterTile; }
		}
		else if (C.Target.IsSet()) { Order.Target = FNetNode::Of(C.Target); }
		else if (C.TargetCiv.IsSet()) { Order.Target = FNetNode::Of(C.TargetCiv); }
		if (Def.bHarms && C.Target.IsSet())   // 背誓：结义的人当了对另一方下坏事敕令的承办人
		{
			XWRomance::BreakOath(World, C.Actor, C.Target);
			for (FPersonHandle M : C.People) { XWRomance::BreakOath(World, M, C.Target); }
		}
		Order.GrantFrom = Def.Id == TEXT("Bribe") ? PayerOf(World, Civ, C) : FHolder::Treasury(Civ);   // 收买可以从内帑出
		if (Def.Id == TEXT("Bribe")) { Order.GrantGold = C.Amount; }
		if (Def.Id == TEXT("Explore")) { Order.TargetTile = C.Tile; }   // 探索点：探索那边接到这桩差事、按剩下的章数改期限、带队走过去
		if (Def.Id == TEXT("Training")) { Order.GrantDivinity = C.Amount; }
		if (Def.Id == TEXT("Relief") || Def.Id == TEXT("Purchase")) { Order.GrantGold = C.Amount; }   // 押运、采买的钱交给承办人，办完剩下的照差事退回（他贪的那一份照队长贪率扣下）
		if (Def.Id == TEXT("Purchase")) { Order.Goal = FName(*(FString(TEXT("Purchase.")) + C.Ids[0].ToString())); }   // 买什么记在目标里
		if (Def.Id == TEXT("InspectCase"))   // 巡察一事：案号记在目标里；下了就算查过（一卷案只查一次）
		{
			Order.Goal = FName(*FString::Printf(TEXT("InspectCase.%d"), C.Slot));
			if (FDocCase* Case = World.Documents.Cases.FindByPredicate([&C](const FDocCase& X) { return X.Thread == C.Slot; })) { Case->InspectedTurn = World.GetCurrentTurn(); }
		}
		Order.Case = C.Case != INDEX_NONE ? C.Case : Def.Id == TEXT("InspectCase") ? C.Slot : INDEX_NONE;   // 出自哪卷案：禀报归回那一卷
		if (C.Deadline > 0) { Order.Turns = C.Deadline * TurnsPerYear(World); }   // 旨意单的期限（年）
		return XWErrands::Start(World, Order);
	}

	/** 差事结束：按敕令结算（Goal = 敕令 Id） */
	void OnErrandEnded(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::ErrandEnded) { return; }
		const FErrand* E = XWErrands::Find(World, Event.Count);
		if (!E) { return; }
		const FString GoalText = E->Goal.ToString();
		FName EdictId = E->Goal;
		bool bExpose = false;
		if (GoalText.StartsWith(TEXT("Scandal."))) { EdictId = TEXT("Scandal"); bExpose = GoalText == TEXT("Scandal.Expose"); }
		FName Goods;
		int32 CaseThread = INDEX_NONE;
		if (GoalText.StartsWith(TEXT("Purchase."))) { EdictId = TEXT("Purchase"); Goods = FName(*GoalText.RightChop(9)); }
		if (GoalText.StartsWith(TEXT("InspectCase."))) { EdictId = TEXT("InspectCase"); CaseThread = FCString::Atoi(*GoalText.RightChop(12)); }
		const FEdictDef* Def = Find(EdictId);
		if (!Def || Def->Settle != EEdictSettle::Errand) { return; }
		const FEdictParams& P = Params();
		const FPersonHandle KingH = E->Issuer.AsPerson();
		const FPerson* KingP = World.GetEntities().FindPerson(KingH);
		const FCivilizationHandle Civ = KingP ? KingP->Civilization : FCivilizationHandle();
		const FPersonHandle Target = E->Target.AsPerson();
		const FCityHandle TargetCity = E->Target.AsCity();
		const FPerson* TargetP = World.GetEntities().FindPerson(Target);
		FCivilizationHandle TargetCiv = E->Target.AsCivilization();
		if (TargetP) { TargetCiv = TargetP->Civilization; }
		if (const FCity* City = World.GetCities().Find(TargetCity)) { TargetCiv = City->Civilization; }

		if (Event.Amount < 0.0f)   // 没办成；暗中的败露满了就是密谕泄露
		{
			const FErrandKindDef* Kind = XWErrands::FindKind(E->Kind);
			if (Kind && Kind->bSecret && E->Exposures > 0)
			{
				if (TargetP) { XWNetwork::Add(World, FNetNode::Of(Target), TEXT("Hatred"), FNetNode::Of(KingH), P.ExposedHatred, TEXT("EdictExposed")); }
				if (TargetCiv.IsSet() && TargetCiv != Civ) { XWRelations::AddOpinion(World, TargetCiv, Civ, EOpinionSource::PlotExposed, -P.ExposedRelation); }   // 坏账传负数（传正数会被夹成 0）
				TArray<FPersonHandle> Peers;   // 本国二级职位的人对王尊敬降（王的精力与威望卡「恩掉：密谕泄露」）
				Officials(World, Civ, KingH, Peers);
				AddFrom(World, Peers, TEXT("Respect"), KingH, -P.ExposedRespect, TEXT("EdictExposed"));
				Note(World, EWorldEventKind::EdictExposed, Civ, Def->Id, Target, E->Leader, TargetCiv, TargetCity);
			}
			return;
		}
		const int32 Grade = static_cast<int32>(Event.Amount);   // 0 普通 … 3 完美
		int32 Count = Grade + 1;
		const FName Id = Def->Id;
		EInstantEdictOutcome Outcome = SettleIntrigueErrand(World, E, Id, Grade, Count, Target, TargetP, TargetCiv, KingH, Civ, P, bExpose);
		if (Outcome == EInstantEdictOutcome::NotMine) { Outcome = SettleSupplyErrand(World, E, Id, Count, Target, TargetP, TargetCiv, TargetCity, KingH, Civ, P, Goods, CaseThread); }
		if (Outcome == EInstantEdictOutcome::Finished) { return; }
		Note(World, EWorldEventKind::EdictDone, Civ, Id, Target.IsSet() ? Target : E->Leader, Target.IsSet() ? Target : FPersonHandle(), TargetCiv, TargetCity, Count);
	}
}
} // namespace XWEdicts
