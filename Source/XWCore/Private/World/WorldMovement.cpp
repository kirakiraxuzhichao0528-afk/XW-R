// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/WorldMovement.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Movement/MovementRules.h"
#include "Progress/CivilizationProgress.h"
#include "World/Abyss.h"
#include "World/BattleState.h"
#include "World/CityDefense.h"
#include "World/Diplomacy.h"
#include "World/Era.h"
#include "World/HomeTerrain.h"
#include "World/Interests.h"
#include "World/Missionary.h"
#include "World/Modifiers.h"
#include "World/MoveOrders.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/WorldVision.h"

static bool MovePersonToInternal(FXWWorld& World, FPersonHandle PersonHandle, int32 GoalTile);

// ---------------------------------------------------------------------------
// 移动
// ---------------------------------------------------------------------------

FPathResult XWMovement::PlanPath(const FXWWorld& World, FPersonHandle PersonHandle, int32 GoalTile,
	bool bRespectMovementBudget, bool bAvoidBlocked)
{
	FPathResult Empty;

	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || !Person->IsOnMap())
	{
		return Empty;
	}

	const FHexPathfinder Pathfinder(World.GetGrid(), World.GetMap());

	FPathRequest Request;
	Request.StartTile = Person->TileIndex;
	Request.GoalTile = GoalTile;
	// ⭐ 按**这个人**取参数 —— ⚠️ 天使会飞（M6.5）
	Request.CostParams = XWMovement::GetMovementParamsFor(World, PersonHandle);

	if (bRespectMovementBudget)
	{
		Request.MaxCost = Person->MovementLeft;
	}

	// ⭐ XY-6：绕开被挡的格子。⚠️ 判据就是 `CanStandAt` ——
	//    与游戏里其他地方同一套（同格上限、异信仰不同格），不另立一套规则。
	//    ⚠️ 必须放在下面「非战斗人员提前返回」**之前**，否则商人那条分支会漏绑。
	// ER-6-11d d3-0（用户定）：所有城的市中心格都不能路过。终点放行——走进目的地城算进城、不算路过；
	//   战斗单位能不能停在那儿由 `CanStandAt` 另管（⚠️ 不能按「是不是商人」放行：派商人时先寻路，那时商路还没登记）
	Request.IsBlocked.BindLambda(
		[&World, PersonHandle, bAvoidBlocked, GoalTile](int32 TileIndex)
		{
			if (TileIndex != GoalTile && XWCityDefense::IsCityCenter(World, TileIndex)) { return true; }
			if (!XWDiplomacy::MayEnterTerritory(World, PersonHandle, TileIndex)) { return true; }   // 边界不让进（外交 w5），寻路一律绕开
			return bAvoidBlocked && !XWMovement::CanStandAt(World, PersonHandle, TileIndex);
		});

	// ⭐⭐ M7.4-R 配套：**非战斗人员不受控制区约束**。
	//
	//   ⚠️⚠️ 守军站到城市中心格上之后，每一座有守军的城都开始施加 ZoC ——
	//      ⭐ 于是**商人被困在外国城里出不来**（`XW.Trade.Route` 变红：
	//         第 7 回合到达，⚠️ 走了 40 回合没回到家，超时）。
	//   ⭐ 与「商人不被攻击」「商人不占格」是同一条原则：
	//      ⚠️ 他不是战斗单位，就不该受战斗单位的规则约束。
	//   🔗 L6 外交上线后三条豁免一并重做。
	if (XWBattleState::IsNonCombatant(World, PersonHandle))
	{
		Request.IsInEnemyZoC.BindLambda([](int32) { return false; });
		return Pathfinder.FindPath(Request);
	}

	// 控制区按**敌对**判定（`XWPeople::AreHostile`，ER-6-11d d1-c）—— 自己人不构成阻挡
	Request.IsInEnemyZoC.BindLambda(
		[&World, PersonHandle](int32 TileIndex)
		{
			const FPerson* Viewer = World.GetEntities().FindPerson(PersonHandle);
			return Viewer && XWMoveOrders::IsInHostileZoneOfControl(World, TileIndex, *Viewer);   // 含哨堡（L2a-5b）
		});

	return Pathfinder.FindPath(Request);
}

/**
 * ⭐⭐ 把 `FromTile` 上**同文明的重伤者**一起挪到 `ToTile`（阶段 5）。
 *
 * ⚠️ 只在 `MovePersonTo` 真的发生了移动之后调 ——
 *    ⭐ 收在一处，⚠️ 免得哪条 `return true` 的路径漏掉（那不会报错）。
 */
