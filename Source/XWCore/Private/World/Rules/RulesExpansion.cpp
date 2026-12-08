// Copyright Epic Games, Inc. All Rights Reserved.

// 开拓类：建城、建改良、探查藏宝点、传教、闯神迹。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
namespace
{
	/**
	 * 这一格在 Civ 看来现在还能不能建城（同「建城」指令的检查：能建城的地形、不在任何城的领土里、离任何城 ≥ 最小间距）。
	 * 地块读本国的认知地图（感知归认知，C1-05）；领土与间距读现状（城的登记不进认知）
	 */
	bool IsFoundableNow(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		const FWorldMap* Believed = World.GetBelievedMapOf(Civ);
		if (!Believed || !World.GetCities().IsValidCitySite(Tile, *Believed, World.GetGrid(), World.CityParams)) { return false; }
		if (World.GetCities().GetTileOwner(Tile).IsSet()) { return false; }
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle H : All)
		{
			const FCity* C = World.GetCities().Find(H);
			if (C && World.GetGrid().GetDistance(Tile, C->CenterTile) < World.CityParams.MinDistanceBetweenCities) { return false; }
		}
		return true;
	}

	/**
	 * 挑新城址：Origin 周围「开拓最远距离」格内，见过的、现在能建城的、站得上去的、
	 * 离看得见的敌人「遇敌回撤距离」+ 1 格以外的格；分 = 按本文明认知算的城址分 × (1 − 折扣 × 距离)。
	 * 分高的先，逐个试从 Starts 里某一格走不走得到，取第一个走得到的
	 */
	TArray<FSiteChoice> CitySites(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, const TSet<int32>& Taken, FPersonHandle Walker, int32 Max)
	{
		TArray<FSiteChoice> Found;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Found; }
		const int32 Range = static_cast<int32>(XWAIRules::GetThreshold(TEXT("SettleMaxDistance")));
		const float Discount = XWAIRules::GetThreshold(TEXT("SettleDistanceDiscount"));
		const int32 SafeDistance = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"))) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Origin, Range, Disk);
		TArray<FSiteChoice> Candidates;
		for (int32 Tile : Disk)
		{
			if (Taken.Contains(Tile) || !Knowledge->IsExplored(Tile) || !IsFoundableNow(World, CivHandle, Tile)) { continue; }
			if (!XWMovement::IsStandable(World.GetMap(), Tile, Walk)) { continue; }
			if (Threats.ContainsByPredicate([&World, Tile, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Tile) <= SafeDistance; })) { continue; }
			const int32 Distance = World.GetGrid().GetDistance(Origin, Tile);
			const float Raw = XWCivBirth::ScoreCitySiteSeenBy(Tile, World, CivHandle);
			Candidates.Add({ Tile, Raw * FMath::Max(0.0f, 1.0f - Discount * Distance), Raw, Distance });
		}
		Candidates.Sort([](const FSiteChoice& A, const FSiteChoice& B) { return A.Score != B.Score ? A.Score > B.Score : A.Tile < B.Tile; });
		const float MinScore = XWAIRules::GetThreshold(TEXT("SettleMinScore"));
		for (const FSiteChoice& S : Candidates)
		{
			if (S.Score < MinScore || Found.Num() >= Max) { break; }
			if (Starts.Contains(S.Tile) || Starts.ContainsByPredicate([&](int32 From) { return PathExists(World, *Knowledge, Walk, From, S.Tile, Walker); })) { Found.Add(S); }
		}
		return Found;
	}

	/** 同上，取第一个走得到的 */
	FSiteChoice FindCitySite(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, const TSet<int32>& Taken, FPersonHandle Walker)
	{
		const TArray<FSiteChoice> Found = CitySites(World, CivHandle, Origin, Starts, Taken, Walker, 1);
		return Found.Num() > 0 ? Found[0] : FSiteChoice();
	}

	/** 从 From 看 To 在哪个方向（八方，按偏移坐标；同地块小卡的写法，文字键 UI.Tile.Dir.*） */
	FText DirectionWord(const FXWWorld& World, int32 From, int32 To)
	{
		const FHexOffset A = World.GetGrid().ToOffset(From), B = World.GetGrid().ToOffset(To);
		const int32 Dx = B.Col - A.Col, Dy = B.Row - A.Row;
		if (Dx == 0 && Dy == 0) { return XWText::Get(TEXT("UI.Tile.Dir.Here")); }
		const float Ang = FMath::RadiansToDegrees(FMath::Atan2(-static_cast<float>(Dy), static_cast<float>(Dx)));   // 行往下增：北是 −Row
		const int32 Oct = ((FMath::RoundToInt(Ang / 45.f) % 8) + 8) % 8;
		static const TCHAR* Keys[] = { TEXT("UI.Tile.Dir.E"), TEXT("UI.Tile.Dir.NE"), TEXT("UI.Tile.Dir.N"), TEXT("UI.Tile.Dir.NW"), TEXT("UI.Tile.Dir.W"), TEXT("UI.Tile.Dir.SW"), TEXT("UI.Tile.Dir.S"), TEXT("UI.Tile.Dir.SE") };
		return XWText::Get(Keys[Oct]);
	}

	/** 城址的说法（玩家谕令单的候选、听令里的理由都用）：地形 · 水源 · 在派出城哪个方向几格；不露坐标和评分（照文明系列，写玩家看得懂的；同地形同距离的几处靠方向分） */
	FString SiteWhy(const FXWWorld& World, const FSiteChoice& S, int32 Origin)
	{
		const FTile& T = World.GetMap().GetTile(S.Tile);
		const TCHAR* WaterKey = FCityRegistry::HasFreshWaterAt(S.Tile, World.GetMap(), World.GetGrid()) ? TEXT("Rule.Why.SiteFresh")
			: FCityRegistry::IsCoastalAt(S.Tile, World.GetMap(), World.GetGrid()) ? TEXT("Rule.Why.SiteCoast") : TEXT("Rule.Why.SiteDry");
		return XWText::Fmt(TEXT("Rule.Why.FoundCityGo"), TEXT("Terrain"), FText::FromString(GetTerrainName(T.Terrain)), TEXT("Water"), XWText::Get(WaterKey), TEXT("Dir"), DirectionWord(World, Origin, S.Tile), TEXT("Distance"), XWText::Int(S.Distance));
	}
}

