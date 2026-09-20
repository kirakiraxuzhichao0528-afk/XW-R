// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityDefense.h"

#include "World/Chronicle.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MapOccupancy.h"
#include "World/Combat.h"
#include "World/TradeRoutes.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"

namespace XWCityDefense
{

// ---------------------------------------------------------------------------
// ⭐ 城防面板 —— ⚠️ 从建筑现算，**取最好的一级，不累加**
// ---------------------------------------------------------------------------

FCityDefenseStats GetStats(const FXWWorld& World, FCityHandle CityHandle)
{
	FCityDefenseStats Stats;
	Stats.MaxWallHealth = World.CityDefenseParams.BareCityHealth;

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Stats; }

	TArray<FDistrictHandle> Districts;
	World.GetDistricts().GetDistrictsOf(CityHandle, Districts);

	for (FDistrictHandle Handle : Districts)
	{
		const FDistrict* District = World.GetDistricts().Find(Handle);
		if (!District) { continue; }

		for (const FDistrictBuilding& Building : District->Buildings)
		{
			// ⚠️ 失效的建筑不算 —— ⭐ 神性溢出会让神迹建筑停摆，
			//    ⏳ 城防楼目前都是普通轨，但规则要一致
			if (!Building.bActive) { continue; }

			const FBuildingDef* Def = XWBuilding::Find(Building.Id);
			if (!Def) { continue; }

			// --- ⭐ 城墙：取**最好的一级**，⚠️ 不累加 ---
			//
			//   ⭐ 升级城墙是"换了一堵更好的墙"，⚠️ 不是"又多了一堵墙"。
			if (Def->IsWall() && Def->CityWallHealth > Stats.MaxWallHealth)
			{
				Stats.MaxWallHealth = Def->CityWallHealth;
				Stats.DefenseMultiplier = FMath::Max(1.0f, Def->CityDefenseMultiplier);
				Stats.BestWall = Def->Id;
			}
		}
	}

	return Stats;
}

void EnsureWallHealth(FXWWorld& World, FCityHandle CityHandle)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }

	const float Max = GetStats(World, CityHandle).MaxWallHealth;

	// ⚠️ **-1 = 还没初始化** —— ⭐ 0 是合法值（墙被打塌了），不能混
	if (City->WallHealth < 0.0f)
	{
		City->WallHealth = Max;
		return;
	}

	City->WallHealth = FMath::Min(City->WallHealth, Max);
}

void GetStandingGarrison(const FXWWorld& World, FCityHandle CityHandle,
	TArray<FPersonHandle>& Out)
{
	Out.Reset();

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }

	for (FPersonHandle Handle : City->Garrison)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);

		// ⚠️ 重伤的守军**还在名单里**（他还活着），⭐ 但守不了城
		if (Person && Person->IsStanding()) { Out.Add(Handle); }
	}
}

float GetDefenseHealth(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return 0.0f; }

	TArray<FPersonHandle> Standing;
	GetStandingGarrison(World, CityHandle, Standing);

	// --- ⭐⭐ 有守军 → 城池血量**就是守军的血**（用户定）---
	if (Standing.Num() > 0)
	{
		float Sum = 0.0f;
		for (FPersonHandle Handle : Standing)
		{
			if (const FPerson* Person = World.GetEntities().FindPerson(Handle))
			{
				Sum += XWCombat::GetHealth(*Person, World.CombatParams);
			}
		}
		return Sum;
	}

	// --- ⭐ 无守军 → 打的是**城墙的血** ---
	return FMath::Max(0.0f, City->WallHealth);
}

// ---------------------------------------------------------------------------
// ⭐ 守军名单
// ---------------------------------------------------------------------------

