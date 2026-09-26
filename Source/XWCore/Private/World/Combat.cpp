// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Combat.h"

// ⭐⭐ 演算器本体（阶段 3）—— 下面的 `ResolveBattleBetween` 只是适配器
#include "World/Battle.h"
#include "World/BattleFormation.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MapOccupancy.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"

namespace XWCombat
{

// ---------------------------------------------------------------------------
// ⭐ 小工具
// ---------------------------------------------------------------------------

/**
 * ⭐ 这一格上**还站着**的人（⚠️ 重伤的不算）。
 *
 * ⚠️ 按句柄槽位排序 —— ⭐ `GetPeopleAt` 的顺序是移动史的产物，
 *    不排的话同一个局面算两遍可能出手顺序不同，⚠️ 而可复现是这个项目的底线。
 */
static void GatherStanding(const FXWWorld& World, int32 TileIndex,
	TArray<FPersonHandle>& Out)
{
	Out.Reset();

	if (!World.GetGrid().IsValidIndex(TileIndex)) { return; }

	for (FPersonHandle Handle : World.GetOccupancy().GetPeopleAt(TileIndex))
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (Person && Person->IsStanding())
		{
			Out.Add(Handle);
		}
	}

	Out.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });
}

/** ⭐ 这一格上**躺着**的人 */
static void GatherFallen(const FXWWorld& World, int32 TileIndex,
	TArray<FPersonHandle>& Out)
{
	Out.Reset();

	if (!World.GetGrid().IsValidIndex(TileIndex)) { return; }

	for (FPersonHandle Handle : World.GetOccupancy().GetPeopleAt(TileIndex))
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (Person && Person->IsIncapacitated())
		{
			Out.Add(Handle);
		}
	}

	Out.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });
}

/** ⭐ 这个人打一场仗灌多少响动 */
static float ClamorOf(const FPerson& Person, const FCombatParams& Params)
{
	// ⭐⭐ 「**神话形态会比较多**」（用户定）——
	//    ⚠️ 它盖过序列那一档，不是叠加：⭐ 展开形态的那一下才是响的源头。
	if (Person.bMythicFormActive)
	{
		return GetMythicFormClamor();
	}

	// ⭐ 响动分档是**序列的属性**，表在 `Entity/SequenceTable.h`
	(void)Params;
	return GetSequenceClamor(Person.Rank);
}


// ---------------------------------------------------------------------------
// ⭐ 血量
// ---------------------------------------------------------------------------

void EnsureHealth(FPerson& Person, const FCombatParams& Params)
{
	// ⭐⭐⭐ 这个函数**几乎不剩什么了**（2026-09-20 R31，🔗 H-52）。
	//
	//   ⚠️ 它原本干两件事：① 把 `CurrentHealth` 从 0 补满；② 夹上限。
	//      ⭐ ① 随 `CurrentHealth` 一起没了 —— **神性天生就有值**（出生带 10），
	//         ⚠️⚠️ 不存在「还没初始化」那个状态，也就没有那个
	//         「0 到底是没初始化还是真没血」的老坑。
	//   ⭐ ② 还得留：`MaxHealth` 是派生的（序列 / 失控 / 神话形态都会改它），
	//      ⚠️ 收形态时要把超额的神性夹回去。
	const FCombatStats Stats = GetStatsFor(Person, Params);
	if (Stats.MaxHealth <= 0.0f) { return; }

	if (Person.GetHeldDivinity() > Stats.MaxHealth)
	{
		Person.BoundReason = Stats.MaxHealth;
	}
}

float RollBaseDamage(FXWWorld& World)
{
	const FCombatParams& Params = World.CombatParams;

	const int32 Steps = FMath::Max(1, Params.BaseDamageRollSteps);
	if (Steps == 1) { return Params.BaseDamageRollMin; }

	// ⚠️⚠️ 必须走世界随机流 —— 🔗 H-48
	const int32 Pick = World.GetSimulationStream().RandRange(0, Steps - 1);

	const float Span = Params.BaseDamageRollMax - Params.BaseDamageRollMin;
	return Params.BaseDamageRollMin + Span * ((float)Pick / (float)(Steps - 1));
}

float GetHealth(const FPerson& Person, const FCombatParams& Params)
{
	// ⭐⭐ 血 = 神性 —— ⚠️ 只剩一个数，不再有「0 = 没初始化」那套约定。
	(void)Params;
	return FMath::Max(0.0f, Person.GetHeldDivinity());
}

