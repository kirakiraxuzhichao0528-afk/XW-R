// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/TradeRoutes.h"
#include "World/Errands.h"
#include "Entity/DistrictRegistry.h"
#include "World/Modifiers.h"
#include "Entity/LifeStage.h"
#include "World/WorldEvents.h"
#include "World/LandmarkTypes.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Movement/HexPathfinder.h"
#include "Progress/CivilizationProgress.h"
#include "World/XWWorld.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "Core/XWText.h"

const TCHAR* GetTradeResultName(ETradeResult Result)
{
	switch (Result)
	{
	case ETradeResult::Ok:              return XWText::Ptr(TEXT("Enum.ETradeResult.Ok"));
	case ETradeResult::InvalidCity:     return XWText::Ptr(TEXT("Enum.ETradeResult.InvalidCity"));
	case ETradeResult::NotUnlocked:     return XWText::Ptr(TEXT("Enum.ETradeResult.NotUnlocked"));
	case ETradeResult::SameCity:        return XWText::Ptr(TEXT("Enum.ETradeResult.SameCity"));
	case ETradeResult::AlreadyHasRoute: return XWText::Ptr(TEXT("Enum.ETradeResult.AlreadyHasRoute"));
	case ETradeResult::TooManyRoutes:   return XWText::Ptr(TEXT("Enum.ETradeResult.TooManyRoutes"));
	case ETradeResult::NoCitizenToSend: return XWText::Ptr(TEXT("Enum.ETradeResult.NoCitizenToSend"));
	case ETradeResult::Unreachable:     return XWText::Ptr(TEXT("Enum.ETradeResult.Unreachable"));
	case ETradeResult::Guarded:         return XWText::Ptr(TEXT("Enum.ETradeResult.Guarded"));
	case ETradeResult::Closed:          return XWText::Ptr(TEXT("Enum.ETradeResult.Closed"));
	case ETradeResult::Embargoed:       return XWText::Ptr(TEXT("Enum.ETradeResult.Embargoed"));
	default:                            return XWText::Ptr(TEXT("Enum.ETradeResult.Default"));
	}
}

namespace XWTrade
{

static FRoutePairGold GRoutePairGold = nullptr;
static FRoutePairBlock GRoutePairBlock = nullptr;

void SetRoutePairHooks(FRoutePairGold Gold, FRoutePairBlock Block) { GRoutePairGold = Gold; GRoutePairBlock = Block; }

/** 禁运（L7a）：两国之间开不了、在跑的断 */
static bool IsPairBlocked(const FXWWorld& World, FCityHandle A, FCityHandle B)
{
	const FCity* CA = World.GetCities().Find(A);
	const FCity* CB = World.GetCities().Find(B);
	return GRoutePairBlock && CA && CB && GRoutePairBlock(World, CA->Civilization, CB->Civilization);
}

/** 这座城此刻发出去了几条路线 */
/** 最后入籍的成年人（重做落地 2c：未成年不出城）；没有返回空 */
static FPersonHandle LastAdultCitizen(const FXWWorld& World, const FCity& City)
{
	for (int32 I = City.Citizens.Num() - 1; I >= 0; --I)
	{
		const FPerson* P = World.GetEntities().FindPerson(City.Citizens[I]);
		if (P && XWLifeStage::IsAdult(*P)) { return City.Citizens[I]; }
	}
	return FPersonHandle();
}

static int32 CountRoutesFrom(FCityHandle City, const FXWWorld& World)
{
	int32 Count = 0;
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		if (Route.HomeCity == City) { ++Count; }
	}
	return Count;
}

