// Copyright Epic Games, Inc. All Rights Reserved.

// 交战与救人：敌人的档、交战树、占城、处决、救人、出征。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
namespace
{
	/** 打这一档要几个人（「出征人数」） */
	int32 SquadNeed(int32 Tier) { return static_cast<int32>(XWAIRules::GetThreshold(Tier == 1 ? TEXT("ExpeditionSizeTier1") : Tier == 2 ? TEXT("ExpeditionSizeTier2") : TEXT("ExpeditionSizeTier3"))); }

	/**
	 * 打这一群要几个人：这个敌人，加上 Tile 周围「敌群范围」格内这个文明看得见的别的站着的敌对者（怪物、失控者、交战国的人），
	 * 每个按自己的档取「出征人数」再加总；群里有三档就另要至少 1 个初阶以上
	 */
	int32 GroupNeed(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Enemy, int32 Tile, bool& bOutNeedExtraordinary)
	{
		const int32 Radius = static_cast<int32>(XWAIRules::GetThreshold(TEXT("EnemyGroupRange")));
		int32 Tier = ThreatTier(World, Enemy);
		int32 Need = SquadNeed(Tier);
		bOutNeedExtraordinary = Tier >= 3;
		for (const TPair<FPersonHandle, int32>& T : VisibleThreats(World, Civ))
		{
			if (T.Key == Enemy || World.GetGrid().GetDistance(T.Value, Tile) > Radius) { continue; }
			Tier = ThreatTier(World, T.Key);
			Need += SquadNeed(Tier);
			if (Tier >= 3) { bOutNeedExtraordinary = true; }
		}
		return Need;
	}
}

/** 这个敌人附近 2 格内本国站着的人（含自己）够不够打它所在的那一群（`GroupNeed`） */
bool EnoughToFight(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Enemy, int32 EnemyTile)
{
	bool bNeedExtraordinary = false;
	const int32 Need = GroupNeed(World, Civ, Enemy, EnemyTile, bNeedExtraordinary);
	int32 Have = 0;
	bool bExtraordinary = false;
	World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& O)
	{
		if (O.Civilization != Civ || O.IsMonster() || !O.IsOnMap() || !O.IsStanding()) { return; }
		if (World.GetGrid().GetDistance(O.TileIndex, EnemyTile) > 2) { return; }
		++Have;
		if (O.Rank != ESequenceRank::Mortal) { bExtraordinary = true; }
	});
	return Have >= Need && (!bNeedExtraordinary || bExtraordinary);
}

namespace
{
	/** 打谁：目标格上站着的敌人里剩余血知道的、少的先（怪物和不认识的人看不到血，按距离），同分近的先、再按格号 */
	/** 挑攻击目标：小队的队长这一仗打的那个优先；其次打得着的仇人（仇恨度 ≥ GrudgeTargetLine，最恨的先，1e-4）；都没有挑血最少的、再近的 */
	const FXWCommand* PickAttack(const FPersonObservation& Obs, int32 From, const FXWWorld& World, FPersonHandle Self)
	{
		const FXWCommand* Best = nullptr;
		float BestBlood = TNumericLimits<float>::Max();
		int32 BestDist = MAX_int32;
		const FXWCommand* Hated = nullptr;
		float HatedGrudge = XWAIRules::GetThreshold(TEXT("GrudgeTargetLine"));
		const FPersonHandle SquadFocus = Self.IsSet() ? XWMorale::GetFocus(World, Self) : FPersonHandle();
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::Attack || C.Tile == INDEX_NONE) { continue; }
			const FObservedPerson* Target = Obs.People.FindByPredicate([&C](const FObservedPerson& O) { return O.Tile == C.Tile && O.bHostile && !O.bDowned; });
			if (!Target) { continue; }   // 打城归占城那一步
			if (SquadFocus.IsSet() && Target->Handle == SquadFocus) { return &C; }   // 小队集火：队长打的那个
			const float Blood = Target->bDivinityKnown ? Target->Divinity : TNumericLimits<float>::Max();
			const int32 Dist = World.GetGrid().GetDistance(From, C.Tile);
			if (Blood < BestBlood || (Blood == BestBlood && Dist < BestDist)) { Best = &C; BestBlood = Blood; BestDist = Dist; }
			if (Self.IsSet())
			{
				const float Grudge = XWBonds::GetGrudge(World, Self, Target->Handle);
				if (Grudge >= HatedGrudge && (!Hated || Grudge > HatedGrudge)) { Hated = &C; HatedGrudge = Grudge; }
			}
		}
		return Hated ? Hated : Best;
	}
}

/**
 * 出手（交战中轮到、或外派遇敌人够多时）：射程内有敌人就打；没有就看这回合走得到的格里，从哪一格能打到敌人，走过去再打。
 * 都不行返回 false（不下令）。走了没打成也返回 true（调用方决定要不要空过）
 */
