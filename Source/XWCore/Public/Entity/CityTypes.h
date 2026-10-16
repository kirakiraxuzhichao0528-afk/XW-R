// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/EntityHandles.h"
#include "Entity/PersonTypes.h"
#include "World/ProductionItem.h"
#include "World/ProjectTypes.h"

// ⚠️ 句柄的 typedef 都在 Entity/EntityHandles.h —— 见那里对头文件循环的说明。


/**
 * ============================================================================
 * FCity —— 一座城市
 * ============================================================================
 *
 * 【玩家只有一座城】（设计文档 L2-1）
 *   所以选址是全局最重要的一次决策，几百回合的地基。
 *   而 AI 可以无限扩城 —— 这个不对称是刻意的。
 *
 * 【工作范围 3 环 = 37 格】
 *   含城市中心自身。M0.1 的 GetSpiral(c, 3) 早就验过这个数。
 *
 * 【市民就是「人」】
 *   城市不持有抽象的人口数字，它持有一批 FPersonHandle。
 *   每个市民都有姓名、出身、人格 —— 这是架构原则 6 的直接体现。
 *
 * 【⭐ 建城不消耗任何人】
 *   本作**没有消耗品单位**，所以不存在文明6 那种"用掉一个定居者"。
 *
 *   建城的规则是：**一个同文明的人站在合适的地点**就能建城
 *   （⭐ 用户 2026-09-20 定，原来是三人同格 —— ⏳ 见 `RequiredFounders`）。
 *   他从【在地图上】转为【在城里】，成为新城的市民 —— **没有人消失**。
 *
 *   这与"招募单位 = 把市民派出去"是同一条路的两个方向。
 *
 *   同文明即同信一神（神 : 途径 : 文明 = 1 : 1 : 1）。
 * ============================================================================
 */
struct FCity
{
	FString Name;

	FCivilizationHandle Civilization;

	/**
	 * ⭐ 是不是首都（这个文明的第一座城）。
	 *
	 * ⚠️ 首都自带**宫殿**，而宫殿是文明6 里金币的主要来源。
	 *    没有它，文明开局国库为 0、收入近乎 0，
	 *    于是所有带维护费的建筑都会被逐个强制拆掉（L3-2）——
	 *    整个建筑系统等于关闭，而且不报错。
	 *    300 回合长跑实测：第 75 回合金币就归零，建筑全没。
	 *
	 * ⏳ 首都将来还会被忠诚度用到（L2-7：离首都越远越不稳）。
	 */
	bool bIsCapital = false;

	// --- ⭐⭐ 失去归属的两种城（M6.6-R，2026-09-05 用户重新界定）------------
	//
	// ⚠️⚠️ 我最初把这两件事**混成了一个字段**。用户重新界定后分界线很清楚：
	//
	// ```
	// 「主」  = 人      →  人死完   =  无主之城
	// 「信仰」= 神      →  神死了   =  无信仰之城
	// ```
	//
	// | | 谁没了 | 城里还有人吗 | 神在哪 | 出路 |
	// | --- | --- | --- | --- | --- |
	// | 无主之城   | 人死完 | ❌ 空城 | ⭐ 在天空游荡，等新信徒 | 被别人**占领** |
	// | 无信仰之城 | 神死了 | ✅ 人还在（无归属） | ❌ 没了 | **找新神** → 新文明 |
	//
	// 【⚠️⚠️ 这两个状态其实早就存在了，只是没人承认它们】
	//
	//   `FEntityRegistry::RemoveCivilization` 删人、删文明，⭐ **但不动城**。
	//   ⚠️ 于是文明灭亡后城还留在注册表里，`Civilization` 指向一个失效句柄：
	//
	// ```
	// 承认之前：这是个悬垂句柄（bug 的形状）
	// 承认之后：⭐⭐ 这是一种城的状态（设计的形状）
	// ```
	//
	//   ⭐ 同一份数据，差别只在**有没有人承认它是一种状态**。