/** 派人去建城：律令解开、本文明在外准备建城的人没到上限；从人口最多、人口够的城派（同样受外派上限约束） */
void DispatchSettler(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("FoundMoreCities"), Civ->Progress, World.GetTrees())) { NoteBlock(TEXT("Locked")); return; }
	if (LeftToDuty(World, CivHandle)) { return; }   // 职守「建城」或别国的单独一格才派
	const bool bPlayer = SendContext().bPlayer;   // 玩家列候选：只看硬条件
	int32 Settlers = 0;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
	{
		const FPerson* P = World.GetEntities().FindPerson(J.Key);
		if (P && P->Civilization == CivHandle && J.Value.Kind == EPersonJobKind::FoundCity) { ++Settlers; }
	}
	if (!bPlayer && Settlers >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("MaxSettlers"), Civ))) { return; }
	if (!bPlayer && XWRelocation::CivHasRoom(World, CivHandle)) { return; }   // 本国还有城能接人：人先搬过去，都满了才建新城

	const int32 MinPop = bPlayer ? 0 : static_cast<int32>(XWAIRules::GetThreshold(TEXT("SettleMinPopulation"), Civ));
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	const FCity* From = nullptr;
	FCityHandle FromHandle;
	for (FCityHandle H : Cities)   // 人口最多的；同人口取先登记的
	{
		const FCity* C = World.GetCities().Find(H);
		if (!C || C->Citizens.Num() < MinPop || DispatchRoom(World, H, *C) <= 0) { continue; }
		if (!From || C->Citizens.Num() > From->Citizens.Num()) { From = C; FromHandle = H; }
	}
	if (!From) { NoteBlock(TEXT("NoRoom")); return; }

	FPersonHandle Pick = PickWorker(World, *From, *Civ, XWGovernor::GetMonarch(World, CivHandle), EPersonJobKind::FoundCity);
	if (!Pick.IsSet()) { NoteBlock(TEXT("NoWorker")); return; }
	TArray<int32> Ring;
	World.GetGrid().GetNeighbors(From->CenterTile, Ring);
	const int32 MaxSites = bPlayer ? 5 : 1;   // 玩家挑：列几处城址
	const TArray<FSiteChoice> Sites = CitySites(World, CivHandle, From->CenterTile, Ring, TakenTargets(World, FPersonHandle()), Pick, MaxSites);
	if (Sites.Num() == 0) { NoteBlock(TEXT("NoSite")); return; }
	for (const FSiteChoice& Site : Sites)
	{
		FPersonJob Job;
		Job.Kind = EPersonJobKind::FoundCity;
		Job.Home = FromHandle;
		Job.TargetTile = Site.Tile;
		Job.SinceTurn = World.GetCurrentTurn();
		SendOut(World, Stats, Pick, Job, SiteWhy(World, Site, From->CenterTile));
	}
}

/** 准备建城的人这回合做什么：目标还能建、到了就建城；目标不能建了就从当前位置重挑；没到就走 */
bool DoFoundCity(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
{
	const bool bFoundable = IsFoundableNow(World, P.Civilization, Job.TargetTile);
	if (bFoundable && !World.GetCities().IsValidCitySite(Job.TargetTile, World.GetMap(), World.GetGrid(), World.CityParams))
	{
		XWDiag::Count(TEXT("BelievedMap"), TEXT("SettlerRecheck"), P.Civilization.Index);   // 长跑诊断：本国以为还能建、其实已经不能建（走近看见了再改道）
	}
	if (!bFoundable)
	{
		const FSiteChoice Next = FindCitySite(World, P.Civilization, P.TileIndex, { P.TileIndex }, TakenTargets(World, Handle), Handle);
		if (Next.Tile == INDEX_NONE) { OutWhyEnd.Set(TEXT("NoSiteNearby")); return false; }
		Job.TargetTile = Next.Tile;
		Job.SinceTurn = World.GetCurrentTurn();
	}
	if (P.TileIndex == Job.TargetTile)
	{
		if (const FXWCommand* Found = Obs.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::FoundCity; }))
		{
			Order(Out, *Found, XWText::Str(TEXT("Rule.Why.FoundCityHere")));
			return true;
		}
		OutWhyEnd.Set(TEXT("CannotFoundHere"));
		return false;
	}
	if (P.MovementLeft <= 0.0f) { return true; }
	FJobEnd Fail;
	FSiteChoice Shown;
	Shown.Tile = Job.TargetTile;
	const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
	if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.FoundCityWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
	if (World.GetCurrentTurn() - Job.SinceTurn < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }
	OutWhyEnd.SetWith(TEXT("NoPathToSite"), Fail);
	return false;
}

/**
 * 按城派工作：外派没满、城里留够人、这座城在外建改良的人没到上限，
 * 而且有收益够的格，就从城里挑一个人出城去建。挑「耕作的那格产出最低」的市民，没分到格的优先；城主和王不派
 */
void DispatchJobs(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	const int32 BuilderCap = static_cast<int32>(XWAIRules::GetThreshold(TEXT("BuildersPerCity")));
	const float MinGain = XWAIRules::GetThreshold(TEXT("ImproveMinGain"));
	const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	for (FCityHandle CityHandle : Cities)   // 注册表序：确定
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		int32 Builders = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			if (J.Value.Home == CityHandle && J.Value.Kind == EPersonJobKind::Improve) { ++Builders; }
		}
		if (DispatchRoom(World, CityHandle, *City) <= 0 || Builders >= BuilderCap) { continue; }

		const FImproveTarget Target = FindImproveTarget(World, CivHandle, *City, TakenTargets(World, FPersonHandle()));
		if (Target.Tile == INDEX_NONE || Target.Score < MinGain) { continue; }
		if (XWHoldings::Get(World, FHolder::OfCity(Target.Tile != INDEX_NONE ? World.GetCities().GetTileOwner(Target.Tile) : CityHandle), EYieldType::Gold) < XWImprove::GetGoldCost(World, Target.Id)) { continue; }   // 那一格所属的城的库不够修这一档就不派

		const FPersonHandle Pick = PickWorker(World, *City, *Civ, King, EPersonJobKind::Improve);
		if (!Pick.IsSet()) { continue; }

		FPersonJob Job;
		Job.Kind = EPersonJobKind::Improve;
		Job.Home = CityHandle;
		Job.TargetTile = Target.Tile;
		Job.Id = Target.Id;
		Job.SinceTurn = World.GetCurrentTurn();
		SendOut(World, Stats, Pick, Job, ImproveWhy(World, Target));
	}
}