ETradeResult CanEstablish(FCityHandle From, FCityHandle To, const FXWWorld& World)
{
	const FCity* FromCity = World.GetCities().Find(From);
	const FCity* ToCity = World.GetCities().Find(To);
	if (!FromCity || !ToCity)
	{
		return ETradeResult::InvalidCity;
	}

	if (From == To)
	{
		return ETradeResult::SameCity;
	}

	if (IsPairBlocked(World, From, To))
	{
		return ETradeResult::Embargoed;
	}

	// ⚠️ 与采集同一套：能不能经商是**文明级的解锁**，不是"这个人会不会"
	{
		const FCivilization* Civ =
			World.GetEntities().FindCivilization(FromCity->Civilization);
		if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Other,
			World.TradeParams.TradeUnlock, Civ->Progress, World.GetTrees()))
		{
			return ETradeResult::NotUnlocked;
		}
	}

	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		if (Route.HomeCity == From && Route.TargetCity == To)
		{
			return ETradeResult::AlreadyHasRoute;
		}
	}

	if (CountRoutesFrom(From, World) >= World.TradeParams.MaxRoutesPerCity
		+ FMath::RoundToInt(XWModifiers::Apply(World, FModifierTarget::OfCity(From), TEXT("TradeRouteCapacity"), 0.0f)))   // 行会会馆 +1（3d-6）
	{
		return ETradeResult::TooManyRoutes;
	}

	if (!LastAdultCitizen(World, *FromCity).IsSet())   // 没有成年人可派（2c）
	{
		return ETradeResult::NoCitizenToSend;
	}

	// 目标国对本国戒备：商人进不去它的领土，开了也走不到（旧 H-159，2026-10-05）
	if (ToCity->Civilization.IsSet() && FromCity->Civilization.IsSet() && ToCity->Civilization != FromCity->Civilization
		&& XWRelations::GetState(World, FromCity->Civilization, ToCity->Civilization) == EDiplomaticState::Guarded)
	{
		return ETradeResult::Guarded;
	}

	// ⚠️⚠️ **走得到吗** —— 这一条必须在 CanEstablish 里，不能只在 Establish 里。
	//
	//   踩过一次：`CanEstablish` 对每一对城都说「可以开」，
	//   而 `Establish` 每次都因为走不到而失败 —— 长跑里商路恒为 0，
	//   诊断却一片"可以开"。
	//
	//   ⭐ **一个 Can 函数说是、Do 函数说不是，本身就是个 bug** ——
	//      它会把所有依赖 Can 的判断（AI、面板、测试）一起带偏。
	//
	// ⚠️ 这里直接用寻路器而不是 World.PlanPath —— 后者要一个站在地图上的"人"，
	//    而此刻商人还没被派出来。
	// 2026-10-04（AI c3 后）：口径对齐 `Establish` 真开时那一次寻路——派的是市民名单最后一个，
	//   他先出城站到城周围一格，再按**他本人**的移动参数走（高低差、坡、近海涉水都按人算）；
	//   商路先登记再寻路，所以商人不受边界、控制区约束；途中不能穿过别的城。
	//   原先从城中心按世界通用参数寻路，候选说能开、真开失败，规则兜底每回合重试。
	{
		const FPersonHandle Merchant = LastAdultCitizen(World, *FromCity);   // 未成年不当商人（2c）
		int32 Start = INDEX_NONE;
		switch (World.CanLeaveCity(Merchant, INDEX_NONE, &Start))
		{
		case ECityPassResult::Ok:         break;
		case ECityPassResult::CenterFull: return ETradeResult::InvalidCity;   // 同 Establish
		default:                          return ETradeResult::NoCitizenToSend;
		}

		const FHexPathfinder Pathfinder(World.GetGrid(), World.GetMap());

		FPathRequest Request;
		Request.StartTile = Start;
		Request.GoalTile = ToCity->CenterTile;
		Request.CostParams = World.GetMovementParamsFor(Merchant);   // 含近海涉水：商人也是人，能涉水的人当商人就能走近海（用户 2026-10-04 定）
		if (World.GetDistricts().CityHasBuildingTag(From, TEXT("WaterWork"))) { Request.CostParams.bCoastalWading = true; }   // 从有船坞的城出发的商路走水路（3d-6）
		// ER-6-11d d3-0：途中不能穿过别的城（终点是目标城，不算路过）
		const int32 Goal = ToCity->CenterTile;
		// 旧 H-159：商人不能进的格（戒备国的领土）也挡路，和真开时 `PlanPath` → `MayEnterTerritory` 同口径
		const FCivilizationHandle TraderCiv = FromCity->Civilization;
		Request.IsBlocked.BindLambda([&World, Goal, TraderCiv](int32 Tile) { return (Tile != Goal && World.IsCityCenter(Tile)) || !XWDiplomacy::MayTraderEnter(World, TraderCiv, Tile); });
		Request.IsInEnemyZoC.BindLambda([](int32) { return false; });   // 商人不受控制区约束（同 PlanPath 的非战斗人员分支）

		if (!Pathfinder.FindPath(Request).bSuccess)
		{
			return ETradeResult::Unreachable;
		}
	}

	return ETradeResult::Ok;
}