	/**
	 * ⭐⭐ **无主之城** —— 人死完了，城空着。
	 *
	 * > 用户原话：「人死完文明覆灭城不灭（无主之城，人死完神没有人信仰
	 * >   会在天空游荡，等着被新的人来信仰）」
	 *
	 * ⚠️ 它**没有人**，所以不产出、不增长。
	 * ⭐ 出路是**被占领**：别的文明的人走进去，城就归那个文明；
	 *    ⭐⭐ 而**无归属的人**走进去，它就变成**无信仰之城** —— 有人了，缺神。
	 */
	bool bUnclaimed = false;

	/**
	 * ⭐⭐ **无信仰之城** —— 神死了，人还在，城还在。
	 *
	 * > 用户原话：「神死文明覆灭，人不死城不灭（无信仰之城），
	 * >   无信仰的城可以找新的神去信仰，成为新的文明」
	 *
	 * ⚠️ 它**有人**（那些人变成了无归属的人），只是没有神 ——
	 *    ⭐ 于是它不是一座废墟，是**一座在等神的城**。
	 *
	 * ⭐⭐ 顺带一提：这也是**开局所有人类的处境** ——
	 *    第一位外神到达之前，地球上只有人，没有信仰。
	 */
	bool bFaithless = false;

	/** ⭐ 这座城现在归属于某个文明吗 */
	bool HasOwner() const { return !bUnclaimed && !bFaithless; }

	/** 城市中心所在格 */
	int32 CenterTile = INDEX_NONE;

	/**
	 * ⭐⭐ 这座城的**城主**（🔗 Q-064）。
	 *
	 * 【⭐ 它是一个**真人**，不是文明6 那种抽象职位】
	 *   ⚠️ 所以他会战死、会老死、占人口、⭐ 而且**加值吃他四维的投射**。
	 *
	 * 【⚠️ 可以为空 —— 空缺是合法状态】
	 *   ⭐ 城主死了 / 被俘 / 城破时**视为空缺**（用户 2026-09-21 定）。
	 *   ⚠️⚠️ 空缺不只是"没有那份加值"，⭐ 用户定还要**额外惩罚**（⏳ 数值未定）。
	 *
	 * 【⭐ 怎么补上】
	 *   ⚠️ 继承规则**由政体决定** —— ⭐ 而最初的政体「无冠」定的是
	 *      **城里序列最高者接任**（同级取先入城的）。
	 *   ⏳ 更讲究的继承（指定 / 世袭 / 推举）归**市政树**。
	 *
	 * 【⚠️⚠️ 没有反查字段，这是有意的】
	 *   ⭐ 「这个人是不是某城城主」靠**遍历城市**回答，不在 `FPerson` 上存一份 ——
	 *   ⚠️ 两边各存一份迟早不同步（`EntityRegistry.h` 开头那条注释就是这个教训），
	 *   ⭐⭐ 而城市数量很少，遍历的代价可以忽略。
	 */
	FPersonHandle Governor;

	/**
	 * 建这座城的人，**还没当上城主**的时候记在这里（2026-09-26，ER-6-4）。
	 * 律令之前没有政体、也就没有城主；有了政体那一刻，他还活着就由他当城主，
	 * 用过即清空（`XWGovernor::TickSuccession`）。
	 */
	FPersonHandle Founder;

	/** 建城那一回合（扶持新城：新城前 N 回合城主加成翻倍） */
	int32 FoundedTurn = 0;

	/**
	 * 这座城拥有的地块（含中心）。
	 * 一格只能属于一座城 —— 由 FCityRegistry 保证。
	 */
	TArray<int32> OwnedTiles;

	/** 在这座城里工作的人 */
	TArray<FPersonHandle> Citizens;

