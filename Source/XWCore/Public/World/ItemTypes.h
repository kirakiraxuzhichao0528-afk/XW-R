// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * ============================================================================
 * ⭐⭐⭐ 全局道具系统 —— 地基（M7.6）
 * ============================================================================
 *
 * 【⚠️⚠️ 为什么要这一层】
 *
 *   ⭐ 在这之前世界上有**两类道具，两种相反的所有权模型**：
 *
 *   | | 安抚物 | 特质 |
 *   | 东西存在哪 | ⭐ **容器里**（人/城的数组） | ⭐ **全局表**，物品自己记容器 |
 *   | 稳定引用   | ⚠️ **没有**（只能按下标，下标会漂） | ⭐ 有 |
 *   | 能无主存在 | ⚠️ **不能** | ⭐ 能 |
 *
 *   ⚠️⚠️ 再来第三类就是**第三套**。
 *
 *   ⭐⭐ 而它已经造成了一个**实测的守恒漏洞**：`KillPerson` 不管身上的
 *      安抚物，⚠️ 探针量到「死之前误差 0 → 死之后误差 50」。
 *      ⭐ 根因不是忘写一行，是**审计硬编码枚举每一个容器** ——
 *         同一份枚举在审计、拆城、算格子、搬运各写了一遍，
 *         ⚠️ 而漏掉任何一处都不报错。
 *
 * 【⭐⭐ 地基只定死四件事，其余都能后加】
 *
 *   ① 定义 / 实例分离      ⭐ 「这是什么」在内容表，「这一件」在世界里
 *   ② 稳定句柄             ⭐ 不用数组下标
 *   ③ 位置统一 + 单一遍历  ⭐⭐ 审计与搬运各只写一次
 *   ④ 效果用**数据**表达   ⚠️ 而不是 C++ 字段
 *
 *   ⚠️ 这四条都很难事后补。⭐ 而堆叠、耐久、交易、图纸、合成都能后加。
 *
 * 【⭐ 检验地基的唯一标准】
 *
 *   ```
 *   想加「遗物」：
 *     1. 内容表加几行 FItemDef（Category = "Relic"）
 *     2. 需要新效果就 EItemEffect 加一个枚举值 + 一处消费代码
 *     3. 完了
 *   ```
 *
 *   ⚠️ 不需要：新结构体、新容器、新审计分支、新存档字段、新搬运函数。
 * ============================================================================
 */


// ---------------------------------------------------------------------------
// ⭐ 位置
// ---------------------------------------------------------------------------

/** ⭐ 一件东西此刻在哪 —— ⚠️ **只能在一个地方** */
enum class EItemPlace : uint8
{
	/** ⚠️ 刚造出来 / 搬运途中 —— ⭐ 也是「无主可抢」 */
	Nowhere = 0,

	/** ⭐ 某人的道具栏 —— ⚠️ 可以被抢、放下、交易 */
	Person,

	/** ⭐ 某座城的国库 */
	City,

	/** ⭐ 掉在地上（⏳ 谁去捡是 M8） */
	Tile,

	/**
	 * ⭐⭐ **长在人身上了** —— ⚠️ 只有 `bContainable` 的东西能到这儿。
	 *
	 * ⭐ 与 `Person` 分开是这一层的关键：「**拿到 ≠ 容纳**」
	 *    （M7.5 用户定）从此写在数据结构里，⚠️ 而不是靠约定。
	 */
	Contained,

	Num
};

XWCORE_API const TCHAR* GetItemPlaceName(EItemPlace Place);


struct FItemLocation
{
	EItemPlace Place = EItemPlace::Nowhere;

	/** ⭐ `Person` 与 `Contained` 用 */
	FPersonHandle Person;

	/** ⭐ `City` 用 */
	FCityHandle City;

	/** ⭐ `Tile` 用 */
	int32 Tile = INDEX_NONE;

	static FItemLocation OnPerson(FPersonHandle Who)
	{
		FItemLocation L; L.Place = EItemPlace::Person; L.Person = Who; return L;
	}
	static FItemLocation ContainedBy(FPersonHandle Who)
	{
		FItemLocation L; L.Place = EItemPlace::Contained; L.Person = Who; return L;
	}
	static FItemLocation InCity(FCityHandle Where)
	{
		FItemLocation L; L.Place = EItemPlace::City; L.City = Where; return L;
	}
	static FItemLocation OnTile(int32 Index)
	{
		FItemLocation L; L.Place = EItemPlace::Tile; L.Tile = Index; return L;
	}

