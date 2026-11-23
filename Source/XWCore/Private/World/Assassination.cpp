// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Assassination.h"

#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Hex/HexGrid.h"
#include "World/Captives.h"
#include "World/Combat.h"
#include "World/Errands.h"
#include "World/MoveOrders.h"
#include "World/Network.h"
#include "World/Holdings.h"
#include "World/Aging.h"
#include "World/Offices.h"
#include "World/RegimeTypes.h"
#include "World/WorldEvents.h"
#include "World/Disasters.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/Interests.h"
#include "Entity/GodTypes.h"
#include "Entity/GodRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/Personality.h"
#include "World/AIRules.h"
#include "Core/XWLog.h"

namespace
{
	const FAssassinParams& AP() { return XWParams::Get<FAssassinParams>(); }

	const FName AssassinateKind(TEXT("Assassinate"));

	/** 目标现在在哪一格（在城里 = 市中心） */
	int32 TargetTile(const FXWWorld& World, FPersonHandle Target)
	{
		const FPerson* T = World.GetEntities().FindPerson(Target);
		if (!T) { return INDEX_NONE; }
		if (T->IsOnMap()) { return T->TileIndex; }
		const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(Target));
		return City ? City->CenterTile : INDEX_NONE;
	}

	bool Stands(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->IsStanding() && !XWCaptives::IsCaptive(World, H);
	}

	/** 目标身边的护卫：同城（或同一格附近）本国二级以上职位的人、结义、挚爱 */
	void Guards(const FXWWorld& World, FPersonHandle Target, TArray<FPersonHandle>& Out)
	{
		const FPerson* T = World.GetEntities().FindPerson(Target);
		if (!T) { return; }
		const FCityHandle In = World.GetCities().GetCityOf(Target);
		const int32 Tile = TargetTile(World, Target);
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (H == Target || !P.IsStanding() || P.IsMonster() || Out.Num() >= AP().MaxGuards) { return; }
			const bool bNear = In.IsSet() ? World.GetCities().GetCityOf(H) == In : (P.IsOnMap() && World.GetGrid().GetDistance(P.TileIndex, Tile) <= 1);
			if (!bNear) { return; }
			const FOfficeDef* Office = P.Civilization == T->Civilization ? XWOffices::GetOffice(World, H) : nullptr;
			const bool bBond = XWNetwork::HasLabel(World, FNetNode::Of(H), TEXT("SwornSibling"), FNetNode::Of(Target)) || XWNetwork::HasLabel(World, FNetNode::Of(H), TEXT("Soulmate"), FNetNode::Of(Target));
			if ((Office && XWOffices::IsKingLevel(*Office)) || bBond) { Out.Add(H); }
		});
	}

	/** 打一下：A 打 B，B 身前还有站着的护卫就打护卫（援护） */
	void Hit(FXWWorld& World, FPersonHandle A, FPersonHandle B)
	{
		if (!Stands(World, A) || !Stands(World, B)) { return; }
		const float Damage = XWCombat::ComputeHit(World, A, B, 1.0f, /*bStrategy*/ false);
		XWCombat::ApplyHit(World, A, B, Damage);
	}

	void OnFactionEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::FactionBacklash || !Event.Civ.IsSet() || !Event.Person.IsSet() || Event.Id.IsNone()) { return; }
		XWAssassins::TryFactionPlot(World, Event.Person, Event.Civ, Event.Amount);
	}

	FXWEventListenerRegistrar GAssassinListener(&OnFactionEvent, nullptr);

	const FName PrivatePlotGoal(TEXT("PrivatePlot"));

	/** 私下暗害败露：差事结束时露过（动手失手也算露了），被暗害的一方恨他，他的王不再信他；只结一次 */
	void OnPlotExposed(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::ErrandEnded || Event.Id != AssassinateKind) { return; }
		const FErrand* E = XWErrands::Find(World, Event.Count);
		const FPerson* Plotter = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
		if (!E || E->Goal != PrivatePlotGoal || E->Exposures <= 0 || !Plotter) { return; }
		XWNetwork::Add(World, E->Target, TEXT("Hatred"), FNetNode::Of(E->Leader), AP().PrivatePlotExposedHatred, TEXT("PrivatePlot"));
		const FPersonHandle King = Plotter->Civilization.IsSet() ? World.GetRulerOf(Plotter->Civilization) : FPersonHandle();
		if (King.IsSet() && King != E->Leader) { XWNetwork::Add(World, FNetNode::Of(King), TEXT("Trust"), FNetNode::Of(E->Leader), -AP().PrivatePlotExposedTrust, TEXT("PrivatePlot")); }
	}

	FXWEventListenerRegistrar GPlotListener(&OnPlotExposed, nullptr);
}