	/**
	 * ⭐⭐ 排队等着入城的信徒（XY-9，2026-09-21）—— ⭐ **到达顺序即队列顺序**。
	 *
	 * > 用户：「信仰该神的角色，如果视野里出现这个城，就会前往这个城境内，
	 * >   会比直接从亚当那里的角色池里拉人**优先**排进下一个该文明增长的人口……
	 * >   有多个角色信仰这个神的话，**按到这个城的优先排队**」
	 *
	 * ⭐ 用户定：**进了队就从地图上消失**，等入城 —— ⚠️ 所以队里的人不占格，
	 *    城境永远不会被排队的人站满。
	 *
	 * ⚠️⚠️ 入城是**转移**不是出生：⭐ 不造人、不从理性池划容量、不耗出生池。
	 */
	TArray<FPersonHandle> ImmigrantQueue;

	/**
	 * ⭐⭐ 忠诚度（L2-7，M5.4）。0 ~ 100，初始满。
	 *
	 * ⭐ 归零 = 叛离。这是**玩家不动兵就能颠覆一个文明**的唯一数值载体。
	 */
	float Loyalty = 100.0f;

	/**
	 * ⭐ 玩家的城**免疫**忠诚度（L2-7 已定）。
	 *
	 * ⚠️ 用一个开关而不是"把压力算出来再忽略" ——
	 *    后者会在面板上显示一个吓人但毫无意义的数字。
	 */
	bool bImmuneToLoyalty = false;

	/**
	 * 市民 → 他工作的地块。
	 * 不在表里的市民是"闲置"或"专家"（专家要等 M3 有区域）。
	 */
	TMap<FPersonHandle, int32> WorkAssignments;

	// --- 增长 ---------------------------------------------------------

	/** 累积的食物。到阈值就 +1 人口 */
	float FoodStockpile = 0.0f;

	/**
	 * 住房上限。人口接近时增长骤降，超过则停滞。
	 * ⚠️ **派生值** = BaseHousing + 建筑提供的，每回合重算。
	 */
	float Housing = 0.0f;

	/**
	 * 城市中心自带的那一份住房（建城时按地形定死）。
	 *
	 * ⚠️ 单独存一份，是因为 Housing 每回合要重算 ——
	 *    建筑会被拆（维护费还不起时），增量累加迟早对不上账。
	 */
	float BaseHousing = 0.0f;

	/** 文化累积，用于自动扩张边界 */
	float CultureStockpile = 0.0f;

	/**
	 * 已经**由文化取得**的格数，文化扩张的代价基数（M2.6）。
	 *
	 * 文明6 的公式是 10 + 6 × n^1.3，n 就是这个数。
	 * ⚠️ 建城送的初始领土与**买来的格都不算** ——
	 *    算进去的话，一座买过地的城再靠文化扩张会莫名其妙地贵。
	 */
	int32 CultureTilesGained = 0;


	/**
	 * ⭐ 生产队列。**单队列**（L2-6）——
	 * 生产力只投给队首，溢出滚到下一项。
	 */
	TArray<FProductionItem> ProductionQueue;

	/** 撤下的生产项和它们的进度（玩家介入 A-8a，用户定丙）：以后再排同一项接着造，进度从这里拿回去。只有玩家撤下过的才有 */
	TArray<FProductionItem> ShelvedProduction;

	/** 存粮见底、要饿死一个人（玩家介入 B-d）：AI 的城当场挑人；犹格的城留着，等玩家选谁（挡回合的「饿肚子」） */
	bool bStarving = false;

	/** 祈愿的城市加成（玩家介入 D-2b）：种类（0 产出 · 1 增长 · 2 安宁，INDEX_NONE = 没有）、到哪一回合（含）。新的盖掉旧的 */
	int32 PrayerKind = INDEX_NONE;
	int32 PrayerUntil = INDEX_NONE;

	/**
	 * 挂着的区域项目（2026-09-26，ER-6-6）—— 不花生产力、不进生产队列，每个区域同时一个。
	 * 规则见 `World/ProjectTypes.h`。
	 */
	TArray<FActiveProject> Projects;

	// ⭐⭐ 城市国库里的东西归**全局道具表**管：
	//    `XWItems::GetStoredIn(World, City, Out)`。
	//    ⭐ 这样**审计与搬运各只写一次** —— ⚠️ 否则一个人带着安抚物死掉
	//       会让守恒静默地少一笔。

