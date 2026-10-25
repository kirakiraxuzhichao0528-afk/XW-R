// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/EntityHandles.h"
#include "Entity/AttributeTypes.h"
#include "Entity/ExperienceTypes.h"
#include "Entity/SequenceTable.h"
#include "World/AppeasementTypes.h"
#include "World/ThresholdAccumulator.h"

/**
 * ============================================================================
 * 「人」的类型定义
 * ============================================================================
 *
 * 【统一实体】（设计文档架构原则 6）
 *   本作里没有抽象的人口数字，也没有消耗品单位。**只有一种实体——「人」。**
 *
 *       在城里    → 工作地块 / 进区域当专家     （文明6 的"市民"）
 *       在地图上  → 移动、战斗、建造、传教       （文明6 的"单位"）
 *
 *   招募单位 = 把一个市民派出去（城市人口 -1）
 *   单位阵亡 = 这个人死了
 *   单位返城 = 他回来继续工作
 *
 *   所以「市民」和「单位」共享同一个结构体，只是 State 不同。
 * ============================================================================
 */

// ⚠️ 句柄的 typedef 都在 Entity/EntityHandles.h —— 见那里对头文件循环的说明。


// ---------------------------------------------------------------------------
// 序列（设计文档 L5-1）
// ---------------------------------------------------------------------------
// ⭐ 序列枚举、名额、神性阶梯在 `Entity/SequenceTable.h`（本文件已 include）。


// ---------------------------------------------------------------------------
// 性格（重做落地 0a，2026-10-17：荣格八维取代原来的四根占位轴）
// ---------------------------------------------------------------------------
/** 荣格八个认知功能。数据表、存档、剧情条件里写英文 Id（Ni …），显示名在文字表 Enum.ECognitiveFunction.* */
enum class ECognitiveFunction : uint8
{
	Ni = 0,   // 内倾直觉
	Ne,       // 外倾直觉
	Si,       // 内倾实感
	Se,       // 外倾实感
	Ti,       // 内倾思考
	Te,       // 外倾思考
	Fi,       // 内倾情感
	Fe,       // 外倾情感
	Num
};

XWCORE_API const TCHAR* GetCognitiveFunctionName(ECognitiveFunction Function);
XWCORE_API const TCHAR* GetCognitiveFunctionId(ECognitiveFunction Function);

/**
 * 四根轴（E/I、S/N、T/F、J/P）。⚠️ 现在只是从十六型的四个字母推出来的读法，给还没换过来的读者用
 * （剧情条件 `Personality.*`、大模型人设的四个字母）；0c 换成类型与八维以后再看要不要留。
 */
enum class EPersonalityAxis : uint8
{
	/** 外向 E ↔ 内向 I。正为外向 */
	ExtraversionIntroversion = 0,

	/** 实感 S ↔ 直觉 N。正为直觉 */
	SensingIntuition,

	/** 思考 T ↔ 情感 F。正为情感 */
	ThinkingFeeling,

	/** 判断 J ↔ 知觉 P。正为知觉 */
	JudgingPerceiving,

	Num
};


namespace XWSkillEffects
{
	/** 被动术式给某一维加多少（`World/SkillEffects.cpp`；有效四维要用，在这里先声明） */
	XWCORE_API float GetPassiveAttributeBonus(const FName* Slots, int32 Num, EAttribute Attribute);
}

/**
 * 一个人的性格：八个功能分 + 十六型之一（规则在 `Entity/Personality.h`）。
 *
 * 【两种填法，同一套标准】玩家捏人时作答（选一档题库）；程序造人时随机（按人群比例抽型，再按标准分加浮动）。
 * 【读的人】大模型人设、剧情条件；以后关系网络的「性格合不合」也读它。
 */
struct FPersonality
{
	/** 八个功能分，0~100，下标是 `ECognitiveFunction` */
	float Functions[(int32)ECognitiveFunction::Num] = {};

	/** 十六型之一（`PersonalityTypes.csv` 的 Id，如 INTJ）；还没定 = NAME_None */
	FName Type;

	float GetFunction(ECognitiveFunction Function) const { return Functions[(int32)Function]; }

	/** 四个字母，比如 INTJ；还没定是「????」 */
	XWCORE_API FString GetLetters() const;

	/** 四根轴的读法：由类型字母推出，偏哪端就是 +1 / -1；还没定是 0 */
	XWCORE_API float Get(EPersonalityAxis Axis) const;

	friend FArchive& operator<<(FArchive& Ar, FPersonality& P)
	{
		for (float& Value : P.Functions)
		{
			Ar << Value;
		}
		Ar << P.Type;
		return Ar;
	}
};


// ⭐ 性别 `EGender` 已移到 `Entity/AttributeTypes.h`（本文件已 include 它）——
//    ⚠️ 外观要读它，而外观头文件不该拖进整个 `FPerson`。


// ---------------------------------------------------------------------------
// 人的状态
// ---------------------------------------------------------------------------
/** 一个人此刻在做什么。统一实体的两种形态就体现在这里。 */
enum class EPersonState : uint8
{
	/** 在城里工作（文明6 的"市民"） */
	InCity = 0,

	/** 在地图上活动（文明6 的"单位"） */
	OnMap,

	Num
};


// ---------------------------------------------------------------------------
// FPerson
// ---------------------------------------------------------------------------
struct FPerson
{
	// --- 身份 ---
	FString Name;

	// 🗑️ 待删（2026-09-19 重构）—— 用户定「出身整个不要了」。
	//    ⚠️ 仍在序列化里，删的时候一起 `SaveStateVersion` +1。
	/** 🗑️ 出身。⚠️ 全项目零机制效果，已废弃 */
	FString Origin;