bool ApplyDamage(FPerson& Person, float Damage, const FCombatParams& Params)
{
	if (Damage <= 0.0f || Person.IsIncapacitated()) { return false; }

	EnsureHealth(Person, Params);

	// ⚠️ 只算**真的掉下去的那部分** —— ⭐ 打过头的溢出不该进伤兵池
	const float Lost = FMath::Min(Damage, FMath::Max(0.0f, Person.GetHeldDivinity()));

	// ⭐⭐⭐ 掉的是**神性本身** —— ⚠️ 神性 = 兵力 = 血，只有这一个数。
	//    ⚠️⚠️ 这不破守恒：⭐ 神性来自阿撒托斯，**整个不守恒**（决策记录 CB-2/CB-3）；
	//       真正守恒的是理性，而这里一点理性都不动。
	Person.BoundReason = FMath::Max(0.0f, Person.BoundReason - Damage);

	// --- ⭐⭐ 掉的血分成两份（2026-09-19 阶段 5）---
	//
	//   ```
	//   Lost × WoundedRatio   →  伤兵池   ⭐ 回城能捞回来
	//   其余                  →  ⚠️ 当场阵亡，捞不回来
	//   ```
	//
	//   ⚠️⚠️ 阵亡那份要**征兵（喂神性）**才补得回来 ——
	//      ⭐ 而征兵链断着（🔗 H-49）。⚠️ 所以现在它就是永久的缺口，
	//         **那是中间状态，不是设计**。
	Person.WoundedTroops += Lost * FMath::Clamp(Params.WoundedRatio, 0.0f, 1.0f);

	if (Person.GetHeldDivinity() > 0.0f) { return false; }

	// --- ⭐⭐ 倒下了 —— ⚠️⚠️ **不是死** ---
	//
	//   > 用户 2026-09-06：「一般来说是**重伤 可以被处置，
	//   >   但是不是实际上死亡**」
	//
	//   ⚠️⚠️ 这里**绝不能调 KillPerson**。
	//      ⭐ 他还活着 —— 理性和神性都还在他身上，两条守恒照旧算他。
	//      ⭐ 真正动账的是 Execute，🔗 那是另一个人做的决定。
	Person.BoundReason = 0.0f;
	Person.bIncapacitated = true;

	return true;
}


// ---------------------------------------------------------------------------
// 演算器本体在 `World/Battle.cpp`（`XWBattle::Resolve`）
// ---------------------------------------------------------------------------
//
//   下面的 `ResolveBattleBetween` 只是一层**适配器**：
//   收数组 -> `XWFormation::FormTeam` 排位 -> 调演算器。
//
//   ⚠️⚠️ **演算器现在没有生产调用方** —— 开战决策随 AI 层删了，
//      剩下的两条（攻城 / 神攻击）自己也需要 AI 去触发。
//      **实际上一场仗都不会打** —— 挂起 H-53。


bool IsNonCombatant(const FXWWorld& World, FPersonHandle Person)
{
	// ⏳ 目前只有**正在跑商路的商人** —— 见头文件里那段说明。
	//    ⚠️ 这是个占位豁免，🔗 L6 外交上线后应当整个删掉。
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		if (Route.Merchant == Person) { return true; }
	}
	return false;
}

FBattleResult ResolveBattleBetween(FXWWorld& World,
	const TArray<FPersonHandle>& InAttackers, const TArray<FPersonHandle>& InDefenders,
	float DefenderDefenseMult)
{
	// ⭐ 适配器：收数组 → `FormTeam` 排位 → `XWBattle::Resolve`。
	//
	//   ⚠️⚠️ **最多 3v3**（队伍上限）—— ⭐ 城防守军超过 3 人时
	//      只有排在前 3 个的上场，⏳ 其余待命。
	//      「一场打几个编队」（逐队打）M7a 记过，留到以后。

	// ⚠️ 先滤掉不站着的 —— ⭐ 否则 `FormTeam` 可能把三个重伤的排上去
	auto Standing = [&World](const TArray<FPersonHandle>& In,
		TArray<FPersonHandle>& Out)
	{
		for (FPersonHandle Handle : In)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (Person && Person->IsStanding()) { Out.AddUnique(Handle); }
		}
	};

	TArray<FPersonHandle> AttackerPool;
	TArray<FPersonHandle> DefenderPool;
	Standing(InAttackers, AttackerPool);
	Standing(InDefenders, DefenderPool);

	FBattleTeam AttackerTeam;
	FBattleTeam DefenderTeam;
	XWFormation::FormTeam(World, AttackerPool, AttackerTeam);
	XWFormation::FormTeam(World, DefenderPool, DefenderTeam);

	FBattleContext Context;
	Context.DefenderDefenseMult = DefenderDefenseMult;

	return XWBattle::Resolve(World, AttackerTeam, DefenderTeam, Context);
}

