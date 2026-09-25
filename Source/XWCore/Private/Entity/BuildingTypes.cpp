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
	// ⭐ 2026-09-26（ER-6-3 1-b）清场：旧的 23 栋全删，只留开局就要用的两栋，
	//    数值照建筑核定表 B1。其余远古 7 栋（粮仓 · 祭坛 · 图书馆 · 砺兵台 ·
	//    夯土垣 · 水磨 · 古林）在 ER-6-5 按星位图新做。内部 id 沿用（Palace / Monument）。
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