	FCivilizationHandle Civilization;

	// --- 能力 ---
	ESequenceRank Rank = ESequenceRank::Mortal;
	FPersonality Personality;

	// --- ⭐ 身体（2026-09-19 用户定）---------------------------------
	//
	//   ⏳ 四项目前**只存不读** —— ⭐ 除了性别会影响身高体重的抽样。
	//   ⚠️ 身高与体重**彼此独立抽样，没有相关性** ——
	//      ⭐ 所以会出现 195cm / 48kg 这种人。⏳ 要排掉得让体重
	//      从身高推（比如 BMI × 身高²），那是个设计决定，本轮没做。

	/** ⭐ 性别。⚠️ 1:1，且决定用哪一套身高/体重分布 */
	EGender Gender = EGender::Male;

	/**
	 * 年龄（岁）。开局与新生的人都是 16 岁（亚当直接生出来的）；每 `Aging.TurnsPerYear` 回合长一岁，
	 * 过了寿命按几率老死（`World/Aging.h`，玩家介入 A-3h）。老了不衰退
	 */
	int32 Age = 16;

	/** ⭐ 身高（厘米）。⚠️ 按性别分开抽样 */
	float Height = 0.0f;

	/** ⭐ 体重（千克）。⚠️ 按性别分开抽样，与身高**不相关** */
	float Weight = 0.0f;

	/**
	 * ⭐⭐ 四维：力量 / 耐力 / 智力 / 敏捷（2026-09-19 用户定）。
	 *
	 * ⭐ 成长与初始值绑定 —— 见 `Entity/AttributeTypes.h`。
	 * ⏳ 用途待定（用户：「具体有什么用你先别管」），⚠️ 现在**只存不读**。
	 */
	FAttributes Attributes;

	// --- ⭐⭐ 理性与神性（2026-09-19 用户重定，⚠️ 语义整个反转） ----------
	//
	// ⚠️⚠️ **推翻了 2026-08-30 那版**（理性是燃料，吸收神性消耗等额理性）。
	//
	//   > 用户 2026-09-19：「理性容量 就是 从尤格那里抽取的理性，
	//   >   **吸收神性不需要消耗理性**，理性容量是容纳神性的盒子」
	//
	// ```
	// 旧：理性是燃料 —— 吸收 N 神性，烧掉 N×1.25 理性，烧掉的绑在神性上
	// 新：理性是盒子 —— 从犹格抽来的那份理性就是容量，神性装进去，不烧
	// ```
	//
	//   ⭐ 出生时**一次性**从犹格池划走 `ReasonCapacity`，人死了整份还回去。
	//      ⚠️ 没有"每回合汲取"这回事了。
	//
	//   ⭐⭐ 守恒账因此变成一条式子：
	//      **犹格池减少量 = 所有活人的理性容量之和**
	//      （旧版是"当前持有 + 已绑定"两项相加）。

	/**
	 * ⭐⭐ 理性容量 = **容纳神性的盒子大小**。
	 *
	 * ⚠️ 出生时从犹格一次性划走这么多理性，⭐ 死了整份归还。
	 * 神性像兵力：只靠征兵回补到上限（`GetDivinityCeiling`），不会被灌、不会溢出。
	 */
	float ReasonCapacity = 0.0f;

	// 🗑️ 待删（2026-09-19 重构）—— 理性出生时一次划走，没有"恢复"这回事。
	//    ⭐ 2026-09-22：`ReplenishFromPool` 与每回合那次调用**都已摘掉** ——
	//    ⚠️ 剩下的障碍只有守恒审计与存档。
	/** 🗑️ 天赋：理性恢复速度。已废弃 */
	float ReasonRecoveryRate = 0.0f;

	// 🗑️ 待删（2026-09-19 重构）—— 理性不再被消耗，它恒等于 `ReasonCapacity`。
	/** 🗑️ 当前持有的理性。已废弃 */
	float CurrentReason = 0.0f;

	/**
	 * ⭐⭐ **当前神性** —— ⚠️ 字段名沿用 `BoundReason`（用户 2026-09-19 定），
	 * 但**它不再绑定任何理性**：
	 *
	 *   > 「沿用现在的 BoundReason 但是不绑定理性了，**有多少就是有多少神性**」
	 *
	 * ⭐ 出生为 0。⚠️ 人死或失控外泄时这部分散出去。
	 * ⏳ 名字迟早要改成 `HeldDivinity`，⚠️ 但那是一次全工程改名，
	 *    ⭐ 等重构落定、实机验过再动 —— 现在改只会让对比变难。
	 */
	// ⭐⭐ 默认 **10** （2026-09-20 R31）—— ⚠️ 放在结构体上而不是
	//    只在模板里赋值，是为了**以后新增的造人路径不会漏掉** ——
	//    ⭐⭐ 神性 = 兵力 = 血，漏了就是一上场就是尸体，而那不报错。
	//    ⚠️ 顺带：`OuterGods` 造的临时替身也会拿到 10 ——
	//       ⭐ 总比 0 强（否则神一出场就倒），⏳ 但神的面板仍是 🔗 旧 H-54。
	float BoundReason = 10.0f;

	/**
	 * 神性上限（第一版落地 L5a-3，用户定）：两层里慢的那层。靠凝聚慢慢往上提（修行、侍奉、神的恩赐），
	 * 最高到这一阶的凝聚天花板与理性容量取小（`GetCondenseLimit`）；当前神性（`BoundReason`）在它以下靠征兵快速回补。
	 * 出生 = 出生时掷的神性（登记进注册表时补上，`FEntityRegistry::AddPerson`）。战斗的血量上限读它
	 */
	float DivinityCap = 0.0f;

