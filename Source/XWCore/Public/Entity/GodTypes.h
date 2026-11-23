// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/AttributeTypes.h"

// 术式的效果指令表
#include "Entity/SkillOps.h"

// 特色区域要说清楚它替换哪个标准区域
#include "Entity/DistrictTypes.h"


/**
 * ============================================================================
 * 神
 * ============================================================================
 *
 * 【神是一等实体，不是文明的一个字段】
 *
 *     神      = 持久实体，独立于文明存在
 *     文明    = 可生可灭的容器
 *     绑定    = 任一时刻 1:1，但神可以「无主」一段时间
 *
 *   这条不落地的话，「文明灭亡 → 神无主 → 新文明重新信奉它」
 *      整条循环都不成立 ——
 *      而那条循环正是"300 回合后期始终有新变量入场"的唯一来源。
 *
 * 【有理智、没有理智】（世界构造第四节）
 *
 *   所有神一样：理性到理智线（`Reason.SanityLine`，现在 10 万）就有理智，否则没有（`FGod::IsLucid`）。
 *   神怎么说话、怎么表现，不在代码里分档，交给大模型（之后设计）。
 *
 * 【三柱神各占一个系统位置，不是某个文明的神】
 *
 *   阿撒托斯不在三柱神里：世界观文档 §2 写得很清楚，三柱神是阿撒托斯梦境的最初诞生的 ——
 *      祂不可能是自己梦里的产物。
 *
 *     犹格索托斯     玩家自己，万能兼容
 *     莎布·尼古拉斯  万物之母 —— 外神都是她生的（世界观 §3），
 *                    于是「三柱神比外神高一档」是设定必然，
 *                       不是为了配数值定出来的。⏳ 本体未落地（Q-033）
 *     奈亚拉托提普   潜伏的伪装者，社交推理。⏳ 未落地（Q-033）
 *
 * 阿撒托斯另占一个位置，而且不是「一位神」：
 *      祂醒来就是结局（四位外神同时在地上，`Reason.WakeCount`）；
 *      以及神性的来源 —— 「神性整个不守恒」的全部理由
 *         就是它来自阿撒托斯，而世界就是阿撒托斯本身。
 * ============================================================================
 */

/**
 * 神的状态。实体不重建，只是状态在演进。
 * 旧日 / 古神只看理性到没到理智线（`IsLucid`）；古神不跌回旧日。
 */
enum class EGodState : uint8
{
	/** 外神 / 旧日：理性没到理智线 */
	Outer = 0,

	/** 古神：理性到了理智线。第一次成为古神时分化特质 */
	Elder,

	/** 已陨落。神性释放，不灭 */
	Fallen,

	Num
};



/**
 * 神在哪儿。
 *
 * 别给 `EGodState` 加一档「星辰」——
 *
 * ```
 * EGodState     它清醒到什么程度   （旧日 / 古神 / 已陨落）
 * EGodPresence  它在哪儿           （场外 / 天上 / 地上）
 * ```
 *
 *   一位刚到的旧日、和一位已经清醒的古神，说的是两件事。
 *   合成一个枚举，两件事会互相污染 —— 而且不会报错，
 *      只是"降临"和"清醒"从此再也分不开了。
 *
 * 在场三档：场外 `Beyond`（外层之外，外层外的外神排队等着来）· 天上 `Star`（两层屏障之间，旧日都在这里）·
 * 地上 `Earth`（内层撤去后没被古神缠住的旧日降临、外神落地；同时四位在地上阿撒托斯苏醒）。
 */
enum class EGodPresence : uint8
{
	/** 场外 —— 外层之外，按星空谱离原点由近到远排队等着来。不能被信奉 */
	Beyond = 0,

	/**
	 * 以星辰的方式寄居在天空。
	 *
	 * 它已经到了，但内层屏障撤去之前落不了地。
	 */
	Star,

	/** 在地上：内层屏障撤了以后，外神从天上落地；同时到四位阿撒托斯苏醒 */
	Earth,

	Num
};



/**
 * 某条途径分化出的特质叫什么。
 *
 * 表里没有的途径会返回一个看得出没配名字的串 ——
 *    别静悄悄地给个漂亮的默认名，那样新加的神会一直没人发现漏配了。
 */
XWCORE_API FString GetTraitNameFor(FName Pathway, int32 Index);



/** 一位神 */
struct FGod
{
	FString Name;

