// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 安宁度（🔗 H-98）—— 城市里的人还撑不撑得住
 * ============================================================================
 *
 * 【⭐⭐ 它不叫「宜居度」的原因】
 *
 *   ⭐ 本作是克苏鲁世界：城里的人不是"不高兴"，是**被侵蚀**。
 *   ⚠️⚠️ 但有一个**必须避开的撞车** —— 本作已经有「**理性**」（`ReasonCapacity`），
 *      那是**个人**承载神性的容量。⭐ 所以名字不能用神智 / 理智 / 清醒那一类。
 *
 *       理性     个人的   能接住多少神性
 *       安宁度   城市的   人群的精神状态
 *
 * 【⭐ 数值口径：全部取《风云变幻》】
 *
 *   ⚠️⚠️ 两处与原版不同，别拿错：
 *     ① 太平 / 安宁在风云变幻是「**所有**产出」—— 原版是「非食物产出 + 增长」两件事
 *     ② 疯乱在风云变幻是 −40% —— 原版是 −60%
 *     ③ ⭐ 风云变幻**不送**首城那 1 点（首都除外）
 *
 * 【⭐⭐ 奢侈资源怎么算「拥有」：**走采集，采回城里放着**】
 *
 *   > 用户 2026-09-21：「可以再走采集，**奇珍采集回市中心放着**」
 *
 *   ⭐ 于是它与安抚物**走同一条路**：派一个真人走过去 → 采 → 背回城 → 存进仓库。
 *   ⚠️⚠️ 但它**不是**安抚物：
 *     ⭐ 安抚物是「**凝固的理性**」—— 采一件就从犹格池里扣走那一份，有品级有词条；
 *     ⭐⭐ 奇珍**一点理性都不凝固**，既不影响守恒审计，也不会被池子卡住。
 *
 *   ⚠️ **没有走改良那条**（文明6 是要求资源被改良）—— 两个硬阻碍：
 *     ① 改良表里**没有任何奇珍**（表里是 `Wheat` / `Copper` 那套旧名）
 *     ② ⭐⭐ **AI 已整个删除**（H-53），没有人会去建改良
 *
 *   ⚠️⚠️ **但采集同样要人去做，而 AI 也已经删了** ——
 *      ⭐ 所以在新 AI 上线之前，**实机跑出来安宁度会一直是 0**。
 *      ⭐⭐ 这不是 bug，是 H-53 的下游。
 *
 * 【⭐ 覆盖规则也与文明6 不同】
 *
 *   ⚠️ 文明6：一种独特奢侈资源只覆盖 **4 座城**（那是为了鼓励资源交易）。
 *   ⭐⭐ 本作（用户 2026-09-21 定）：**直接覆盖全文明所有城**。
 *   ⚠️ 同一种资源**有多份也只算一次** —— 这一条与文明6 相同。
 * ============================================================================
 */

/**
 * ⭐ 安宁度的可调参数。
 *
 * ⚠️⚠️ **`bEffectsEnabled` 默认关**（2026-09-21 用户定：「接但留开关」）。
 *
 *   ⭐ 理由：安宁度的来源要靠**采集**，而采集要人去做，
 *      ⚠️ 而 **AI 已整个删除**（H-53）—— ⭐⭐ 所以现在开着它，
 *      **所有城市都会一直吃 −10%~−20% 的惩罚，而且没有任何办法改善**。
 *
 *   ⭐ 关着的时候：安宁度照算、读数照打，⚠️ 但**不影响任何产出与增长** ——
 *      ⭐⭐ 于是同一个种子跑出来的世界与接之前**完全一样**。
 *   ⏳ 等新 AI 会派人采集了，把它打开。
 */
struct FSerenityParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Serenity 段（ER-6-10D D-6），这里只有字段与说明

	/** ⚠️ 默认 **false** —— 见上。⭐ 打开后七档的奖惩才真的生效 */
	bool bEffectsEnabled;

	/**
	 * ⭐ 骚动 / 疯乱档时，每座城每回合有多大概率让一个人失控。
	 * ⚠️ 文明6 那边是"偶尔刷出叛军单位"，⭐ 本作不另造单位 ——
	 *    用户 2026-09-21 定：**叛军就是失控者**。
	 */
	float RogueChancePerTurn;

	/**
	 * 骚动 / 疯乱档的城会不会生出失控者（ER-6-11d d1-g，默认开）。
	 * 与 `bEffectsEnabled` 分开：那个只管产出与增长的奖惩。
	 */
	bool bRogueEnabled;
};


/** ⭐ 安宁度的七档。⚠️ 命名由用户 2026-09-21 定，别改 */
enum class ESerenityLevel : uint8
{
	Peace = 0,   // 太平 —— 盈余 ≥5
	Serene,      // 安宁 —— 盈余 3~4
	Calm,        // 平静 —— 盈余 0~2
	Uneasy,      // 不安 —— 缺 1~2
	Fearful,     // 惶惑 —— 缺 3~4
	Turmoil,     // 骚动 —— 缺 5~6
	Frenzy,      // 疯乱 —— 缺 ≥7