bool AddToGarrison(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Person)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }

	if (City->Garrison.Num() >= World.CityDefenseParams.GarrisonLimit) { return false; }
	if (City->Garrison.Contains(Person)) { return false; }

	// ⚠️⚠️ 这里原先还有一道「**守军必须是这座城的市民**」的检查 ——
	//    ⭐ 那是 M7.4 的旧规则（守军是城里的人、不占中心格），
	//    ⭐⭐ 而 **2026-09-08 用户重定：守军站到中心格上** ——
	//       于是真正的驻防路径会让人**离开城市**站到格子上，他**不再是市民**。
	//
	//   ⚠️ 那道检查因此与现行设计**正好相反**：它会恰好拒绝掉
	//      现行系统要驻防的那些人。⭐ 2026-09-12 删掉（用户定）。
	//
	//   ⏳ 注意这个函数**只管名单**：⭐ 真正的驻防还要把人从城里放出来、
	//      站到中心格上。⚠️ 别拿它当完整的驻防入口。
	City->Garrison.Add(Person);
	return true;
}

bool RemoveFromGarrison(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Person)
{
	FCity* City = World.GetCities().Find(CityHandle);
	return City && City->Garrison.Remove(Person) > 0;
}
// ---------------------------------------------------------------------------
// ⭐⭐ 攻城
// ---------------------------------------------------------------------------