ETradeResult Establish(FCityHandle From, FCityHandle To, bool bPenetrate,
	FXWWorld& World)
{
	const ETradeResult Check = CanEstablish(From, To, World);
	if (Check != ETradeResult::Ok)
	{
		return Check;
	}

	const FCity* FromCity = World.GetCities().Find(From);
	const FCity* ToCity = World.GetCities().Find(To);

	// --- ⭐⭐⭐ M8.3-4：收编 ③ 贸易 —— ⚠️ 不再直接抓人，改成**申领** ---
	//
	//   ⚠️⚠️ 以前是 `FromCity->Citizens.Last()` 直接拿走 —— ⭐ 贸易排在回合的**最后**，
	//      于是它捡的是驻防和改良都挑剩下的，⭐⭐ 而"抽走一个正在干活的市民"零成本。
	//
	//   ⭐ 商人这一条尤其该有代价：⚠️ 他从此在城外，**随时可能死**
	//      （L3-1 的"人质"），⭐⭐ 而他一死整条商路当场断。
	if (!LastAdultCitizen(World, *FromCity).IsSet())   // 没有成年人可派（2c）
	{
		return ETradeResult::NoCitizenToSend;
	}

	// ⚠️⚠️ 派谁去当商人**没有任何取舍** —— 直接拿市民名单最后一个。
	//    ⭐ 于是「抽走一个正在干活的市民」是**零成本**的。
	//    ⏳ 新 AI 要把这一口接回去（🔗 旧 H-53）。

	// ⭐ 2026-09-26：出城走 `LeaveCity`（连专家岗一起撤；原先只摘市民名单，专家名单里会留着他）
	const FPersonHandle Merchant = LastAdultCitizen(World, *FromCity);   // 未成年不当商人（2c）
	switch (World.LeaveCity(Merchant))
	{
	case ECityPassResult::Ok:         break;
	case ECityPassResult::CenterFull: return ETradeResult::InvalidCity;
	default:                          return ETradeResult::NoCitizenToSend;
	}

	FTradeRoute Route;
	Route.Merchant = Merchant;
	Route.HomeCity = From;
	Route.TargetCity = To;
	Route.State = ETradeLegState::Outbound;
	Route.bPenetrate = bPenetrate;

	// ⚠️⚠️ **没有任何东西记着这个人被商路占用了** —— 🔗 旧 H-53。

	// 先登记再寻路（外交 w5）：边界规则认「是不是某条商路的商人」来放行，寻路那一刻就得认得出
	World.TradeRoutes.Add(Route);

	// ⚠️ 走得到吗 —— 派之前先问一次。
	//    ⭐ 这个检查是从 M5.2 派工人那里学来的：不问的话，
	//       商人会一直"在路上"直到超时，白占一个商路名额。
	{
		const FPathResult Path = World.PlanPath(Merchant, ToCity->CenterTile,
			/*bRespectMovementBudget*/ false);
		if (!Path.bSuccess)
		{
			World.TradeRoutes.Pop();   // 刚登记的那条撤回
			// 他还站在市中心格上 —— 走进城，占格一起清（原先直接入籍，占格表里会留着他）
			World.EnterCity(Merchant);
			return ETradeResult::Unreachable;
		}
	}
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::TradeRouteOpened;
		E.City = From;
		E.OtherCity = To;
		E.Other = Merchant;
		XWEvents::Note(World, MoveTemp(E));
	}
	// 跑商记一桩差事（一人一事，2.0 落地 B5-5）：商路在就一直做，商路无论怎么结束都收尾；他手上原来的差事作罢（人去跑商了）
	{
		if (const FErrand* Old = XWErrands::FindActiveOf(World, Merchant)) { XWErrands::Abandon(World, Old->Id); }
		if (const FErrand* Old = XWErrands::FindOngoingOf(World, Merchant)) { XWErrands::Finish(World, Old->Id, true); }
		FErrandOrder Order;
		Order.Kind = TEXT("Trade");
		Order.Issuer = FNetNode::Of(Merchant);
		Order.Leader = Merchant;
		Order.Target = FNetNode::Of(To);
		Order.TargetTile = ToCity->CenterTile;
		XWErrands::Start(World, Order);
	}

	return ETradeResult::Ok;
}

