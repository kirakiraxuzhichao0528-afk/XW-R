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
	case EBuildingPlacementResult::TrackMismatch:       return TEXT("轨道与所在区域不符");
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
	// ⚠️⚠️ 占位内容表。数值按文明6 的量级摆，真实内容待设计。
	//
	// ⭐ 摆这几栋的目的是把**机制**跑通：
	//      前置链 / 双轨 / 住房 / 专家槽位 / 维护费 / ⭐神性仓储
	//    换成真实内容时代码一行都不用改。
	static const TArray<FBuildingDef> Table = []()
	{
		TArray<FBuildingDef> Out;

		auto Add = [&Out](FName Id, const TCHAR* Name, EDistrictType District,
			EBuildTrack Track, FName Prereq)
			-> FBuildingDef&
		{
			FBuildingDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Id;
			Def.DisplayName = Name;
			Def.RequiredDistrict = District;
			Def.Track = Track;
			Def.Prerequisite = Prereq;
			return Def;
		};

		// --- ⭐⭐ 宫殿：建城时首都自动获得 ---
		//
		//   文明6 里宫殿也是首都城市中心的一栋建筑。
		//   ⭐ 本作额外给它**安抚物格子** —— 放进去的安抚物直接提供神性载量。
		//   ⚠️ 它不进生产队列，也不收维护费：建城就有。
		{
			FBuildingDef& Palace = Add(TEXT("Palace"), TEXT("宫殿"),
				EDistrictType::CityCenter, EBuildTrack::Normal, NAME_None);
			Palace.Yields.Set(EYieldType::Gold, 5.0f);
			Palace.Yields.Set(EYieldType::Production, 2.0f);
			Palace.Yields.Set(EYieldType::Science, 2.0f);
			Palace.Yields.Set(EYieldType::Culture, 1.0f);
			Palace.Housing = 1.0f;
			// ⏳⏳ **2026-09-09 调参**（用户定：「理性不够就**给安抚物**」）—— ⭐ 3 → 8。
			//
			//   ⚠️⚠️ 格子数是**「这座城存得下几件安抚物」的闸**
			//      （`XWItems` 存放上限走 `GetCityAppeasementSlots`）——
			//      ⭐ 只有 3 个格子时，⚠️ 新城自带的 6 件就已经**卸不下第 7 件**，
			//         ⭐⭐ 采集回来的一件都放不进去（★ `XW.Resource.Gathering` 当场红）。
			//
			//   ⭐ 而天使之王需要约 **135** 点容量，天赋上限只有 **90** ——
			//      ⚠️ 缺的 45 点只能靠安抚物，⭐⭐ 而安抚物得先**存得下**。
			//   ⚠️ 注意两个口径不同：⭐ 城市自己的神性载量只算**前 N 件**（占格子的），
			//      ⭐⭐ 而给人的**理性容量加成**算城市库存全部 —— 两者刻意不同。
			Palace.AppeasementSlots = 8;   // ⏳ 3 → 8（M8.8-3）
			Palace.ProductionCost = 0.0f;
			Palace.GoldMaintenance = 0.0f;
		}

		// --- ⭐⭐ 城市中心：纪念碑 ---
		//
		//   ⚠️ 这栋是**补漏**（2026-09-01 用户指出）：早先的建筑表里
		//      根本没有纪念碑，于是一个文明在整局里唯一的文化来源只有
		//      宫殿的 +1 —— 单城文化产出约 0.83/回合，而市政节点要 20~110。
		//      结果是市政树几乎不动、政体永远停在酋邦、神学树一次都开不出来。
		//
		//   ⭐ 教训：**一栋建筑没加，塌掉的是它下游的整条链**。
		//      而症状不是报错，是"某棵树推得莫名其妙地慢"—— 极难一眼看出。
		//
		//   ⭐ 文明6 真数据：城市中心，60 锤，1 金维护，+2 文化，**无前置**。
		{
			FBuildingDef& Monument = Add(TEXT("Monument"), TEXT("纪念碑"),
				EDistrictType::CityCenter, EBuildTrack::Normal, NAME_None);
			Monument.Yields.Set(EYieldType::Culture, 2.0f);
			Monument.ProductionCost = 60.0f;
			Monument.GoldMaintenance = 1.0f;
		}

		// --- 城市中心：谷仓 ---
		{
			FBuildingDef& Granary = Add(TEXT("Granary"), TEXT("谷仓"),
				EDistrictType::CityCenter, EBuildTrack::Normal, NAME_None);
			Granary.Yields.Set(EYieldType::Food, 1.0f);
			Granary.Housing = 2.0f;
			Granary.ProductionCost = 65.0f;
			Granary.GoldMaintenance = 1.0f;
		}

		// --- 圣地：神庙 → 神殿 ---
		{
			FBuildingDef& Shrine = Add(TEXT("Shrine"), TEXT("神龛"),
				EDistrictType::HolySite, EBuildTrack::Normal, NAME_None);
			Shrine.Yields.Set(EYieldType::Faith, 2.0f);
			Shrine.SpecialistSlots = 1;
			Shrine.ProductionCost = 70.0f;
			Shrine.GoldMaintenance = 1.0f;

			FBuildingDef& Temple = Add(TEXT("Temple"), TEXT("神庙"),
				EDistrictType::HolySite, EBuildTrack::Normal, TEXT("Shrine"));
			Temple.Yields.Set(EYieldType::Faith, 4.0f);
			Temple.SpecialistSlots = 1;
			Temple.ProductionCost = 120.0f;
			Temple.GoldMaintenance = 2.0f;
		}

		// --- 学院：图书馆 → 大学 ---
		{
			FBuildingDef& Library = Add(TEXT("Library"), TEXT("图书馆"),
				EDistrictType::Campus, EBuildTrack::Normal, NAME_None);
			Library.Yields.Set(EYieldType::Science, 2.0f);
			Library.SpecialistSlots = 1;
			Library.ProductionCost = 90.0f;
			Library.GoldMaintenance = 1.0f;

			FBuildingDef& University = Add(TEXT("University"), TEXT("大学"),
				EDistrictType::Campus, EBuildTrack::Normal, TEXT("Library"));
			University.Yields.Set(EYieldType::Science, 4.0f);
			University.Housing = 1.0f;
			University.SpecialistSlots = 1;
			University.ProductionCost = 190.0f;
			University.GoldMaintenance = 2.0f;
		}

		// --- 商业中心：市场 ---
		{
			FBuildingDef& Market = Add(TEXT("Market"), TEXT("市场"),
				EDistrictType::CommercialHub, EBuildTrack::Normal, NAME_None);
			Market.Yields.Set(EYieldType::Gold, 3.0f);
			Market.SpecialistSlots = 1;
			Market.ProductionCost = 60.0f;
		}

		// --- 工业区：作坊 ---
		{
			FBuildingDef& Workshop = Add(TEXT("Workshop"), TEXT("作坊"),
				EDistrictType::IndustrialZone, EBuildTrack::Normal, NAME_None);
			Workshop.Yields.Set(EYieldType::Production, 2.0f);
			Workshop.SpecialistSlots = 1;
			Workshop.ProductionCost = 90.0f;
			Workshop.GoldMaintenance = 1.0f;
		}

		// --- 剧院广场：圆形剧场 ---
		{
			FBuildingDef& Amphi = Add(TEXT("Amphitheater"), TEXT("圆形剧场"),
				EDistrictType::TheaterSquare, EBuildTrack::Normal, NAME_None);
			Amphi.Yields.Set(EYieldType::Culture, 2.0f);
			Amphi.SpecialistSlots = 1;
			Amphi.ProductionCost = 150.0f;
			Amphi.GoldMaintenance = 1.0f;
		}

		// ⚠️ 水渠**没有建筑** —— 文明6 里水渠/邻里/运河/堤坝都是
		//    "区域本身就是效果"，不挂任何楼。⭐ 别给它编一栋。


		// --- 娱乐中心：竞技场 —— ⭐ 给的是**神性稳定度**（文明6 的宜居度） ---
		{
			FBuildingDef& Arena = Add(TEXT("Arena"), TEXT("竞技场"),
				EDistrictType::EntertainmentComplex, EBuildTrack::Normal, NAME_None);
			// ⚠️ 我的引申：文明6 的宜居度建筑映射成"提供神性载量"。
			//    载量的主来源仍是安抚物（用户定）。
			Arena.DivinityCapacity = 2.0f;
			Arena.ProductionCost = 150.0f;
			Arena.GoldMaintenance = 1.0f;
		}

		// --- ⭐⭐ 港口：灯塔（M8.7-2）---
		//
		//   ⚠️⚠️ 港口以前**一栋楼都没有** —— ⭐ 而专家岗位来自建筑，
		//      ⭐⭐ 于是「深潜」那条途径的特色区域（潮汐阶 = 港口）
		//      **永远是 0 个岗位**，⚠️ 沐浴神恩在那条途径上不可能发生。
		//
		//   ⭐ 数值是**真文明6**（2026-09-09 联网核实，非记忆）：
		//      灯塔 120 锤 · 天体导航 · +1 食物 +1 金币 +1 住房 +1 专家位 · 维护 1
		//   ⏳ 文明6 的灯塔还有「+25% 海军战斗经验」与「本城海岸格 +1 食物」——
		//      ⚠️ 前者本作没有单位经验，⭐ 后者要动地块产出，🔗 都先不做。
		{
			FBuildingDef& Lighthouse = Add(TEXT("Lighthouse"), TEXT("灯塔"),
				EDistrictType::Harbor, EBuildTrack::Normal, NAME_None);
			Lighthouse.Yields.Set(EYieldType::Food, 1.0f);
			Lighthouse.Yields.Set(EYieldType::Gold, 1.0f);
			Lighthouse.Housing = 1.0f;
			Lighthouse.SpecialistSlots = 1;
			Lighthouse.ProductionCost = 120.0f;
			Lighthouse.GoldMaintenance = 1.0f;
		}

		// --- ⭐⭐ 军营：兵营 → 军械库（M8.7-2）---
		//
		//   ⚠️ 与港口同一个理由：⭐ 军营是「风行」与「猎渊」两条途径的特色区域，
		//      而它以前**既不在建造表里、也一栋楼都没有**。
		//
		//   ⭐ 真文明6（已核实）：
		//      兵营 90 锤 · 青铜铸造 · +1 生产 +1 住房 +1 专家位 · 维护 1
		//      军械库 195 锤 · 军事工程 · +2 生产 +1 专家位 · 维护 2 · 前置兵营
		//   ⏳ **马厩 Stable** 不做 —— ⚠️ 文明6 里它与兵营**互斥**（二选一），
		//      ⭐ 而本作没有骑兵/近战的兵种分支，两支等价。🔗 有分支时再补。
		//   ⏳ **军事学院** 不做 —— ⚠️ 它给的是「训练成军团/军队」的能力，
		//      ⭐ 本作没有编队等级那一层。
		{
			FBuildingDef& Barracks = Add(TEXT("Barracks"), TEXT("兵营"),
				EDistrictType::Encampment, EBuildTrack::Normal, NAME_None);
			Barracks.Yields.Set(EYieldType::Production, 1.0f);
			Barracks.Housing = 1.0f;
			Barracks.SpecialistSlots = 1;
			Barracks.ProductionCost = 90.0f;
			Barracks.GoldMaintenance = 1.0f;

			FBuildingDef& Armory = Add(TEXT("Armory"), TEXT("军械库"),
				EDistrictType::Encampment, EBuildTrack::Normal, TEXT("Barracks"));
			Armory.Yields.Set(EYieldType::Production, 2.0f);
			Armory.SpecialistSlots = 1;
			Armory.ProductionCost = 195.0f;
			Armory.GoldMaintenance = 2.0f;
		}

		// --- ⭐⭐ 神性回廊：神性仓库（神迹轨） ---
		{
			FBuildingDef& Vault = Add(TEXT("DivineVault"), TEXT("神性仓库"),
				EDistrictType::DivineCloister, EBuildTrack::Miracle, NAME_None);
			Vault.DivinityStorage = 20.0f;
			Vault.SpecialistSlots = 1;
			Vault.ProductionCost = 150.0f;
			Vault.FaithCost = 100.0f;
			// ⭐ 神迹设施占用神性载量 —— 没有足够的安抚物就只能强行建
			Vault.DivinityLoad = 2.0f;
			Vault.GoldMaintenance = 2.0f;

			// 更大的仓库，前置是小的
			FBuildingDef& Reliquary = Add(TEXT("GreatReliquary"), TEXT("巨型圣物库"),
				EDistrictType::DivineCloister, EBuildTrack::Miracle, TEXT("DivineVault"));
			Reliquary.DivinityStorage = 40.0f;
			Reliquary.Yields.Set(EYieldType::Divinity, 1.0f);
			Reliquary.SpecialistSlots = 1;
			Reliquary.ProductionCost = 300.0f;
			Reliquary.FaithCost = 250.0f;
			// 更强的设施占得更多 —— "造哪一栋"因此是真取舍
			Reliquary.DivinityLoad = 4.0f;
			Reliquary.GoldMaintenance = 4.0f;
		}

		// --- 神迹轨的圣地建筑：与普通版并列，不是升级 ---
		{
			FBuildingDef& Sanctum = Add(TEXT("MiracleSanctum"), TEXT("神迹圣所"),
				EDistrictType::HolySite, EBuildTrack::Miracle, NAME_None);
			Sanctum.Yields.Set(EYieldType::Faith, 5.0f);
			Sanctum.Yields.Set(EYieldType::Divinity, 1.0f);
			Sanctum.SpecialistSlots = 2;
			Sanctum.ProductionCost = 140.0f;
			Sanctum.FaithCost = 120.0f;
			Sanctum.DivinityLoad = 3.0f;
			Sanctum.GoldMaintenance = 3.0f;
		}

		// ==================================================================
		// ⭐⭐ 城防：九级城墙 + 八级攻击性设施（M7.4，2026-09-06 用户定）
		// ==================================================================
		//
		// 【⭐ 哪些是文明6 真有的】
		//
		//   ⭐ 只有**三级城墙**：古代城墙（砌砖）、中世纪城墙（城堡）、
		//      文艺复兴城墙（攻城战术，内部名 star fort）。
		//   ⚠️ 文明6 **没有独立的攻击性城防设施** ——
		//      那边城市的远程打击是**城墙自带**的。
		//   ⭐ 用户：「**设施要对应更多时代，文明6 的太少了**」——
		//      ⏳ 所以另外六级城墙与全部八级炮台都是我们加的。
		//
		// 【⭐ 为什么是指数式】
		//
		//   ⚠️ 与 M7.1 的面板同一条曲线（2/5/12/28/70/160/400/900）——
		//      ⭐ 否则到了后期，一个天使之王一炮就能轰平任何城墙。
		//
		// 【⚠️ 取值规则：**取最好的一级，不累加**】
		//
		//   ⭐ 升级城墙是"换了一堵更好的墙"，⚠️ 不是"又多了一堵墙"。

		auto AddWall = [&Add](FName Id, const TCHAR* Name, FName Prereq,
			float Health, float DefenseMult, float Cost, float Upkeep)
		{
			FBuildingDef& Wall = Add(Id, Name, EDistrictType::CityCenter,
				EBuildTrack::Normal, Prereq);
			Wall.CityWallHealth = Health;
			Wall.CityDefenseMultiplier = DefenseMult;
			Wall.ProductionCost = Cost;
			Wall.GoldMaintenance = Upkeep;
		};

		// --- ⭐ 九级城墙（⏳ 数值占位）---
		//                id                  名字            前置                 血    防御   造价   维护
		AddWall(TEXT("AncientWalls"),     TEXT("古代城墙"),   NAME_None,             40.0f, 1.5f,   80.0f, 0.0f);
		AddWall(TEXT("StoneRampart"),     TEXT("石砌壁垒"),   TEXT("AncientWalls"),  80.0f, 1.7f,  150.0f, 0.0f);
		AddWall(TEXT("MedievalWalls"),    TEXT("中世纪城墙"), TEXT("StoneRampart"), 160.0f, 2.0f,  225.0f, 0.0f);
		AddWall(TEXT("StarFort"),         TEXT("星形要塞"),   TEXT("MedievalWalls"),320.0f, 2.3f,  305.0f, 0.0f);
		AddWall(TEXT("BastionBattery"),   TEXT("棱堡炮台"),   TEXT("StarFort"),     640.0f, 2.6f,  480.0f, 0.0f);
		AddWall(TEXT("ReinforcedWorks"),  TEXT("钢筋混凝土工事"), TEXT("BastionBattery"), 1300.0f, 2.9f, 700.0f, 0.0f);
		AddWall(TEXT("UndergroundBunker"),TEXT("地下掩体"),   TEXT("ReinforcedWorks"), 2600.0f, 3.2f, 950.0f, 0.0f);
		AddWall(TEXT("AutoDefenseGrid"),  TEXT("自动防御网"), TEXT("UndergroundBunker"), 5200.0f, 3.5f, 1200.0f, 0.0f);
		AddWall(TEXT("PhaseBulwark"),     TEXT("相位壁垒"),   TEXT("AutoDefenseGrid"), 10000.0f, 4.0f, 1500.0f, 0.0f);

		// ⚠️⚠️ **城防里没有任何会开火的设施** —— ⭐ 城墙只挡，不还击。
		//    ⚠️ 注意「棱堡炮台」在上面的城墙表里 —— ⭐ 它名字带炮台，
		//       但它本来就是一堵**墙**（`AddWall`），不是炮。

		// 🔗 **神迹轨的城防**（用神性驱动的防御设施）—— ⏳ 一栋都还没有。
		//    ⚠️ 别忘了这个洞：⭐ 神迹轨现在只有产出建筑，没有防御建筑。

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

void GetBuildingsFor(EDistrictType District, EBuildTrack Track, TArray<FName>& OutIds)
{
	OutIds.Reset();

	// ⚠️ 按表的顺序遍历，不按哈希 —— 保证 UI 与 AI 每次看到的顺序相同
	for (const FBuildingDef& Def : GetAll())
	{
		if (Def.RequiredDistrict == District && Def.Track == Track)
		{
			OutIds.Add(Def.Id);
		}
	}
}

} // namespace XWBuilding