static void CarryFallenAlong(FXWWorld& World, int32 FromTile, int32 ToTile,
	FCivilizationHandle Civ)
{
	if (FromTile == ToTile || !World.GetGrid().IsValidIndex(ToTile)) { return; }

	// ⚠️ 名单要先拷一份 —— ⭐ 下面会改占位索引，边遍历边改会出事
	TArray<FPersonHandle> AtTile(World.GetOccupancy().GetPeopleAt(FromTile));

	// ⚠️ 按句柄排序 —— ⭐ 确定性（`GetPeopleAt` 的顺序是移动史的产物）
	AtTile.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });

	for (FPersonHandle Handle : AtTile)
	{
		FPerson* Fallen = World.GetEntities().FindPerson(Handle);

		// ⭐ 只带**自己文明**的、**躺着**的人
		if (!Fallen || !Fallen->IsOnMap()) { continue; }
		if (!Fallen->IsIncapacitated()) { continue; }
		if (Fallen->Civilization != Civ) { continue; }

		// ⚠️ 不判 `CanStandAt` —— ⭐ 重伤者**不占格**（用户 2026-09-06 定），
		//    所以带多少个都不会撑破 1UPT。
		Fallen->TileIndex = ToTile;
		World.GetOccupancyMutable().OnPersonMoved(Handle, FromTile, ToTile);
	}
}

bool XWMovement::MovePersonTo(FXWWorld& World, FPersonHandle PersonHandle, int32 GoalTile)
{
	// --- ⭐⭐ 跟随移动：**把同格的伤员一起带走**（2026-09-19 阶段 5）---
	//
	//   > 用户原话：「赢了的，重伤的人**跟随队伍移动**（回城恢复伤兵和脱离重伤）；
	//   >   输了的也就是全重伤，那就是等待被处置（伤兵不会恢复，
	//   >   **可以带回城救助**脱离重伤）；平局，那就是重伤的人跟随队伍移动」
	//
	//   ⭐⭐ 这条解掉了一个死锁：⚠️ 重伤者自己不能移动，
	//      而恢复又只在城里 —— ⚠️⚠️ 不带的话**躺在野外的人永远回不了城**。
	//
	//   ⭐ 全队重伤时没人带得动，他们就躺在原地等处置 ——
	//      ⚠️ 但别的队伍走过来仍然会把他们捎上（「可以带回城救助」）。
	//
	//   ⚠️⚠️ 包在最外层而不是塞进各条 `return true` 的路径里 ——
	//      ⭐ 里面有两处独立的成功出口，⚠️ 漏掉一处**不会报错**。
	const FPerson* Before = World.GetEntities().FindPerson(PersonHandle);
	if (!Before) { return false; }

	const int32 StartTile = Before->TileIndex;
	const FCivilizationHandle Civ = Before->Civilization;

	if (!MovePersonToInternal(World, PersonHandle, GoalTile)) { return false; }
	XWMissionary::Interrupt(World, PersonHandle, TEXT("Moved"));   // 传教中一动就打断（ER-6-11e b）
	if (XWAbyss::SweepIfAbyss(World, PersonHandle)) { return true; }   // 走进吞舟渊：只卷走他一个，跟着的人留下（内容审核第 9 批）

	if (const FPerson* After = World.GetEntities().FindPerson(PersonHandle))
	{
		CarryFallenAlong(World, StartTile, After->TileIndex, Civ);
	}

	return true;
}