	/**
	 * 🗑️ 待删（2026-09-19 重构）——
	 * ⚠️ 旧含义是「从犹格占用的总理性 = 当前持有 + 已绑定」。
	 * ⭐ 新模型下这个数就是 `ReasonCapacity`，这个函数没有存在的必要。
	 */
	float GetTotalReasonHeld() const { return CurrentReason + BoundReason; }

	/**
	 * ⭐⭐ 他现在**最多能持有多少神性** —— ⚠️ **两道闸取小**。
	 *
	 * ```
	 * 第一版落地 L5a-3 起只剩 `DivinityCap`（凝聚出来的上限），它自己不超过 GetCondenseLimit（天花板与理性取小）；下面是旧的两道闸的说明
	 * 阶梯    下一阶门槛（旧）
	 * 天花板  ReasonCapacity                    ⭐ 出生时从犹格划走的那个盒子
	 * ```
	 *
	 * ⚠️⚠️ **两道闸的性质完全不同**，别合并：
	 *   - 阶梯是**暂时**的 —— ⭐ 晋升一级就抬一格
	 *   - 容量是**终身**的 —— ⚠️⚠️ 容量不到 2100 的人**这辈子当不上准神**，
	 *     ⭐ 除非靠安抚物补那一截（🔗 旧 H-6）
	 *
	 * ⭐ 于是「他还没攒够」和「他这辈子都不够」是两句不同的话 ——
	 *    ⚠️ 面板和 AI 都要分得清，所以 `CanBreakThrough` 也分了两个返回值。
	 */
	float GetDivinityCeiling() const
	{
		if (IsMonster()) { return MonsterMaxBlood; }   // 怪物没有理性容量，上限按物种表（d4-a）
		return DivinityCap;   // 第一版落地 L5a-3：上限是凝聚出来的，不再等于下一阶门槛
	}

	/** 神性上限最多凝聚到哪：这一阶的凝聚天花板与理性容量取小（第一版落地 L5a-3） */
	float GetCondenseLimit() const { return FMath::Min(GetCondenseCeiling(Rank), ReasonCapacity); }

	/**
	 * 此人体内承载的神性量。
	 *
	 * ⭐ 新模型下它**就是** `BoundReason`，一个数两个名字。
	 * ⏳ 等改名做完，这个函数就可以去掉了。
	 */
	float GetHeldDivinity() const { return BoundReason; }

	// --- 失控（设计文档 L2-4，系统 B） --------------------------------
	//
	// ⚠️ 失控**不是 EPersonState 的一种**。
	//    一个人可以「在城里失控」，也可以「在地图上失控」——
	//    它与他此刻在做什么是正交的，所以必须是独立的标志位。


	// --- 中立怪物（ER-6-11d d4-a，`World/Monsters.h`）---

	/** 物种（`Monsters.csv` 的 Id）；空 = 人。怪物不属于任何文明、理性容量 0 */
	FName MonsterSpecies;

	/** 怪物的血上限（物种表的血）；人不用 */
	float MonsterMaxBlood = 0.0f;

	bool IsMonster() const { return !MonsterSpecies.IsNone(); }

	// --- 传教（ER-6-11e b，`World/Missionary.h`）---

	/** 正在对哪座城传教；空 = 没在传 */
	FCityHandle PreachCity;

	/** 已投入几回合（满 `Faith.MissionTurns` 判定；移动、出手、进入战斗清零） */
	int32 PreachTurns = 0;

	/** 传教被打断但进度保留（信条 · 注视，ER-6-11f b3）：对同一座城重新下令就接着算 */
	bool bPreachPaused = false;

	/** 这次交战从哪个世界回合开始（ER-6-11g c5b）：交战第 N 回合 = 当前回合 − 它 + 1；INDEX_NONE = 没在交战 */
	int32 EngagedSinceTurn = INDEX_NONE;

	/** 到过回春泉（站上或挨着过一次）：之后在任何文明的城的领土里每回合回神性（ER-4-5c） */
	bool bLandmarkRecovery = false;

	/** 出过城（「第一次出城」剧情触发点用，玩家介入 A-3f1）。开局直接站在地图上的人不算出过 */
	bool bEverLeftCity = false;

	/** 出发城：最后一次出的那座城（`FXWWorld::LeaveCity` 记，玩家介入 D-2c）。献祭归这座城的城主定（不是本国的城了就归王） */
	FCityHandle FromCity;

	/** 跨回合目的地（「前往」令，玩家介入 A-6a）：每回合开头接着走，到了 / 走不了 / 看见敌人 / 进了交战就清掉；INDEX_NONE = 没有 */
	int32 MoveGoal = INDEX_NONE;

	/** 待命（「待命」令，玩家介入 A-7c）：原地待着、不算「有人没命令」；回合开头看见敌人 / 进了交战 / 倒下 / 不在地图上就解除，下了别的个人指令也解除 */
	bool bStandby = false;

	/** 亚当孕育的第一人（玩家介入 A-8f）：`XWYogStart::BirthChild` 生下时打上，人页、人物面板标出来 */
	bool bAdamChild = false;

	/** 主角：犹格析出的一份特质（犹格·索托斯的特质）活化而成（玩家介入 C-1a）；`XWYogStart` 生成时打上。占犹格途径的准神名额，能力见 `World/ProtagonistAbilities.h` */
	bool bProtagonist = false;

	/**
	 * 劳累 0~100（第一版落地 L3a-1）：主角透支精力攒的，没透支的回合慢慢退；到档就疲惫、病、可能累死（`World/Authority.h`）。
	 * 记在人身上：以后犹格·索托斯的能力的代价（健康变差）也写这里
	 */
	float Strain = 0.0f;