bool TryFight(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, bool& bOutAttacked)
{
	bOutAttacked = false;
	const FPerson* P = World.GetEntities().FindPerson(H);
	if (!P) { return false; }
	FPersonObservation Obs = XWObserve::ObservePerson(World, H);
	if (const FXWCommand* Attack = PickAttack(Obs, P->TileIndex, World, H))
	{
		FXWCommand C = *Attack;
		C.Reason = XWText::Str(TEXT("Rule.Why.ShootInRange"));
		bOutAttacked = IssueOne(World, Stats, C);
		return bOutAttacked;
	}
	// 走过去打：这回合能走到的格（移动候选）里，离某个站着的敌人在射程内的；敌人按上面的顺序，落脚格近的先
	const int32 Range = XWCombat::GetAttackRange(World, H);
	const FXWCommand* Step = nullptr;
	int32 StepDist = MAX_int32;
	for (const FObservedPerson& O : Obs.People)
	{
		if (!O.bHostile || O.bDowned) { continue; }
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::Move || XWSpatial::GetDistance(World, C.Tile, O.Tile, ESpatialDistance::Cliff) > Range) { continue; }   // 射程按断崖距离（4b）
			const int32 D = World.GetGrid().GetDistance(P->TileIndex, C.Tile);
			if (D < StepDist) { Step = &C; StepDist = D; }
		}
	}
	if (!Step) { return false; }
	FXWCommand M = *Step;
	M.Reason = XWText::Str(TEXT("Rule.Why.MoveToShoot"));
	if (!IssueOne(World, Stats, M)) { return false; }
	P = World.GetEntities().FindPerson(H);
	if (!P) { return true; }
	Obs = XWObserve::ObservePerson(World, H);
	if (const FXWCommand* Attack = PickAttack(Obs, P->TileIndex, World, H))
	{
		FXWCommand C = *Attack;
		C.Reason = XWText::Str(TEXT("Rule.Why.ShootAfterMove"));
		bOutAttacked = IssueOne(World, Stats, C);
	}
	return true;
}

namespace
{
	// ---- 交战那棵树的叶子（顺序由 Content/XW/Data/AI/Battle.json 定） ----

	/** 交战树的上下文：交战中轮到的一个人 */
	struct FBattleTreeContext
	{
		FXWWorld& World;
		FPersonHandle Handle;
		FRuleStats& Stats;
		/** 这回合出过手没有（占城、打到、处决会记上）：出过手就不再空过。只走过去没打到不算 */
		bool bActed = false;
	};

	/** 交战树的六个叶子：名字就是树文件里写的 Leaf */
	struct FBattleLeaves
	{
		FBattleLeaves()
		{
			auto Ctx = [](void* C) -> FBattleTreeContext& { return *static_cast<FBattleTreeContext*>(C); };
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("CaptureCity"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				if (!TryCapture(X.World, X.Handle, X.Stats)) { return false; }
				X.bActed = true;
				return true;
			}, TEXT("AITree.Battle.CaptureCity"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Fight"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				if (const FPersonJob* Job = X.World.Errands.Walks.Find(X.Handle); Job && Job->Kind == EPersonJobKind::Return) { return false; }   // 召回的不打，往下走「撤」
				bool bAttacked = false;
				const bool bFought = TryFight(X.World, X.Handle, X.Stats, bAttacked);
				if (bAttacked) { ++X.Stats.BattleAttacks; X.bActed = true; }
				return bFought;
			}, TEXT("AITree.Battle.Fight"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Execute"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				if (!TryExecute(X.World, X.Handle, X.Stats)) { return false; }
				X.bActed = true;
				return true;
			}, TEXT("AITree.Battle.Execute"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Retreat"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				const FPerson* P = X.World.GetEntities().FindPerson(X.Handle);
				if (!P) { return false; }
				const FPersonObservation Obs = XWObserve::ObservePerson(X.World, X.Handle);
				const bool bEnemySeen = Obs.People.ContainsByPredicate([](const FObservedPerson& O) { return O.bHostile && !O.bDowned; });
				const FPersonJob* Job = X.World.Errands.Walks.Find(X.Handle);
				const bool bExpedition = Job && Job->Kind == EPersonJobKind::Expedition;   // 出征的人不撤，照出征的规矩接着朝目标走
				if (!bEnemySeen || bExpedition) { return false; }
				const float Stay = XWAIRules::GetThreshold(TEXT("CherishedStayDistance"));   // 在乎的人倒在身边：这一场不撤
				if (Obs.People.ContainsByPredicate([&](const FObservedPerson& O)
					{ return O.bDowned && !O.bHostile && P->IsOnMap() && X.World.GetGrid().GetDistance(O.Tile, P->TileIndex) <= Stay && XWNetwork::Cares(X.World, X.Handle, O.Handle, XWParams::Get<FMoraleParams>().CherishedLine); }))
				{
					return false;
				}
				TArray<FXWCommand> Out;
				ReturnHome(X.World, X.Handle, *P, Obs, XWText::Str(TEXT("Rule.Why.RetreatOutOfReach")), Out);
				++X.Stats.BattleRetreats;
				for (const FXWCommand& Order : Out) { IssueOne(X.World, X.Stats, Order); }
				return true;
			}, TEXT("AITree.Battle.Retreat"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("AsPerson"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				const FPerson* P = X.World.GetEntities().FindPerson(X.Handle);
				if (!P) { return false; }
				// 还算交战（脱战要几回合）但已经看不见敌人，或出征的人：照普通人的规矩做手上的工作（救人、建改良…），没工作就回城
				TArray<FXWCommand> Out;
				DecidePerson(X.World, X.Handle, *P, X.Stats, Out);
				for (const FXWCommand& Order : Out) { IssueOne(X.World, X.Stats, Order); }
				return true;
			}, TEXT("AITree.Battle.AsPerson"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Pass"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				if (X.bActed) { return false; }
				const FPerson* P = X.World.GetEntities().FindPerson(X.Handle);
				if (!P || !P->IsOnMap() || XWBattleState::FindZoneOf(X.World, X.Handle) == INDEX_NONE || !XWBattle::IsTurnOf(X.World, X.Handle)) { return false; }
				FXWCommand Pass;
				Pass.Verb = ECommandVerb::Pass;
				Pass.Issuer = X.Handle;
				Pass.Reason = XWText::Str(TEXT("Rule.Why.Pass"));
				if (!IssueOne(X.World, X.Stats, Pass)) { return false; }
				++X.Stats.BattlePasses;
				return true;
			}, TEXT("AITree.Battle.Pass"));
		}
	};
	FBattleLeaves GBattleLeaves;