/** 建改良的人这回合做什么：目标没了就同一趟找本城下一块；到了就开工（差事办成才建好）；没到就走。干不了返回 false */
bool DoImprove(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
{
	const FCity* Home = World.GetCities().Find(Job.Home);
	if (!Home || Home->Civilization != P.Civilization) { OutWhyEnd.Set(TEXT("HomeCityLost")); return false; }
	if (XWErrands::IsBusy(World, Handle)) { return true; }   // 正在修：待着，修完这一格建不了了再找下一块
	if (XWImprove::CanBuildAt(World, P.Civilization, Job.TargetTile, Job.Id) != EImproveResult::Ok)
	{
		const FImproveTarget Next = FindImproveTarget(World, P.Civilization, *Home, TakenTargets(World, Handle));
		if (Next.Tile == INDEX_NONE || Next.Score < XWAIRules::GetThreshold(TEXT("ImproveMinGain"))) { OutWhyEnd.Set(TEXT("NothingWorthBuilding")); return false; }
		Job.TargetTile = Next.Tile;
		Job.Id = Next.Id;
		Job.SinceTurn = World.GetCurrentTurn();   // 换目标：等待从这回合重新算
	}
	if (P.TileIndex == Job.TargetTile)
	{
		// 走到了却没钱：结束这件工作，人回去照常安排，不占着人干等
		if (XWImprove::CanStart(Handle, Job.Id, World) == EImproveResult::NotEnoughGold) { OutWhyEnd.Set(TEXT("NoGold")); return false; }
		if (const FXWCommand* Build = Obs.Actions.FindByPredicate([&Job](const FXWCommand& C) { return C.Verb == ECommandVerb::Improve && C.Id == Job.Id; }))
		{
			const FImprovementDef* Def = XWImprovements::Find(Job.Id);
			Order(Out, *Build, XWText::Fmt(TEXT("Rule.Why.ImproveHere"), TEXT("Improvement"), FText::FromString(Def ? Def->DisplayName : Job.Id.ToString())));
		}
		return true;   // 建不了（比如这回合没候选）就原地等
	}
	if (P.MovementLeft <= 0.0f) { return true; }   // 这回合走不动了
	FImproveTarget Shown;
	Shown.Tile = Job.TargetTile;
	Shown.Id = Job.Id;
	FJobEnd Fail;
	if (MoveToward(World, Handle, P, Obs, Job.TargetTile, ImproveWhy(World, Shown, /*bShowGain*/ false), Out, &Fail)) { return true; }
	// 一时走不了（被人堵着）先原地等；从派出或换目标起等够「工作最多等」回合才放弃
	if (World.GetCurrentTurn() - Job.SinceTurn < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }
	OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
	return false;
}

namespace
{
	// ---- 探查藏宝点 ----

	/** 落叶之地是哪一种（宝图上写着；看地形定） */
	FName GuessKind(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		(void)Civ;
		if (const FLeafSite* S = World.Exploration.Leaves.FindByPredicate([Tile](const FLeafSite& X) { return X.Tile == Tile; })) { return S->Kind; }
		return XWExploration::GetLeafKindAt(World, Tile);
	}
}

/** 这个人去探这一种合不合适：那一种判定看的四维平均；没过要掉神性的（冰隙、崖巢）不派神性太低的。不合适返回负数 */
float ExplorerScore(const FPerson& P, FName Kind)
{
	const FFallenLeafKindDef* Def = XWExploration::FindLeafKind(Kind);
	const TArray<EAttribute> All = { EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
	const TArray<EAttribute>& Attrs = Def ? Def->Attributes : All;
	if (Def && Def->FailDivinity > 0.0f && P.GetHeldDivinity() <= XWAIRules::GetThreshold(TEXT("HillExploreMinDivinity"))) { return -1.0f; }
	float Sum = 0.0f;
	for (EAttribute A : Attrs) { Sum += P.GetEffectiveAttribute(A); }
	return Attrs.Num() > 0 ? Sum / Attrs.Num() : 0.0f;
}

namespace
{
	/**
	 * 离 Origin「探查最远距离」格内、能去的落叶之地，从近到远（不查走不走得到）：图在本文明城里、这个文明见过那一格、
	 * 本文明的人站得上去、没有别人站着、离看得见的敌人「遇敌回撤距离」+ 1 格以外、没被别的工作占着、没别人在探
	 */
	TArray<FExploreChoice> ExploreCandidates(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TSet<int32>& Taken, FPersonHandle Walker)
	{
		TArray<FExploreChoice> Candidates;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Candidates; }
		const int32 Range = static_cast<int32>(XWAIRules::GetThreshold(TEXT("ExploreMaxDistance")));
		const int32 SafeDistance = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"))) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
		for (const FLeafSite& Site : World.Exploration.Leaves)   // 生成序：确定
		{
			if (!Site.Map.IsSet() || !IsMapOf(World, Site.Map, CivHandle) || Taken.Contains(Site.Tile) || !Knowledge->IsExplored(Site.Tile)) { continue; }
			if (Site.Explorer.IsSet() && Site.Explorer != Walker && World.GetEntities().FindPerson(Site.Explorer)) { continue; }
			const int32 Distance = World.GetGrid().GetDistance(Origin, Site.Tile);
			if (Distance > Range || !XWMovement::IsStandable(World.GetMap(), Site.Tile, Walk)) { continue; }
			if (World.GetOccupancy().GetPeopleAt(Site.Tile).ContainsByPredicate([Walker](FPersonHandle H) { return H != Walker; })) { continue; }   // 有别人站着：站不进去
			if (Threats.ContainsByPredicate([&World, &Site, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Site.Tile) <= SafeDistance; })) { continue; }
			Candidates.Add({ Site.Tile, Site.Map, Distance, !Site.GiftPathway.IsNone() });
		}
		Algo::StableSortBy(Candidates, [](const FExploreChoice& C) { return C.Distance; });
		Algo::StableSortBy(Candidates, [](const FExploreChoice& C) { return C.bGift ? 0 : 1; });   // 保底那一处排最前，其余照远近
		return Candidates;
	}
}

/** 从 Starts 里任一格走不走得到（带上本人：不进不让进的领土） */
bool ReachableFrom(const FXWWorld& World, FCivilizationHandle CivHandle, const TArray<int32>& Starts, int32 Tile, FPersonHandle Walker)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	if (!Civ || !Knowledge) { return false; }
	const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
	return Starts.Contains(Tile) || Starts.ContainsByPredicate([&](int32 From) { return PathExists(World, *Knowledge, Walk, From, Tile, Walker); });
}

/** 同上，取第一个走得到的（同一趟找下一处用） */
FExploreChoice FindExploreSite(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, const TSet<int32>& Taken, FPersonHandle Walker)
{
	for (const FExploreChoice& C : ExploreCandidates(World, CivHandle, Origin, Taken, Walker))
	{
		if (ReachableFrom(World, CivHandle, Starts, C.Tile, Walker)) { return C; }
	}
	return FExploreChoice();
}