	/** 折寿（年，L3a-1）：透支、病档永久减掉的寿命，`XWAging::GetLifespan` 减它 */
	float LifespanLost = 0.0f;

	/** 经历账本（玩家介入 A-3e）：只记账，规则不读，剧情的条件读。见 `Entity/ExperienceTypes.h`、`World/Experience.h` */
	FExperienceLog Experiences;

	// ⭐⭐ 这个人身上的东西归**全局道具表**管：`XWItems::GetContainedBy(World, Who, Out)`。
	// ⚠️ 2026-09-22：背包已删 —— ⭐ 「揣着」这一路没有了，只剩**容纳**。
	//    ⭐ 「带上安抚物再离开城区，以免连锁」是成立的操作；
	//    ⚠️ 东西归世界所有、人只是它的**位置** —— ⭐ 于是他死了，东西掉得下来。

	// --- ⭐⭐ 培养履历（设计文档 L5-1；2026-08-31 用户定）-----------------
	//
	// 「玩家可以通过建设不同区域和专家岗来控制角色每一段的途径……
	//   不过到具体的单位上，一个单位也只能在**相邻途径**跨着升阶」
	//
	// ⚠️⚠️ 这份履历**必须从第一天就存下来**。
	//    跨途径升阶要靠它才判得了 —— 等 M6 再补的话，
	//    老存档里没有这段历史，只能瞎猜。
	//    这是那种"现在加只要一行，将来补就再也补不回来"的数据。

	/**
	 * 每一段晋升走的是哪条途径。索引即序列层级。
	 *
	 * AI 文明的角色这里永远只有一种值（单途径）；
	 * 玩家的角色可以是一条在途径邻接图上走出来的路线 —— 那就是 BD。
	 */
	TArray<FName> PathwayHistory;

	/** 他最近一次晋升走的途径。没晋升过则为空 */
	FName GetLatestPathway() const
	{
		return PathwayHistory.Num() > 0 ? PathwayHistory.Last() : FName();
	}

	// --- 位置 ---
	EPersonState State = EPersonState::InCity;

	/** 在地图上时的所在格；在城里时为 INDEX_NONE */
	int32 TileIndex = INDEX_NONE;

	/**
	 * 术式槽（ER-6-11a，规格 05「槽位与阶梯」）：槽 1 ~ 4，存术式 Id，None = 空。
	 * 凡人槽 1 装本文明已解开的 D 级构筑术式；其余槽与非凡者的槽 1 还没开放。规则在 `World/SkillSlots.h`。
	 *
	 * 原来的 `Skills` 集合（按途径表发主技能 / 领域）2026-09-27 作废删除（用户定）。
	 */
	static constexpr int32 SkillSlotCount = 4;
	FName SkillSlots[SkillSlotCount];

	/** 天使绑的构筑神迹（第 6 步 6c：一名天使对应一座；晋升时绑，死了或掉阶就没了；空 = 没绑） */
	FName BoundWonder;

	/** 天使的异化（第 6 步 6d）：按哪条途径长的（`Mutations.csv` 的一行；四维走效果骨架）；空 = 没有 */
	FName Mutation;
	/** 异化的二级、三级词条（`Affix.*`），战斗里和装备词条一样当被动读 */
	TArray<FName> MutationAffixes;

	/**
	 * 恩赐（神注视 3c-2b）：身上常驻的效果 Id（`SkillEffects.json` 里的 `Boon.*`），读法与被动术式相同（四维、伤害、进战）。
	 * 只是缓存：数据在关系网络（被注视、注视度），由 `XWGaze::RefreshBoons` 算出来；不进存档，读档后重算
	 */
	TArray<FName> Boons;

	/**
	 * 装备槽（ER-6-11c d；第 4 步 4c 起两格）：武器 / 防具，下标同 `EEquipSlot`。道具本身的位置是「穿在他身上」。
	 * 规则在 `World/Equipping.h`。
	 */
	static constexpr int32 EquipSlotCount = 2;   // 武器 · 防具（第 4 步 4c，原 3）
	FItemHandle EquipSlots[EquipSlotCount];

	/** 身上装备的四维加值合计（最终值、不乘成长），穿脱时由 `XWEquip` 重算；按 EAttribute 下标 */
	float EquipBonus[(int32)EAttribute::Num] = {};

	/** 身上装备的词条（`SkillEffects.json` 的 `Affix.*`，装备重核 6g-2），穿脱时由 `XWEquip` 重算；战斗里当被动读 */
	TArray<FName> GearAffixes;

	/** 效果骨架给的四维加值（`Attr.*`，人的效果；5d-1 禅让制，用户定甲）。缓存，不存档：`FXWWorld::RefreshAttributeBonuses` 每回合开头、换体制、读档后重算 */
	float ModifierAttrBonus[(int32)EAttribute::Num] = {};

	/**
	 * ⭐ 有效四维 = 底值 + 装备加值（规格 08「加值全吃」）。**所有读四维的地方都走这里**，
	 *    底值 `Attributes` 只在晋升 / 成长时改。
	 */
	float GetEffectiveAttribute(EAttribute A) const
	{
		// 底值 + 装备 + 被动术式（ER-6-11d d2-d：被动四维随时生效，像装备一样）
		return Attributes.Get(A) + EquipBonus[(int32)A] + ModifierAttrBonus[(int32)A] + XWSkillEffects::GetPassiveAttributeBonus(SkillSlots, SkillSlotCount, A)
			+ XWSkillEffects::GetPassiveAttributeBonus(Boons.GetData(), Boons.Num(), A);   // 恩赐（神注视 3c-2b）
	}