/** ⭐ `MovePersonTo` 的本体 —— ⚠️ 别直接调，外面那层还要带走伤员 */
static bool MovePersonToInternal(FXWWorld& World, FPersonHandle PersonHandle, int32 GoalTile)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || !Person->IsOnMap() || !World.GetGrid().IsValidIndex(GoalTile))
	{
		return false;
	}

	// --- ⭐⭐ **重伤的人不能移动**（M7.3，2026-09-06 用户定）---
	//
	//   ⚠️ 他还在那一格上、还能被打（处决）—— ⭐ 只是走不动了（⚠️ 但不占格）。
	//      ⚠️⚠️ 挡在这一层而不是各个调用方：⭐ AI 建城、聚人、改良、
	//         贸易全都走 `MovePersonTo`，⚠️ 一处一处去加判断迟早漏一个，
	//         而漏掉的那一处**不会报错**，只会让躺着的人自己爬走。
	if (Person->IsIncapacitated()) { return false; }

	if (Person->TileIndex == GoalTile)
	{
		return false;
	}

	// --- ⭐⭐ **1UPT / 3 人同格**（L5-2，M7.2）---
	//
	//   ⚠️⚠️ 在此之前**一格上想站几个站几个** —— 1UPT 从来没被约束过。
	//   ⭐ 同文明最多 3 个（一支队伍），⚠️ 异文明一个都不行。
	//
	//   ⚠️ 挡在寻路**之前**：⭐ 目标格站不下的话，算出一条路来也没用。
	//      ⏳ 真正该做的是让寻路本身避开站不下的格子 —— 🔗 那要动 M1 的
	//         寻路层，留到 M7.3 演算器需要"绕过友军"时一起做。
	if (!XWMovement::CanStandAt(World, PersonHandle, GoalTile)) { return false; }

	const FPathResult Path = XWMovement::PlanPath(World, PersonHandle, GoalTile, /*bRespectMovementBudget*/ true);
	if (!Path.bSuccess || Path.GetStepCount() == 0)
	{
		// ⭐⭐ 文明系的通行规则：**只要还有移动力，至少能走一格**。
		//
		// ⚠️⚠️ 2026-09-01 补 —— 这是 M5.2 派人去改良时暴露出来的 M1 层 bug：
		//
		//    移动力上限是 2.0，而丘陵(2.0) + 森林(1.0) = 3.0。
		//    没有这条规则时，**任何单步消耗大于移动力上限的地形都是
		//    永久不可通行的** —— 寻路说"走得到"（不看预算），
		//    实际移动却每回合都失败，人就永远停在原地。
		//
		//    ⭐ 症状是"AI 派了人出去却什么都没建成"，
		//       看起来像 AI 有问题，其实是移动层缺了一条规则。
		//       ⚠️ 这个洞同样会咬到 M7 的单位。
		if (Person->MovementLeft > 0.0f)
		{
			TArray<int32> Neighbors;
			World.GetGrid().GetNeighbors(Person->TileIndex, Neighbors);

			if (Neighbors.Contains(GoalTile)
				&& XWMovement::IsStandable(World.GetMap(), GoalTile, XWMovement::GetMovementParamsFor(World, PersonHandle))
				&& XWMovement::CanCrossTerrace(World.GetMap(), Person->TileIndex, GoalTile,
					XWMovement::GetMovementParamsFor(World, PersonHandle)))   // 2026-09-26：断崖不能硬跨
			{
				const int32 FromTile = Person->TileIndex;

				Person->TileIndex = GoalTile;
				Person->MovementLeft = 0.0f;   // ⚠️ 走这一步把移动力全用光
				World.GetOccupancyMutable().OnPersonMoved(PersonHandle, FromTile, GoalTile);
				XWVision::RefreshKnowledge(World, Person->Civilization);
				return true;
			}
		}

		return false;
	}

	const int32 FromTile = Person->TileIndex;

	// 跨系统操作收在一处：位置、占位索引、移动力，一个都不能漏。
	// 漏掉占位索引的症状是"控制区失效"，漏掉视野刷新是"看到了不该看到的" ——
	// 两者都极难追查。
	Person->TileIndex = GoalTile;
	Person->MovementLeft = FMath::Max(0.0f, Person->MovementLeft - Path.TotalCost);
	// ⭐ 2026-09-26（6-d）：进水格耗尽本回合剩余移动力（寻路已保证水格只会是这一步的终点）
	if (XWMovement::StopsOnEnter(World.GetMap().GetTile(GoalTile), XWMovement::GetMovementParamsFor(World, PersonHandle)))   // 克苏鲁的人在海上不停（2.0 落地 B2-12）
	{
		Person->MovementLeft = 0.0f;
	}
	// 攀岩（L2a-3）：最后一步跨了断崖，同样耗尽（寻路已保证攀岩只会是这一步的终点）
	if (Path.Tiles.Num() >= 2 && XWMovement::IsClimbStep(World.GetMap(), Path.Tiles[Path.Tiles.Num() - 2], GoalTile, XWMovement::GetMovementParamsFor(World, PersonHandle)))
	{
		Person->MovementLeft = 0.0f;
	}
	// 控制区（文明6，ER-6-11d d1-c）：走进敌方控制区（含哨堡，L2a-5b），剩余移动力清零；非战斗人员（跑商的商人）不受
	if (!XWBattleState::IsNonCombatant(World, PersonHandle)
		&& XWMoveOrders::IsInHostileZoneOfControl(World, GoalTile, *Person))
	{
		Person->MovementLeft = 0.0f;
	}
	World.GetOccupancyMutable().OnPersonMoved(PersonHandle, FromTile, GoalTile);

	// 移动后视野会变，立刻刷新这个文明的认知。
	// ⚠️ 只刷新它自己 —— 别的文明看不看得见他，取决于**它们**下次刷新时的视野，
	//    在这里顺手刷别人等于给了它们免费的即时情报。
	XWVision::RefreshKnowledge(World, Person->Civilization);

	return true;
}