namespace
{
	FString ExploreWhy(const FXWWorld& World, const FExploreChoice& C)
	{
		const FHexOffset O = World.GetGrid().ToOffset(C.Tile);
		return XWText::Fmt(TEXT("Rule.Why.ExploreGo"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Distance"), XWText::Int(C.Distance));
	}
}

/** 派人去探查：本文明在外探查的没到上限；每座还能外派的城看离它最近的能去的点，挑属性最合适的人（按地形猜类型） */
/** 玩家国的传教、探索由办这件事的人（指派专人或机构主事）每年派，派人树那一片不替他派；别国由派人树派 */

void DispatchExplorers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	if (LeftToDuty(World, CivHandle)) { return; }
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	// 同时在外探查的上限跟城数走（上限固定的话，大国会压着几十张没探的宝图）
	const int32 Cap = FMath::Max(static_cast<int32>(XWAIRules::GetThreshold(TEXT("MaxExplorers"))), FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("MaxExplorersPerCity")) * Cities.Num()));
	TOptional<bool> bWantsLeaves;
	for (FCityHandle CityHandle : Cities)   // 注册表序：确定
	{
		int32 Explorers = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Explore && P && P->Civilization == CivHandle) { ++Explorers; }
		}
		if (Explorers >= Cap)   // 到了上限：本国有人晋升只差理性之叶就多派几个（晋升补给；只在到上限时判一次，WantsAppeasement 对本国每人跑晋升检查）
		{
			if (!bWantsLeaves.IsSet()) { bWantsLeaves = WantsAppeasement(World, CivHandle); }
			if (!bWantsLeaves.GetValue() || Explorers >= Cap + static_cast<int32>(XWAIRules::GetThreshold(TEXT("PromoteNeedExtraExplorers")))) { return; }
		}
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || DispatchRoom(World, CityHandle, *City) <= 0) { continue; }
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(City->CenterTile, Ring);
		FExploreChoice Site;
		FPersonHandle Pick;
		float Best = -1.0f;
		for (const FExploreChoice& C : ExploreCandidates(World, CivHandle, City->CenterTile, TakenTargets(World, FPersonHandle()), FPersonHandle()))
		{
			// 派谁：按地形猜的类型挑判定属性最高的；城主、王、专家、倒下的不派；同分按市民名单序
			const FName Guess = GuessKind(World, CivHandle, C.Tile);
			FPersonHandle Who;
			float Score = -1.0f;
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, *City) || H == King) { continue; }
				if (World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
				const float Raw = ExplorerScore(*P, Guess);
				const float S = Raw >= 0.0f ? Raw * JobLean(World, H, EPersonJobKind::Explore) : Raw;
				if (S > Score) { Score = S; Who = H; }
			}
			if (!Who.IsSet() || Score < 0.0f) { continue; }
			if (!ReachableFrom(World, CivHandle, Ring, C.Tile, Who)) { continue; }   // 带上本人查：不让进的领土绕不过去就换下一处
			Site = C;
			Pick = Who;
			Best = Score;
			break;
		}
		if (Site.Tile == INDEX_NONE) { continue; }

		FPersonJob Job;
		Job.Kind = EPersonJobKind::Explore;
		Job.Home = CityHandle;
		Job.TargetTile = Site.Tile;
		Job.SinceTurn = World.GetCurrentTurn();
		SendOut(World, Stats, Pick, Job, ExploreWhy(World, Site) + XWText::Fmt(TEXT("Rule.Why.ExploreScore"), TEXT("Score"), XWText::Num(Best, 1)));
	}
}

/** 探查的人这回合做什么：那一处结算了就记结果、同一趟找下一处；到了就下令探查、然后站着等；没到就走 */
bool DoExplore(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
{
	const FLeafSite* Site = World.Exploration.Leaves.FindByPredicate([&Job](const FLeafSite& S) { return S.Tile == Job.TargetTile && S.Map.IsSet(); });
	const bool bMine = Site && Site->Explorer == Handle;
	if (!Site || !IsMapOf(World, Site->Map, P.Civilization)
		|| (Site->Explorer.IsSet() && !bMine && World.GetEntities().FindPerson(Site->Explorer)))
	{
		if (!Site && P.TileIndex == Job.TargetTile)   // 站在那一格上、那一处没了：是自己探完结算了
		{
			++Stats.Explored;
			const bool bGot = World.RecentEvents.ContainsByPredicate([Handle, &Job](const FWorldEvent& E)
			{
				return E.Kind == EWorldEventKind::ExploreDone && E.Person == Handle && E.Tile == Job.TargetTile && E.Count > 0;
			});
			if (bGot) { ++Stats.ExploreGot; }
			++Stats.JobEnds.FindOrAdd(bGot ? TEXT("Explore: Done(Found)") : TEXT("Explore: Done(Nothing)"));
		}
		// 同一趟找离自己最近的下一处
		const FExploreChoice Next = FindExploreSite(World, P.Civilization, P.TileIndex, { P.TileIndex }, TakenTargets(World, Handle), Handle);
		if (Next.Tile == INDEX_NONE) { OutWhyEnd.Set(TEXT("NothingToExplore")); return false; }
		Job.TargetTile = Next.Tile;
		Job.SinceTurn = World.GetCurrentTurn();   // 换目标：等待从这回合重新算
		Site = World.Exploration.Leaves.FindByPredicate([&Job](const FLeafSite& S) { return S.Tile == Job.TargetTile && S.Map.IsSet(); });
	}
	if (P.TileIndex == Job.TargetTile)
	{
		if (Site && Site->Explorer == Handle) { return true; }   // 在探：站着等结算
		if (const FXWCommand* Explore = Obs.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::Explore; }))
		{
			Order(Out, *Explore, XWText::Str(TEXT("Rule.Why.ExploreHere")));
		}
		return true;   // 这回合下不了（比如没候选）就原地等
	}
	if (P.MovementLeft <= 0.0f) { return true; }
	const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
	FJobEnd Fail;
	if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.ExploreWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
	if (World.GetCurrentTurn() - Job.SinceTurn < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }
	OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
	return false;
}

// ---- 传教 ----

/** 这个人能不能去传（信本文明主神、有布道、信徒以上，不看教派；一次传教只给信仰度加点，不看能不能当场转人） */
bool CanPreachFor(const FXWWorld& World, FPersonHandle H, const FPerson& P, const FCivilization& Civ)
{
	return Civ.PrimaryGod.IsSet() && P.MainGod == Civ.PrimaryGod
		&& XWMissionary::GetPreach(World, H) > 0.0f && P.Rank >= ESequenceRank::Believer;
}

