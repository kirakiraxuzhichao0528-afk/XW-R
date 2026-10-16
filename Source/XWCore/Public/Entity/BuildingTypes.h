// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/DistrictTypes.h"
#include "World/YieldTypes.h"
#include "World/SignatureSkills.h"

/**
 * ============================================================================
 * 建筑 —— 挂在区域上（设计文档 L2-5）
 * ============================================================================
 *
 * 【沿用文明6】
 *   建筑挂在特定区域上，有**前置链**（图书馆 → 大学），
 *   提供产出 / 住房 / 专家槽位，收维护费，纯数据驱动。
 *
 * 【⭐ 建筑也分普通 / 神迹两轨】（2026-08-31 用户确认「都分」）
 *   同一个圣地上，可以盖普通神庙，也可以盖神迹神庙。
 *
 * 【⚠️⚠️ 神性**没有仓储上限**（2026-09-21 用户定）】
 *   > 「现在不需要神性仓库这个概念了，**神性就和金币信仰一样可以攒着**」
 *
 *   ⭐ 于是原先那一整套（仓储容量 / 神性载量 / 越满越泄 / 超编拆楼）**全部删除**，
 *      ⭐⭐ 神性改为**走消耗**：建神迹设施时花掉一笔（`DivinityCost`），花完就没了。
 *   ⚠️ 角色那一侧的上限仍在，看的是**持有者的理性**（`GetDivinityCeiling`）。
 *
 * 【⚠️ 建筑用 FName 而不是枚举】
 *   建筑数量会长到几十上百，且大量是内容而非机制。
 *   枚举意味着每加一栋楼都要改 XWCore 的头文件，
 *   而且存档里存的是数值，中间插一个就全错位。
 * ============================================================================
 */



/**
 * ⭐⭐ 一栋楼能给所在城市开什么**能力**（BD-1-2）。
 *
 * 【⚠️⚠️ 为什么是枚举而不是自由 FName】
 *   能力要被**规则代码**消费（「这座城能不能做 X」），
 *   ⭐ 自由字符串意味着拼错了不报错、只是永远返回 false。
 *
 * 【⚠️⚠️ 加一位的规矩：**必须同时指出消费者是谁**】
 *   > 用户 2026-09-20：「肯定会有某栋楼才能做某件事」——⭐ 所以这个枚举一定会长。
 *   ⚠️ 但没有消费者的那一位就是下一个 旧 H-61（规则落地、零调用方，查都查不出来）。
 *   ⭐ 加之前先回答：谁调 `CityHasAbility` 来问它？
 *
 * ⚠️ 新增只能往下加，不能插在中间。
 */
enum class EBuildingAbility : uint8
{
	None = 0,

	// ⚠️ 2026-09-26：「征兵（喂神性）」改由远古密修所的 `DivinityRecoveryBonus` 直接接上，这一位删除

	Num
};

XWCORE_API const TCHAR* GetBuildingAbilityName(EBuildingAbility Ability);
XWCORE_API const TCHAR* GetBuildingAbilityId(EBuildingAbility Ability);   // 英文 Id（日语版 T-1a）


/**
 * 一栋楼每回合产出的一种点数（BD-9-0）。
 *
 * 现有四种：`Point.SkillResearch`（术式研究）· `Point.Crafting`（装备制造）·
 * `Point.Seafaring`（航海）· `Point.Renown`（传颂）。
 *
 * 用 `FName` 是为了加一种不必动代码——与 `FItemDef::Category` 同一条路子。
 */
struct FBuildingPointGain
{
	FName PointId;
	float PerTurn = 0.0f;
};


/** 一种建筑的定义。⚠️ 纯数据 —— 换内容不改代码 */
struct FBuildingDef
{
	/** 内容表 id */
	FName Id;

	/** 显示名 */
	FString DisplayName;

	/** 必须建在这种区域上 */
	EDistrictType RequiredDistrict = EDistrictType::CityCenter;

	/** 前置建筑（空 = 无前置）。⚠️ 前置必须在**同一个区域**上 */
	FName Prerequisite;