	/** 交战中轮到这个人：跑交战那棵树（`Content/XW/Data/AI/Battle.json`；默认 占城 → 打 → 处决 → 撤 → 照普通人的规矩，再看要不要空过） */
	void ActInBattle(FXWWorld& World, FPersonHandle H, FRuleStats& Stats)
	{
		FBattleTreeContext Context{ World, H, Stats };
		XWAITree::Run(EAITreeKind::Battle, &Context);
	}
}

/**
 * 交战区域里轮到本文明的人（不含失控者、怪物）就替他出手或撤，直到没有区域在等本文明的人。
 * 轮到城先空过，免得后面的人轮不到
 */
void RunBattles(FXWWorld& World, const FRuleSkip& Skip)
{
	// 战斗不等玩家：犹格文明的人与城也由规则兜底的战术打
	for (int32 Guard = 0; Guard < 1000; ++Guard)
	{
		FPersonHandle Actor;
		bool bCityPassed = false;
		for (int32 Z = 0; Z < World.BattleZones.Num() && !Actor.IsSet(); ++Z)
		{
			const FBattleZone& Zone = World.BattleZones[Z];
			if (Zone.Cursor >= Zone.Order.Num()) { continue; }
			if (Zone.CityAt(Zone.Cursor).IsSet())
			{
				// 轮到城：射程内有敌人就由城主（空缺时王）下「城出手」，打不着或下不成就空过，免得后面的人轮不到
				const FCityHandle CityHandle = Zone.CityAt(Zone.Cursor);
				const int32 CursorBefore = Zone.Cursor;
				const int32 ZonesBefore = World.BattleZones.Num();
				const FCityObservation CityObs = XWObserve::ObserveCity(World, CityHandle);
				const FCity* City = World.GetCities().Find(CityHandle);
				if (City && CityObs.Issuer.IsSet())
				{
					if (const FXWCommand* Shot = PickCityAttack(World, CityObs))
					{
						FRuleStats& CityStats = World.RuleStats.FindOrAdd(City->Civilization);
						if (CityStats.ByVerb.Num() == 0) { CityStats.ByVerb.Init(0, static_cast<int32>(ECommandVerb::Num)); }
						FXWCommand C = *Shot;
						C.Reason = XWText::Str(TEXT("Rule.Why.CityTurnShoots"));
						IssueOne(World, CityStats, C);
					}
				}
				if (World.BattleZones.IsValidIndex(Z) && World.BattleZones[Z].Cursor < World.BattleZones[Z].Order.Num() && World.BattleZones[Z].CityAt(World.BattleZones[Z].Cursor) == CityHandle)
				{
					XWBattle::PassCity(World, CityHandle);
				}
				const bool bMoved = World.BattleZones.Num() != ZonesBefore || !World.BattleZones.IsValidIndex(Z) || World.BattleZones[Z].Cursor != CursorBefore;
				if (bMoved) { bCityPassed = true; break; }   // 队列动过了，从头再看
				continue;   // 城出手、空过都没成（极少见）：看下一个区域
			}
			const FPersonHandle A = XWBattle::GetCurrentActor(World, Z);
			const FPerson* P = World.GetEntities().FindPerson(A);
			if (P && P->Civilization.IsSet() && !P->IsMonster() && P->IsOnMap() && P->IsStanding()) { Actor = A; }
		}
		if (bCityPassed) { continue; }
		if (!Actor.IsSet()) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		FRuleStats& Stats = World.RuleStats.FindOrAdd(P->Civilization);
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, static_cast<int32>(ECommandVerb::Num)); }
		ActInBattle(World, Actor, Stats);
		if (XWBattleState::FindZoneOf(World, Actor) != INDEX_NONE && XWBattle::IsTurnOf(World, Actor))
		{
			XWBattle::Pass(World, Actor);   // 指令没下成（极少见）：直接空过，别让队列卡住
		}
	}
}

namespace
{
	// ---- 救助 / 处决 ----

	/** 这一格上倒着的本国人（按句柄序取第一个） */
	FPersonHandle DownedOwnAt(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		FPersonHandle Out;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Tile))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Civilization == Civ && P->IsIncapacitated() && (!Out.IsSet() || H < Out)) { Out = H; }
		}
		if (Out.IsSet()) { return Out; }
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)   // 倒下的人不占格，占格表里可能没有：再按位置找一遍
		{
			if (P.Civilization == Civ && P.IsOnMap() && P.TileIndex == Tile && P.IsIncapacitated() && (!Out.IsSet() || H < Out)) { Out = H; }
		});
		return Out;
	}
}