/**
 * ⭐ 沿路径尽量往前走一回合，并**踩出道路**。
 *
 * ⚠️ `MovePersonTo` 是"要么走到底、要么不走"的 —— M5.2 踩过一次，
 *    这里沿用同样的写法：从最远的一格往回试。
 *
 * ⭐ 道路是**贸易的副产品**（L3-1）：商人走过哪儿，哪儿就有路。
 */
static bool WalkAndPave(FPersonHandle Merchant, int32 GoalTile, FXWWorld& World)
{
	const FPathResult Path =
		World.PlanPath(Merchant, GoalTile, /*bRespectMovementBudget*/ false);

	if (!Path.bSuccess || Path.Tiles.Num() < 2)
	{
		return false;
	}

	const FPerson* Before = World.GetEntities().FindPerson(Merchant);
	const int32 FromTile = Before ? Before->TileIndex : INDEX_NONE;

	for (int32 Index = Path.Tiles.Num() - 1; Index >= 1; --Index)
	{
		if (!World.MovePersonTo(Merchant, Path.Tiles[Index]))
		{
			continue;
		}

		// ⭐ 把这一回合真正走过的那几格铺上路。
		// ⚠️ 只铺走过的，不铺整条规划路径 —— 没走到的地方不该有路。
		World.GetMapMutable().SetRoad(FromTile, true);
		for (int32 Step = 1; Step <= Index; ++Step)
		{
			World.GetMapMutable().SetRoad(Path.Tiles[Step], true);
		}
		return true;
	}

	return false;
}

float GetRouteGold(const FXWWorld& World, FCityHandle HomeHandle, FCityHandle TargetHandle)
{
	const FCity* Home = World.GetCities().Find(HomeHandle);
	const FCity* Target = World.GetCities().Find(TargetHandle);
	if (!Home || !Target) { return 0.0f; }
	const float Multiplier = Home->Civilization != Target->Civilization ? World.TradeParams.InternationalMultiplier : 1.0f;
	// 额外的定额加在**国际倍率之后**（文明6 的原文是"额外 +2"）
	const float Percent = XWModifiers::Get(World, FModifierTarget::OfCity(HomeHandle), TEXT("TradeRoutePct")).Percent;   // 效果骨架：教义 · 深潜者的金饰的代价（5c）
	return FMath::Max(0.0f, 1.0f + Percent / 100.0f) * (World.TradeParams.GoldPerTurn * Multiplier
		+ XWModifiers::Apply(World, FModifierTarget::OfCity(HomeHandle), TEXT("TradeRouteGold"), 0.0f)   // 效果骨架：熟手商人（3d-6）、教义 · 顺风（5c）
		+ (Home->Civilization != Target->Civilization
			? XWModifiers::Apply(World, FModifierTarget::OfCity(HomeHandle), TEXT("ForeignTradeRouteGold"), 0.0f) : 0.0f)   // 通往别国的商路（神迹 · 泪湖 / 金骸城，第一版落地 L5d 起走效果骨架）
		+ (GRoutePairGold ? GRoutePairGold(World, HomeHandle, TargetHandle) : 0.0f));   // 互市（L7a）
}