FMovementCostParams XWMovement::GetBaseMovementParams(const FXWWorld& World)
{
	FMovementCostParams Out = World.MovementParams;
	XWMovement::ApplyRoadEra(Out, (int32)XWEra::GetEra(World));
	return Out;
}

FMovementCostParams XWMovement::GetMovementParamsFor(const FXWWorld& World, FPersonHandle PersonHandle)
{
	FMovementCostParams Out = XWMovement::GetBaseMovementParams(World);   // 路按世界时代（内容审核第 9 批）
	const FMovementCostParams Base = Out;

	// ⭐⭐ **天使长出翅膀就能飞**（M6.5，用户定：丙）——
	//    无视地形消耗 + 能跨水域。
	//    ⚠️ 这是 M6 唯一伸进 M1 移动层的地方。
	if (const FPerson* Person = World.GetEntities().FindPerson(PersonHandle))
	{
		Out.bFlying = (Person->Rank >= ESequenceRank::Angel);
		Out.bAbyssEnterable = !Person->IsMonster();   // 吞舟渊人走得进去、怪物不进（内容审核第 9 批）

		// --- 道路与桥：路的级跟世界时代（`GetBaseMovementParams`），本国的星（骑乘术）再往下减 ---
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization))
		{
			const FModifierTarget OfCiv = FModifierTarget::OfCiv(Person->Civilization);
			// 骑乘术叠在路的级上（用户 11-12 定乙）：进格不低于 0.1，桥不低于这一级的进格
			Out.RoadCost = FMath::Max(0.1f, XWModifiers::Apply(World, OfCiv, TEXT("RoadCost"), Base.RoadCost));
			if (Out.bRoadBridge) { Out.RoadRiverCrossingCost = FMath::Max(Out.RoadCost, XWModifiers::Apply(World, OfCiv, TEXT("RoadRiverCrossingCost"), Base.RoadRiverCrossingCost)); }

			// ⭐ 航海（星「航海」，能力 CoastalWading；2.0 落地 B2 起所有没结冰的水格都能走）
			Out.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"),
				Civ->Progress, World.GetTrees());
			// 攀岩（L2a-3 · 星「攀崖者」）
			Out.bClimbing = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Cliffclimb"), Civ->Progress, World.GetTrees());
		}

		// 学会下水（3d-6）：在船坞熟练到熟手的人没点亮也按航海走；从有船坞的城出发跑商路的商人也能
		if (!Out.bCoastalWading)
		{
			Out.bCoastalWading = XWInterests::IsAdept(World, PersonHandle, TEXT("Craft.Seafaring"))
				|| World.TradeRoutes.ContainsByPredicate([&World, PersonHandle](const FTradeRoute& R) { return R.Merchant == PersonHandle && World.GetDistricts().CityHasBuildingTag(R.HomeCity, TEXT("WaterWork")); });
		}

		// 各神的地形特色（2.0 落地 B2-12）：偏爱的地形不减速；克苏鲁的海、哈斯塔的山放开（要在近海涉水之后填：克苏鲁看它）
		XWHomeTerrain::FillMovement(World, Person->Civilization, Out);
	}

	return Out;
}