/**
 * 占城：挨着交战国城防空了的城（城里一个站得起来的人都没有），「进城」就是占城，下了它。成了返回 true。
 * 不专门派人去占（观察层看不出远处的城空没空），也不攻城；占下的城不摧毁
 */
bool TryCapture(FXWWorld& World, FPersonHandle H, FRuleStats& Stats)
{
	bool bCapture = false;
	if (XWMovement::CanEnterCity(World, H, nullptr, &bCapture) != ECityPassResult::Ok || !bCapture) { return false; }
	FXWCommand C;
	C.Verb = ECommandVerb::EnterCity;
	C.Issuer = H;
	C.Reason = XWText::Str(TEXT("Rule.Why.Capture"));
	return IssueOne(World, Stats, C);
}

/**
 * 处决：同一格有倒下的敌人就下「处决」；挨着就先走过去再处决。成了返回 true
 */
bool TryExecute(FXWWorld& World, FPersonHandle H, FRuleStats& Stats)
{
	const FPerson* P = World.GetEntities().FindPerson(H);
	if (!P || !P->IsOnMap()) { return false; }
	bool bAny = false;   // 先便宜地看一眼：1 格内有没有倒下的人，没有就不去算局面
	World.GetEntities().ForEachPerson([&](FPersonHandle OH, const FPerson& O)
	{
		if (!bAny && O.IsOnMap() && (O.IsIncapacitated() || XWMorale::IsSurrendered(World, OH)) && World.GetGrid().GetDistance(O.TileIndex, P->TileIndex) <= 1) { bAny = true; }
	});
	if (!bAny) { return false; }
	FPersonObservation Obs = XWObserve::ObservePerson(World, H);
	// 俘获：倒下的是信徒以上的就俘，凡人处决；投降的一律俘
	auto FindExecute = [&World](const FPersonObservation& O)
	{
		const FXWCommand* Take = O.Actions.FindByPredicate([&World](const FXWCommand& C)
		{
			const FPerson* T = C.Verb == ECommandVerb::CaptureFallen ? World.GetEntities().FindPerson(C.Target) : nullptr;
			return T && ((T->IsIncapacitated() && T->Rank >= ESequenceRank::Believer) || XWMorale::IsSurrendered(World, C.Target));
		});
		return Take ? Take : O.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::ExecuteFallen; });
	};
	if (const FXWCommand* Exec = FindExecute(Obs))
	{
		FXWCommand C = *Exec;
		C.Reason = XWText::Str(TEXT("Rule.Why.ExecuteHere"));
		return IssueOne(World, Stats, C);
	}
	for (const FObservedPerson& O : Obs.People)
	{
		if (!O.bHostile || !O.bDowned || World.GetGrid().GetDistance(O.Tile, P->TileIndex) != 1) { continue; }
		const FXWCommand* Step = Obs.Actions.FindByPredicate([&O](const FXWCommand& C) { return C.Verb == ECommandVerb::Move && C.Tile == O.Tile; });
		if (!Step) { continue; }
		FXWCommand M = *Step;
		M.Reason = XWText::Str(TEXT("Rule.Why.WalkToFallen"));
		if (!IssueOne(World, Stats, M)) { continue; }
		Obs = XWObserve::ObservePerson(World, H);
		if (const FXWCommand* Exec = FindExecute(Obs))
		{
			FXWCommand C = *Exec;
			C.Reason = XWText::Str(TEXT("Rule.Why.Execute"));
			return IssueOne(World, Stats, C);
		}
		return false;
	}
	return false;
}

/**
 * 派人救倒下的本国人：本文明在外救人的没到「同时救助上限」；倒下的人按倒下得早的先（剩余回合少）；
 * 那一格附近（「遇敌回撤距离」+ 1 格）看得见敌人就先不派。先找地图上离他最近、没在交战、走得到、在「救助最远距离」内的本国人（有别的工作就改成救人），
 * 没有就从最近一座还能外派、在距离内的城派一个出去
 */