namespace XWAssassins
{

bool Strike(FXWWorld& World, int32 ErrandId)
{
	const FErrand* E = XWErrands::Find(World, ErrandId);
	if (!E || E->Status != EErrandStatus::Active) { return false; }
	const FPersonHandle Target = E->Target.AsPerson();
	TArray<FPersonHandle> Killers;
	if (Stands(World, E->Leader)) { Killers.Add(E->Leader); }
	for (FPersonHandle M : E->Members) { if (Stands(World, M)) { Killers.Add(M); } }
	const FPerson* T = World.GetEntities().FindPerson(Target);
	if (!T || Killers.Num() == 0) { XWErrands::Finish(World, ErrandId, false); return false; }
	TArray<FPersonHandle> Shield;
	Guards(World, Target, Shield);
	const FPersonHandle Leader = E->Leader;
	for (int32 Round = 0; Round < FMath::Max(1, AP().Rounds); ++Round)
	{
		for (FPersonHandle K : Killers)   // 刺客先手：护卫站着就先打护卫
		{
			FPersonHandle Victim = Target;
			for (FPersonHandle G : Shield) { if (Stands(World, G)) { Victim = G; break; } }
			Hit(World, K, Victim);
		}
		if (!Stands(World, Target)) { break; }
		TArray<FPersonHandle> Defenders = Shield;
		Defenders.Insert(Target, 0);
		for (FPersonHandle D : Defenders)   // 还手：打第一个站着的刺客
		{
			for (FPersonHandle K : Killers) { if (Stands(World, K)) { Hit(World, D, K); break; } }
		}
		if (!Killers.ContainsByPredicate([&World](FPersonHandle K) { return Stands(World, K); })) { break; }
	}
	const bool bDone = World.GetEntities().FindPerson(Target) && !Stands(World, Target);
	FCityHandle Jail = World.GetCities().GetCityOf(Target);
	if (!Jail.IsSet()) { Jail = World.GetCities().GetCapitalOf(T->Civilization); }
	const FCivilizationHandle TargetCiv = T->Civilization;
	for (FPersonHandle K : Killers)   // 倒下的刺客成了目标那国的囚
	{
		const FPerson* P = World.GetEntities().FindPerson(K);
		if (P && P->IsIncapacitated() && Jail.IsSet() && TargetCiv.IsSet()) { XWCaptives::Imprison(World, K, Jail, TEXT("CaughtAssassin"), Target); }
	}
	if (bDone)
	{
		World.KillPerson(Target, Leader, TEXT("Assassinated"));
		XWErrands::Finish(World, ErrandId, true);
		return true;
	}
	XWErrands::Expose(World, ErrandId);   // 没办成就是露了
	XWErrands::Finish(World, ErrandId, false);
	return false;
}

void TickTurn(FXWWorld& World)
{
	TArray<int32> Ids;
	for (const FErrand& E : World.Errands.List) { if (E.Status == EErrandStatus::Active && E.Kind == AssassinateKind) { Ids.Add(E.Id); } }
	for (int32 Id : Ids)
	{
		const FErrand* E = XWErrands::Find(World, Id);
		if (!E) { continue; }
		const int32 Goal = TargetTile(World, E->Target.AsPerson());
		if (Goal == INDEX_NONE) { XWErrands::Finish(World, Id, false); continue; }   // 目标死了或不见了
		const FPersonHandle Leader = E->Leader;
		if (World.GetCities().GetCityOf(Leader).IsSet()) { XWMovement::LeaveCity(World, Leader); }
		const FPerson* L = World.GetEntities().FindPerson(Leader);
		if (!L || !L->IsOnMap() || !L->IsStanding() || XWCaptives::IsCaptive(World, Leader)) { continue; }
		if (World.GetGrid().GetDistance(L->TileIndex, Goal) <= 1) { Strike(World, Id); continue; }
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(Goal, Ring);
		int32 Best = INDEX_NONE, BestD = MAX_int32;
		for (int32 T : Ring)
		{
			const int32 D = World.GetGrid().GetDistance(T, L->TileIndex);
			if (D < BestD && XWMoveOrders::Plan(World, Leader, T).bOk) { BestD = D; Best = T; }
		}
		if (Best != INDEX_NONE) { XWMoveOrders::GoTo(World, Leader, Best); }
		L = World.GetEntities().FindPerson(Leader);
		if (L && L->IsOnMap() && World.GetGrid().GetDistance(L->TileIndex, Goal) <= 1) { Strike(World, Id); }
	}
}

bool TryFactionPlot(FXWWorld& World, FPersonHandle Leader, FCivilizationHandle Civ, float Strength)
{
	const FPersonHandle Hero = World.GetProtagonist();
	const FPerson* L = World.GetEntities().FindPerson(Leader);
	if (!World.IsPlayerControlled(Civ) || !Hero.IsSet() || !L || L->Civilization != Civ || Strength < AP().FactionPlotStrength || XWErrands::IsBusy(World, Leader)) { return false; }
	FErrandOrder Order;
	Order.Kind = AssassinateKind;
	Order.Issuer = FNetNode::Of(Leader);
	Order.Beneficiary = FHolder::OfPerson(Leader);
	Order.Leader = Leader;
	Order.Target = FNetNode::Of(Hero);
	Order.Goal = TEXT("FactionPlot");
	const bool bOk = XWErrands::Start(World, Order) != INDEX_NONE;
	if (bOk) { UE_LOG(LogXWCore, Log, TEXT("[XW.Assassination] %s plots against the protagonist"), *L->Name); }
	return bOk;
}

namespace
{
	/** 「在乎他的人」有几个（亲人、恋人、挚友、朋友、好感过线；只看对他有关系的人，便宜的估法） */
	int32 CountCarers(const FXWWorld& World, FPersonHandle Who, FPersonHandle Except)
	{
		const TArray<FNetNode>* Inbound = World.Network.Inbound.Find(FNetNode::Of(Who));
		int32 N = 0;
		if (Inbound)
		{
			for (const FNetNode& S : *Inbound)
			{
				if (S.Kind == ENetNodeKind::Person && S.AsPerson() != Except && XWNetwork::Cares(World, S.AsPerson(), Who, 50.0f)) { ++N; }
			}
		}
		return N;
	}