FAssaultResult Assault(FXWWorld& World, int32 AttackerTile, FCityHandle CityHandle)
{
	FAssaultResult Result;
	Result.City = CityHandle;
	Result.AttackerTile = AttackerTile;

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Result; }

	EnsureWallHealth(World, CityHandle);

	const FCityDefenseStats Stats = GetStats(World, CityHandle);

	TArray<FPersonHandle> Standing;
	GetStandingGarrison(World, CityHandle, Standing);

	// =====================================================================
	// ⭐⭐ 有守军 —— ⚠️ 和野外三人编队**没区别**（用户定③）
	// =====================================================================
	if (Standing.Num() > 0)
	{
		Result.bAgainstGarrison = true;

		// =================================================================
		// ⭐⭐⭐ **逐编队打**（M7.4-R，2026-09-08 用户定③）
		// =================================================================
		//
		//   > 用户原话：「战斗演算器打八回合（战斗回合），如果**单次战斗打赢了
		//   >   就接着往下打下一队**，如果**平了就要暂停**，可以进行撤退，
		//   >   **如果还要打，就得下一回合（世界回合）**」
		//
		//   ⭐ 守军「每个编队三个人，但编队没有上限」——
		//      ⚠️ 于是一座满员的城是**一队接一队**地守。
		//
		//   ⭐⭐ 血量跨编队往下带（M7.3 的持久血量）—— ⚠️ 这才是消耗战：
		//      ⭐ 打赢第一队的代价，会带进第二队。
		for (;;)
		{
			// ⭐ 攻方每一轮都重新收 —— ⚠️ 上一队可能已经把他们打倒了几个
			TArray<FPersonHandle> Attackers;
			for (FPersonHandle Handle : World.GetOccupancy().GetPeopleAt(AttackerTile))
			{
				const FPerson* Person = World.GetEntities().FindPerson(Handle);
				if (Person && Person->IsStanding()) { Attackers.Add(Handle); }
			}
			Attackers.Sort([](FPersonHandle A, FPersonHandle B)
			{
				return A.Index < B.Index;
			});

			if (Attackers.Num() == 0) { break; }

			TArray<FPersonHandle> Left;
			GetStandingGarrison(World, CityHandle, Left);
			if (Left.Num() == 0) { break; }

			// ⭐⭐ 取**最前面的一个编队**（⏳ 3 人一队，按名单顺序 —— 确定性）
			TArray<FPersonHandle> Squad;
			const int32 SquadSize = FMath::Max(1, World.CombatParams.TileStackLimit);
			for (FPersonHandle Handle : Left)
			{
				if (Squad.Num() >= SquadSize) { break; }
				Squad.Add(Handle);
			}

			// ⭐ 城墙给**守方的防**加值 —— ⚠️ 每个编队都吃，
			//    ⭐ 城墙是城的属性，不是某一队的装备。
			const FBattleResult Battle = XWCombat::ResolveBattleBetween(
				World, Attackers, Squad, Stats.DefenseMultiplier);

			if (!Battle.bResolved) { break; }

			Result.bResolved = true;
			Result.GarrisonDowned += Battle.Downed.Num();
			++Result.SquadsFought;

			if (Battle.bDefenderWon)
			{
				// ⚠️ 攻方全倒 —— ⭐ 攻城到此为止
				break;
			}

			if (!Battle.bAttackerWon)
			{
				// ⭐⭐⭐ **打平了** —— ⚠️ 8 回合打完双方都还站着。
				//    ⭐ 本世界回合到此为止：AI 可以撤退，
				//      ⚠️ 还想打就得下一个世界回合（⭐ 接着打**同一队**，血量往下带）。
				Result.bStalemate = true;
				break;
			}

			// ⭐ 攻方赢了这一队 —— ⚠️ 循环回去接着打下一队
		}

		// ⭐⭐ 守军全倒 = 城防打光 —— ⚠️ 但**一个人都没死**（他们是重伤）
		TArray<FPersonHandle> Remaining;
		GetStandingGarrison(World, CityHandle, Remaining);
		Result.bDefenseBroken = Result.bResolved && (Remaining.Num() == 0);

		return Result;
	}


	// =====================================================================
	// ⭐ 无守军 —— 打的是**城墙的血**，⚠️ 打光了也没有人死
	// =====================================================================
	{
		TArray<FPersonHandle> Attackers;
		for (FPersonHandle Handle : World.GetOccupancy().GetPeopleAt(AttackerTile))
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (Person && Person->IsStanding()) { Attackers.Add(Handle); }
		}
		Attackers.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });

		if (Attackers.Num() == 0) { return Result; }

		Result.bResolved = true;

		// ⏳ 城墙没有"防御力"这个字段 —— ⭐ 用防御加值折算成一堵墙的硬度，
		//    ⚠️ 于是"更好的墙更难拆"这件事不用另写一条规则。
		// ⚠️⚠️ 这个合成面板**没有按新伤害公式重新标定** —— 🔗 H-51（平衡活）。
		FCombatStats WallAsTarget;
		WallAsTarget.Defense = FMath::Max(1.0f, Stats.MaxWallHealth * 0.05f
			* FMath::Max(1.0f, Stats.DefenseMultiplier));
		WallAsTarget.MaxHealth = Stats.MaxWallHealth;

		float Damage = 0.0f;
		for (int32 Round = 1;
			Round <= FMath::Max(1, World.CombatParams.RoundsPerBattle); ++Round)
		{
			for (FPersonHandle Handle : Attackers)
			{
				const FPerson* Person = World.GetEntities().FindPerson(Handle);
				if (!Person || !Person->IsStanding()) { continue; }

				const FCombatStats Mine = XWCombat::GetStatsFor(*Person, World.CombatParams);
				const float Roll = XWCombat::RollBaseDamage(World);
				Damage += XWCombat::ComputeAttackDamage(Mine, WallAsTarget,
					World.CombatParams, Roll);
			}

			if (Damage >= FMath::Max(0.0f, World.GetCities().Find(CityHandle)->WallHealth))
			{
				break;
			}
		}

		FCity* Mutable = World.GetCities().Find(CityHandle);
		Mutable->WallHealth = FMath::Max(0.0f, Mutable->WallHealth - Damage);

		Result.WallDamage = Damage;
		Result.WallHealthLeft = Mutable->WallHealth;

		// ⭐⭐ 墙塌了 —— ⚠️ 「城可以进了」，⭐ 而不是「有人死了」
		Result.bDefenseBroken = (Mutable->WallHealth <= 0.0f);
	}

	return Result;
}