void DispatchRescuers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	if (!Civ || !Knowledge) { return; }
	const bool bFromCity = !LeftToDuty(World, CivHandle);   // 派人树只做 ①（在外的人自己去，个人的事），② 从城里派归职守「救人」
	int32 Rescuers = 0;
	TSet<int32> Targeted;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
	{
		const FPerson* P = World.GetEntities().FindPerson(J.Key);
		if (J.Value.Kind == EPersonJobKind::Rescue && P && P->Civilization == CivHandle) { ++Rescuers; Targeted.Add(J.Value.TargetTile); }
	}
	const int32 Cap = static_cast<int32>(XWAIRules::GetThreshold(TEXT("MaxRescuers")));
	if (Rescuers >= Cap) { return; }
	const int32 Range = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RescueMaxDistance")));
	const int32 SafeDistance = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"))) + 1;
	const TArray<TPair<FPersonHandle, int32>> Threats = VisibleThreats(World, CivHandle);
	const FMovementCostParams Walk = CivWalkParams(World, CivHandle);

	TArray<FPersonHandle> Downed;
	for (FPersonHandle H : Civ->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->IsOnMap() && P->IsIncapacitated() && !Targeted.Contains(P->TileIndex)) { Downed.Add(H); }
	}
	Algo::StableSortBy(Downed, [&World](FPersonHandle H) { return World.GetEntities().FindPerson(H)->DownedTurn; });   // 倒下得早的先

	for (FPersonHandle D : Downed)
	{
		if (Rescuers >= Cap) { return; }
		const int32 Tile = World.GetEntities().FindPerson(D)->TileIndex;
		// 附近看得见的敌人：每个都要附近本国人够打它（出征人数）才派；有一个不够就先不派
		if (Threats.ContainsByPredicate([&World, CivHandle, Tile, SafeDistance](const TPair<FPersonHandle, int32>& T)
		{
			return World.GetGrid().GetDistance(T.Value, Tile) <= SafeDistance && !EnoughToFight(World, CivHandle, T.Key, T.Value);
		}))
		{
			continue;
		}
		FPersonJob Job;
		Job.Kind = EPersonJobKind::Rescue;
		Job.TargetTile = Tile;
		Job.SinceTurn = World.GetCurrentTurn();
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		const FString Why = XWText::Fmt(TEXT("Rule.Why.RescueGo"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Name"), FText::FromString(World.GetEntities().FindPerson(D)->Name));

		// ① 地图上的本国人：最近的、没交战、不是商人、站着、走得到
		FPersonHandle Near;
		int32 NearDist = MAX_int32;
		float NearCare = 0.0f;
		for (FPersonHandle H : Civ->People)   // 去救的人：在乎他的先（在乎度高的先），一样再比远近（1e-4）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsOnMap() || !P->IsStanding() || IsTradeMerchant(World, H) || XWBattleState::FindZoneOf(World, H) != INDEX_NONE || P->bProtagonist || IsStuckOnErrand(World, H)) { continue; }   // 在办不走路的差事的不挑：那种差事的人整回合不动（派出城的都记差事）
			const int32 Dist = World.GetGrid().GetDistance(P->TileIndex, Tile);
			const float Care = FMath::Max(0.0f, XWBonds::GetCare(World, H, D));
			if (Dist > Range || Care < NearCare || (Care == NearCare && Dist >= NearDist)) { continue; }
			if (Dist > 0 && !PathExists(World, *Knowledge, Walk, P->TileIndex, Tile, H)) { continue; }
			Near = H;
			NearDist = Dist;
			NearCare = Care;
		}
		if (Near.IsSet() && !bFromCity)
		{
			const FPersonJob* Old = World.Errands.Walks.Find(Near);
			Job.Home = Old ? Old->Home : World.GetCities().GetCityOf(Near);
			World.Errands.Walks.Add(Near, Job);   // 有别的工作就改成救人
			++Stats.Dispatched;
			++Rescuers;
			continue;
		}

		if (!bFromCity || Near.IsSet()) { continue; }   // 有人自己去了不再从城里派
		// ② 从最近一座还能外派的城派
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		const FCity* From = nullptr;
		FCityHandle FromHandle;
		int32 FromDist = MAX_int32;
		for (FCityHandle C : Cities)   // 注册表序：同距离取先登记的
		{
			const FCity* City = World.GetCities().Find(C);
			const int32 Dist = City ? World.GetGrid().GetDistance(City->CenterTile, Tile) : MAX_int32;
			if (!City || Dist > Range || Dist >= FromDist || DispatchRoom(World, C, *City) <= 0) { continue; }
			From = City;
			FromHandle = C;
			FromDist = Dist;
		}
		if (!From) { continue; }
		const FPersonHandle Pick = PickWorker(World, *From, *Civ, XWGovernor::GetMonarch(World, CivHandle), EPersonJobKind::Rescue);
		if (!Pick.IsSet()) { continue; }
		Job.Home = FromHandle;
		if (SendOut(World, Stats, Pick, Job, Why)) { ++Rescuers; }
	}
}

/** 救人的这回合做什么：那一格已经没有倒下的本国人（救回去了或死了）就结束；到了就下「救助」；没到就走 */
bool DoRescue(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
{
	const FPersonHandle Target = DownedOwnAt(World, P.Civilization, Job.TargetTile);
	if (!Target.IsSet()) { OutWhyEnd.Set(TEXT("RescueTargetGone")); return false; }
	if (P.TileIndex == Job.TargetTile)
	{
		if (const FXWCommand* Rescue = Obs.Actions.FindByPredicate([Target](const FXWCommand& C) { return C.Verb == ECommandVerb::RescueFallen && C.Target == Target; }))
		{
			Order(Out, *Rescue, XWText::Str(TEXT("Rule.Why.RescueHere")));
		}
		return true;
	}
	if (P.MovementLeft <= 0.0f) { return true; }
	const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
	FJobEnd Fail;
	if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.RescueWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
	if (World.GetCurrentTurn() - Job.SinceTurn < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }
	OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
	return false;
}

namespace
{
	// ---- 出征 ----

	/** 这座城按名额还能派几个（同 `DispatchRoom`，但不看城边有没有敌人——迎击城边的怪正是那种时候） */
	int32 QuotaRoom(const FXWWorld& World, FCityHandle CityHandle, const FCity& City)
	{
		int32 Out = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks) { if (J.Value.Home == CityHandle) { ++Out; } }
		const int32 Ratio = FMath::Max(1, static_cast<int32>(XWAIRules::GetThreshold(TEXT("OutworkPopulationRatio"))));
		const int32 Pop = City.Citizens.Num();
		return FMath::Min((Pop + Out) / Ratio - Out, Pop - static_cast<int32>(XWAIRules::GetThreshold(TEXT("MinStayInCity"))));
	}

	/** 一队出征的人（同一个 Id 的「出征」工作，按句柄排） */
	TArray<FPersonHandle> ExpeditionTeam(const FXWWorld& World, FName Id)
	{
		TArray<FPersonHandle> Team;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks) { if (J.Value.Kind == EPersonJobKind::Expedition && J.Value.Id == Id) { Team.Add(J.Key); } }
		Team.Sort();
		return Team;
	}
}