	/**
	 * ⭐⭐ 互斥组名。同组的楼**一座城只能有一栋**。空 = 不互斥。（BD-1-1）
	 *
	 * 【⚠️⚠️ 作用域是**城**，不是区域】
	 *   参照文档第四节点名：食品市场 / 购物商场的限制是城市级，
	 *   ⭐ **不能通过第二个社区绕开**。⚠️ 判成区域级就会漏掉这一类。
	 *   ⭐ 而区域本来每城一座，城市级涵盖得住区域级的那些（两种博物馆、电厂）。
	 *
	 * 【⭐ 互斥是真锁死】
	 *   参照文档同节：电厂改型要走**专门的转换项目**，
	 *   「不要把所有互斥选项都理解成可以随意免费切换」。
	 *   ⚠️ 本作目前**没有转换项目** —— 选了就是选了，拆掉重建是唯一的路。
	 *
	 * ⏳ BD-1 阶段**全表为空**，第一批真值在 BD-3-11（政府广场）。
	 */
	FName MutexGroup;

	/**
	 * ⭐ 这栋楼给**所在城市**开的能力（BD-1-2）。
	 * ⚠️ 空数组 = 不开任何能力，绝大多数楼都是空的。
	 */
	TArray<EBuildingAbility> Abilities;

	/**
	 * 每回合产出的**点数**（BD-9-0）。
	 *
	 * 术式研究 / 装备制造 / 航海 / 传颂四种形状完全一样，所以走一个列表，
	 * 而不是开四个字段——以后还会加。
	 *
	 * 用 `TArray` 不用 `TMap`：项目里遍历一律按槽位序，`TMap` 会把确定性搞掉。
	 * 用 `FName` 不用枚举：加一种点数不必动代码。
	 *
	 * 每回合进文明的通用点数库（`FCivilization::Points`，ER-6-11a）。现在只有术式研究有人花（`World/SkillResearch.h`）；
	 * 装备制造 BD-9-15 · 航海 BD-9-3 · 传颂 BD-9-12 先攒着。
	 */
	TArray<FBuildingPointGain> PointsPerTurn;

	/** 学院项目「术式研究」能从哪几级抽图纸（一个学院 = 上面各栋楼的并集；ER-6-11a） */
	TArray<ESkillGrade> SkillGrades;

	// --- 效果 -----------------------------------------------------------

	/** 直接产出 */
	FYields Yields;

	/** 提供的住房 */
	float Housing = 0.0f;

	/** 提供的专家槽位数 */
	int32 SpecialistSlots = 0;

	/**
	 * ⭐⭐ 这栋楼给**本城**提供多少**安宁度**（2026-09-21，🔗 旧 H-98）。
	 *
	 * ⭐ 文明6 原值举例：竞技场 +2 · 摩天轮 +2 · 宫殿 +1。
	 * ⚠️ 文明6 里动物园 / 体育场 / 水族馆那几栋是**跨城**的（6 格 / 9 格）——
	 *    ⭐ 本作有现成的 `EffectRange` + `RangedSerenity` 走那条，别混进这一项。
	 * ⏳ 具体给多少等 **B5 批次**核定，本步骤只把机制接通。
	 */
	float Serenity = 0.0f;
	/**
	 * 这栋楼给**本城**每回合多少忠诚度（2026-09-26，旧日方尖碑 +1）。
	 * 文明6 纪念碑的「忠诚度 +1」；走 `ELoyaltyPressure::Buildings`。
	 */
	float LoyaltyPerTurn = 0.0f;
	/**
	 * 本城忠诚度**满**时额外给的文化（2026-09-26，旧日方尖碑 +1）。
	 * 文明6 纪念碑「忠诚度满时 +1 文化」。
	 */
	float CultureAtFullLoyalty = 0.0f;