FBattleResult ResolveBattle(FXWWorld& World, int32 AttackerTile, int32 DefenderTile)
{
	TArray<FPersonHandle> Attackers;
	TArray<FPersonHandle> Defenders;
	GatherStanding(World, AttackerTile, Attackers);
	GatherStanding(World, DefenderTile, Defenders);

	// ⚠️ 2026-09-26（ER-6-5 3-b）：旧城防整套删除，城墙不再给这里的防御倍率。
	//    城市攻防按规格 07 重做（H-123）。
	const float DefMult = 1.0f;

	FBattleResult Result = ResolveBattleBetween(World, Attackers, Defenders,
		DefMult);
	Result.AttackerTile = AttackerTile;
	Result.DefenderTile = DefenderTile;
	return Result;
}


// ---------------------------------------------------------------------------
// ⭐ 重伤的两条出路
// ---------------------------------------------------------------------------

bool Execute(FXWWorld& World, FPersonHandle Handle, FPersonHandle Slayer)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);

	// ⚠️ 只对**重伤**的人生效 —— ⭐ 站着的人不能被处决，那是战斗的事
	if (!Person || !Person->IsIncapacitated()) { return false; }

	// ⭐⭐ 走现成的 KillPerson：⚠️ 理性回归犹格、体内神性散在原地，
	//    ⭐ 两条守恒都不破 —— 这一条路 M6.7 已经修对了，别另写一遍。
	// ⭐⭐ `Slayer` 会顺手拿走他身上的**特质**（M7.5）——
	//    ⚠️ 那正是「杀掉对方的天使之王来抢特质」的落点。
	return World.KillPerson(Handle, Slayer);
}

bool Rescue(FXWWorld& World, FPersonHandle Handle, float Amount)
{
	// ⚠️ 2026-09-06 用户定：「还有救助，用技能来回血，先占位」。
	//
	//   ⚠️⚠️ **零调用方** —— ⭐ 救助要 AI 去发起，而 AI 已整个删除（🔗 H-53）。
	//
	// ⭐⭐ **2026-09-19 阶段 5：救助也只能从伤兵池里捞。**
	//    ⚠️ 原先是凭空加血 —— ⭐ 那样"救助"可以把已经阵亡的那份也变回来，
	//       ⚠️⚠️ 伤兵 / 阵亡的二分就形同虚设了。
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || Amount <= 0.0f) { return false; }

	const FCombatStats Stats = GetStatsFor(*Person, World.CombatParams);

	// ⭐ 三者取小：要救的量 / 伤兵池 / 还差多少才满
	const float Healed = FMath::Min3(
		Amount, Person->WoundedTroops, Stats.MaxHealth - Person->GetHeldDivinity());

	if (Healed <= 0.0f) { return false; }

	Person->BoundReason += Healed;
	Person->WoundedTroops -= Healed;

	// ⭐ 救到线上就站起来 —— ⚠️ 与自愈用的是同一条线，别写成两个数
	if (Person->IsIncapacitated()
		&& Person->GetHeldDivinity() >= Stats.MaxHealth * World.CombatParams.StandUpRatio)
	{
		Person->bIncapacitated = false;
	}

	return true;
}


// ---------------------------------------------------------------------------
// ⭐ 每回合
// ---------------------------------------------------------------------------

/**
 * 这个人此刻在自己文明的哪座城里（2026-09-26 由 `IsInOwnCity` 改成返回是哪座城）。
 * 城里的市民算；站在自家市中心格上的也算。不在就返回无效句柄。
 */