	/**
	 * ⭐⭐ **单独指派**给这个人的途径（M6.3-1）。
	 *
	 * ⚠️⚠️ **空 = 跟着他的文明所信之神走**，而那是**常态**。
	 *
	 *   > 用户 2026-09-04：「正常文明的途径只有一条。
	 *   >   通过区域和专家岗控制角色每一段的途径是**玩家文明特有的**。」
	 *
	 *   ⭐ 所以 AI 文明的人这个字段**永远是空的**。
	 *   ⚠️⚠️ 但「他们的途径由**文明** → 神 → 途径推出来」这半句
	 *      已被 XY-2 作废 —— ⭐ 现在先看**他自己信的神**，文明主神只是兜底。
	 *   ⏳ 只有玩家能往里写（M9 玩家进场）。
	 *
	 * ⚠️ 要问一个人**实际**走哪条途径，用 `FXWWorld::GetPathwayOf()`，
	 *    ⭐ **不要直接读这个字段** —— 直接读会把绝大多数人读成"没有途径"。
	 *
	 * ⚠️⚠️ 原先这里写着「文明改信别的神时，所有人的途径**自动跟着变**，
	 *    一行同步代码都不用写」—— ⭐ **XY-2（2026-09-21）之后这条作废**：
	 *    途径现在首先跟着**这个人自己信的神**走，见 `MainGod` 那一段。
	 */
	FName AssignedPathway;

	/**
	 * ⭐⭐⭐ **他自己信的那位神**（M8.6-2，2026-09-09 用户定）。
	 *
	 * > 用户原话：「不应该有无城文明，只有三人口建城以后，有了城才称得上文明，
	 * >   ⭐ **前期是个人信仰旧日，然后聚集，然后建城有文明**」
	 *
	 * 【⚠️⚠️ 为什么必须挂在人身上】
	 *
	 *   ⭐ 在此之前，信仰**只存在于文明**上：`GetPathwayOf` 走的是
	 *      「人 → 他的文明 → 那个文明信的神 → 神的途径」。
	 *   ⚠️ 于是「还没建城」和「城被打光了」这两种人**问不出途径** ——
	 *      ⭐⭐ 既不能修炼、也不能重建文明，是一批**什么都做不了的活死人**。
	 *
	 * 【⭐ 三个来源，优先级从高到低】（`FXWWorld::GetPathwayOf`）
	 *
	 * ```
	 * ① AssignedPathway   ⏳ 玩家单独指派（M9）
	 * ② MainGod       ⭐⭐⭐ **他自己信的那位**（XY-2 于 2026-09-21 提到这里）
	 * ③ 他的文明**主神**   ⭐ 兜底 —— 他自己什么都不信时
	 * ```
	 *
	 *   ⚠️⚠️ **②③ 的顺序在 2026-09-21 反转过**，原先是「文明 > 个人」。
	 *
	 *   ⭐ 原先那条理由是：「文明改信别的神时，所有人的途径**自动跟着变**，
	 *      一行同步代码都不用写」。⚠️ 多信仰之后它**不再成立**，
	 *      也不再需要 —— 多信仰是**累加**，没有"全员改信"这件事了。
	 *
	 *   ⭐⭐ 反转的正面理由是 BD：用户 2026-09-21 指出
	 *      「单信仰会造成单途径……组队会有那种**三个人都是同样的主技能领域**」。
	 *      ⚠️ 不反转的话，文明就算解锁了三条途径，人也照旧全员走主神那条。
	 *
	 * ⚠️ 空句柄 = 他谁也不信（合法状态：外神还没靠近过他）。
	 *
	 * 【主信（重做落地 1c-b，2026-10-17 用户定乙）】原名 `BelievedGod`。现在是信仰度的缓存：
	 *   对每位神的信仰度存在关系网络里（立场模块），这里只记「信仰度最高且 ≥ 50 的那位」。
	 *   ⚠️ **只许 `XWStances::SetBelief` 写**（`Scripts/check_maingod.py` 守着，提交前检查），读的地方照常读。
	 */
	FGodHandle MainGod;

	/**
	 * ⭐⭐⭐ **谁的呓语在影响他**（XY-5，2026-09-21）。
	 *
	 * ⚠️ 空 = 从来没被任何呓语罩到过（合法状态，多数人开局都是）。
	 *
	 * ⭐⭐ **一个人至多被一位神影响** —— 这不是取舍出来的，
	 *    是用户 2026-09-21 定的「**两位外神的呓语范围不能重叠**」
	 *    直接推出来的：⭐ 不重叠 → 同一格不可能属于两个圈 →
	 *    ⚠️ 根本不存在"该信谁"这个问题，于是这里是**单句柄**而不是一张表。
	 *
	 * ⚠️ 一旦设上就**不再改**：⭐ 他走出圈子也不会被别人抢走
	 *    （用户定：影响回合数**只增不减**）。
	 */
	FGodHandle WhisperSource;

	/**
	 * ⭐⭐ 他**累计被呓语影响了几个回合**（XY-5）。
	 *
	 * > 用户：「在被影响 **10 个回合**后，会**产生信仰**」
	 *
	 * ⭐ 用户 2026-09-21 定：离开呓语范围**保留，只增不减** ——
	 *    ⚠️ 出了圈就是**不加**，不清零、不衰减。
	 *
	 * ⚠️⚠️ 选「只增不减」而不是「离开就清零」的理由：
	 *    ⭐ 清零会出现"差一回合被挤出圈、于是永远信不了"这种
	 *       玩家完全看不出原因的结果；⚠️ 衰减则要多标定一个速率，
	 *       ⭐⭐ 而且调试时根本看不出一个角色为什么还没信。
	 */
	int32 WhisperTurns = 0;