	/**
	 * 提供的**储物格**数（BD-9-0 从 `AppeasementSlots` 改名）。
	 *
	 * 改名的理由：它现在存的不只安抚物——B4 / B6 定了还要存特质、宝图、装备
	 * （Q-005 / Q-068）。名字不改，以后每次读它都要先想一下「这是不是只给安抚物的」。
	 *
	 * 原注释保留在下面。
	 *
	 * 2026-08-31 用户定：「宫殿里应该有格子放安抚物，可以直接提供神性载量」。
	 *
	 * ⭐ 这让安抚物有了**位置**：它不再是一堆漂浮的数值，而是要占格子的东西。
	 *    于是神性载量有了天然的上限（格子数），
	 *    而不是"安抚物越多越好"。
	 */
	int32 StorageSlots = 0;


	// --- ⭐⭐ 跨城范围效果（BD-1-3）--------------------------------------
	//
	//   ⚠️⚠️ **测距的两端是「本区域所在的格」→「目标城市的市中心格」**，
	//      ⭐ 不是两座市中心之间（参照文档第五节第 4 条点名过这件事）。
	//
	//   ⚠️ **只投给同文明的城**（2026-09-20 用户定）——
	//      ⭐ 文明6 的工厂也只给自己的城。

	/** ⭐ 覆盖半径。**0 = 只作用本城**（绝大多数楼都是 0） */
	int32 EffectRange = 0;

	/**
	 * ⚠️ 范围内**每座**城得到的产出。
	 * ⭐⭐ 与 `Yields` **分开** —— `Yields` 只给本城，这一项只给范围内的城。
	 * ⚠️ 防叠加：同一种楼在一座城**只算最强的一份**，不累加
	 *    （参照文档第五节：同类区域效果不能靠多座同类建筑叠加）。
	 */
	FYields RangedYields;

	/**
	 * ⭐ 范围内每座城得到的**安宁度**（2026-09-21）。
	 * ⚠️ 文明6 的动物园 / 体育场（6 格）、水族馆 / 水上运动中心（9 格）走这一项。
	 */
	float RangedSerenity = 0.0f;

	// ⭐⭐ 2026-09-21：`TrainingBonus`（BD-1-4 加的）**已删** ——
	//    ⚠️ 途径养成整套废除，它唯一的读取点跟着没了。
	//    ⭐ 建筑给「伟人点 → 养成加速」这条映射作废，🔗 见对照表全局规则。

	// --- 成本 -----------------------------------------------------------

	float ProductionCost = 0.0f;

	// ⚠️ 2026-09-22：`FaithCost` 随神迹轨删除（用户：「不要保留，以后需要再加」）。

	/**
	 * ⭐ 每回合的金币维护费（L3-2）。
	 * 金币耗尽时强制拆建筑 —— 经济压力是真实约束，
	 * 也是玩家介入的杠杆（**搞垮敌国的经济**）。
	 */
	float GoldMaintenance = 0.0f;

	// --- ⭐⭐ 城防（M7.4）------------------------------------------------
	//
	//   ⚠️⚠️ 本作的城防与文明6 **刻意不同**（已查证文明6 真规则）：
	//
	//   | | 文明6 | ⭐ 本作 |
	//   | 城池血量 | 固定 200，与守军无关 | ⭐⭐ **就是守军的血** |
	//   | 城墙 | **独立外层血条** 300 | ⭐ 防御加值 + **空城时**的血 |
	//   | 远程 | 有城墙就有 | ⭐ 要**专门的攻击性设施** |
	//
	//   ⭐⭐ 偏离指向「统一实体」：**城池不是一个有血条的建筑，
	//      城池就是一支守军** —— ⚠️ 攻城 = 杀穿它的守护者。

		// --- BD-9-0 新增的字段 ------------------------------------------------
	//
	// 这一批只加字段、不填值、不接消费者，全部给默认值，所以**行为零变化**。
	// 每一条都写明消费者在哪一步——否则它就是下一个「定义了没人读」。
	// 填值在 BD-9-13，接消费者在各自那一层。

	/** 用电量。消费者：BD-9-1 电力 */
	int32 PowerCost = 0;

	/** 自己发多少电（水电站坝 6）。消费者：BD-9-1 */
	int32 PowerOutput = 0;