static FCityHandle GetOwnCityOf(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person)
{
	if (Person.State == EPersonState::InCity)
	{
		return World.GetCities().GetCityOf(Handle);
	}
	if (!Person.IsOnMap()) { return FCityHandle(); }

	const FCityHandle Owner = World.GetCities().GetTileOwner(Person.TileIndex);
	const FCity* City = World.GetCities().Find(Owner);

	return (City && City->CenterTile == Person.TileIndex
		&& City->Civilization == Person.Civilization) ? Owner : FCityHandle();
}

/**
 * 这座城的征兵速度：城里英灵场上最好那栋密修所的 `DivinityRecoveryBonus`（远古密修所 20）。
 * 0 = 这座城没有英灵场或没有密修所 —— 伤兵不回、也不征兵（用户 2026-09-26 定）。
 */
static float GetRecruitRate(const FXWWorld& World, FCityHandle CityHandle)
{
	float Best = 0.0f;
	TArray<FDistrictHandle> Handles;
	World.GetDistricts().GetDistrictsOf(CityHandle, Handles);
	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = World.GetDistricts().Find(Handle);
		if (!District || District->Type != EDistrictType::Encampment) { continue; }

		for (const FDistrictBuilding& Building : District->Buildings)
		{
			if (const FBuildingDef* Def = XWBuilding::Find(Building.Id))
			{
				Best = FMath::Max(Best, Def->DivinityRecoveryBonus);
			}
		}
	}
	return Best;
}

void TickRecovery(FXWWorld& World)
{
	const FCombatParams& Params = World.CombatParams;

	int32 Recovered = 0;

	// --- 神性恢复 = 征兵链（2026-09-26 用户定，ER-6-5 3-c）---
	//
	//   掉的神性照旧分两份：92% 进伤兵池、8% 当场阵亡。回到自己的城、且城里有
	//   **英灵场 + 密修所**时：
	//
	//   ```
	//   ① 伤兵池   一回合全部回来，不花国库
	//   ② 阵亡那份 征兵 —— 每回合从**文明国库**的神性里补，最多补密修所给的量
	//              （远古密修所 20，对应初阶上限 100 → 5 回合补满）；国库不够就只补剩下的
	//   ```
	//   ⚠️ 神性不守恒，这里不记账（用户 2026-09-26：「神性账本本来就不用对上」）。
	//   ⚠️ 重伤者自己走不动 —— 靠**跟随队伍移动**被带回城（见 `FXWWorld::MovePersonTo`）。
	World.GetEntities().ForEachPersonMutable(
		[&World, &Params, &Recovered](FPersonHandle Handle, FPerson& Person)
		{
			const FCombatStats Stats = GetStatsFor(Person, Params);
			if (Stats.MaxHealth <= 0.0f) { return; }

			EnsureHealth(Person, Params);

			if (Person.GetHeldDivinity() >= Stats.MaxHealth) { return; }

			const FCityHandle City = GetOwnCityOf(World, Handle, Person);
			if (!City.IsSet()) { return; }

			const float RecruitRate = GetRecruitRate(World, City);
			if (RecruitRate <= 0.0f) { return; }

			// ① 伤兵池：一回合回满
			const float Healed = FMath::Min(Person.WoundedTroops,
				Stats.MaxHealth - Person.GetHeldDivinity());
			if (Healed > 0.0f)
			{
				Person.BoundReason += Healed;
				Person.WoundedTroops -= Healed;
			}

			// ② 阵亡那份：伤兵池空了才征兵，花文明国库
			const float Missing = Stats.MaxHealth - Person.GetHeldDivinity();
			if (Missing > 0.0f && Person.WoundedTroops <= 0.0f)
			{
				if (FCivilization* Civ = World.GetEntities().FindCivilization(Person.Civilization))
				{
					float& Stock = Civ->Treasury.Values[(int32)EYieldType::Divinity];
					const float Drawn = FMath::Min3(RecruitRate, Missing, FMath::Max(0.0f, Stock));
					if (Drawn > 0.0f)
					{
						Stock -= Drawn;
						Person.BoundReason += Drawn;
					}
				}
			}

			// ⭐⭐ 回到线上就**站起来**（用户定：30%）
			if (Person.IsIncapacitated()
				&& Person.GetHeldDivinity() >= Stats.MaxHealth * Params.StandUpRatio)
			{
				Person.bIncapacitated = false;
				++Recovered;
			}
		});

	World.LastCombatReport.RecoveredCount += Recovered;
}