bool XWMovement::CanStandAt(const FXWWorld& World, FPersonHandle PersonHandle, int32 TileIndex)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || !World.GetGrid().IsValidIndex(TileIndex)) { return false; }

	// ⭐ 已经站在那儿了 —— ⚠️ 别把"原地不动"判成越界
	if (Person->IsOnMap() && Person->TileIndex == TileIndex) { return true; }

	// 边界不让进（外交 w5）：站在里面的由每回合结算传送出境
	if (!XWDiplomacy::MayEnterTerritory(World, PersonHandle, TileIndex)) { return false; }

	// ⭐⭐ **守军编队与 1UPT 无关**（M7.4-R，2026-09-08 用户定）——
	//    ⚠️ 「每个编队三个人，但编队没有上限，可以把所有人都上上去」。
	// ⭐⭐ M7.4-R 配套：**非战斗人员不参与 1UPT** ——
	//    ⚠️⚠️ 守军站到中心格上之后，异文明的商人就再也走不进对方的城了
	//       （`XW.Trade.Route` / `XW.Trade.Penetration` 当场变红）——
	//    ⭐ 而「商人要走进对方城里」是贸易 / 情报 / 渗透三条线的前提。
	//    ⭐⭐ 与 M7.4 那条「商人不被攻击」的豁免是同一个思路：
	//       ⚠️ 他不是战斗单位，就不该参与战斗单位的占格规则。
	//    🔗 L6 外交上线后与那条豁免一并重做。
	if (XWBattleState::IsNonCombatant(World, PersonHandle)) { return true; }

	// ER-6-11d d3-0（用户定）：所有城的市中心格都不能停（出城落在城周围一格）
	if (XWCityDefense::IsCityCenter(World, TileIndex)) { return false; }

	const TConstArrayView<FPersonHandle> Standing = World.GetOccupancy().GetPeopleAt(TileIndex);

	int32 SameSide = 0;
	for (FPersonHandle Other : Standing)
	{
		if (Other == PersonHandle) { continue; }

		const FPerson* OtherPerson = World.GetEntities().FindPerson(Other);
		if (!OtherPerson) { continue; }

		// --- ⭐⭐ **躺着的人不占格**（M7.3，2026-09-06 用户定）---
		//
		//   ⚠️⚠️ 这一条**放宽**了 M7.2 刚加上的 1UPT：
		//      ⭐ 一格上可以是「3 个站着的人 + N 个躺着的人」，
		//      ⚠️ **异文明也能同格** —— 只要对方全躺着。
		//
		//   ⭐⭐ 而那正是要的：「不占格」和「打赢占格」是**配套**的 ——
		//      正因为倒下的人不再占名额，赢家才走得进来，
		//      ⭐ 于是**「走到倒下的人身上」就是补刀的动作**。
		if (!OtherPerson->IsStanding()) { continue; }

		// ⚠️⚠️ **异文明一个都不行** —— ⭐ 这才是 1UPT 的本意。
		//
		//   ⭐⭐ M7.4-R：**守军也照此挡住敌人** —— ⚠️ 这正是
		//      「守军倒光之前进不去、倒光了就进得去」的全部实现：
		//      ⭐ 守军全部重伤 → 他们不再"站着" → 这一条自动放行。
		// ⭐⭐⭐ M8.6-2：**信同一位神的个人信徒也算同一边**。
		//
		//   ⚠️⚠️ 这一条以前是缺的：`Person->Civilization.IsSet()` 对
		//      **无归属的人**恒为 false —— ⭐ 于是两个个人信徒
		//      **永远站不到同一格**。
		//   ⭐⭐ 而「个人信仰旧日 → **然后聚集** → 建城有文明」
		//      （2026-09-09 用户定）的第二步**就是要他们站到同一格**。
		//   ⚠️ 少了这一条，真开局里第一个文明**永远诞生不了**，而且不报错。
		//
		//   ⏳ 判据：⭐ 有文明就比文明；⚠️ 都没有文明就比**信的神** ——
		//      信同一位神的人不会互相为敌。
		const bool bSameCiv = Person->Civilization.IsSet()
			&& OtherPerson->Civilization == Person->Civilization;

		//   ⚠️⚠️ `MainGod` 必须**真的有** —— ⭐ 两个「什么都不信」的
		//      流浪者是**陌生人**，不是同道。
		//      ⚠️ 只比 `==` 的话，两个空句柄会相等，⭐ 陌生人就结成队了。
		const bool bSameFaith = !Person->Civilization.IsSet()
			&& !OtherPerson->Civilization.IsSet()
			&& Person->MainGod.IsSet()
			&& Person->MainGod == OtherPerson->MainGod;

		const bool bSameSide = bSameCiv || bSameFaith;

		// ⭐ 挡路的若是非战斗人员，⚠️ 他也不挡人
		if (XWBattleState::IsNonCombatant(World, Other)) { continue; }

		if (!bSameSide) { return false; }

		// ⭐⭐ 同文明的**守军不占名额** —— ⚠️ 否则第 4 个守军就上不去了，
		//    而且一支路过的援军会被守军挤在城外。

		++SameSide;
	}

	// ⭐ 守军自己不受 3 人上限约束；⚠️ 普通编队仍然最多 3 个
	// ⚠️ 2026-09-26：「守军不占名额 / 不受上限」的例外随旧城防删除
	return SameSide < World.CombatParams.TileStackLimit;
}