	/** ⭐ 无主 —— ⚠️ 「可抢」问的就是这个 */
	bool IsUnowned() const
	{
		return Place == EItemPlace::Nowhere || Place == EItemPlace::Tile;
	}

	friend bool operator==(const FItemLocation& A, const FItemLocation& B)
	{
		return A.Place == B.Place && A.Person == B.Person
			&& A.City == B.City && A.Tile == B.Tile;
	}

	friend FArchive& operator<<(FArchive& Ar, FItemLocation& L)
	{
		uint8 Raw = (uint8)L.Place;
		Ar << Raw;
		if (Ar.IsLoading()) { L.Place = (EItemPlace)Raw; }

		Ar << L.Person;
		Ar << L.City;
		Ar << L.Tile;
		return Ar;
	}
};


// ---------------------------------------------------------------------------
// ⭐⭐⭐ 效果 —— ⚠️ 这一条是全部可扩展性的来源
// ---------------------------------------------------------------------------

/**
 * ⭐⭐ 一件道具能做什么。
 *
 * ⚠️⚠️ **对比之前**：安抚物的四种效果曾是一个专用结构上的
 *    **四个具名字段** —— ⭐ 加第五种要改结构 + 改所有读它的地方。
 * ⭐⭐ 改成列表之后：**加一个枚举值 + 一处消费代码**，别的都不动。
 *
 * ⚠️ 顺序**只能往后加** —— 存档里存的是数值。
 */
enum class EItemEffect : uint8
{
	/** ⭐ 每回合能吸收多少外泄的神性（⚠️ 超出的照样传播出去） */
	DivinityAbsorption = 0,

	/** ⭐ 给持有者的理性恢复速度加成 */
	ReasonRecovery,

	/**
	 * ⭐⭐ 临时提高持有者的**理性上限**。
	 *
	 * ⚠️ 这一条比看上去重要：恢复条件是「当前理性 >= 体内神性」，
	 *    ⭐ 没有加成时它等价于「必须泄到半载才救得回来」——
	 *    ⭐⭐ 加了上限才能**救回一个还带着神性的人**。
	 */
	ReasonCapacity,

	/**
	 * ⭐⭐ 能撑住多少**城市设施**的神性载量。
	 *
	 * ⚠️ 与上面三条不同：那三条作用于**人**，这一条作用于**城市设施**。
	 *    ⭐ 同一件物品同时是"救人的药"和"神迹路线的准入门槛"。
	 */
	DivinityCapacity,

	// 🔗 以后：CombatAttack / CombatDefense / ClamorReduction /
	//          PathwayAffinity / MovementBonus …… ⚠️ 加一个枚举值就够了

	Num
};

XWCORE_API const TCHAR* GetItemEffectName(EItemEffect Effect);


struct FItemEffect
{
	EItemEffect Type = EItemEffect::DivinityAbsorption;
	float Magnitude = 0.0f;

	/** ⏳ 可选参数 —— ⭐ 比如「只对沉眠途径有效」。目前没人用 */
	FName Param;

	friend FArchive& operator<<(FArchive& Ar, FItemEffect& E)
	{
		uint8 Raw = (uint8)E.Type;
		Ar << Raw;
		if (Ar.IsLoading()) { E.Type = (EItemEffect)Raw; }

		Ar << E.Magnitude;
		Ar << E.Param;
		return Ar;
	}
};


// ---------------------------------------------------------------------------
// ⭐ 定义（内容表）—— ⚠️ 与 FBuildingDef / FPathwayDef 同构
// ---------------------------------------------------------------------------

/**
 * ⭐⭐ 「这是什么东西」—— ⚠️ 全世界共享一份。
 *
 * ⭐ 与 `FBuildingDef` / `FPathwayDef` 完全同构 ——
 *    ⚠️ 项目里已经有两套这种表，⭐ 道具是第三套，**照着做，别发明新形状**。
 */
struct FItemDef
{
	FName Id;
	FString DisplayName;

	/**
	 * ⭐⭐ **类别是 `FName`，不是枚举** —— ⚠️ 这是"能加新种类"的第一层。
	 *
	 * ⭐ 加一类道具**不需要碰任何 enum**：内容表加一行就够了。
	 */
	FName Category;