bool Capture(FXWWorld& World, FCityHandle CityHandle, FCivilizationHandle NewOwner)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !NewOwner.IsSet()) { return false; }
	if (City->Civilization == NewOwner) { return false; }

	const FCivilizationHandle OldOwner = City->Civilization;

	// --- ⭐⭐ 城里的人**跟着城易主**（2026-09-06 用户定）---
	//
	//   > 用户原话：「⭐ **跟着城易主 可以被处置**」
	//
	//   ⚠️⚠️ 与文明6 不同 —— 那边城破时城内战斗单位**直接消灭**。
	//   ⭐ 本作里「重伤 ≠ 死」，⭐⭐ 所以重伤的守军**换了主人，仍然重伤** ——
	//      ⚠️ 新主人可以救他（⏳ `Rescue`），也可以处决他（`Execute`）。
	//   ⭐⭐ 而那很克苏鲁：**你没被杀死，你换了一个神。**
	//
	//   ⭐ 这一条**一行新规则都没有发明**：易主走 `ReassignPerson`（M6 现成），
	//      处置走 `XWCombat::Execute`（M7.3 现成）。
	{
		TArray<FPersonHandle> Residents = City->Citizens;
		for (FPersonHandle Handle : Residents)
		{
			World.GetEntities().ReassignPerson(Handle, NewOwner);
		}
	}

	City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }

	City->Civilization = NewOwner;

	// ⭐⭐ M8.6-5：抢来的城也算「有过城」——
	//    ⚠️ 一个靠打下别人的城起家的文明，同样受「丢光城就解散」约束。
	if (FCivilization* Owner = World.GetEntities().FindCivilization(NewOwner))
	{
		Owner->bEverHadCity = true;
	}

	// ⭐ 打下来的城不是首都 —— ⚠️ 宫殿留在原主人那边
	City->bIsCapital = false;

	// ⭐ 它现在有主了
	City->bUnclaimed = false;
	City->bFaithless = false;

	// ⏳ 忠诚度归到一个偏低的值 —— ⚠️ 刚被打下来的城不会立刻死心塌地。
	//    🔗 真正的占领后果（人口损失、建筑损毁、战利品）留给 M8。
	City->Loyalty = FMath::Min(City->Loyalty, 50.0f);

	// ⭐ 墙塌了就是塌了 —— ⚠️ 换了主人也不会自己立起来
	City->WallHealth = 0.0f;

	// ⚠️ 守军名单要清 —— ⭐ 他们现在是新主人的人，不再是"守军"
	City->Garrison.Reset();

	World.RefreshKnowledge(OldOwner);
	World.RefreshKnowledge(NewOwner);

	UE_LOG(LogTemp, Log,
		TEXT("[XW] ⭐⭐ 城「%s」被攻下了 —— 城里的人跟着易主（%d 人）。"),
		*City->Name, City->Citizens.Num());

	// ⭐⭐ M8.5：进编年史 —— ⚠️ 名字当场快照（这座城马上就换主人了）
	{
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::CityCaptured;
		Entry.City = CityHandle;
		Entry.SubjectName = City->Name;
		Entry.Civ = OldOwner;
		Entry.OtherCiv = NewOwner;
		Entry.Count = City->Citizens.Num();
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	return true;
}


// ---------------------------------------------------------------------------
// ⭐ 每回合
// ---------------------------------------------------------------------------

void TickWallRepair(FXWWorld& World)
{
	const FCityDefenseParams& Params = World.CityDefenseParams;

	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);

	for (FCityHandle Handle : All)
	{
		EnsureWallHealth(World, Handle);

		const float Max = GetStats(World, Handle).MaxWallHealth;

		if (FCity* City = World.GetCities().Find(Handle))
		{
			// ⭐ 与重伤自愈同一条规矩：⚠️ 打塌了不是永久的，⭐ 但要花时间
			City->WallHealth = FMath::Min(
				City->WallHealth + Max * Params.WallRepairRate, Max);
		}
	}
}
// ⚠️⚠️ **城市不再有守军** —— ⭐ `FCity::Garrison` 那份名单、`AddToGarrison`、
//    `Assault` 都还在，⏳ 只是**没有任何东西会把人放进去**（派人要 AI）。🔗 H-53。


void TickCityDefense(FXWWorld& World)
{
	World.LastCityDefenseReport.Reset();

	// ⭐ 顺序：**驻防 → 修墙**。
	//
	//   ⚠️ 驻防在最前：⭐ 敌人这一回合刚进领土，守军就该上位 ——
	//      否则"发现敌人"和"有人守"之间会白白差一回合。
	//
	TickWallRepair(World);
}

} // namespace XWCityDefense