bool XWMovement::TakePersonOffMap(FXWWorld& World, FPersonHandle PersonHandle)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || !Person->IsOnMap()) { return false; }

	const int32 FromTile = Person->TileIndex;
	Person->TileIndex = INDEX_NONE;
	World.GetOccupancyMutable().OnPersonRemoved(PersonHandle, FromTile);
	return true;
}

bool XWMovement::PlacePersonAt(FXWWorld& World, FPersonHandle PersonHandle, int32 TileIndex)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || !World.GetGrid().IsValidIndex(TileIndex))
	{
		return false;
	}

	// --- ⭐⭐ **1UPT / 3 人同格**（L5-2，M7.2）---
	//
	//   ⚠️⚠️ 在此之前**一格上想站几个站几个** —— 1UPT 从来没被约束过。
	//   ⭐ 同文明最多 3 个（一支队伍），⚠️ 异文明一个都不行。
	if (!XWMovement::CanStandAt(World, PersonHandle, TileIndex)) { return false; }

	const int32 FromTile = Person->IsOnMap() ? Person->TileIndex : INDEX_NONE;

	Person->State = EPersonState::OnMap;
	Person->TileIndex = TileIndex;
	World.GetOccupancyMutable().OnPersonMoved(PersonHandle, FromTile, TileIndex);

	XWVision::RefreshKnowledge(World, Person->Civilization);
	return true;
}

// ---------------------------------------------------------------------------
// 出城 / 进城（2026-09-26）
// ---------------------------------------------------------------------------
//
//   人有两种形态：城中（市民名单里，不占格——干活、专家、守军、继承人选、人口都只看这里）
//   与城外（站在地图上，像文明6 的单位）。两边只走这两个函数换。

const TCHAR* GetCityPassResultName(ECityPassResult Result)
{
	switch (Result)
	{
	case ECityPassResult::Ok:            return XWText::Ptr(TEXT("Enum.ECityPassResult.Ok"));
	case ECityPassResult::NoPerson:      return XWText::Ptr(TEXT("Enum.ECityPassResult.NoPerson"));
	case ECityPassResult::Incapacitated: return XWText::Ptr(TEXT("Enum.ECityPassResult.Incapacitated"));
	case ECityPassResult::NotInCity:     return XWText::Ptr(TEXT("Enum.ECityPassResult.NotInCity"));
	case ECityPassResult::NotOnMap:      return XWText::Ptr(TEXT("Enum.ECityPassResult.NotOnMap"));
	case ECityPassResult::NotAtOwnCity:  return XWText::Ptr(TEXT("Enum.ECityPassResult.NotAtOwnCity"));
	case ECityPassResult::CenterFull:    return XWText::Ptr(TEXT("Enum.ECityPassResult.CenterFull"));
	case ECityPassResult::BadTile:       return XWText::Ptr(TEXT("Enum.ECityPassResult.BadTile"));
	default:                             return XWText::Ptr(TEXT("Enum.ECityPassResult.Default"));
	}
}

bool XWCityDefense::IsCityCenter(const FXWWorld& World, int32 TileIndex)
{
	const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(TileIndex));
	return City && City->CenterTile == TileIndex;
}

ECityPassResult XWMovement::CanLeaveCity(const FXWWorld& World, FPersonHandle PersonHandle, int32 PreferredTile, int32* OutTile)
{
	if (OutTile) { *OutTile = INDEX_NONE; }
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return ECityPassResult::NoPerson; }
	if (Person->IsIncapacitated()) { return ECityPassResult::Incapacitated; }

	const FCityHandle CityHandle = World.GetCities().GetCityOf(PersonHandle);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return ECityPassResult::NotInCity; }

	// 出城站到城周围一格（ER-6-11d d3-0：市中心格不站人）；能站、地形能站的才行
	const int32 Center = City->CenterTile;
	const FMovementCostParams Move = XWMovement::GetMovementParamsFor(World, PersonHandle);
	const int32 Reach = 1;   // 城周围一格（万门城墙「两格内」2026-11-08 随神的特色删，D3-1）
	auto CanUse = [&World, Center, PersonHandle, &Move, Reach](int32 Tile)
	{
		const int32 Distance = World.GetGrid().IsValidIndex(Tile) ? World.GetGrid().GetDistance(Center, Tile) : 0;
		return Distance >= 1 && Distance <= Reach
			&& XWMovement::IsStandable(World.GetMap(), Tile, Move) && XWMovement::CanStandAt(World, PersonHandle, Tile);
	};
	int32 Tile = INDEX_NONE;
	if (PreferredTile != INDEX_NONE)
	{
		if (!CanUse(PreferredTile)) { return ECityPassResult::BadTile; }
		Tile = PreferredTile;
	}
	else
	{
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(Center, Around);
		for (int32 T : Around) { if (CanUse(T)) { Tile = T; break; } }
		// 周围一圈都站不了：非战斗人员（商人）可以站市中心
		if (Tile == INDEX_NONE && XWBattleState::IsNonCombatant(World, PersonHandle) && XWMovement::CanStandAt(World, PersonHandle, Center)) { Tile = Center; }
	}
	if (Tile == INDEX_NONE) { return ECityPassResult::CenterFull; }
	if (OutTile) { *OutTile = Tile; }
	return ECityPassResult::Ok;
}