	bool PathwaysFeud(FName A, FName B)
	{
		if (A.IsNone() || B.IsNone()) { return false; }
		const FString SA = A.ToString(), SB = B.ToString();
		for (const FPantheonRelation& R : XWPantheonContent::GetRelations())
		{
			if (!R.bNear && ((R.A == SA && R.B == SB) || (R.A == SB && R.B == SA))) { return true; }
		}
		return false;
	}

	/**
	 * 求注视的人挑谁暗害（从关系网络出发）：分 = 预计这位神给的注视 − 关系代价。
	 * 注视：亲友的悲痛（在乎他的人 × 40 × 权重）、外邦的悲痛（死者是外国人）、宿敌信徒的仇恨（死者主信和这位神刻意拉远的神）、自身的绝望（死者是他在乎的人：愧疚绝望 60）；
	 * 代价 = 他对那人的好感（在乎的至少 50）× 念旧情 × `GazeCareCost`。候选：本国的人、身在本国领土上的外国人；王、主角、未成年、怪物不挑
	 */
	FPersonHandle PickGazeVictim(const FXWWorld& World, FPersonHandle H, FGodHandle God)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FGod* G = World.GetGods().Find(God);
		if (!P || !G) { return FPersonHandle(); }
		auto Love = [&World, God](const TCHAR* Id) { const int32 I = XWInterests::Find(Id); return !ensureMsgf(I != INDEX_NONE, TEXT("[XW.Assassination] unknown interest %s"), Id) ? 0.0f : XWNetwork::Get(World, FNetNode::Of(God), TEXT("Desire"), FNetNode::OfInterest(I)); };
		const float WGrief = Love(TEXT("Change.Grief")), WForeign = Love(TEXT("Change.GriefForeign")), WRival = Love(TEXT("Change.RivalHatred")), WDespair = Love(TEXT("Change.OwnDespair"));
		if (WGrief <= 0.0f && WForeign <= 0.0f && WRival <= 0.0f && WDespair <= 0.0f) { return FPersonHandle(); }
		const float CareCost = XWAIRules::GetThreshold(TEXT("GazeCareCost")) * XWPersonality::GetTrait(P->Personality, ETendency::Warmth);
		// 候选（便宜的先筛，规则兜底的性能第 3 条）：他那座城的市民、他在乎的人、身在本国领土上的外国人
		TArray<FPersonHandle> Pool;
		if (const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(H))) { Pool.Append(Home->Citizens); }
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
		{
			for (const FRelationTie& T : Book->Ties) { if (T.Target.Kind == ENetNodeKind::Person && XWNetwork::Cares(World, H, T.Target.AsPerson(), 50.0f)) { Pool.AddUnique(T.Target.AsPerson()); } }
		}
		if (WForeign > 0.0f || WRival > 0.0f)
		{
			World.GetEntities().ForEachPerson([&](FPersonHandle V, const FPerson& Q)
			{
				if (Q.IsMonster() || !Q.IsOnMap() || Q.Civilization == P->Civilization) { return; }
				const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(Q.TileIndex));
				if (Owner && Owner->Civilization == P->Civilization) { Pool.AddUnique(V); }
			});
		}
		FPersonHandle Best;
		float BestScore = XWAIRules::GetThreshold(TEXT("GazePlotMin"));
		for (FPersonHandle V : Pool)   // 城的名单序、关系簿序、注册表序：确定
		{
			const FPerson* QP = World.GetEntities().FindPerson(V);
			if (!QP) { continue; }
			const FPerson& Q = *QP;
			if (V == H || Q.IsMonster() || Q.bProtagonist || !Q.IsStanding() || !XWLifeStage::IsAdult(Q) || (Q.Civilization.IsSet() && World.GetRulerOf(Q.Civilization) == V)) { continue; }
			const bool bForeign = Q.Civilization != P->Civilization;
			const bool bCares = XWNetwork::Cares(World, H, V, 50.0f);
			const float Carers = static_cast<float>(CountCarers(World, V, H));
			const FGod* Theirs = Q.MainGod.IsSet() ? World.GetGods().Find(Q.MainGod) : nullptr;
			float Gain = WGrief * 40.0f * Carers;
			if (bForeign) { Gain += WForeign * 40.0f * Carers; }
			if (Theirs && PathwaysFeud(Theirs->Pathway, G->Pathway)) { Gain += WRival * 40.0f * Carers; }
			if (bCares) { Gain += WDespair * 60.0f; }
			const float Care = FMath::Max(XWNetwork::Get(World, FNetNode::Of(H), TEXT("Affection"), FNetNode::Of(V)), bCares ? 50.0f : 0.0f);
			const float Score = Gain - Care * CareCost;
			if (Score > BestScore) { Best = V; BestScore = Score; }
		}
		return Best;
	}
}