namespace
{
	/**
	 * 离 Origin「传教最远距离」格内、能去传的城（本国城里还有不信本国主神的人也算），从近到远取第一个有落脚格的：别国的城要这个文明见过；不跳过的话，
	 * 正在交战的国家、本文明承诺过不对它传教的国家都不去。落脚格 = 城周围一格里见过的、站得上去的、没别人站着的、
	 * 离看得见的敌人「遇敌回撤距离」+ 1 格以外的、带上本人从 Starts 走得到的（不让进的领土走不进去）
	 */
	TArray<FPreachChoice> PreachTargets(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, FPersonHandle Walker, FCityHandle Except, int32 Max)
	{
		TArray<FPreachChoice> Found;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Found; }
		const int32 Range = static_cast<int32>(XWAIRules::GetThreshold(TEXT("PreachMaxDistance")));
		const int32 SafeDistance = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"))) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
		TArray<FPreachChoice> Candidates;
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle H : All)   // 注册表序：同距离取先登记的
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City || H == Except || !City->Civilization.IsSet()) { continue; }
			if (City->Civilization == CivHandle)   // 本国的城也传：城里还有不信本国主神的人才去
			{
				if (!City->Citizens.ContainsByPredicate([&World, Civ](FPersonHandle C) { const FPerson* Q = World.GetEntities().FindPerson(C); return Q && !Q->IsMonster() && Q->MainGod != Civ->PrimaryGod; })) { continue; }
			}
			else
			{
				if (!Knowledge->IsExplored(City->CenterTile)) { continue; }
				if (XWRelations::IsAtWar(World.GetEntities(), CivHandle, City->Civilization)) { continue; }   // 交战中的国不去
				if (XWDiplomacy::HasAgreement(World, CivHandle, City->Civilization, EDealItemKind::NoPreachPromise)) { continue; }   // 承诺过不传：去了就违约
			}
			const int32 Distance = World.GetGrid().GetDistance(Origin, City->CenterTile);
			if (Distance > Range) { continue; }
			Candidates.Add({ H, INDEX_NONE, Distance });
		}
		Algo::StableSortBy(Candidates, [](const FPreachChoice& C) { return C.Distance; });
		for (FPreachChoice& C : Candidates)
		{
			if (Found.Num() >= Max) { break; }
			const FCity* City = World.GetCities().Find(C.City);
			TArray<int32> Ring;
			World.GetGrid().GetNeighbors(City->CenterTile, Ring);
			Algo::StableSortBy(Ring, [&World, Origin](int32 T) { return World.GetGrid().GetDistance(Origin, T); });   // 离自己近的落脚格先试
			for (int32 Spot : Ring)
			{
				if (Spot == INDEX_NONE || !Knowledge->IsExplored(Spot) || XWCityDefense::IsCityCenter(World, Spot) || !XWMovement::IsStandable(World.GetMap(), Spot, Walk)) { continue; }
				if (World.GetOccupancy().GetPeopleAt(Spot).ContainsByPredicate([Walker](FPersonHandle P) { return P != Walker; })) { continue; }
				if (Threats.ContainsByPredicate([&World, Spot, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Spot) <= SafeDistance; })) { continue; }
				if (Walker.IsSet() && !XWDiplomacy::MayEnterTerritory(World, Walker, Spot)) { continue; }
				if (!ReachableFrom(World, CivHandle, Starts, Spot, Walker)) { continue; }
				C.Spot = Spot;
				Found.Add(C);
				break;
			}
		}
		return Found;
	}
}

/** 同上，取第一个 */
FPreachChoice FindPreachTarget(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, FPersonHandle Walker, FCityHandle Except)
{
	const TArray<FPreachChoice> Found = PreachTargets(World, CivHandle, Origin, Starts, Walker, Except, 1);
	return Found.Num() > 0 ? Found[0] : FPreachChoice();
}

namespace
{
	FString PreachWhy(const FXWWorld& World, const FPreachChoice& C)
	{
		const FCity* City = World.GetCities().Find(C.City);
		return XWText::Fmt(TEXT("Rule.Why.PreachGo"), TEXT("City"), FText::FromString(City ? City->Name : FString(TEXT("?"))), TEXT("Distance"), XWText::Int(C.Distance));
	}
}

/** 派人去传教：解开秘传、有主神、本文明在外传教的没到上限；在各座还能外派的城里，取离目标城最近的那一对派（城里布道最高的人） */
void DispatchPreachers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	if (LeftToDuty(World, CivHandle)) { return; }
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !Civ->PrimaryGod.IsSet() || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Missionary"), Civ->Progress, World.GetTrees())) { return; }
	int32 Preachers = 0;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
	{
		const FPerson* P = World.GetEntities().FindPerson(J.Key);
		if (J.Value.Kind == EPersonJobKind::Preach && P && P->Civilization == CivHandle) { ++Preachers; }
	}
	if (Preachers >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("MaxPreachers"), Civ))) { return; }

	const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
	FCityHandle BestCity;
	FPersonHandle BestWho;
	FPreachChoice Best;
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	for (FCityHandle CityHandle : Cities)   // 注册表序：同距离取先登记的
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || DispatchRoom(World, CityHandle, *City) <= 0) { continue; }
		// 派谁：信本文明主神、布道最高的；城主、王、专家、倒下的不派；同分按市民名单序
		FPersonHandle Who;
		float WhoPreach = -1.0f;
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, *City) || H == King) { continue; }
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || !CanPreachFor(World, H, *P, *Civ)) { continue; }
			const float Preach = XWMissionary::GetPreach(World, H) * JobLean(World, H, EPersonJobKind::Preach);
			if (Preach > WhoPreach) { WhoPreach = Preach; Who = H; }
		}
		if (!Who.IsSet()) { continue; }
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(City->CenterTile, Ring);
		const FPreachChoice C = FindPreachTarget(World, CivHandle, City->CenterTile, Ring, Who, FCityHandle());
		if (C.City.IsSet() && (!Best.City.IsSet() || C.Distance < Best.Distance)) { Best = C; BestCity = CityHandle; BestWho = Who; }
	}
	if (!Best.City.IsSet()) { return; }
	FPersonJob Job;
	Job.Kind = EPersonJobKind::Preach;
	Job.Home = BestCity;
	Job.TargetCity = Best.City;
	Job.TargetTile = Best.Spot;
	Job.SinceTurn = World.GetCurrentTurn();
	SendOut(World, Stats, BestWho, Job, PreachWhy(World, Best) + XWText::Fmt(TEXT("Rule.Why.PreachScore"), TEXT("Preach"), XWText::Num(XWMissionary::GetPreach(World, BestWho), 1)));
}

/**
 * 传教的人这回合做什么：正在传就站着等；上一次判定结束了就记结果——一个都没转过来就换附近下一座城；
 * 挨着目标城就下令传教；没到就走（落脚格被占了就换一格）
 */