	// ⚠️ 2026-09-26（ER-6-5 3-b）：旧城防的守军名单与城墙血量删除。
	//    新规则（规格 07）：守军从城里的人里按四维选，不另设名单。

	/** 城最近一次出手是哪一回合（ER-6-11d d3-b：每回合一次；出手守军中途换人也不能再打） */
	int32 LastShotTurn = INDEX_NONE;

	/** 城是哪一回合被占下的（d3-d：只有占下的那一回合能选摧毁） */
	int32 CapturedTurn = INDEX_NONE;

	/** 建这座城的文明（玩家介入 A-1：解放 = 还给它） */
	FCivilizationHandle FoundingCivilization;

	/** 最近一次被打下时是从谁手里打下的（解放不能还给被打的那一方） */
	FCivilizationHandle CapturedFrom;

	/** 信仰动荡（ER-6-11e d）：主流变成了哪位神；空 = 没在动荡 */
	FGodHandle UnrestGod;

	/** 信仰动荡从哪一回合开始（满 `Faith.UnrestTurns` 没下令就按迁徙） */
	int32 UnrestTurn = INDEX_NONE;

	int32 GetPopulation() const { return Citizens.Num(); }

	friend FArchive& operator<<(FArchive& Ar, FCity& City)
	{
		Ar << City.Name;
		Ar << City.Civilization;
		Ar << City.bIsCapital;
		Ar << City.bUnclaimed;    // ⭐ 无主之城：人死完（M6.6-R）
		Ar << City.bFaithless;    // ⭐ 无信仰之城：神死了（M6.6-R）
		Ar << City.CenterTile;
		// ⚠️ 2026-09-21（Q-064）新增 —— 存档状态版本随之 +1
		Ar << City.Governor;
		Ar << City.Founder;       // ⚠️ 2026-09-26 ER-6-4 —— SaveStateVersion 21 → 22
		Ar << City.FoundedTurn;
		Ar << City.OwnedTiles;
		Ar << City.Citizens;
		Ar << City.ImmigrantQueue;   // ⚠️ XY-9 —— SaveStateVersion 11 → 12
		Ar << City.Loyalty;
		Ar << City.bImmuneToLoyalty;
		XWArchive::SerializeSorted(Ar, City.WorkAssignments);
		Ar << City.FoodStockpile;
		Ar << City.Housing;
		Ar << City.BaseHousing;
		Ar << City.CultureStockpile;
		Ar << City.CultureTilesGained;
		Ar << City.ProductionQueue;
		Ar << City.Projects;      // ⚠️ 2026-09-26 ER-6-6 —— SaveStateVersion 25 → 26
		Ar << City.LastShotTurn;  // ER-6-11d d3-b —— SaveStateVersion 40 → 41
		Ar << City.CapturedTurn;  // ER-6-11d d3-d —— SaveStateVersion 41 → 42
		Ar << City.UnrestGod;     // ER-6-11e d —— SaveStateVersion 46 → 47
		Ar << City.UnrestTurn;
		Ar << City.FoundingCivilization;   // 玩家介入 A-1 —— SaveStateVersion 69 → 70
		Ar << City.CapturedFrom;
		Ar << City.ShelvedProduction;      // 玩家介入 A-8a —— SaveStateVersion 78 → 79
		Ar << City.bStarving;              // 玩家介入 B-d —— SaveStateVersion 82 → 83
		Ar << City.PrayerKind;             // 玩家介入 D-2b —— 91 → 92
		Ar << City.PrayerUntil;
		return Ar;
	}
};