bool TryPrivatePlot(FXWWorld& World, FPersonHandle Plotter, FPersonHandle Victim)
{
	const FPerson* P = World.GetEntities().FindPerson(Plotter);
	const FPerson* V = World.GetEntities().FindPerson(Victim);
	if (!P || !V || P->bProtagonist || P->IsMonster() || !P->IsStanding() || Plotter == Victim || XWErrands::IsBusy(World, Plotter)) { return false; }
	const FHolder Purse = FHolder::OfPerson(Plotter);
	if (XWHoldings::Get(World, Purse, EYieldType::Gold) < AP().PrivatePlotGold) { return false; }
	FErrandOrder Order;
	Order.Kind = AssassinateKind;
	Order.Issuer = FNetNode::Of(Plotter);
	Order.Beneficiary = Purse;
	Order.Leader = Plotter;
	Order.Target = FNetNode::Of(Victim);
	Order.Goal = PrivatePlotGoal;
	if (XWErrands::Start(World, Order) == INDEX_NONE) { return false; }
	XWHoldings::Spend(World, Purse, EYieldType::Gold, AP().PrivatePlotGold, TEXT("PrivatePlot"));   // 雇人的钱
	UE_LOG(LogXWCore, Log, TEXT("[XW.Assassination] %s plots privately against %s"), *P->Name, *V->Name);
	return true;
}

void RunPrivatePlots(FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C || !XWAging::IsNewYear(World)) { return; }
	const TArray<FPersonHandle> People = C->People;   // 注册表序
	for (FPersonHandle H : People)
	{
		FNetNode Target;
		if (!XWNetwork::HasLabelAny(World, FNetNode::Of(H), TEXT("AimRevenge"), &Target) || !Target.AsPerson().IsSet()) { continue; }
		if (XWNetwork::Get(World, FNetNode::Of(H), TEXT("Hatred"), Target) < AP().PrivatePlotHatred) { continue; }
		TryPrivatePlot(World, H, Target.AsPerson());
	}
	for (FPersonHandle H : People)   // 求注视：主神爱亲友悲痛、外邦悲痛、宿敌信徒仇恨、自身绝望的人，年头挑一个划算的人暗害
	{
		FNetNode GodNode;
		if (!XWNetwork::HasLabelAny(World, FNetNode::Of(H), TEXT("AimGaze"), &GodNode) || GodNode.Kind != ENetNodeKind::God) { continue; }
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !XWLifeStage::IsAdult(*P)) { continue; }
		const FPersonHandle Victim = PickGazeVictim(World, H, GodNode.AsGod());
		if (Victim.IsSet()) { TryPrivatePlot(World, H, Victim); }
	}
}

} // namespace XWAssassins