	/**
	 * ⭐⭐ 他是**开国者**的话，选好的城址（XY-7，2026-09-21）。
	 *
	 * > 用户：「第一个产生信仰的角色，会在附近寻找一个合适的建城点建城，然后文明诞生」
	 *
	 * ⚠️ `INDEX_NONE` = 他不是开国者（绝大多数人）。
	 * ⭐ 用户定「**走过去再建**」（照文明6 开拓者）—— 所以要记住城址，
	 *    游荡那一步（`XWWandering`）据此让他朝这里走，到了才建。
	 */
	int32 FounderSite = INDEX_NONE;

	/** 开国者等外人让出城址已等了几回合（ER-6-11d d1-a） */
	int32 FounderWaitTurns = 0;

	/**
	 * ⭐⭐ 他**要去 / 正排在**哪座城（XY-9，2026-09-21）。
	 *
	 * ```
	 * 空                            普通游荡
	 * 有值 且 在地图上              ⭐ 看见了那座城，正朝城境走
	 * 有值 且 **不在**地图上        ⭐ 已入队，等入城（用户定：进了队就从地图上消失）
	 * ```
	 *
	 * ⚠️ 2026-09-23：次信仰已删 —— 只剩「主信他那位神的城」这一种。原注：
	 *    还会把走那条途径的人**吸引进来**，那正是 BD 的人口来源。
	 */
	FCityHandle ImmigrantCity;

	/**
	 * ⚠️ 入队时他站的那一格 —— ⭐ **队散了要把他放回哪**。
	 *
	 * ⚠️⚠️ 人进了队就不在地图上了。城要是被**整个毁掉**，城心都没了，
	 *    ⭐ 不记下这一格的话，他会永远卡在一个**看不见的地方**，而那不报错。
	 */
	int32 QueueReturnTile = INDEX_NONE;

	// ⭐⭐ 2026-09-21：`TrainingPathway` / `PathwayProgress` / `bBathedInGrace`
	//    **三个字段整组删除**（养成废除，用户定）。⚠️ 存档版本随之 +1。
	//    ⭐ 晋升现在只看「理性容量 ≥ 神性阶梯门槛 + 当前神性 ≥ 门槛」。
	//    ⏳ 新的晋升条件（收集素材 → 调配药品 → 服下）待设计。

	/**
	 * ⚠️⚠️ **半疯**：容纳了跨途径的东西，而神谱耦合度不够（M6.3-4，L4-3）。
	 *
	 * > 用户 2026-09-04：「半疯就是让 **LLM 人格变得疯狂偏执，
	 * >   但是还可以有限交流**，这个可以让 LLM 发挥。」
	 *
	 * ⭐⭐ 所以半疯**不是一个数值状态**，是**人格描述**：
	 *
	 * ```
	 * 正常   能交流
	 * 半疯   ⭐ 能交流，但疯狂偏执     ← 载体是 LLM 人格（⏳ M10）
	 * ```
	 *
	 * ⏳ 在 M10 接上之前，这个标记**没有任何机械后果** ——
	 *    ⚠️ 所以它必须**在面板上看得见**，否则就是个埋雷。
	 */
	bool bMaddened = false;

	/**
	 * ⭐ 是**哪条途径**的东西让他半疯的（M6.3-4）。
	 *
	 * ⏳ M10 的人格提示要用它 —— ⭐ 「一个沉眠途径的人被塞进了燃烬的东西」
	 *    和「被塞进了深潜的东西」，疯法应当不一样。
	 */
	FName MaddenedBy;

	/**
	 * ⏳ 已通过的试炼（`ETrial` 的整数值，M6.5）。
	 *
	 * ⚠️ 试炼**是神谕任务的一种**（用户 2026-09-04 定）——
	 *    ⭐ 任务本体在 M11，难度由**神的态度**决定（M10 的 LLM）。
	 *    ⏳ 这里只存"过没过"这个标记。
	 */
	TSet<uint8> PassedTrials;

	/**
	 * ⭐⭐ 准神的**神话生物形态**展开着（M6.5，用户定：可切换 + 有代价）。
	 *
	 * ⚠️ 展开着每回合：往响动里灌一笔 **+** 烧掉他自己的理性。
	 *    ⭐ 「半神形态」不是免费的强力按钮 ——
	 *       **禁令不是规则写死的，是代价写死的**（与 M6.2 古神动用神力同一条规矩）。
	 */
	bool bMythicFormActive = false;

	// --- ⭐⭐ 血量与重伤（L5-2，M7.3；2026-09-06 用户定）-----------------
	//
	//   > 「输了一般来说是 **重伤 可以被处置，但是不是实际上死亡**，
	//   >   序列会对重伤战败死亡带来影响，但是现在不做先占位」
	//
	//   ⚠️⚠️ **血量必须是持久字段**（用户定：乙）。
	//      ⭐ 失控者每回合无差别打邻居一下 —— 如果血量只活在一场战斗里，
	//         那一下**打完就复原，等于没打**。
	//
	//   ⭐⭐ 「重伤」不是死：
	//
	//   ```
	//   血 > 0   正常
	//   血 ≤ 0   ⭐⭐ **重伤** —— ⚠️ 不是死
	//            ├─ ⭐ 会自愈，回到 30% 站起来
	//            └─ ⭐ 可以被**处置**（`XWCombat::Execute`）→ 那才是死
	//   ```
	//
	//   ⚠️ `MaxHealth` 仍然是**派生**的（`XWCombatStats::GetStatsFor` 按序列现算）——
	//      ⭐ 只有"现在还剩多少"需要存。

