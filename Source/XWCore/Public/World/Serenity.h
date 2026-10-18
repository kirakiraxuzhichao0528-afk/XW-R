// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWRandom.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 安宁度（🔗 旧 H-98）—— 城市里的人还撑不撑得住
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
 *     ② ⭐⭐ **AI 已整个删除**（旧 H-53），没有人会去建改良
 *
 *   ⚠️⚠️ **但采集同样要人去做，而 AI 也已经删了** ——
 *      ⭐ 所以在新 AI 上线之前，**实机跑出来安宁度会一直是 0**。
 *      ⭐⭐ 这不是 bug，是 旧 H-53 的下游。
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
 * `bEffectsEnabled` 在 `Params.csv` 里打开（玩家介入 B-a，全部文明）；
 * 关着时安宁度照算、读数照打，但不影响任何产出与增长。
 */
struct FSerenityParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Serenity 段（ER-6-10D D-6），这里只有字段与说明

	/** 打开后七档的奖惩才真的生效 —— 见上 */
	bool bEffectsEnabled;


	/**
	 * 骚动 / 疯乱档的城会不会生出失控者（ER-6-11d d1-g，默认开）。
	 * 与 `bEffectsEnabled` 分开：那个只管产出与增长的奖惩。
	 */
	bool bRogueEnabled;

	// --- 民心（重做落地 1e-1，2026-10-18 用户定）：每个市民的心气 0~100，城的民心是平均 ---
	float MoraleBase = 50.0f;
	/** 对本国认同的权重与支点：+ 权重 ×（认同 − 支点） */
	float MoraleIdentity = 0.3f;
	float MoraleIdentityPivot = 50.0f;
	/** 对王、对本城城主忠诚的权重与支点 */
	float MoraleLoyaltyKing = 0.2f;
	float MoraleLoyaltyGovernor = 0.2f;
	float MoraleLoyaltyPivot = 30.0f;
	/** 心境：+ 喜悦 × 这个，− 悲痛 / 愤怒 / 恐惧 / 绝望 × 各自的 */
	float MoraleJoy = 0.5f;
	float MoraleGrief = 0.3f;
	float MoraleAnger = 0.3f;
	float MoraleTerror = 0.3f;
	float MoraleDespair = 0.5f;
	/** 设施来源改成每年给市民的喜悦（用户定乙）：每人 + 这个数 × 份额，份额 = 来源合计 ÷ ⌈人口 ÷ 2⌉ */
	float JoyPerAmenityShare = 10.0f;
};


/**
 * ⭐ 民心的七档（原安宁度）。⚠️ 命名由用户 2026-09-21 定，别改。
 * 1e-1 起按城的民心（0~100）分档，分界线与每档的效果在 `MoraleTiers.csv`（下面注释里的盈余是旧口径）
 */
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
XWCORE_API const TCHAR* GetSerenityLevelId(ESerenityLevel Level);   // 英文 Id（日志、长跑读数用，日语版 T-5d）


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

	/** 每回合冒出失控者的几率（0 = 不出；用户定：叛军就是失控者；1e-1 起按档分开） */
	float RogueChance = 0.0f;

	/** 城里的人对本国认同每年额外加减多少（1e-1：人心涣散时认同慢慢下降，接 1e-2 的倒戈） */
	float IdentityPerYear = 0.0f;

	/** 心防系数（按个人心气分档）：外神低语转信需要的回合、被传教时的守信都乘它；低于 1 更容易被侵蚀、被改信 */
	float Resist = 1.0f;
};

XWCORE_API FSerenityEffect GetSerenityEffect(ESerenityLevel Level);


/** 城的民心（重做落地 1e-1）：市民心气的平均与分档 */
struct FCityMorale
{
	float Value = 50.0f;
	int32 Citizens = 0;
	/** 平均里立场（认同、忠诚）与心境各占多少（相对基础的偏移） */
	float FromStances = 0.0f;
	float FromMoods = 0.0f;
	ESerenityLevel Level = ESerenityLevel::Calm;
};

/** ⭐ 一座城的设施来源账（原安宁度；1e-1 起不再直接定档，每年按份额给市民喜悦）—— 逐项可见，给面板与调试 */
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

	/** 祈愿「安宁」（玩家介入 D-2b） */
	float FromRituals = 0.0f;

	float GetTotal() const { return FromLuxuries + FromBuildings + FromRanged + FromWonders + FromCreeds + FromLandmarks + FromRituals; }

	/** 份额：来源合计 ÷ 需要的量（1 = 刚好够；1e-1 起只用来算每年给市民的喜悦） */
	float GetShare() const { return Required > 0.0f ? GetTotal() / Required : 0.0f; }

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
	 * 这座城生一个失控者（ER-6-11d d1-g）：Who 给了就是他，否则取站得起来、没失控、不是化身的人里心气最低的（重做落地 1h），
	 * 出城（人口 −1）、站到本城领地里随机一格能站的空地（不含市中心），当场动手一次（`XWCombat::RogueAct`）。
	 * 城里只剩一个人、或领地里没有空地，就不生。
	 * @return 失控的人；没生返回空句柄
	 */
	XWCORE_API FPersonHandle SpawnRogue(FXWWorld& World, FCityHandle City, FPersonHandle Who = FPersonHandle(), EXWRandom Stream = EXWRandom::Serenity);

	/**
	 * 每回合：民心档有失控几率（`MoraleTiers.csv` 的 RogueChance）的城各掷一次，中了就 `SpawnRogue`（文明6 的「刷出叛军」；
	 * 用户 2026-09-21 定叛军就是失控者）。只看 `bRogueEnabled`，与产出奖惩的 `bEffectsEnabled` 无关。
	 * 随机走世界的模拟流 —— 同种子必得同结果。
	 * @return 这一回合新失控了几个人
	 */
	XWCORE_API int32 TickSerenityRogues(FXWWorld& World);

	/** 民心的一档：分界线（城的民心 ≥ 这个就是这一档）与效果，`MoraleTiers.csv` */
	XWCORE_API ESerenityLevel GetMoraleLevel(float Morale);

	/**
	 * 一个市民的心气（0~100）：基础 + 对本国的认同 + 对王、本城城主的忠诚 + 心境（关系网络里的数，立场与人际写）；
	 * 认同、忠诚还没有时按支点算（不加不减）。
	 * OutStances / OutMoods：立场、心境两部分各贡献多少（给读数）
	 */
	XWCORE_API float GetCitizenMorale(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ, FPersonHandle King, FPersonHandle Governor,
		float* OutStances = nullptr, float* OutMoods = nullptr);

	/** 城的民心：城里活着的市民心气的平均；没人算平静 */
	XWCORE_API FCityMorale ComputeCityMorale(FCityHandle City, const FXWWorld& World);

	/**
	 * 每年（年头由 `FXWWorld` 判断，见关系网络卡「模块分工」）：设施来源改成给市民的喜悦（用户定乙）；
	 * 城里的人对本国认同按民心档额外加减（`MoraleTiers.csv` 的 IdentityPerYear）
	 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 一个人自己的心气（在城里按本城城主算，不在城里只看本国与王）；没有文明的人按基础值 */
	XWCORE_API float GetPersonMorale(const FXWWorld& World, FPersonHandle Person);

	/** 心防系数：按个人心气分档取 `MoraleTiers.csv` 的 Resist（外神低语、传教守信用） */
	XWCORE_API float GetResist(const FXWWorld& World, FPersonHandle Person);
}