	/** ⭐ 标签 —— ⚠️ 查询靠它，不靠 `if (Kind == ...)` */
	TSet<FName> Tags;

	// --- ⭐ 能力位：这件东西能待在哪、能被怎么对待 ---

	/** 能进人的道具栏 */
	bool bCarryable = true;

	/** 能进城的国库 */
	bool bStorable = true;

	/** 能掉在地上 */
	bool bDroppable = true;

	/** ⭐⭐ 能被**容纳**（⚠️ 只有特质是 true） */
	bool bContainable = false;

	/** ⚠️ 全世界只能有一件 */
	bool bUnique = false;

	/** ⭐ 占几个格子（⚠️ 宫殿的安抚物格子用它；⭐ 特质为 0，不占） */
	int32 SlotCost = 1;

	/** ⏳ def 级的固定效果 —— ⭐ 实例还可以叠自己的 */
	TArray<FItemEffect> Effects;

	bool HasTag(FName Tag) const { return Tags.Contains(Tag); }
};


// ---------------------------------------------------------------------------
// ⭐ 实例 —— ⚠️ **薄**，而且**没有类别分支**
// ---------------------------------------------------------------------------

/**
 * ⭐⭐ 世界上真实存在的**这一件**。
 *
 * ⚠️⚠️ **这里没有 `FAppeasementItem`，也没有 `FDivineTrait`** ——
 *    ⭐ 那两个结构整个消失了，字段要么进 def、要么进这里、要么变成效果。
 *    ⚠️ `FAppeasementItem` 的最后残骸 2026-09-12 才清掉 —— ⭐ 它在被取代之后
 *       又以"零构造点的空壳"形态留了很久，连存档序列化一起。
 */
struct FItemInstance
{
	/** ⭐ 指向内容表 */
	FName DefId;

	/** ⭐⭐ 它此刻在哪 —— ⚠️ 只有一个位置 */
	FItemLocation Where;

	/**
	 * ⭐⭐ 它凝固了多少理性 —— ⚠️ **守恒审计只看这一栏**。
	 *
	 * ⭐ 提到通用层，于是审计**不必知道这是哪一类道具** ——
	 *    ⚠️⚠️ 而那正是「加第三类道具会漏账」这个病的根治法。
	 */
	float StoredReason = 0.0f;

	/** ⭐ 这一件**自己**的效果（⚠️ 随机词条产生的）—— 与 def 的相加 */
	TArray<FItemEffect> Effects;

	/** ⏳ 品级（⚠️ 目前只有安抚物在用，⭐ 但"品级"本来就是通用概念） */
	uint8 Tier = 0;

	/** ⏳ 词条 —— ⭐ 用 `FName` 而不是枚举，⚠️ 加词条不必动代码 */
	TArray<FName> Affixes;

	/**
	 * ⭐ 出处 —— ⚠️ 目前只有特质需要（它记得自己出自哪位神）。
	 *
	 * ⏳ 这是**唯一**的实体引用槽。🔗 将来要引用别的实体再加一个 ——
	 *    ⚠️ 别提前做成通用引用袋，⭐ 那只会换来一堆没人用的间接层。
	 */
	FGodHandle SourceGod;

	/** ⚠️ 容纳者跨谱系太远而**半疯**（⭐ 特质专用状态，L4-3） */
	bool bBearerMaddened = false;

	/**
	 * ⭐ 「传说·梦脂（承接·厚重）」这种全名。
	 *
	 * ⚠️ 不需要世界 —— ⭐ 品级与词条都在实例上；
	 *    ⏳ def 的显示名要另查（`XWItems::Describe` 那个带世界的版本）。
	 */
	XWCORE_API FString Describe() const;

	/** ⭐ 它有没有任何效果 */
	bool HasAnyEffect() const { return Effects.Num() > 0; }

	friend FArchive& operator<<(FArchive& Ar, FItemInstance& It)
	{
		Ar << It.DefId;
		Ar << It.Where;
		Ar << It.StoredReason;
		Ar << It.Effects;
		Ar << It.Tier;
		Ar << It.Affixes;
		Ar << It.SourceGod;
		Ar << It.bBearerMaddened;
		return Ar;
	}
};