	// ⭐⭐⭐ `CurrentHealth` **已删除**（2026-09-20 R31，🔗 旧 H-52 结案）。
	//
	//   ⚠️⚠️ 它原本是「兵力」的**临时替身** —— ⭐ 当年映射就定了
	//      「**神性 = 当前兵力**」，⚠️ 但 旧 H-49 说没人拿得到神性，
	//      ⭐ 直接上神性的话主伤害恒为 0，所以先拿血量顶着。
	//
	//   ⭐⭐ 2026-09-20 用户定：「把血量这个**临时利用的东西删掉**，
	//      改成真实神性，然后**神性初始值是 10**；神性就等同于率土的兵力」。
	//
	//   ⚠️ 于是现在只有**一个数**：`BoundReason`（= 当前神性 = 兵力 = 血）。
	//      ⭐ 两个字段各存一份的那种错（打了血没扣兵、喂了神性没回血）**不可能再发生**。



	/**
	 * ⭐⭐ **伤兵池**（2026-09-19 阶段 5）—— ⚠️ 掉下去的兵力里**还捞得回来的那份**。
	 *
	 * > 率土：损失兵力的 90~95% 转为**伤兵**（可恢复），其余**直接阵亡**（不可恢复）。
	 * > 用户 2026-09-19 定：取 **92%**。
	 *
	 * ```
	 * 掉血 D ──┬─→ D × 0.92  进这里      ⭐ 回城能捞回来
	 *          └─→ D × 0.08  ⚠️ 真的没了  —— 要**征兵**才补得回来
	 *
	 * 每个**战斗回合** ×0.87 递减        ⚠️ 拖久了伤兵也会变成阵亡
	 * 恢复 = min(理论量, 伤兵池, 血上限 − 当前血)
	 * ```
	 *
	 * ⭐⭐ **恢复只能从这里捞** —— ⚠️ 这一条让「早救」有了机制意义，
	 *    ⭐ 也让重伤第一次有了**时间压力**。
	 *
	 * ⚠️⚠️ **阵亡那 8% 现在补不回来**：补它要靠**征兵（喂神性）**，
	 *    而征兵链断着（🔗 旧 H-49），且兵力现在喂的还是血量不是神性（🔗 旧 H-52）。
	 *    ⭐ 所以长跑里会出现**血上限打不满的人** —— 那是**中间状态，不是设计**。
	 */
	float WoundedTroops = 0.0f;

	/** 本回合还能攻击几次（每回合开始重置成 `Combat.AttacksPerTurn`，术式可以再加；ER-6-11d d1-b） */
	int32 AttacksLeft = 0;

	/** 最后一次交手（打人或被打）的世界回合；从没交过手是 INDEX_NONE（ER-6-11d d1-b） */
	int32 LastEngagedTurn = INDEX_NONE;

	/** 倒下（重伤）的世界回合；没倒下是 INDEX_NONE。满 `Combat.DownedDeathTurns` 回合直接死（ER-6-11d d1-e） */
	int32 DownedTurn = INDEX_NONE;

	/**
	 * ⭐⭐ **重伤**（M7.3，用户定）—— ⚠️ 他倒下了，但**还活着**。
	 *
	 * ```
	 * 不能移动、不能上岗、⚠️ 不能攻击（含失控者的无差别攻击）
	 * ⭐ 可以被喂神性        ← 用户定，⚠️ 与"不能上岗"相反
	 * ⭐⭐ 不占格            ← 用户定，⚠️ 敌人走得进来
	 * ⭐ 还能被打（处决）
	 * ```
	 *
	 * ⭐⭐ 「不占格」和「打赢占格」是**配套**的：正因为倒下的人不再占
	 *    1UPT 名额，赢家才走得进来 —— ⚠️ 而这让**处决有了空间语义**：
	 *    **「走到倒下的人身上」就是补刀的动作。**
	 *
	 * ⏳ 序列对「重伤战败死亡」的影响 —— 用户定：先占位，不做。
	 */
	bool bIncapacitated = false;

	/** ⭐ 他倒下了吗 —— ⚠️ 倒下 ≠ 死 */
	bool IsIncapacitated() const { return bIncapacitated; }

	/**
	 * ⭐ 他此刻**站得起来**吗（能移动、能攻击、能上岗、占格）。
	 *
	 * ⚠️ 只要问"这个人还算不算一个活动单位"，就用这个 ——
	 *    ⭐ 别到处写 `!bIncapacitated`，那种判断漏一处就是个静默的洞。
	 */
	bool IsStanding() const { return !bIncapacitated; }

	/** 每回合的移动力上限。⏳ 目前所有人一样，将来会由序列与技能决定 */
	float MaxMovement = 2.0f;

	/** 本回合剩余移动力 */
	float MovementLeft = 0.0f;

	bool IsOnMap() const { return State == EPersonState::OnMap && TileIndex != INDEX_NONE; }

	/**
	 * ⭐ 这是不是一个**神格的人**（`Rank == God`）。
	 *
	 *   ⭐⭐ 世界上**唯一**可能是 `Rank = God` 的人，是
	 *      `XWOuterGods` 在「拦截」时造的**临时场外替身**（Phantom）：
	 *      地球外没有格子，而战斗函数两边都要一个 `FPerson`，
	 *      ⚠️ 所以造一个、打完就删。⭐ 它不落地、不占格、不进任何遍历。
	 *
	 *   ⚠️ 排除检查因此**仍然要留着**：那个替身活着的那一瞬间，
	 *      它确实是注册表里的一个人。⭐ 漏一处不会报错，
	 *      只会表现为「神跑去建城」这类看着很怪却查不出来的事。
	 *
	 * ⭐ 遍历请走 `Entity/UnitQuery.h` 的 `XWUnits::FUnitFilter`，
	 *    把排除条件写成参数，别再各处手写 `Rank == ESequenceRank::God`。
	 *
	 * ⚠️ 序列里的 `God` 这一档**本身保留**（用户 2026-09-19 定）——
	 *    ⭐ 它是全局实力刻度的顶端，战斗按序列差算时要用到。
	 */
	bool IsAvatar() const { return Rank == ESequenceRank::God; }