bool DoPreach(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(P.Civilization);
	if (!Civ || !CanPreachFor(World, Handle, P, *Civ)) { OutWhyEnd.Set(TEXT("FaithChanged")); return false; }
	if (P.PreachCity == Job.TargetCity) { return true; }   // 在传：站着等判定

	// 上一次判定的结果（从下令那回合起的「传教完成」）：记统计；一个都没转过来就换城
	bool bSwitch = false;
	for (const FWorldEvent& E : World.RecentEvents)
	{
		if (E.Kind != EWorldEventKind::PreachDone || E.Person != Handle || E.Turn < Job.SinceTurn) { continue; }
		++Stats.Preached;
		Stats.Converted += E.Count;
		if (E.Count == 0) { bSwitch = true; }
		Job.SinceTurn = World.GetCurrentTurn();   // 这一次记过了
	}
	const FCity* Target = World.GetCities().Find(Job.TargetCity);
	const FCivilizationHandle Owner = Target ? Target->Civilization : FCivilizationHandle();
	const bool bInvalid = !Target || !Owner.IsSet() || (Owner != P.Civilization && XWRelations::IsAtWar(World.GetEntities(), P.Civilization, Owner))   // 本国的城也能传
		|| XWDiplomacy::HasAgreement(World, P.Civilization, Owner, EDealItemKind::NoPreachPromise);
	if (bSwitch || bInvalid)
	{
		const FPreachChoice Next = FindPreachTarget(World, P.Civilization, P.TileIndex, { P.TileIndex }, Handle, Job.TargetCity);
		if (!Next.City.IsSet()) { OutWhyEnd.Set(bSwitch ? TEXT("NoOtherCity") : TEXT("TargetCityClosed")); return false; }
		Job.TargetCity = Next.City;
		Job.TargetTile = Next.Spot;
		Job.SinceTurn = World.GetCurrentTurn();
		Target = World.GetCities().Find(Job.TargetCity);
	}

	if (World.GetGrid().GetDistance(P.TileIndex, Target->CenterTile) == 1)
	{
		if (const FXWCommand* Preach = Obs.Actions.FindByPredicate([&Job](const FXWCommand& C) { return C.Verb == ECommandVerb::Preach && C.City == Job.TargetCity; }))
		{
			Order(Out, *Preach, XWText::Fmt(TEXT("Rule.Why.PreachHere"), TEXT("City"), FText::FromString(Target->Name)));
			Job.SinceTurn = World.GetCurrentTurn();   // 从这回合起等这一次的判定
		}
		return true;   // 这回合下不了（比如行动用完）就原地等
	}
	if (P.MovementLeft <= 0.0f) { return true; }
	if (World.GetOccupancy().GetPeopleAt(Job.TargetTile).ContainsByPredicate([Handle](FPersonHandle O) { return O != Handle; }))
	{
		const FPreachChoice Again = FindPreachTarget(World, P.Civilization, P.TileIndex, { P.TileIndex }, Handle, FCityHandle());
		if (Again.City == Job.TargetCity) { Job.TargetTile = Again.Spot; }   // 同一座城换一格落脚
	}
	FJobEnd Fail;
	if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.PreachWalk"), TEXT("City"), FText::FromString(Target->Name)), Out, &Fail)) { return true; }
	if (World.GetCurrentTurn() - Job.SinceTurn < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }
	OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
	return false;
}

// ---- 闯神迹 ----

// 探索神迹：规则兜底配队、落脚，到了由队长下「探索」令开一桩差事，之后探索带着走、按章推进；Job.Id 记神迹 Id
const FExploreSite* TrialSite(const FXWWorld& World, FName Landmark) { return XWExploration::FindWonderSite(World, Landmark); }

namespace
{
	/** 难度（守卫的档、判定扣的） */
	int32 TrialTier(const FXWWorld& World, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return S ? S->Difficulty : 0; }
	/** 配队时挑人看的四维（轮着挑，队里四维齐全） */
	EAttribute TrialAttribute(int32 Index) { static const EAttribute Order[] = { EAttribute::Strength, EAttribute::Agility, EAttribute::Intelligence, EAttribute::Endurance }; return Order[FMath::Abs(Index) % 4]; }
}
/** 对本国结束了：探完了（谁探完都关闭）、本国还没发现 */
bool TrialDoneFor(const FXWWorld& World, FCivilizationHandle Civ, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return !S || S->bDone || !XWExploration::IsKnownBy(*S, Civ); }

namespace
{
	/** 这一队打得过守卫的几率（估的：全队神性对守卫的血） */
	float TrialChance(const FXWWorld& World, const TArray<FPersonHandle>& Team, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return S ? XWExploration::EstimateChance(World, S->Id, Team) : 0.0f; }
}

/** 神性不多于这么多的人不派（难度 × `BadDivinityPerDifficulty`） */
float TrialRisk(const FXWWorld& World, FName Landmark) { return XWExploration::GetParams().BadDivinityPerDifficulty * TrialTier(World, Landmark); }

/** Center 周围 Radius 格内、这个文明认知地图上的神迹（见过的格、本国发现了的探索点），按种类归在一起；Only 不空就只要这一种。顺序 = 螺旋序（确定） */
TArray<FSeenLandmark> SeenLandmarks(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Center, int32 Radius, FName Only)
{
	TArray<FSeenLandmark> Out;
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	if (!Knowledge) { return Out; }
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Center, Radius, Disk);
	for (int32 T : Disk)
	{
		if (!Knowledge->IsExplored(T)) { continue; }
		const FLandmarkDef* Def = XWLandmarks::FindAt(Knowledge->GetBelievedMap(), T);
		if (!Def || (!Only.IsNone() && Def->Id != Only)) { continue; }
		const FExploreSite* Site = XWExploration::FindWonderSite(World, Def->Id);
		if (!Site || !XWExploration::IsKnownBy(*Site, CivHandle)) { continue; }
		FSeenLandmark* L = Out.FindByPredicate([Def](const FSeenLandmark& X) { return X.Id == Def->Id; });
		if (!L) { L = &Out.AddDefaulted_GetRef(); L->Id = Def->Id; }
		L->Tiles.Add(T);
	}
	return Out;
}

/** 这个神迹挨着的、能落脚的格：神迹格本身或挨着的格里见过的、站得上去的、没别人站着的、离看得见的敌人远的；按离 Origin 近的排 */
TArray<int32> TrialSpots(const FXWWorld& World, FCivilizationHandle CivHandle, const FSeenLandmark& Inst, int32 Origin, const TSet<int32>& Taken, FPersonHandle Except)
{
	TArray<int32> Out;
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	if (!Civ || !Knowledge) { return Out; }
	const int32 SafeDistance = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"))) + 1;
	const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
	const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
	TSet<int32> Seen;
	for (int32 Tile : Inst.Tiles)
	{
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(Tile, Around);
		Around.Insert(Tile, 0);
		for (int32 T : Around)
		{
			if (T == INDEX_NONE || Seen.Contains(T)) { continue; }
			Seen.Add(T);
			if (Taken.Contains(T) || !Knowledge->IsExplored(T) || XWCityDefense::IsCityCenter(World, T) || !XWMovement::IsStandable(World.GetMap(), T, Walk)) { continue; }
			if (World.GetOccupancy().GetPeopleAt(T).ContainsByPredicate([Except](FPersonHandle H) { return H != Except; })) { continue; }
			if (Threats.ContainsByPredicate([&World, T, SafeDistance](int32 X) { return World.GetGrid().GetDistance(X, T) <= SafeDistance; })) { continue; }
			Out.Add(T);
		}
	}
	Algo::StableSortBy(Out, [&World, Origin](int32 T) { return World.GetGrid().GetDistance(Origin, T); });
	return Out;
}