int32 TickTradeRoutes(FXWWorld& World)
{
	int32 Producing = 0;
	TArray<int32> Dead;

	for (int32 Index = 0; Index < World.TradeRoutes.Num(); ++Index)
	{
		FTradeRoute& Route = World.TradeRoutes[Index];

		const FPerson* Merchant = World.GetEntities().FindPerson(Route.Merchant);

		// ⚠️⚠️ 商人死了 → **路线当场断掉**。
		//    ⭐ 这正是 L3-1 说的"他同时是人质" ——
		//       贸易的风险不是一个抽象的百分比，是"那个人回不来了"。
		if (!Merchant || !Merchant->IsOnMap())
		{
			Dead.Add(Index);
			continue;
		}

		const FCity* HomeCity = World.GetCities().Find(Route.HomeCity);
		const FCity* TargetCity = World.GetCities().Find(Route.TargetCity);
		if (!HomeCity || !TargetCity)
		{
			Dead.Add(Index);   // 城没了
			continue;
		}

		if (IsPairBlocked(World, Route.HomeCity, Route.TargetCity))
		{
			Dead.Add(Index);   // 禁运（L7a）：商路断
			continue;
		}

		switch (Route.State)
		{
		case ETradeLegState::Outbound:
		{
			if (Merchant->TileIndex == TargetCity->CenterTile)
			{
				Route.State = ETradeLegState::Staying;
				Route.TurnsTraveling = 0;
				break;
			}

			WalkAndPave(Route.Merchant, TargetCity->CenterTile, World);

			const FPerson* Moved = World.GetEntities().FindPerson(Route.Merchant);
			if (Moved && Moved->TileIndex == TargetCity->CenterTile)
			{
				Route.State = ETradeLegState::Staying;
				Route.TurnsTraveling = 0;
			}
			else if (++Route.TurnsTraveling >= World.TradeParams.MaxTravelTurns)
			{
				// ⚠️ 走不到就放弃 —— 与 M5.2 的派工同一个坑，同一个解法
				Dead.Add(Index);
			}
			break;
		}

		case ETradeLegState::Staying:
		{
			++Route.TurnsStayed;
			++Producing;

			// ⭐ 产出给**起点城所属的文明**（国库是文明级的）
			const bool bInternational =
				HomeCity->Civilization != TargetCity->Civilization;
			const float Multiplier = bInternational
				? World.TradeParams.InternationalMultiplier : 1.0f;

			if (FCivilization* Civ =
				World.GetEntities().FindCivilization(HomeCity->Civilization))
			{
				// ⭐ 商队驿站（政策卡）：每条路线额外 +2 金币（2026-09-11 接上）。
				// ⚠️ 加在**国际倍率之后** —— 文明6 的原文是"额外 +2"，
				//    ⭐ 是一笔定额，不跟着倍率放大。
				const float Gold = GetRouteGold(World, Route.HomeCity, Route.TargetCity);   // 含政令、信条（ER-6-11f b1）
				const float Faith = World.TradeParams.FaithPerTurn * Multiplier;

				const float ToMerchant = World.GetEntities().FindPerson(Route.Merchant) ? Gold * FMath::Clamp(World.TradeParams.MerchantShare, 0.0f, 1.0f) : 0.0f;   // 跑商路的人分一份（L9c 交易第二轮）
				XWHoldings::Earn(World, FHolder::OfCity(Route.HomeCity), EYieldType::Gold, Gold - ToMerchant, TEXT("TradeRoute"));   // 进出发的那座城（L4-1）
				if (ToMerchant > 0.0f) { XWHoldings::Earn(World, FHolder::OfPerson(Route.Merchant), EYieldType::Gold, ToMerchant, TEXT("MerchantShare")); }
				XWHoldings::Earn(World, FHolder::OfCity(Route.HomeCity), EYieldType::Divinity, Faith, TEXT("TradeRoute"));   // 原来出信仰，2026-11-08 并进神性（D4-9）

				Route.TotalYielded.Values[(int32)EYieldType::Gold] += Gold;
				Route.TotalYielded.Values[(int32)EYieldType::Divinity] += Faith;
			}

			// ⭐⭐ 信仰渗透 —— ⚠️ **只有出发前就定了要做的才做**。
			//
			//    2026-09-01 用户修订：这不是自动发生的副作用，
			//    是一个要下决心去用的介入手段。
			//
			//    ⏳ 忠诚度系统在 M5.4 —— 现在只累计，等它上线再真的扣。
			if (Route.bPenetrate && bInternational)
			{
				World.PenetrationLedger.FindOrAdd(Route.TargetCity)
					+= World.TradeParams.PenetrationPerTurn;
			}

			if (Route.TurnsStayed >= World.TradeParams.StayTurns)
			{
				Route.State = ETradeLegState::Returning;
			}
			break;
		}

		case ETradeLegState::Returning:
		{
			if (Merchant->TileIndex == HomeCity->CenterTile)
			{
				// ⭐ 到家了 —— 人归队，路线结束
				// ⭐⭐ M8.3-4：到家归队 = ⚠️ 解除劳力占用
				World.EnterCity(Route.Merchant);
				Dead.Add(Index);
				break;
			}

			WalkAndPave(Route.Merchant, HomeCity->CenterTile, World);

			const FPerson* Moved = World.GetEntities().FindPerson(Route.Merchant);
			if (Moved && Moved->TileIndex == HomeCity->CenterTile)
			{
				// ⭐⭐ M8.3-4：到家归队 = ⚠️ 解除劳力占用
				World.EnterCity(Route.Merchant);
				Dead.Add(Index);
			}
			else if (++Route.TurnsTraveling >= World.TradeParams.MaxTravelTurns)
			{
				Dead.Add(Index);
			}
			break;
		}

		default:
			break;
		}
	}

	// ⭐⭐ M8.3-4：路线**无论怎么结束**都要销占用 ——
	//    ⚠️⚠️ 到家、超时、商人死了、城没了 …… ⭐ 出口有五个；
	//       只在「到家」那一处销的话，⭐⭐ 其余四条会留下**幽灵占用**：
	//       一个已经不存在的商路仍然「占着」那个人，⚠️ 谁也抢不走。
	for (int32 Index : Dead)
	{
		const FTradeRoute Route = World.TradeRoutes[Index];
		if (const FErrand* Trade = XWErrands::FindOngoingOf(World, Route.Merchant); Trade && Trade->Kind == TEXT("Trade"))
		{
			XWErrands::Finish(World, Trade->Id, World.GetEntities().FindPerson(Route.Merchant) != nullptr);   // 跑商收尾（B5-5）：人还在算办完
		}
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::TradeRouteEnded;
		E.City = Route.HomeCity;
		E.OtherCity = Route.TargetCity;
		E.Other = Route.Merchant;
		XWEvents::Note(World, MoveTemp(E));
	}

	// ⚠️ 倒着删 —— 正着删会把后面的下标全打乱
	for (int32 Index = Dead.Num() - 1; Index >= 0; --Index)
	{
		World.TradeRoutes.RemoveAt(Dead[Index]);
	}

	return Producing;
}