	friend FArchive& operator<<(FArchive& Ar, FPerson& Person)
	{
		Ar << Person.Name;
		Ar << Person.Origin;
		Ar << Person.Civilization;

		uint8 RankRaw = (uint8)Person.Rank;
		Ar << RankRaw;
		if (Ar.IsLoading()) { Person.Rank = (ESequenceRank)RankRaw; }

		Ar << Person.Personality;
		Ar << Person.Attributes;   // ⭐ 四维（2026-09-19）

		// ⭐ 身体（2026-09-19）
		uint8 GenderRaw = (uint8)Person.Gender;
		Ar << GenderRaw;
		if (Ar.IsLoading()) { Person.Gender = (EGender)GenderRaw; }
		Ar << Person.Age;
		Ar << Person.Height;
		Ar << Person.Weight;
		Ar << Person.ReasonCapacity;
		Ar << Person.ReasonRecoveryRate;
		Ar << Person.CurrentReason;
		Ar << Person.BoundReason;
		Ar << Person.PathwayHistory;

		uint8 StateRaw = (uint8)Person.State;
		Ar << StateRaw;
		if (Ar.IsLoading()) { Person.State = (EPersonState)StateRaw; }

		Ar << Person.TileIndex;
		for (FName& Slot : Person.SkillSlots) { Ar << Slot; }   // ⭐ 2026-09-27（ER-6-11a d）：取代 `Skills` 集合
		for (FItemHandle& Slot : Person.EquipSlots) { Ar << Slot; }   // ⭐ 2026-09-27（ER-6-11c d）—— 33 → 34
		for (float& V : Person.EquipBonus) { Ar << V; }
		Ar << Person.GearAffixes;   // 装备词条（装备重核 6g-2）—— 128 → 129
		Ar << Person.AssignedPathway;
		Ar << Person.MainGod;   // ⭐ M8.6-2 —— ⚠️ 个人信仰，没有文明时唯一的来源

		// ⚠️⚠️ XY-5（2026-09-21）：呓语影响 —— ⭐ SaveStateVersion 8 → 9
		Ar << Person.WhisperSource;
		Ar << Person.WhisperTurns;
		Ar << Person.FounderSite;   // ⚠️ XY-7 —— SaveStateVersion 10 → 11
		Ar << Person.FounderWaitTurns;   // ⭐ 2026-09-27（ER-6-11d d1-a）—— 34 → 35
		Ar << Person.ImmigrantCity;     // ⚠️ XY-9 —— SaveStateVersion 11 → 12
		Ar << Person.QueueReturnTile;
		Ar << Person.bMaddened;
		Ar << Person.MaddenedBy;
		XWArchive::SerializeSorted(Ar, Person.PassedTrials);
		Ar << Person.bMythicFormActive;
		Ar << Person.WoundedTroops;   // ⭐ 伤兵池（2026-09-19 阶段 5）
		Ar << Person.AttacksLeft;     // ⭐ 2026-09-27（ER-6-11d d1-b）—— 35 → 36
		Ar << Person.LastEngagedTurn;
		Ar << Person.DownedTurn;      // ⭐ 2026-09-27（ER-6-11d d1-e）—— 36 → 37
		Ar << Person.bIncapacitated;
		Ar << Person.MaxMovement;
		Ar << Person.MovementLeft;
		Ar << Person.MonsterSpecies;   // ⭐ 2026-09-30（ER-6-11d d4-a）—— 42 → 43
		Ar << Person.MonsterMaxBlood;
		Ar << Person.PreachCity;   // ⭐ 2026-09-30（ER-6-11e b）—— 45 → 46
		Ar << Person.PreachTurns;
		Ar << Person.bPreachPaused;   // ⭐ 2026-10-01（ER-6-11f b3）—— 48 → 49
		Ar << Person.EngagedSinceTurn;   // ER-6-11g c5b —— 53 → 54
		Ar << Person.bLandmarkRecovery;  // 远古收尾盘点 R3 —— 56 → 57
		Ar << Person.Experiences;        // 经历账本（玩家介入 A-3e）—— 70 → 71
		Ar << Person.bEverLeftCity;      // 碎片剧情（A-3f1）—— 71 → 72
		Ar << Person.MoveGoal;           // 跨回合目的地（A-6a）—— 76 → 77
		Ar << Person.bStandby;           // 待命（A-7c）—— 77 → 78
		Ar << Person.bAdamChild;         // 亚当之子（A-8f）—— 79 → 80
		Ar << Person.bProtagonist;       // 主角 · 犹格·索托斯（C-1a）—— 84 → 85
		Ar << Person.FromCity;           // 出发城（D-2c）—— 92 → 93
		Ar << Person.BoundWonder;        // 天使绑的构筑神迹（第 6 步 6c）—— 126 → 127
		Ar << Person.Mutation;           // 天使的异化（第 6 步 6d）—— 129 → 130
		Ar << Person.MutationAffixes;
		Ar << Person.Strain;             // 劳累、折寿（第一版落地 L3a-1）—— 142 → 143
		Ar << Person.LifespanLost;
		Ar << Person.DivinityCap;        // 神性上限（第一版落地 L5a-3）—— 147 → 148
		return Ar;
	}
};


namespace XWPeople
{
	// 敌我判定挪到 `XWRelations::AreHostile`（外交 w1，2026-10-02）：不同文明要看外交关系，这里拿不到
}