/** 离 Tile 最近（3 格内）的、这个文明看得见的、站着的、对它敌对的人（怪物、失控者、交战国的人）：出征的目标会走动，每回合按它最新的位置找 */
FPersonHandle FindTargetNear(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, int32* OutTile)
{
	FPersonHandle Best;
	const FCivilizationKnowledge* Known = World.GetKnowledge(Civ);
	if (!Known) { return Best; }
	int32 BestDist = 4;
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& O)
	{
		if (!O.IsOnMap() || !O.IsStanding() || !Known->IsVisible(O.TileIndex) || !IsHostileTo(World, Civ, O)) { return; }
		const int32 D = World.GetGrid().GetDistance(O.TileIndex, Tile);
		if (D < BestDist || (D == BestDist && Best.IsSet() && H < Best)) { Best = H; BestDist = D; }
	});
	if (OutTile && Best.IsSet()) { *OutTile = World.GetEntities().FindPerson(Best)->TileIndex; }
	return Best;
}

namespace
{
	struct FExpeditionTarget { FPersonHandle Enemy; int32 Tile; int32 Distance; FString What; };

	/** 出征的目标（f4、f5，见下面 `DispatchExpedition` 的说明）：按离最近本国城的距离从近到远 */
	TArray<FExpeditionTarget> ExpeditionTargets(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		TArray<FExpeditionTarget> Targets;
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Knowledge) { return Targets; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		auto NearestCityDist = [&](int32 Tile)
		{
			int32 Best = MAX_int32;
			for (FCityHandle C : Cities) { if (const FCity* City = World.GetCities().Find(C)) { Best = FMath::Min(Best, World.GetGrid().GetDistance(City->CenterTile, Tile)); } }
			return Best;
		};
		const int32 Range = static_cast<int32>(XWAIRules::GetThreshold(TEXT("ExpeditionMaxDistance")));
		const bool bFar = XWAIRules::GetThreshold(TEXT("ExpeditionHuntNestMothers")) > 0.0f;   // 默认关：只迎击城边的怪
		for (const FMonsterNest& Nest : World.MonsterNests)   // 巢穴格见过的巢母：目标记巢穴格，不读巢母在迷雾里的位置（走近看见了由 FindTargetNear 锁定）
		{
			const FPerson* M = World.GetEntities().FindPerson(Nest.Mother);
			if (!M || !M->IsOnMap() || !M->IsStanding() || !Knowledge->IsExplored(Nest.Tile)) { continue; }
			const int32 D = NearestCityDist(Nest.Tile);
			const bool bNear = D <= static_cast<int32>(XWAIRules::GetThreshold(TEXT("NestClearCityDistance")));   // 清巢（晋升补给）：巢挨着本国的城就去打，掉奇珍与战略资源
			if ((bFar && D <= Range) || bNear) { Targets.Add({ Nest.Mother, Nest.Tile, D, XWText::Str(TEXT("Rule.Why.ClearNest")) }); }
		}
		const int32 Edge = static_cast<int32>(XWAIRules::GetThreshold(TEXT("CityMonsterRange")));
		for (const TPair<FPersonHandle, int32>& T : VisibleThreats(World, CivHandle))   // 城边的怪；进了本国领土的交战国的人
		{
			const FPerson* M = World.GetEntities().FindPerson(T.Key);
			if (!M || Targets.ContainsByPredicate([&T](const FExpeditionTarget& X) { return X.Enemy == T.Key; })) { continue; }
			const int32 D = NearestCityDist(T.Value);
			if (M->IsMonster())
			{
				if (D <= Edge) { Targets.Add({ T.Key, T.Value, D, XWText::Str(TEXT("Rule.Why.MonsterAtCity")) }); }
				continue;
			}
			const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T.Value));
			if (Owner && Owner->Civilization == CivHandle) { Targets.Add({ T.Key, T.Value, D, XWText::Str(TEXT("Rule.Why.Intruder")) }); }
		}
		Algo::StableSortBy(Targets, [](const FExpeditionTarget& T) { return T.Distance; });
		return Targets;
	}

	/** 出征挑人：From 城里四维总和高的先；三档要先挑一个初阶以上的。凑不够 Need 返回 false */
	bool PickSquad(const FXWWorld& World, const FCity& From, FPersonHandle King, int32 Need, bool bNeedExtraordinary, TArray<FPersonHandle>& Squad)
	{
		TArray<FPersonHandle> Pool;
		for (FPersonHandle H : From.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, From) || H == King || World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
			Pool.Add(H);
		}
		auto Power = [&World](FPersonHandle H)   // 四维总和 × 教义对出征的倾向（5j）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			float Sum = 0.0f;
			for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Sum += P->GetEffectiveAttribute(static_cast<EAttribute>(A)); }
			return Sum * JobLean(World, H, EPersonJobKind::Expedition);
		};
		Algo::StableSortBy(Pool, [&Power](FPersonHandle H) { return -Power(H); });
		Squad.Reset();
		if (bNeedExtraordinary)
		{
			const int32 I = Pool.IndexOfByPredicate([&World](FPersonHandle H) { return World.GetEntities().FindPerson(H)->Rank != ESequenceRank::Mortal; });
			if (I == INDEX_NONE) { return false; }
			Squad.Add(Pool[I]);
			Pool.RemoveAt(I);
		}
		if (Squad.Num() > 0)   // 其余按领队的在乎度挑（同分按四维），1e-4
		{
			const FPersonHandle Leader = Squad[0];
			Algo::StableSortBy(Pool, [&World, Leader](FPersonHandle H) { return -XWBonds::GetCare(World, Leader, H); });
		}
		for (FPersonHandle H : Pool) { if (Squad.Num() < Need) { Squad.Add(H); } }
		return Squad.Num() >= Need;
	}
}