int32 TickTradePlanning(FXWWorld& World)
{
	int32 Opened = 0;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	// ⚠️ 按注册表槽位顺序 —— 确定性
	for (FCityHandle From : Cities)
	{
		const FCity* FromCity = World.GetCities().Find(From);
		if (!FromCity) { continue; }

		if (FromCity->GetPopulation() < World.TradeParams.MinPopulationToSend)
		{
			continue;
		}

		// ⭐ 挑目标：**国际路线优先**（照文明6，国际更赚）
		FCityHandle Best;
		bool bBestInternational = false;

		for (FCityHandle To : Cities)
		{
			if (CanEstablish(From, To, World) != ETradeResult::Ok) { continue; }

			const FCity* ToCity = World.GetCities().Find(To);
			const bool bInternational =
				ToCity->Civilization != FromCity->Civilization;

			if (!Best.IsSet() || (bInternational && !bBestInternational))
			{
				Best = To;
				bBestInternational = bInternational;
			}
		}

		if (!Best.IsSet()) { continue; }

		// ⭐⭐ 要不要渗透 —— 玩家能改的只有这个**倾向**（架构原则 7）。
		//
		// ⚠️ 刻意**不提供**"这一趟给我渗透"的接口：
		//    接口一旦存在，迟早有人用它绕过原则 7。
		//    ⏳ AI 真正的判断（值不值得为此冒险）在 M8。
		const bool bPenetrate = bBestInternational
			&& World.GetRandom(EXWRandom::Trade).FRand() < World.TradeParams.PenetrationTendency;

		if (Establish(From, Best, bPenetrate, World) == ETradeResult::Ok)
		{
			++Opened;
		}
	}

	return Opened;
}

} // namespace XWTrade