	/** 神 : 途径 = 1 : 1 */
	FName Pathway;

	EGodState State = EGodState::Outer;

	/**
	 * 以它为主信仰的那个文明。一个文明只信一位神。
	 *
	 * 【排他的是主信仰】
	 *
	 *   以某位神为主信仰先建立了文明，
	 *   其他人只能以别的神为主信仰建立城市和文明。
	 *
	 * ```
	 * PrimaryBeliever      至多一个   —— 谁用它建了文明，这个位置就占住了
	 * ```
	 *
	 * 【为什么排他这一条必须留着】
	 *
	 *   `IsUnclaimed()` 只看这一个字段，而它身上挂着一条设计：
	 *   「场上有多少无主之神」就是「新文明的供给量」。
	 *
	 *   ⚠️ 要是把主信仰也放开成 N:N，七位神、每个文明信 2~3 个 →
	 *      全世界只会剩下两三个文明，而且不报任何错，
	 *      症状只是"这局文明特别少"。
	 *
	 * 可以为空 —— 那就是「无主」，等着被新诞生的文明重新信奉。
	 */
	FCivilizationHandle PrimaryBeliever;



	/** 它持有多少神性。神性守恒要把它算进去 */
	float Divinity = 0.0f;

	/** 出生时定的神性上限：开局的神性；吸收理性后上限 = 它 + 理性 × `GodReasonToCap`（`XWDivinityFlow::GetGodCap`） */
	float BaseCap = 0.0f;

	/**
	 * 它自己的理性 —— 这是被驯化的程度，不是生命值：归零不会陨落
	 *
	 * 犹格这一栏是理性池余额的一份镜像 ——
	 *    犹格的理性要远超神性，否则他很容易就疯了，
	 *       而他的理性就是池子本身，不另开一本账。
	 *    每回合由 `SyncPlayerGodReason()` 同步；
	 *       `FReasonPool::Audit` 本来就跳过犹格，所以镜像不会双重记账。
	 */
	float Reason = 0.0f;

	/**
	 * 它的四维。
	 *
	 * 神没有四维的话 `ComputeAttackDamage` 第一行就
	 *    `if (Attack <= 0) return 0`：神是个零伤害的靶子。
	 *
	 * 值由 `XWPantheonContent::GetGodAttributes()` 按途径份额算出来，
	 *    不在内容表里逐个写死 —— 改份额时它自己跟着走。
	 *
	 * ⚠️ `Growth` 全部置 1.0：成长是出生滚出来的东西，神没有出生。
	 *    不置 1 的话 `AddBonus` 会乘 0，将来给神加值会静默失效。
	 */
	FAttributes Attributes;

	/** 它在三维星空谱上的坐标 */
	FVector PantheonPosition = FVector::ZeroVector;

	/** 玩家自己那位 —— 犹格。万能兼容不受神谱距离限制 */
	bool bIsPlayerGod = false;


	// --- 降临 ----------------------------------------------------------------

	/**
	 * 它在哪儿 —— 与 `State` 正交，别合并（见 `EGodPresence`）。
	 *
	 * 谁在场外由 `CreatePantheon` 决定，不是内容表 ——
	 *    真开局里所有神都从宇宙来，只有犹格在场；
	 *       而测试用的直开局会把前 N 位拉到场上绑给文明。
	 */
	EGodPresence Presence = EGodPresence::Star;

	/** 外层外的外神：`OuterGodsBeyond.csv` 的 Id（旧日、犹格是空的） */
	FName OuterId;
	/** 第几批（6 位轮完、莎布还在就从头再来一批，强度上浮） */
	int32 OuterRound = 0;
	/** 在地上（`Earth`）时落在哪一格 */
	int32 EarthTile = INDEX_NONE;
	/** 古神：内层撤时缠住的那位旧日，一直缠到结局（世界构造第五节） */
	FGodHandle Binding;

	/**
	 * 它陨落时的神性已经释放过了。
	 *
	 * ⚠️ 释放只能发生一次 —— 没有这道闸，每回合扫到这位死神
	 *    就会再释放一遍，每回合凭空造神性，而且不报错。
	 */
	bool bDivinityReleased = false;

	/**
	 * 它在星图上离原点（犹格）多远 —— 这就是"还有多久到"。
	 *
	 * 别再造第二套距离：
	 *    "逼近"落地成坐标朝原点移动，而不是一个新的进度字段。
	 *       另开一个 `ApproachProgress` 的话，它与星图距离迟早会对不上，
	 *          而对不上的症状是"星图上明明很远，它却到了"。
	 */
	float GetPantheonDistance() const { return PantheonPosition.Size(); }