ECityPassResult XWMovement::LeaveCity(FXWWorld& World, FPersonHandle PersonHandle, int32 PreferredTile)
{
	int32 Tile = INDEX_NONE;
	const ECityPassResult Result = XWMovement::CanLeaveCity(World, PersonHandle, PreferredTile, &Tile);
	if (Result != ECityPassResult::Ok) { return Result; }
	const FCityHandle CityHandle = World.GetCities().GetCityOf(PersonHandle);

	// 2026-09-26：出城连专家岗一起撤（原先只摘市民名单，专家名单里会留着他）
	const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(PersonHandle);
	if (Post.IsSet()) { World.GetDistricts().RemoveSpecialist(Post, PersonHandle, World.GetEntities()); }

	World.GetCities().RemoveCitizen(CityHandle, PersonHandle);
	XWMovement::PlacePersonAt(World, PersonHandle, Tile);   // CanLeaveCity 已问过 CanStandAt
	if (FPerson* Left = World.GetEntities().FindPerson(PersonHandle))
	{
		Left->FromCity = CityHandle;   // 出发城（D-2c）：献祭归这座城的城主定
		// 第一场战斗加成（第 4 步 4d-2）：出发城给的「第一场战斗造成伤害 %」大于 0 就挂标记，脱离交战或回城去掉
		World.Effects.Remove([PersonHandle](const FEffectInstance& E) { return E.Owner == PersonHandle && E.Tags.Contains(FName(TEXT("Mark.FirstBattle"))); });
		if (XWModifiers::Get(World, FModifierTarget::OfPerson(PersonHandle), TEXT("FirstBattleDamagePct")).Percent > 0.0f)
		{
			FEffectInstance Mark;
			Mark.Source = Mark.Owner = PersonHandle;
			Mark.Category = EEffectCategory::Marker;
			Mark.Tags.Add(TEXT("Mark.FirstBattle"));
			Mark.bBeneficial = true;
			Mark.RemainingRounds = -1;                 // 不按回合掉
			Mark.ExpireAnchor = EExpireAnchor::RoundEnd;   // 不跟「维持到脱离交战」那一路（没交战就会被清）；脱离交战时战斗另外清
			World.Effects.Apply(MoveTemp(Mark));
		}
		if (!Left->bEverLeftCity)
		{
			Left->bEverLeftCity = true;
			XWEvents::Signal(World, TEXT("FirstOut"), PersonHandle);   // 碎片剧情（A-3f1）
		}
	}
	return ECityPassResult::Ok;
}