void TickRogueRampage(FXWWorld& World)
{
	const FCombatParams& Params = World.CombatParams;

	// --- ⭐ 先收齐名单，再动手 ---
	//
	//   ⚠️⚠️ 边遍历边打的话，这一回合刚倒下的人会不会挨第二下，
	//      取决于他在注册表里的槽位 —— ⭐ 那是个隐蔽的不可复现。
	TArray<FPersonHandle> Rogues;
	World.GetEntities().ForEachPerson(
		[&Rogues](FPersonHandle Handle, const FPerson& Person)
		{
			// ⚠️ 重伤的失控者**不出手**（用户定：重伤不能攻击）
			if (Person.bRogue && Person.IsOnMap() && Person.IsStanding())
			{
				Rogues.Add(Handle);
			}
		});

	TArray<int32> Neighbors;
	TArray<FPersonHandle> Victims;

	for (FPersonHandle RogueHandle : Rogues)
	{
		const FPerson* Rogue = World.GetEntities().FindPerson(RogueHandle);

		// ⚠️ 他可能在这一轮里已经被别的失控者打倒了
		if (!Rogue || !Rogue->IsOnMap() || !Rogue->IsStanding()) { continue; }

		const int32 Origin = Rogue->TileIndex;

		// --- ⭐⭐ 「**无差别攻击附近的人**」（用户原话）---
		//
		//   ⚠️⚠️ **不分敌我** —— ⭐ 自己脚下那一格的队友也在名单里。
		//      ⭐⭐ 这条把系统 B 从泄神性升级成**真的会有人倒下**。
		TArray<int32> Tiles;
		Tiles.Add(Origin);

		if (Params.RogueRampageRadius > 0)
		{
			World.GetGrid().GetNeighbors(Origin, Neighbors);
			Tiles.Append(Neighbors);
		}

		bool bStruck = false;

		for (int32 Tile : Tiles)
		{
			GatherStanding(World, Tile, Victims);

			for (FPersonHandle VictimHandle : Victims)
			{
				if (VictimHandle == RogueHandle) { continue; }

				const FPerson* Attacker = World.GetEntities().FindPerson(RogueHandle);
				const FPerson* Target = World.GetEntities().FindPerson(VictimHandle);
				if (!Attacker || !Attacker->IsStanding() || !Target) { continue; }

				const FCombatStats Mine = GetStatsFor(*Attacker, Params);
				const FCombatStats Theirs = GetStatsFor(*Target, Params);

				// ⚠️ 暴走不吃城防 —— ⭐ 他不是在攻城，他是在原地乱挥
				// ⭐ 阶段 4：新公式，⚠️ 每一下重新掷波动
				const float Roll = RollBaseDamage(World);
				const float Damage =
					ComputeAttackDamage(Mine, Theirs, Params, Roll);

				FPerson* Victim = World.GetEntities().FindPerson(VictimHandle);
				if (!Victim) { continue; }

				if (ApplyDamage(*Victim, Damage, Params))
				{
					++World.LastCombatReport.DownedCount;
				}

				bStruck = true;
			}
		}

		if (bStruck)
		{
			++World.LastCombatReport.RampageCount;
			// ⭐⭐ M8.3 修正：⚠️ 记下**谁家**出的暴走者（Rogue 在上面已取）
			World.LastCombatReport.RampageCivs.Add(Rogue->Civilization);

			if (const FPerson* Noisy = World.GetEntities().FindPerson(RogueHandle))
			{
				const float Noise = ClamorOf(*Noisy, Params);
				World.PendingCombatClamor += Noise;
				World.LastCombatReport.Clamor += Noise;
			}
		}
	}
}


void TickCombat(FXWWorld& World)
{
	World.LastCombatReport.Reset();

	// ⭐ 顺序：**自愈 → 开战 → 失控者暴走**。
	//
	//   ⚠️ 自愈在最前：⭐ 这一回合刚站起来的人应该能参战，
	//      否则回到 30% 站起来要白等一整回合。
	//   ⚠️ 暴走在最后：⭐ 失控者不听指挥，他打的是**战斗结束后**的场面 ——
	//      于是刚打完一场、残血站在原地的队伍会被他补上一刀，
	//      ⭐⭐ 而那正是系统 A 与系统 B 应该互相咬合的地方。
	TickRecovery(World);
	// ⚠️⚠️ **没有开战决策** —— ⭐⭐ 一场仗都不会打（🔗 H-53）。
	TickRogueRampage(World);
}

} // namespace XWCombat