	/**
	 * 「无主」= 没有信徒文明，等着被人信奉。
	 *
	 *   犹格的理性就是那个池子，审计时是跳过它的。任何一笔进了犹格自己账上的理性，
	 *      都会从池子里扣走、又被计进一栏不算数的账 ——
	 *      理性守恒当场就破（犹格被 AI 绑上时怎么看账，见函数体）。
	 */
	bool IsUnclaimed() const
	{
		// 场外的神不算无主 ——
		//    「无主」的意思是等着被信奉，而它还没到，
		//       谁也信不了它。
		//    不挡的话，场外的外神会一上来就被算成"新文明的供给"，
		//       于是「放一个外神进来」这件事不放也照样发生。
		//
		// 犹格不特例排除：犹格开局就被玩家信奉、锁定了犹格文明，
		//    排他性来自玩家已经占住了那个位置
		//      （`PrimaryBeliever` 已经有值），而不是“犹格天生不可被信奉”。
		//      于是保护是结构性的，不靠一个特例分支。
		//
		// 犹格可以被 AI 绑上（用 AI 测试以后给玩家的文明）：
		//      `XW.Sim.Run` 里有守恒审计读数，
		//      犹格被 AI 绑上之后账到底对不对，能看到数。
		//   ⚠️ `XW.Core.ReasonConservation` 走直开局、不绑犹格，
		//      所以它绿并不能证明这件事安全。
		//
		// 只看 `PrimaryBeliever`。
		return Presence != EGodPresence::Beyond
			&& !PrimaryBeliever.IsSet()
			&& State != EGodState::Fallen;
	}
	bool IsAlive() const { return State != EGodState::Fallen; }
	/** 外层外的外神（`OuterGodsBeyond.csv` 一行）：没有途径、信徒，不参与理性池 */
	bool IsBeyondOuter() const { return !OuterId.IsNone(); }

	/** 有没有理智：理性到了理智线（`Reason.SanityLine`，所有神一样，世界构造第四节） */
	bool IsLucid(float SanityLine) const { return Reason >= SanityLine; }

	friend FArchive& operator<<(FArchive& Ar, FGod& God)
	{
		Ar << God.Name;
		Ar << God.Pathway;

		uint8 StateRaw = static_cast<uint8>(God.State);
		Ar << StateRaw;
		if (Ar.IsLoading()) { God.State = static_cast<EGodState>(StateRaw); }

		Ar << God.PrimaryBeliever;
		Ar << God.Divinity;
		Ar << God.Reason;

		Ar << God.Attributes;

		Ar << God.PantheonPosition;
		Ar << God.bIsPlayerGod;

		// 降临
		uint8 PresenceRaw = static_cast<uint8>(God.Presence);
		Ar << PresenceRaw;
		if (Ar.IsLoading()) { God.Presence = static_cast<EGodPresence>(PresenceRaw); }

		Ar << God.bDivinityReleased;   // 神性释放过了
		Ar << God.BaseCap;             // 出生上限
		Ar << God.OuterId;             // 外层外的外神
		Ar << God.OuterRound;
		Ar << God.EarthTile;
		Ar << God.Binding;

		return Ar;
	}
};


// 术式的定义不在这里：自带术式 `FSignatureSkillDef`（`World/SignatureSkills.h`）、中立池 `FNeutralSkillDef`（`World/NeutralSkillPool.h`）；
//   `ESkillType` / `ETargetGroup` 在 `Entity/SkillOps.h`，`EScalingAttribute` 在 `Entity/AttributeTypes.h`（战斗层不必 include `GodTypes.h`）。



// ---------------------------------------------------------------------------
// 四维加值（途径模板 §1.5）
// ---------------------------------------------------------------------------
/**
 * 主属性个数 → 总乘数。
 *
 * 为什么是一张离散表而不是幂函数：
 *    幂缩放的性质是「摊得越开总数越高」—— 四维平均会反超双修，
 *       而要的次序是 专精 1.00 < 全面 1.10 < 双修 1.15。
 *    这张表简单到近乎粗糙，但它是唯一能精确命中那三个数、
 *       且次序正确的写法。
 *
 * `PrimaryCount` 是途径声明的，不从份额反推 ——
 *    反推会让「.34/.33/.33」这种份额算成几个主属性变成一个阈值问题。
 */
