// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/BuildingTypes.h"

const TCHAR* GetBuildingResultName(EBuildingPlacementResult Result)
{
	switch (Result)
	{
	case EBuildingPlacementResult::Ok:                  return TEXT("可以建造");
	case EBuildingPlacementResult::UnknownBuilding:     return TEXT("没有这种建筑");
	case EBuildingPlacementResult::InvalidDistrict:     return TEXT("区域无效");
	case EBuildingPlacementResult::WrongDistrictType:   return TEXT("不能建在这种区域上");
	case EBuildingPlacementResult::AlreadyBuilt:        return TEXT("已经建过了");
	case EBuildingPlacementResult::MissingPrerequisite: return TEXT("缺少前置建筑");
	case EBuildingPlacementResult::MutexConflict:       return TEXT("这座城已经有同类的另一栋了");
	default:                                            return TEXT("未知原因");
	}
}

const TCHAR* GetBuildingAbilityName(EBuildingAbility Ability)
{
	switch (Ability)
	{
	case EBuildingAbility::None:         return TEXT("无");
	case EBuildingAbility::FeedDivinity: return TEXT("征兵（喂神性）");
	default:                             return TEXT("未知能力");
	}
}

namespace XWBuilding
{

const TArray<FBuildingDef>& GetAll()
{
	// ⭐ 2026-09-26：只有星位图远古的 9 栋（ER-6-3 1-b 清场后 ER-6-5 补齐），数值照建筑核定表。
	//    内部 id 能对上旧的沿用（Palace / Monument / Granary / Shrine / Library / Barracks / AncientWalls）。
	static const TArray<FBuildingDef> Table = []()
	{
		TArray<FBuildingDef> Out;

		auto Add = [&Out](FName Id, const TCHAR* Name, EDistrictType District,
			FName Prereq)
			-> FBuildingDef&
		{
			FBuildingDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Id;
			Def.DisplayName = Name;
			Def.RequiredDistrict = District;
			Def.Prerequisite = Prereq;
			return Def;
		};

		// --- 王庭（原宫殿）：建城时首都自动获得，不进生产队列、不可购买 ---
		//     核定表 B1：+1 文化 · +5 金 · +2 生产力 · +2 科技 · +1 住房 ·
		//     +2 神性 · +1 安宁度 · 秘藏储物室（储物格 80，城市基础 20 → 首都 100）
		{
			FBuildingDef& Palace = Add(TEXT("Palace"), TEXT("王庭"),
				EDistrictType::CityCenter, NAME_None);
			Palace.Yields.Set(EYieldType::Culture, 1.0f);
			Palace.Yields.Set(EYieldType::Gold, 5.0f);
			Palace.Yields.Set(EYieldType::Production, 2.0f);
			Palace.Yields.Set(EYieldType::Science, 2.0f);
			Palace.Yields.Set(EYieldType::Divinity, 2.0f);
			Palace.Housing = 1.0f;
			Palace.Serenity = 1.0f;
			Palace.StorageSlots = 80;
			Palace.ProductionCost = 0.0f;
			Palace.GoldMaintenance = 0.0f;
		}

		// --- 旧日方尖碑（原纪念碑）：市中心，开局无前置 ---
		//     核定表 B1：60 生产力 · 无维护 · +1 文化 · +4 信仰 · +3 神性 ·
		//     每回合忠诚度 +1，忠诚度满时再 +1 文化
		//     ⚠️ 王庭 +2 与它的 +3 是开局仅有的神性来源——非凡树靠它推进。
		{
			FBuildingDef& Monument = Add(TEXT("Monument"), TEXT("旧日方尖碑"),
				EDistrictType::CityCenter, NAME_None);
			Monument.Yields.Set(EYieldType::Culture, 1.0f);
			Monument.Yields.Set(EYieldType::Faith, 4.0f);
			Monument.Yields.Set(EYieldType::Divinity, 3.0f);
			Monument.LoyaltyPerTurn = 1.0f;
			Monument.CultureAtFullLoyalty = 1.0f;
			Monument.ProductionCost = 60.0f;
			Monument.GoldMaintenance = 0.0f;
		}

		// --- 粮仓：市中心 · 知识「制陶」—— 核定表 B1 ---
		{
			FBuildingDef& Granary = Add(TEXT("Granary"), TEXT("粮仓"),
				EDistrictType::CityCenter, NAME_None);
			Granary.Yields.Set(EYieldType::Food, 1.0f);
			Granary.Housing = 2.0f;
			Granary.ProductionCost = 65.0f;
			Granary.GoldMaintenance = 0.0f;
		}

		// --- 水磨：市中心 · 知识「造车」· 城市须临河 —— 核定表 B1 ---
		{
			FBuildingDef& Mill = Add(TEXT("WaterMill"), TEXT("水磨"),
				EDistrictType::CityCenter, NAME_None);
			Mill.Yields.Set(EYieldType::Food, 1.0f);
			Mill.Yields.Set(EYieldType::Production, 1.0f);
			Mill.bRequiresRiver = true;
			Mill.ProductionCost = 80.0f;
			Mill.GoldMaintenance = 0.0f;
		}

		// --- 远古城墙（原夯土垣）：市中心 · 知识「垒石」· 不可购买 —— 核定表 B1 ---
		//     ⏳ 减伤 20% 与「城市守军可以出手」等城市攻防重做（H-123）
		{
			FBuildingDef& Walls = Add(TEXT("AncientWalls"), TEXT("远古城墙"),
				EDistrictType::CityCenter, NAME_None);
			Walls.WallDamageReductionPercent = 20.0f;
			Walls.bNoGoldPurchase = true;
			Walls.ProductionCost = 80.0f;
			Walls.GoldMaintenance = 0.0f;
		}

		// --- 祭坛：圣地一级 · 知识「占卜」—— 核定表 B2 ---
		//     ⏳ 皈依（皈依神谕，ER-6-6）、晋升初阶 / 中阶与「把国库神性灌给要晋升的人」
		//        （晋升系统，H-96）、传教（H-127）都等对应系统
		{
			FBuildingDef& Shrine = Add(TEXT("Shrine"), TEXT("祭坛"),
				EDistrictType::HolySite, NAME_None);
			Shrine.Yields.Set(EYieldType::Faith, 2.0f);
			Shrine.SpecialistSlots = 1;
			Shrine.ProductionCost = 70.0f;
			Shrine.GoldMaintenance = 1.0f;
		}

		// --- 图书馆：学院一级 · 知识「铭文」—— 核定表 B3 ---
		//     ⏳ +1 术式研究点数、可研究 D / C 级，等术式系统（H-103）
		{
			FBuildingDef& Library = Add(TEXT("Library"), TEXT("图书馆"),
				EDistrictType::Campus, NAME_None);
			Library.Yields.Set(EYieldType::Science, 2.0f);
			Library.SpecialistSlots = 1;
			Library.PointsPerTurn.Add({ TEXT("SkillResearch"), 1.0f });
			Library.ProductionCost = 90.0f;
			Library.GoldMaintenance = 1.0f;
		}

		// --- 远古密修所（原兵营 / 砺兵台）：英灵场一级 · 知识「冶铜」—— 核定表 B5 ---
		//     伤兵池回血要城里有它（ER-6-5 3-c）；阵亡那份由它每回合从国库补 20（征兵）。
		//     ⏳ 打造普通 / 优秀装备（H-108）、战略资源上限 +10（H-111）
		{
			FBuildingDef& Retreat = Add(TEXT("Barracks"), TEXT("远古密修所"),
				EDistrictType::Encampment, NAME_None);
			Retreat.Yields.Set(EYieldType::Production, 1.0f);
			Retreat.Housing = 1.0f;
			Retreat.SpecialistSlots = 1;
			Retreat.DivinityRecoveryBonus = 20.0f;   // 征兵：每回合从国库补回阵亡的神性
			Retreat.MaxCraftTier = 2;                // 普通 / 优秀
			Retreat.StrategicCapacityBonus = 10;
			Retreat.ProductionCost = 120.0f;
			Retreat.GoldMaintenance = 1.0f;
		}

		// --- 古林：保护区一级 · 社会「秘传」· 免维护 —— 核定表 B6 ---
		//     相邻、没有改良的地块：魅力 2~3 → +1 食物 +1 信仰；≥4 → +2 食物 +2 信仰 +2 文化
		{
			FBuildingDef& Grove = Add(TEXT("Grove"), TEXT("古林"),
				EDistrictType::Preserve, NAME_None);
			Grove.CharmingNeighborYields.Set(EYieldType::Food, 1.0f);
			Grove.CharmingNeighborYields.Set(EYieldType::Faith, 1.0f);
			Grove.BreathtakingNeighborYields.Set(EYieldType::Food, 2.0f);
			Grove.BreathtakingNeighborYields.Set(EYieldType::Faith, 2.0f);
			Grove.BreathtakingNeighborYields.Set(EYieldType::Culture, 2.0f);
			Grove.ProductionCost = 150.0f;
			Grove.GoldMaintenance = 0.0f;
		}

		return Out;
	}();

	return Table;
}

const FBuildingDef* Find(FName Id)
{
	if (Id.IsNone())
	{
		return nullptr;
	}

	for (const FBuildingDef& Def : GetAll())
	{
		if (Def.Id == Id)
		{
			return &Def;
		}
	}
	return nullptr;
}

void GetBuildingsFor(EDistrictType District, TArray<FName>& OutIds)
{
	OutIds.Reset();

	// ⚠️ 按表的顺序遍历，不按哈希 —— 保证 UI 与 AI 每次看到的顺序相同
	for (const FBuildingDef& Def : GetAll())
	{
		if (Def.RequiredDistrict == District)
		{
			OutIds.Add(Def.Id);
		}
	}
}

} // namespace XWBuilding