/** 本文明闯这个神迹的队伍（挂着同一个神迹「闯神迹」工作的人，按句柄排；第一个是领队） */
TArray<FPersonHandle> TrialTeam(const FXWWorld& World, FCivilizationHandle CivHandle, FName Landmark)
{
	TArray<FPersonHandle> Team;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
	{
		const FPerson* P = World.GetEntities().FindPerson(J.Key);
		if (J.Value.Kind == EPersonJobKind::Trial && J.Value.Id == Landmark && P && P->Civilization == CivHandle) { Team.Add(J.Key); }
	}
	Team.Sort();
	return Team;
}

namespace
{
	/**
	 * 闯神迹配队：最多 Room 人，第 i 个挑「第 Stage + i 关（剩下几关里轮着）考的属性」最高的（城主、王、专家、倒下的、
	 * 神性不多于 档 × 10 的）；落脚格按人分（带上本人从 Ring 查走得到）
	 */
	void BuildTrialTeam(const FXWWorld& World, FCivilizationHandle CivHandle, const FCity* City, FPersonHandle King, const FSeenLandmark& Inst, int32 Room,
		int32 Origin, const TArray<int32>& Ring, TArray<FPersonHandle>& Team, TArray<int32>& Spots)
	{
		const float Risk = TrialRisk(World, Inst.Id);
		TSet<int32> TakenSpots;
		for (int32 I = 0; I < Room; ++I)
		{
			FPersonHandle Who;
			if (City)
			{
				const EAttribute Attr = TrialAttribute(I);
				float Best = -1.0f;
				for (FPersonHandle H : City->Citizens)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || Team.Contains(H) || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, *City) || H == King) { continue; }
					if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || P->GetHeldDivinity() <= Risk || XWErrands::IsBusy(World, H)) { continue; }
					const float V = P->GetEffectiveAttribute(Attr) * JobLean(World, H, EPersonJobKind::Trial);
					if (V > Best) { Best = V; Who = H; }
				}
			}
			if (!Who.IsSet()) { break; }
			int32 Spot = INDEX_NONE;
			for (int32 T : TrialSpots(World, CivHandle, Inst, Origin, TakenSpots, FPersonHandle()))
			{
				if (XWDiplomacy::MayEnterTerritory(World, Who, T) && ReachableFrom(World, CivHandle, Ring, T, Who)) { Spot = T; break; }
			}
			if (Spot == INDEX_NONE) { break; }
			Team.Add(Who);
			Spots.Add(Spot);
			TakenSpots.Add(Spot);
		}
	}
}

/**
 * 派一队去闯神迹：本文明在外的队没到「同时闯关队数」；每座还能外派的城看「闯神迹最远距离」格内见过、没通关的神迹，从近到远：
 * 队伍最多 3 人（名额不够就少派），按接下来几关考的属性分头挑（城主、王、专家、倒下的、神性不多于 档 × 10 的不挑），
 * 这一关预计成功率 ≥「闯关最低成功率」、每人都有走得到的落脚格才派
 */
void DispatchTrialTeam(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	if (LeftToDuty(World, CivHandle)) { return; }   // 职守「闯神迹」才派
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	if (!Civ || !Knowledge) { return; }
	TSet<FName> Teams;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
	{
		const FPerson* P = World.GetEntities().FindPerson(J.Key);
		if (J.Value.Kind == EPersonJobKind::Trial && P && P->Civilization == CivHandle) { Teams.Add(J.Value.Id); }
	}
	int32 Running = 0;   // 已经在探的队（差事办着）也算
	for (const FExploreSite& S : World.Exploration.Sites)
	{
		const FErrand* E = S.Errand != INDEX_NONE ? XWErrands::Find(World, S.Errand) : nullptr;
		const FPerson* L = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
		if (L && L->Civilization == CivHandle) { ++Running; }
	}
	const bool bPlayer = SendContext().bPlayer;   // 玩家列候选：不限同时几队、不看胜率线（胜率写在候选里）
	if (!bPlayer && Teams.Num() + Running >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("MaxTrialTeams"), Civ))) { return; }
	const int32 Range = static_cast<int32>(XWAIRules::GetThreshold(TEXT("TrialMaxDistance"), Civ));
	const float MinChance = XWAIRules::GetThreshold(TEXT("TrialMinSuccessRate"));
	const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	for (FCityHandle CityHandle : Cities)   // 注册表序：确定
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const int32 Room = City ? FMath::Min(3, DispatchRoom(World, CityHandle, *City)) : 0;
		if (Room <= 0) { continue; }
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(City->CenterTile, Ring);

		const TArray<FSeenLandmark> Landmarks = SeenLandmarks(World, CivHandle, City->CenterTile, Range);   // 螺旋序：从近到远
		for (const FSeenLandmark& Inst : Landmarks)
		{
			const int32 Tier = TrialTier(World, Inst.Id);
			const FExploreSite* Site = TrialSite(World, Inst.Id);
			if (Teams.Contains(Inst.Id) || TrialDoneFor(World, CivHandle, Inst.Id) || (Site && Site->Errand != INDEX_NONE)) { continue; }   // 没探完、本国发现了、没人在探的才去
			TArray<FPersonHandle> Team;
			TArray<int32> Spots;
			BuildTrialTeam(World, CivHandle, City, King, Inst, Room, City->CenterTile, Ring, Team, Spots);
			if (Team.Num() == 0) { continue; }
			int32 BestRank = 0;   // 难度不超过队里最强那人的序列 + 1
			for (FPersonHandle H : Team) { if (const FPerson* X = World.GetEntities().FindPerson(H)) { BestRank = FMath::Max(BestRank, static_cast<int32>(X->Rank)); } }
			if (!bPlayer && Tier > BestRank + 1) { continue; }
			const float Chance = TrialChance(World, Team, Inst.Id);
			if (!bPlayer && Chance < MinChance) { continue; }

			const FLandmarkDef* Def = XWLandmarks::Find(Inst.Id);
			TArray<FPersonJob> Jobs;
			for (int32 I = 0; I < Team.Num(); ++I)
			{
				FPersonJob& Job = Jobs.AddDefaulted_GetRef();
				Job.Kind = EPersonJobKind::Trial;
				Job.Home = CityHandle;
				Job.TargetTile = Spots[I];
				Job.Id = Inst.Id;
				Job.SinceTurn = World.GetCurrentTurn();
			}
			SendTeam(World, Stats, Team, Jobs, XWText::Fmt(TEXT("Rule.Why.TrialGo"),
				TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Inst.Id.ToString()), TEXT("Tier"), XWText::Int(Tier), TEXT("Team"), XWText::Int(Team.Num()), TEXT("Chance"), XWText::Num(Chance * 100.0f)));
			if (!bPlayer) { return; }   // 一回合派一队；玩家列候选时列全
		}
	}
}