inline constexpr float GetAttributeShareMultiplier(int32 PrimaryCount)
{
	if (PrimaryCount <= 1) { return 1.00f; }   // 专精
	if (PrimaryCount == 2) { return 1.15f; }   // 双修补贴最厚
	return 1.10f;                              // 全面
}

// ---------------------------------------------------------------------------
// 神的四维
// ---------------------------------------------------------------------------
/**
 * 八位外神同预算、不同分配 —— 这是「外神就是差不多」的落地形态：
 *   神和神之间的差距不该比人和狗之间的差距还大，外神是差不多的区间，
 *   三柱神比他们高但是也差不多。
 *
 *   于是强弱只放在神性上（6000 / 6300 / 6600，极差 1.10），
 *      四维只回答「它擅长什么」 —— 预算一样，份额各不相同。
 *
 * 【底盘这一项必须有】
 *
 *   不加底盘的话克苏鲁力量 = 80 × 0.10 = 8，比凡人中位 12 还低 ——
 *      「神在自己不擅长的方向上弱于凡人」读起来不对。
 *   凡人那头的底盘是出生滚出来的（中位 12），神没有出生，所以给定值。
 *
 * ⏳ 所有系统落地后再做平衡 ——
 *    这四个数是有依据的占位，不是最终平衡值。
 */
struct FGodAttributeTier
{
	/** 全属性底盘 —— 对应凡人出生滚出来的那一份 */
	float Base = 0.0f;

	/** 按途径份额分配的预算 —— 对应凡人那头晋升时加的四维（人现在由吃的安抚物给） */
	float Budget = 0.0f;
};

/** 外神档 —— 八位全部用这一档 */
inline constexpr FGodAttributeTier GetOuterGodAttributeTier()
{
	return FGodAttributeTier{ 20.0f, 80.0f };
}

/**
 * 三柱神档 —— 犹格 / 莎布 / 奈亚。
 *
 * 比外神高一档（合计 246 vs 外神均值 166，1.48 倍），
 *    与神性那头的 9000/6300 = 1.43 同步 —— 两条线不各走各的。
 */
inline constexpr FGodAttributeTier GetPillarGodAttributeTier()
{
	return FGodAttributeTier{ 30.0f, 110.0f };
}


/**
 * 一条途径（数据表 `Pathways.csv`）。
 * 术式在 `SignatureSkills.csv`，天使异化在 `Mutations.csv`
 */
/** 地形特色「走不了的地形放开到哪」（`Pathways.csv` 的 `WalkScope`） */
enum class EHomeWalkScope : uint8
{
	None = 0,
	/** 只限本国领土里的那几格（哈斯塔的山） */
	OwnTerritory,
	/** 本国没点亮「近海航行」（能力 `CoastalWading`）时只限本国领土，点亮以后哪里都行（克苏鲁的海岸与深海） */
	OwnUntilWading,

	Num
};

XWCORE_API const TCHAR* GetHomeWalkScopeId(EHomeWalkScope Scope);

struct FPathwayDef
{
	FName Id;

	/** 途径名、神名：文字表 `God.<Id 去掉 Path.>.Name / God`，切语言时重填 */
	FString DisplayName;
	FString GodName;

	// --- 四维加值（途径模板 §1.5）------------------------------------

	/** 原始份额，和为 1。实得权重见 `GetAttributeWeight()` */
	float AttributeShares[static_cast<int32>(EAttribute::Num)] = {};

	/** 主属性个数 —— 途径自己声明，不从份额反推 */
	int32 PrimaryAttributeCount = 1;

	/** 不生成神（`Pathways.csv` 的 `NoGod`）：途径照样能查（术式、打法、序列），但开局不造这位神、不出特质 */
	bool bNoGod = false;

	/** 王位怎么接（`Pathways.csv` 的 `Succession`：Hereditary · Abdication · Election · Divine · Protagonist） */
	FName Succession;

	/** 始祖偏爱的地形（`Pathways.csv` 的 `FounderTerrain`，地形或地貌的英文 Id；世界构造第十四节第 3 条） */
	TArray<FName> FounderTerrain;

	// --- 地形特色（世界构造第十四节「神的差异第二轮」；规则在 `World/HomeTerrain`）---