/** 建城的规则参数 */
struct FCityFoundingParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 CityFounding 段（ER-6-10D D-6），这里只有字段与说明

	/**
	 * ⭐⭐ 建城需要多少人站在同一格 —— **1**（用户 2026-09-20 定：「现在可以单人建城了」）。
	 *
	 * ⏳ 原来是 3，理由是 L5-2 定的「结队时最多 3 个角色共占一格」，
	 *    "一队人马走到目标点建城"恰好用满队伍上限。⚠️ 那条理由不再适用。
	 *
	 * ⚠️⚠️ 改成 1 的直接起因是 **旧 H-75**：亚当改成只投 20 个之后，
	 *    ⭐ 建城要三人同格、而招募半径只有 `WorkRadius = 3` ——
	 *    ⭐⭐ 20 个人散在 2400 格上凑不到一起，**300 回合 0 个文明**。
	 *
	 * ⚠️ 这个数被**两条路**共用：`CityRegistry`（普通建城）与
	 *    `CivilizationBirth`（无主之地诞生新文明）。⭐ 改这里两边一起变，不会分叉。
	 *
	 * ⚠️ 队伍上限 `FCombatParams::TileStackLimit` **不跟着改** ——
	 *    ⭐ 它现在是独立的一条规则（一格最多站 3 个同文明的人），
	 *    不再由建城人数推导。
	 */
	int32 RequiredFounders;

	/** 城市之间的最小间距 */
	int32 MinDistanceBetweenCities;

	/**
	 * ⭐⭐ 建城时初始拥有的环数 —— **1**（用户 2026-09-20：「初始就只给一环」）。
	 *
	 * ⏳ 原来是 2，理由是：文明6 的新城只拥有中心+1 环，但那里新城是 **1 人口**；
	 *    而本作当时是**三人建城**、起步就要喂 3 个人，
	 *    只有 6 块可工作的地时，碰上一圈平原丘陵会直接饿死
	 *    （实测：产出 5 食物、消耗 6）—— 2 环给 18 块候选地才够挑。
	 *
	 * ⭐⭐ 2026-09-20 改成**单人建城**之后，那笔账不成立了：
	 *    ⭐ 新城只有 **1 个市民**，按 `FoodPerCitizen = 2` 只消耗 2；
	 *    一环给中心 + 6 格，结构上已经宽裕。
	 *    ⭐ 于是又回到了文明6 的那个形状（1 人口 / 1 环）。
	 *
	 * ⚠️ 它只影响**新建的城** —— ⭐ 已有城市拥有的地块存在存档里，不会因这个参数变。
	 * ⚠️ 与 `WorkRadius = 3` 不是一回事：拥有 ≠ 可工作，
	 *    ⭐ 城只能工作自己拥有的格子，往外扩是边界增长的事。
	 */
	int32 InitialOwnedRadius;

	/** 工作范围的环数。3 环 = 37 格（含中心） */
	int32 WorkRadius;

	/**
	 * 城市中心自带的住房。
	 *
	 * ⚠️ **必须大于 RequiredFounders**，否则新城一出生就超住房上限、永远长不了。
	 *
	 * 文明6 的城市中心是 2 住房，但那里新城只有 1 人口。
	 * 早先本作是三人建城，数值必须跟着改 —— 直接照搬会得到一座生下来就停滞的城，
	 * 而症状只是"人口不涨"，很难一眼看出是住房卡住的。
	 *
	 * ⏳ 2026-09-20 改成单人建城之后，5 > 1 依然成立，⭐ 这个数不用动。
	 */
	float BaseHousing;

	/** 临淡水（河流/湖泊）的额外住房 —— 早期建城选址的头号考量 */
	float FreshWaterHousingBonus;

	/** 临海的额外住房 */
	float CoastalHousingBonus;

	/**
	 * ⭐⭐ **每座城**的基础储物格（2026-09-22 用户定）。
	 *
	 * ⭐ 总容量 = 这个数 + 建筑给的储物格（`GetCityAppeasementSlots`）——
	 *    ⚠️ 王庭只建在首都，⭐⭐ 所以**首都 100 格、别的城 20 格**。
	 *
	 * ⚠️⚠️ 2026-09-12 曾把「仓库容量」与「宫殿格子」拆成两个数，
	 *    ⭐ 理由是采集队同时卸货会挤爆仓库 —— **采集已删，拆开的理由没了**。
	 */
	int32 BaseCityStorage;
};