	Num
};

XWCORE_API const TCHAR* GetSerenityLevelName(ESerenityLevel Level);


/**
 * ⭐ 一档的后果。
 *
 * ⚠️⚠️ **两种修正的形态不同，所以分成两个字段**：
 *   ⭐ 太平 / 安宁加的是**所有产出**（含食物）；
 *   ⚠️ 不安以下扣的是**非食物产出**，食物另有增长那一项管。
 *   ⭐⭐ 合成一个字段就一定会把其中一边算错。
 */
struct FSerenityEffect
{
	/** 太平 / 安宁用：所有产出 ×这个数 */
	float AllYieldMultiplier = 1.0f;

	/** 不安以下用：非食物产出 ×这个数 */
	float NonFoodMultiplier = 1.0f;

	/** 人口增长 ×这个数 */
	float GrowthMultiplier = 1.0f;

	/** ⭐⭐ 这一档会不会刷出**失控者**（文明6 的叛军，用户定：就是失控者）*/
	bool bSpawnsRogue = false;
};

XWCORE_API FSerenityEffect GetSerenityEffect(ESerenityLevel Level);


/** ⭐ 一座城这一回合的安宁度账 —— 逐项可见，给面板与调试 */
struct FCitySerenity
{
	/** ⭐ 文明的奢侈资源给的（⚠️ 全文明共享同一份） */
	float FromLuxuries = 0.0f;

	/** 本城建筑给的 */
	float FromBuildings = 0.0f;

	/** ⭐ 别的城投射过来的（`EffectRange` + `RangedSerenity`） */
	float FromRanged = 0.0f;

	/** 构筑神迹给的（洗礼池 · 月狩祠，2026-09-26） */
	float FromWonders = 0.0f;

	/** 万神殿信条给的（安眠 · 暖屋，ER-6-11f b2） */
	float FromCreeds = 0.0f;

	/** ⚠️ 这座城要多少才够：`⌈人口 ÷ 2⌉` */
	float Required = 0.0f;

	/** 领土里的神迹给的（白阶泉，ER-4-5c） */
	float FromLandmarks = 0.0f;

	float GetTotal() const { return FromLuxuries + FromBuildings + FromRanged + FromWonders + FromCreeds + FromLandmarks; }

	/** ⭐ 盈余（负数 = 缺口） */
	float GetSurplus() const { return GetTotal() - Required; }

	/** ⚠️ 要导出：`XW` 模块（控制台读数、面板）跨模块调它 */
	XWCORE_API ESerenityLevel GetLevel() const;
};


namespace XWSerenity
{
	/**
	 * ⭐⭐ 这个文明靠奇珍拿到多少安宁度。
	 *
	 * ⚠️ 按**种类**去重 —— ⭐ 同一种资源有八块也只算一次（文明6 同规则）。
	 * ⚠️ 只看**城市领土内**、**已改良**、看得见的地块（`FCity::OwnedTiles`）。
	 */
	XWCORE_API float GetCivilizationLuxurySerenity(FCivilizationHandle Civ,
		const FXWWorld& World);

	/** ⭐ 算一座城这一回合的安宁度账 */
	XWCORE_API FCitySerenity ComputeCitySerenity(FCityHandle City, const FXWWorld& World);

	/** ⚠️ 这座城要多少安宁度才够：`⌈人口 ÷ 2⌉`（⭐ 风云变幻口径，不送首城那 1 点）*/
	XWCORE_API float GetRequiredSerenity(int32 Population);

	/**
	 * 这座城生一个失控者（ER-6-11d d1-g）：取市民数组里第一个站得起来、没失控、不是化身的人，
	 * 出城（人口 −1）、站到本城领地里随机一格能站的空地（不含市中心），当场动手一次（`XWCombat::RogueAct`）。
	 * 城里只剩一个人、或领地里没有空地，就不生。
	 * @return 失控的人；没生返回空句柄
	 */
	XWCORE_API FPersonHandle SpawnRogue(FXWWorld& World, FCityHandle City);

	/**
	 * 每回合：**骚动 / 疯乱**档的城各按 `RogueChancePerTurn` 掷一次，中了就 `SpawnRogue`（文明6 的「刷出叛军」；
	 * 用户 2026-09-21 定叛军就是失控者）。只看 `bRogueEnabled`，与产出奖惩的 `bEffectsEnabled` 无关。
	 * 随机走世界的模拟流 —— 同种子必得同结果。
	 * @return 这一回合新失控了几个人
	 */
	XWCORE_API int32 TickSerenityRogues(FXWWorld& World);
}