	/** 烧 1 单位燃料出多少电（燃煤 4 / 燃油 4 / 核能 16）。消费者：BD-9-1 */
	int32 PowerPerFuel = 0;

	/** 烧哪种战略资源。消费者：BD-9-1 */
	FName FuelResource;

	/** 通电之后**额外**的产出。消费者：BD-9-1 → `ComputeCityYields` */
	FYields PoweredYields;

	/** 通电之后额外的本城安宁度。消费者：BD-9-1 + BD-9-5 */
	float PoweredSerenity = 0.0f;

	/** 通电之后额外的**跨城**安宁度（走现成的 `EffectRange`）。消费者：同上 */
	float PoweredRangedSerenity = 0.0f;

	/** 给本城 +N 商路容量。消费者：商路系统（现成） */
	int32 TradeRouteCapacity = 0;

	/** 抬**城主加值的基础值**（政府广场十栋各 +1）。消费者：BD-9-9 */
	float GovernorBonus = 0.0f;

	/** 抬战略资源存量上限（英灵场三栋各 +10）。消费者：BD-9-7 */
	int32 StrategicCapacityBonus = 0;

	/** 抬神性回复速率。消费者：BD-9-10 */
	float DivinityRecoveryBonus = 0.0f;

	/** 能驻留几位天使级以上的角色（栖所 / 临空台 各 +2）。消费者：BD-9-11 */
	int32 AngelSlots = 0;

	/** 同时能有几支队（英灵堂 3 / 英灵殿 5）。消费者：BD-9-10 */
	int32 SquadCap = 0;

	/** 要求城市临河（水磨、水电站坝）。消费者：`XWProduction::CanEnqueue`（2026-09-26 接上，市中心挨河） */
	bool bRequiresRiver = false;

	/**
	 * 能打造到哪一档装备（匠坊 优秀 / 工场 完美 / 铸造院 神话）。
	 * 0 表示这栋楼不能打造。消费者：BD-9-15 装备
	 */
	uint8 MaxCraftTier = 0;

	/** 不能用金币买（文明6 的城墙；2026-09-26） */
	bool bNoGoldPurchase = false;

	/**
	 * 城墙给防守方的百分比减伤（2026-09-26，规格 07 城市攻防：远古城墙 20 / 中世纪 25 / 文艺复兴 30）。
	 * ⏳ 消费者：城市攻防重做（旧 H-123）；一座城取最好的一级。
	 */
	float WallDamageReductionPercent = 0.0f;

	/**
	 * 保护区建筑给**相邻、没有改良**的地块加产出，按地块魅力分两档（2026-09-26，古林）。
	 * 魅力 2~3（迷人）给 `CharmingNeighborYields`，≥4（惊艳）给 `BreathtakingNeighborYields`。
	 */
	FYields CharmingNeighborYields;
	FYields BreathtakingNeighborYields;

	// ⚠️ 2026-09-26：旧城防的「空城血量 / 防御倍率」删除，城墙改用 `WallDamageReductionPercent`。
};


/** 为什么建不了这栋楼 */
enum class EBuildingPlacementResult : uint8
{
	Ok = 0,
	UnknownBuilding,
	InvalidDistrict,
	WrongDistrictType,
	AlreadyBuilt,
	MissingPrerequisite,
	/** ⭐ 这座城已经有同一互斥组的另一栋楼了（BD-1-1） */
	MutexConflict,

	Num
};

XWCORE_API const TCHAR* GetBuildingResultName(EBuildingPlacementResult Result);


namespace XWBuilding
{
	/** 查一种建筑的定义。找不到返回 nullptr */
	XWCORE_API const FBuildingDef* Find(FName Id);

	/** 所有建筑定义（⚠️ 占位内容表） */
	XWCORE_API const TArray<FBuildingDef>& GetAll();

	/** 能建在这种区域的所有建筑 */
	XWCORE_API void GetBuildingsFor(EDistrictType District, TArray<FName>& OutIds);
}