/**
 * 闯神迹的人这回合做什么。领队（队里句柄最小的）：读上一次闯关的结果（没过记连败）；通关、连败到上限、或有人神性不多于 档 × 10
 * 就整队散掉；人到齐（或等满「工作最多等」回合）就带上已到的人下令闯关。队员：没到就走，到了站着等；领队散了就回城
 */
bool DoTrial(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
{
	const float Risk = TrialRisk(World, Job.Id);
	const TArray<FPersonHandle> Team = TrialTeam(World, P.Civilization, Job.Id);
	const bool bLeader = Team.Num() > 0 && Team[0] == Handle;
	auto Disband = [&World, &Team, Handle]()
	{
		for (FPersonHandle H : Team) { if (H != Handle) { World.Errands.Walks.Remove(H); } }   // 整队回城（他们下回合没工作就回城）
	};

	if (bLeader)
	{
		for (const FWorldEvent& E : World.RecentEvents)   // 上一次闯关（下令那回合起）的结果
		{
			if (E.Kind != EWorldEventKind::TrialDone || E.Person != Handle || E.Id != Job.Id || E.Turn < Job.SinceTurn) { continue; }
			++Stats.TrialTries;
			if (E.Count > 0) { ++Stats.TrialPassed; Job.Misses = 0; } else { ++Job.Misses; }
			if (E.Count == 2) { ++Stats.TrialCleared; }
			Job.SinceTurn = World.GetCurrentTurn();
		}
	}
	if (TrialDoneFor(World, P.Civilization, Job.Id))
	{
		const FExploreSite* Done = TrialSite(World, Job.Id);
		OutWhyEnd.Set(Done && Done->DoneBy == P.Civilization ? TEXT("Cleared") : TEXT("ClaimedByOther"));
		if (bLeader) { Disband(); }
		return false;
	}
	if (!Team.Contains(Handle) || (!bLeader && !World.Errands.Walks.Contains(Team[0]))) { OutWhyEnd.Set(TEXT("TeamBroken")); return false; }
	if (bLeader && Job.Misses >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("TrialMaxLossStreak")))) { OutWhyEnd.Set(TEXT("LossStreak")); Disband(); return false; }

	const TArray<FSeenLandmark> Found = SeenLandmarks(World, P.Civilization, Job.TargetTile, 4, Job.Id);   // 落脚格挨着神迹，4 格内够找全它的格
	const FSeenLandmark* Inst = Found.Num() > 0 ? &Found[0] : nullptr;
	auto IsNear = [&World, Inst](const FPerson& X)
	{
		return Inst && X.IsOnMap() && Inst->Tiles.ContainsByPredicate([&World, &X](int32 T) { return World.GetGrid().GetDistance(T, X.TileIndex) <= 1; });
	};

	if (IsNear(P))
	{
		if (!bLeader) { return true; }   // 队员：站着等领队下令
		TArray<FPersonHandle> Here;
		bool bAll = true;
		for (FPersonHandle H : Team)
		{
			const FPerson* X = World.GetEntities().FindPerson(H);
			if (X && IsNear(*X)) { Here.Add(H); } else { bAll = false; }
		}
		for (FPersonHandle H : Here)
		{
			const FPerson* X = World.GetEntities().FindPerson(H);
			if (X && X->GetHeldDivinity() <= Risk) { OutWhyEnd.Set(TEXT("DivinityTooLow")); Disband(); return false; }
		}
		if (!bAll && World.GetCurrentTurn() - Job.SinceTurn < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }   // 等人到齐
		const FExploreSite* Site = TrialSite(World, Job.Id);
		if (const FXWCommand* Trial = Site ? Obs.Actions.FindByPredicate([Site](const FXWCommand& C) { return C.Verb == ECommandVerb::ExploreSite && C.Tile == Site->Tile; }) : nullptr)
		{
			FXWCommand C = *Trial;
			for (FPersonHandle H : Here) { if (H != Handle) { C.People.Add(H); } }
			const FLandmarkDef* Def = XWLandmarks::Find(Job.Id);
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.TrialHere"), TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Job.Id.ToString()), TEXT("Team"), XWText::Int(Here.Num())));
			Job.SinceTurn = World.GetCurrentTurn();   // 从这回合起等这一次的结果
		}
		return true;
	}
	if (P.MovementLeft <= 0.0f) { return true; }
	if (World.GetOccupancy().GetPeopleAt(Job.TargetTile).ContainsByPredicate([Handle](FPersonHandle O) { return O != Handle; }) && Inst)
	{
		TSet<int32> Taken;
		for (FPersonHandle H : Team) { if (const FPersonJob* J = World.Errands.Walks.Find(H)) { if (H != Handle) { Taken.Add(J->TargetTile); } } }
		const TArray<int32> Spots = TrialSpots(World, P.Civilization, *Inst, P.TileIndex, Taken, Handle);
		if (Spots.Num() > 0) { Job.TargetTile = Spots[0]; }   // 落脚格被别人站了换一格
	}
	const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
	FJobEnd Fail;
	if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.TrialWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
	if (World.GetCurrentTurn() - Job.SinceTurn < static_cast<int32>(XWAIRules::GetThreshold(TEXT("JobMaxWait")))) { return true; }
	OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
	if (bLeader) { Disband(); }
	return false;
}

// ---- 交战 ----

/** 敌人的档：怪物按物种表；别的人按序列——凡人一档，初阶及以上三档 */
int32 ThreatTier(const FXWWorld& World, FPersonHandle H)
{
	const FPerson* P = World.GetEntities().FindPerson(H);
	if (!P) { return 1; }
	if (P->IsMonster())
	{
		const FMonsterDef* Def = XWMonsters::FindFor(World, H);
		return Def ? FMath::Clamp(Def->Tier, 1, 3) : 1;
	}
	return P->Rank == ESequenceRank::Mortal ? 1 : 3;
}

} // namespace XWRules