ECityPassResult XWMovement::CanEnterCity(const FXWWorld& World, FPersonHandle PersonHandle, FCityHandle* OutCity, bool* bOutCapture)
{
	if (OutCity) { *OutCity = FCityHandle(); }
	if (bOutCapture) { *bOutCapture = false; }
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return ECityPassResult::NoPerson; }
	if (!Person->IsOnMap()) { return ECityPassResult::NotOnMap; }

	// 站在本文明的城周围一格（或市中心）
	const int32 Tile = Person->TileIndex;
	FCityHandle CityHandle;
	bool bCapture = false;
	{
		TArray<FCityHandle> Own;
		World.GetCities().GetCitiesOf(Person->Civilization, Own);
		for (FCityHandle H : Own)   // 注册表序：挨着好几座就进先登记的
		{
			const FCity* C = World.GetCities().Find(H);
			if (C && World.GetGrid().GetDistance(C->CenterTile, Tile) <= 1) { CityHandle = H; break; }
		}
		// 挨着的是别人的城、城防已空：进城就是占城（ER-6-11d d3-d；商人不能占）
		if (!CityHandle.IsSet() && Person->Civilization.IsSet() && !XWBattleState::IsNonCombatant(World, PersonHandle))
		{
			TArray<FCityHandle> All;
			World.GetCities().GetAllCities(All);
			for (FCityHandle H : All)
			{
				const FCity* C = World.GetCities().Find(H);
				if (!C || C->Civilization == Person->Civilization || World.GetGrid().GetDistance(C->CenterTile, Tile) > 1) { continue; }
				if (C->Civilization.IsSet() && !XWRelations::IsAtWar(World.GetEntities(), Person->Civilization, C->Civilization)) { continue; }   // 外交 w1：只占交战国的城
				if (XWCityDefense::GetDefender(World, H).IsSet()) { continue; }
				CityHandle = H;
				bCapture = true;
				break;
			}
		}
	}
	if (!World.GetCities().Find(CityHandle) || !Person->Civilization.IsSet()) { return ECityPassResult::NotAtOwnCity; }
	if (OutCity) { *OutCity = CityHandle; }
	if (bOutCapture) { *bOutCapture = bCapture; }
	return ECityPassResult::Ok;
}

ECityPassResult XWMovement::EnterCity(FXWWorld& World, FPersonHandle PersonHandle)
{
	FCityHandle CityHandle;
	bool bCapture = false;
	const ECityPassResult Result = XWMovement::CanEnterCity(World, PersonHandle, &CityHandle, &bCapture);
	if (Result != ECityPassResult::Ok) { return Result; }
	if (bCapture && !XWCityDefense::Capture(World, CityHandle, World.GetEntities().FindPerson(PersonHandle)->Civilization, /*bConquest*/ true, /*bLiberation*/ false, PersonHandle))
	{
		return ECityPassResult::NotAtOwnCity;
	}

	const FCivilizationHandle Civ = World.GetEntities().FindPerson(PersonHandle)->Civilization;
	const FCityHandle From = World.GetEntities().FindPerson(PersonHandle)->FromCity;
	XWMovement::TakePersonOffMap(World, PersonHandle);
	World.GetCities().AddCitizen(CityHandle, PersonHandle, World.GetEntities());
	World.Effects.Remove([PersonHandle](const FEffectInstance& E) { return E.Owner == PersonHandle && E.Tags.Contains(FName(TEXT("Mark.FirstBattle"))); });   // 回城：第一场战斗标记去掉（4d-2）
	XWVision::RefreshKnowledge(World, Civ);
	return ECityPassResult::Ok;
}

float XWMovement::ComputeMaxMovement(const FXWWorld& World, const FPerson& Person)
{
	if (Person.IsMonster()) { return Person.MaxMovement; }
	const FPersonMovementParams& P = World.PersonMovementParams;
	const float Agility = Person.GetEffectiveAttribute(EAttribute::Agility);
	int32 Raw = 1;
	for (float Threshold : P.AgilityThresholds) { if (Agility >= Threshold) { ++Raw; } }
	float Move = (float)Raw;   // 只看敏捷（重做落地 3b：去掉序列范围，用户定）
	if (CanSequenceFly(Person.Rank)) { Move += P.FlyingBonus; }   // 会飞（序列表；与 GetMovementParamsFor 同一条线）
	return Move;
}

float XWMovement::ComputeYearlyMovement(const FXWWorld& World, const FPerson& Person)
{
	if (Person.IsMonster()) { return Person.MaxMovement; }
	const FPersonMovementParams& P = World.PersonMovementParams;
	const float Agility = Person.GetEffectiveAttribute(EAttribute::Agility);
	float Move = P.YearlyBase;
	for (float Threshold : P.YearlyAgilityThresholds) { if (Agility >= Threshold) { Move += P.YearlyStep; } }
	return Move;   // 会飞的平时不多走（用户 2026-11-08 照甲）
}

float XWMovement::GetTurnMovement(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return 0.0f; }
	if (Person->IsMonster()) { return Person->MaxMovement; }
	const bool bEngaged = XWBattleState::FindZoneOf(World, Handle) != INDEX_NONE;   // 交战里一回合打几轮照旧按战斗移动力（B8 再定）
	const float Base = bEngaged || Person->MaxMovement <= 0.0f ? Person->MaxMovement : XWMovement::ComputeYearlyMovement(World, *Person);
	return Base + XWModifiers::Get(World, FModifierTarget::OfPerson(Handle), TEXT("Movement")).Apply(0.0f);
}