	/** 偏爱的地形：格的地形、地貌、起伏任一对上就算（`HomeTerrains` / `HomeFeatures` / `HomeElevations`）。对上的格走路按平地、工作多一份 `HomeYield`、`HomeDisaster` 伤害减半 */
	TArray<ETerrainType> HomeTerrains;
	TArray<EFeatureType> HomeFeatures;
	TArray<EElevationType> HomeElevations;
	/** 照常谁都走不了、对这位神的人放开的地形与起伏（`WalkOn`：克苏鲁的海岸与深海、哈斯塔的山） */
	TArray<ETerrainType> WalkTerrains;
	TArray<EElevationType> WalkElevations;
	/** 放开到哪（`WalkScope`） */
	EHomeWalkScope WalkScope = EHomeWalkScope::None;
	/** 在偏爱的地形工作时多一份的产出（`YieldBonus`）；`Num` = 不给 */
	EYieldType HomeYield = EYieldType::Num;
	/** 偏爱的地形上伤害减半的灾害（`DisasterHalf`，灾害的英文 Id）；空 = 不减 */
	FName HomeDisaster;

	/** 这一格是不是这位神偏爱的地形 */
	bool IsHomeTile(const FTile& Tile) const
	{
		return HomeTerrains.Contains(Tile.Terrain) || (Tile.Feature != EFeatureType::None && HomeFeatures.Contains(Tile.Feature)) || HomeElevations.Contains(Tile.Elevation);
	}



	/** 这一项四维加值的实得权重 =原始份额 × 主属性个数乘数 */
	float GetAttributeWeight(EAttribute Attribute) const
	{
		return AttributeShares[static_cast<int32>(Attribute)]
			* GetAttributeShareMultiplier(PrimaryAttributeCount);
	}
};



/**
 * 神谱上一条设计好的关系。
 *
 * 这些是固定的，不随局变 —— 而绝对坐标每局随机。
 *    位置全固定的话，每一局外神到达的顺序都一样，
 *       那张星图就退化成了一张背景图。
 */
struct FPantheonRelation
{
	/** 两条途径的 Id（`Path.X`）—— 不用神名：神名随语言变 */
	FString A;
	FString B;

	/** true = 天然接近，false = 刻意拉远 */
	bool bNear = true;

	/** 为什么 —— 写下来免得以后没人知道这条关系是哪来的 */
	FString Reason;
};


namespace XWPantheonContent
{
	/** 途径表（`Pathways.csv`），一条途径一行（标 `NoGod` 的不生成神） */
	XWCORE_API const TArray<FPathwayDef>& GetPathways();

	XWCORE_API const FPathwayDef* FindPathway(FName Id);

	/**
	 * 这位神的神话古文明名：神话古文明表，原本就和外神对应（比如克苏鲁和拉莱耶）。
	 *
	 * 首都与文明同名（拉莱耶文明的首都就叫拉莱耶）。
	 *
	 * 犹格索托斯那一行「亚狄斯」是暂用 —— 原典里犹格没有固定居所。
	 *
	 * 表外的途径返回空串 —— 调用方据此退回占位名并出声，
	 *    别在这里给个漂亮的默认名：那样新加的神会一直没人发现漏配了。
	 */
	XWCORE_API FString GetAncientCivilizationName(FName PathwayId);

	/** 设计好的相邻 / 拉远关系（`PantheonRelations.csv`，固定，不随局变） */
	XWCORE_API const TArray<FPantheonRelation>& GetRelations();

	// --- 神的属性 ----------------------------

	/**
	 * 这位神开局持有多少神性 —— 按途径查。
	 *
	 * 三档：弱 6000 / 中 6300 / 强 6600，三柱神 9000。
	 *    极差只有 1.10 —— 外神是差不多的区间。
	 *
	 * 表外的途径返回外神中档 —— 将来加神时至少不会是 0
	 *    （神性为 0 的神打不了仗）。
	 */
	XWCORE_API float GetGodDivinity(FName Pathway);

	/**
	 * 这位神的四维 —— 由途径份额算出来，不是查表查出来的。
	 *
	 * 内容表（`Pathways.csv`）里只填份额，
	 *    逐个写死 36 个数字的话，改份额时迟早有人忘了同步。
	 *
	 * @param Pathway  它走哪条途径 —— 份额从这里取
	 * @param Tier     外神档还是三柱神档
	 */
	XWCORE_API FAttributes GetGodAttributes(FName Pathway, const FGodAttributeTier& Tier);
}