/**
 * 派一队出征：本文明在外的队没到「同时出征队数」。目标（这个文明见过的）：巢穴格见过的巢母、本文明揭晓过的古冢里还活着的守墓者、
 * 本国城中心「城边怪范围」格内看得见的怪物和失控者、本国领土里看得见的交战国的人；按离最近本国城的距离从近到远（巢母、守墓者要在「出征最远距离」内）。
 * 人数按目标所在的那一群（`GroupNeed`），群里有三档要至少 1 个初阶以上；别的队目标「敌群范围」内的算同一群，不另派；
 * 从一座按名额（不看城边敌人）够派的城出，挑有效四维总和最高的
 */
void DispatchExpedition(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	if (LeftToDuty(World, CivHandle)) { return; }   // 出征是王的事：别国的单独一格、列候选才跑
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	if (!Civ || !Knowledge) { return; }
	TSet<FName> Teams;
	TSet<int32> Targeted;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
	{
		const FPerson* P = World.GetEntities().FindPerson(J.Key);
		if (J.Value.Kind == EPersonJobKind::Expedition && P && P->Civilization == CivHandle) { Teams.Add(J.Value.Id); Targeted.Add(J.Value.TargetTile); }
	}
	if (!SendContext().bPlayer && Teams.Num() >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("MaxExpeditions"), Civ))) { return; }   // 玩家列候选不限同时几队

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	const TArray<FExpeditionTarget> Targets = ExpeditionTargets(World, CivHandle);

	const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
	const int32 GroupRadius = static_cast<int32>(XWAIRules::GetThreshold(TEXT("EnemyGroupRange")));
	for (const FExpeditionTarget& T : Targets)
	{
		if (Targeted.Array().ContainsByPredicate([&World, &T, GroupRadius](int32 X) { return World.GetGrid().GetDistance(X, T.Tile) <= GroupRadius; })) { continue; }   // 同一群已经有队在打
		bool bNeedExtraordinary = false;
		const int32 Need = GroupNeed(World, CivHandle, T.Enemy, T.Tile, bNeedExtraordinary);
		// 从离目标最近、名额够全队的城派
		const FCity* From = nullptr;
		FCityHandle FromHandle;
		int32 FromDist = MAX_int32;
		for (FCityHandle C : Cities)
		{
			const FCity* City = World.GetCities().Find(C);
			const int32 D = City ? World.GetGrid().GetDistance(City->CenterTile, T.Tile) : MAX_int32;
			if (!City || D >= FromDist || QuotaRoom(World, C, *City) < Need) { continue; }
			From = City;
			FromHandle = C;
			FromDist = D;
		}
		if (!From) { continue; }
		TArray<FPersonHandle> Squad;
		if (!PickSquad(World, *From, King, Need, bNeedExtraordinary, Squad)) { continue; }
		// 全队要都出得了城：城周围能站、从那里走得到目标附近的格要够人数（一格只站一人），不够就别派，免得派一半当回合收队、下回合又派
		{
			const FPersonObservation LeaveObs = XWObserve::ObservePerson(World, Squad[0]);
			const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
			int32 Exits = 0;
			for (const FXWCommand& C : LeaveObs.Actions)
			{
				if (C.Verb != ECommandVerb::LeaveCity || !World.GetGrid().IsValidIndex(C.Tile)) { continue; }
				if (World.GetGrid().GetDistance(C.Tile, T.Tile) <= 1 || PathExists(World, *Knowledge, Walk, C.Tile, T.Tile)) { ++Exits; }
			}
			if (Exits < Need) { continue; }
		}

		FPersonJob Job;
		Job.Kind = EPersonJobKind::Expedition;
		Job.Home = FromHandle;
		Job.TargetTile = T.Tile;
		Job.Id = FName(*FString::Printf(TEXT("Expedition_%d_%d"), World.GetCurrentTurn(), T.Tile));
		Job.SinceTurn = World.GetCurrentTurn();
		const FPerson* M = World.GetEntities().FindPerson(T.Enemy);
		const FString Why = XWText::Fmt(TEXT("Rule.Why.Expedition"), TEXT("What"), FText::FromString(T.What), TEXT("Target"), FText::FromString(M ? M->Name : FString(TEXT("?"))), TEXT("Need"), XWText::Int(Need), TEXT("Squad"), XWText::Int(Squad.Num()));
		TArray<FPersonJob> Jobs;
		Jobs.Init(Job, Squad.Num());
		SendTeam(World, Stats, Squad, Jobs, Why);
		if (ExpeditionTeam(World, Job.Id).Num() > 0) { ++Stats.Expeditions; }
		return;   // 一回合派一队
	}
}

/**
 * 出征的人这回合做什么：按目标最新的位置更新；目标没了收队；活着站着的队员少于所需人数、或超过「出征最多回合」就收队。
 * 离目标远就朝它旁边走；到了「出征集合距离」内先停下，全队都到（或等满「工作最多等」）再出手（射程内打、否则走过去打）
 */
bool DoExpedition(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
{
	const TArray<FPersonHandle> Team = ExpeditionTeam(World, Job.Id);
	const bool bLeader = Team.Num() > 0 && Team[0] == Handle;
	auto Disband = [&World, &Team, Handle]() { for (FPersonHandle H : Team) { if (H != Handle) { World.Errands.Walks.Remove(H); } } };

	int32 TargetTile = INDEX_NONE;
	const FPersonHandle Target = FindTargetNear(World, P.Civilization, Job.TargetTile, &TargetTile);
	const FCivilizationKnowledge* Known = World.GetKnowledge(P.Civilization);
	const bool bBlind = !Target.IsSet() && Known && !Known->IsVisible(Job.TargetTile);   // 目标格还在迷雾里：照记下的格接着走，走近看见了再锁定
	if (!Target.IsSet() && !bBlind)
	{
		OutWhyEnd.Set(TEXT("TargetGone"));
		if (bLeader) { ++Stats.ExpeditionDone; Disband(); }
		return false;
	}
	if (bBlind)
	{
		TargetTile = Job.TargetTile;
		if (bLeader) { XWDiag::Count(TEXT("BelievedMap"), TEXT("ExpeditionMarch"), P.Civilization.Index); }   // 长跑诊断：队伍朝看不见的目标格走了几回合
	}
	else
	{
		Job.TargetTile = TargetTile;
		for (FPersonHandle H : Team) { if (FPersonJob* J = World.Errands.Walks.Find(H)) { J->TargetTile = TargetTile; } }
	}

	int32 Alive = 0;
	bool bExtraordinary = false;
	for (FPersonHandle H : Team)
	{
		const FPerson* M = World.GetEntities().FindPerson(H);
		if (M && M->IsOnMap() && M->IsStanding()) { ++Alive; if (M->Rank != ESequenceRank::Mortal) { bExtraordinary = true; } }
	}
	bool bNeedExtraordinary = false;   // 每回合按目标最新的位置重算那一群要几个人
	const FErrand* March = XWErrands::FindActiveOf(World, Handle);   // 出征的做法：强攻剩 ExpeditionAssaultNeed 成人也接着追，稳进照常
	const float NeedScale = March && March->Kind == TEXT("Expedition") && March->PlanMethod == TEXT("Assault") ? XWAIRules::GetThreshold(TEXT("ExpeditionAssaultNeed")) : 1.0f;
	if (!bBlind && (Alive < FMath::CeilToInt(GroupNeed(World, P.Civilization, Target, TargetTile, bNeedExtraordinary) * NeedScale) || (bNeedExtraordinary && !bExtraordinary)))
	{
		OutWhyEnd.Set(TEXT("TooFewLeft"));
		if (bLeader) { ++Stats.ExpeditionAborts; Disband(); }
		return false;
	}
	if (World.GetCurrentTurn() - Job.SinceTurn > static_cast<int32>(XWAIRules::GetThreshold(TEXT("ExpeditionMaxTurns"))))
	{
		OutWhyEnd.Set(TEXT("TooLong"));
		if (bLeader) { ++Stats.ExpeditionAborts; Disband(); }
		return false;
	}

	const int32 Gather = static_cast<int32>(XWAIRules::GetThreshold(TEXT("ExpeditionGatherDistance")));
	const int32 Dist = World.GetGrid().GetDistance(P.TileIndex, TargetTile);
	if (!bBlind && Dist <= Gather)
	{
		if (Job.Misses == 0) { Job.Misses = World.GetCurrentTurn(); }   // 到集合距离的回合
		bool bAll = true;
		for (FPersonHandle H : Team)
		{
			const FPerson* M = World.GetEntities().FindPerson(H);
			if (M && M->IsOnMap() && M->IsStanding() && World.GetGrid().GetDistance(M->TileIndex, TargetTile) > Gather) { bAll = false; }
		}
		if (!bAll && World.GetCurrentTurn() - Job.Misses < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }   // 等人
		bool bAttacked = false;
		if (TryFight(World, Handle, Stats, bAttacked)) { return true; }
	}
	if (P.MovementLeft <= 0.0f) { return true; }
	// 朝目标旁边走（目标格自己被占着，寻路走不进去）
	TArray<int32> Around;
	World.GetGrid().GetNeighbors(TargetTile, Around);
	Algo::StableSortBy(Around, [&World, &P](int32 T) { return World.GetGrid().GetDistance(P.TileIndex, T); });
	const FPerson* Self = World.GetEntities().FindPerson(Handle);
	if (!Self) { return true; }
	for (int32 T : Around)
	{
		if (T == INDEX_NONE || T == P.TileIndex) { continue; }
		FJobEnd Fail;
		if (MoveToward(World, Handle, *Self, Obs, T, XWText::Fmt(TEXT("Rule.Why.ExpeditionWalk"), TEXT("Distance"), XWText::Int(Dist)), Out, &Fail)) { return true; }
	}
	return true;   // 一时走不了：原地等（超时会收队）
}

} // namespace XWRules
