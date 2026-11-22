// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/AttributeTypes.h"
#include "Entity/ExperienceTypes.h"
#include "Entity/PersonalityTypes.h"
#include "Entity/SequenceTable.h"

/**
 * 「人」的类型定义。
 *
 * 本作没有抽象的人口数字，也没有可生产的单位，只有一种实体：人。
 * 在城里时上岗工作，在地图上时移动、战斗、建造、传教；派出去、阵亡、返城都是同一个人换了状态（`EPersonState`）。
 *
 * 句柄在 `Entity/EntityHandles.h`（那里说明了为什么单放）；序列枚举、名额、神性阶梯在 `Entity/SequenceTable.h`；
 * 性别在 `Entity/AttributeTypes.h`（外观要读它，外观头不该拖进整个 `FPerson`）；性格在 `Entity/PersonalityTypes.h`。
 */


namespace XWSkillEffects
{
	/** 被动术式给某一维加多少（`World/SkillEffects.cpp`；有效四维要用，在这里先声明） */
	XWCORE_API float GetPassiveAttributeBonus(const FName* Slots, int32 Num, EAttribute Attribute);
}


/** 一个人此刻在做什么 */
enum class EPersonState : uint8
{
	/** 在城里工作 */
	InCity = 0,

	/** 在地图上活动 */
	OnMap,

	Num
};


struct FPerson
{
	// --- 身份 ---
	FString Name;

	FCivilizationHandle Civilization;

	// --- 能力 ---
	ESequenceRank Rank = ESequenceRank::Mortal;
	FPersonality Personality;

	// --- 身体 ---

	/** 性别，1:1；决定用哪一套身高、体重分布 */
	EGender Gender = EGender::Male;

	/** 年龄（岁）。每 `Aging.TurnsPerYear` 回合长一岁，过了寿命按几率老死（`World/Aging.h`）；老了不衰退 */
	int32 Age = 16;

	/** 身高（厘米），按性别抽样 */
	float Height = 0.0f;

	/** 体重（千克），按性别抽样；与身高各抽各的，不相关 */
	float Weight = 0.0f;

	/** 四维底值：力量 / 耐力 / 智力 / 敏捷（成长与初始值绑定，见 `Entity/AttributeTypes.h`）。读四维一律走 `GetEffectiveAttribute` */
	FAttributes Attributes;

	// --- 理性与神性 ---
	//
	// 理性是盛神性的盒子，不是燃料：吸收神性不消耗理性。
	// 出生时从犹格池一次性划走 `ReasonCapacity`，死时整份交回（有主信的神时按比例交给那位神，`XWReasonPool::ReturnAllReason`），
	// 所以守恒账是：犹格池减少量 = 活人理性容量之和 + 神收走的理性。

	/** 理性容量：容纳神性的盒子大小，终身的；晋升时吃下的理性之叶能补 */
	float ReasonCapacity = 0.0f;

	/**
	 * 当前神性 = 兵力 = 血（战斗读它，一个数，不另存血量）。字段名沿用 `BoundReason`，它不绑定任何理性。
	 * 默认 10 写在结构体上而不是只在模板里赋值：新加的造人路径漏了也不会让人一上场就是尸体（那不报错）。
	 * 人死时散出去。
	 */
	float BoundReason = 10.0f;

	/**
	 * 神性上限：靠凝聚慢慢往上提（修行、侍奉、神的恩赐），最高到 `GetCondenseLimit`；当前神性在它以下靠征兵快速回补。
	 * 出生 = 出生时掷的神性（登记进注册表时补上，`FEntityRegistry::AddPerson`）。战斗的血上限读它
	 */
	float DivinityCap = 0.0f;

	/** 他现在最多能持有多少神性：怪物按物种表的血，人是凝聚出来的上限 `DivinityCap` */
	float GetDivinityCeiling() const
	{
		if (IsMonster()) { return MonsterMaxBlood; }   // 怪物没有理性容量
		return DivinityCap;
	}

	/**
	 * 神性上限最多凝聚到哪：这一阶的凝聚天花板与理性容量取小。
	 * 天花板晋升一阶就抬一格，理性容量是终身的——「还没攒够」和「这辈子都不够」是两回事，面板与 AI 要分得清
	 */
	float GetCondenseLimit() const { return FMath::Min(GetCondenseCeiling(Rank), ReasonCapacity); }

	/** 此人体内的神性量，就是 `BoundReason` */
	float GetHeldDivinity() const { return BoundReason; }

	// --- 中立怪物（`World/Monsters.h`）---

	/** 物种（`Monsters.csv` 的 Id）；空 = 人。怪物不属于任何文明、理性容量 0 */
	FName MonsterSpecies;

	/** 怪物的血上限（物种表的血）；人不用 */
	float MonsterMaxBlood = 0.0f;

	bool IsMonster() const { return !MonsterSpecies.IsNone(); }

	// --- 传教（`World/Missionary.h`）---

	/** 正在对哪座城传教；空 = 没在传 */
	FCityHandle PreachCity;

	/** 已投入几回合（满传教回合数判定，`XWMissionary::GetMissionTurns`；移动、出手、进入战斗清零） */
	int32 PreachTurns = 0;

	/** 这次交战从哪个世界回合开始：交战第 N 回合 = 当前回合 − 它 + 1；INDEX_NONE = 没在交战 */
	int32 EngagedSinceTurn = INDEX_NONE;

	/** 到过回春泉（站上或挨着过一次）：之后在任何文明的城的领土里每回合回神性 */
	bool bLandmarkRecovery = false;

	/** 出过城（「第一次出城」剧情触发点用）。开局直接站在地图上的人不算出过 */
	bool bEverLeftCity = false;

	/** 出发城：最后一次出的那座城（`XWMovement::LeaveCity` 记）。献祭归这座城的城主定（不是本国的城了就归王） */
	FCityHandle FromCity;

	/** 出生的城：城里生下、亚当在城里生的记那座城；建城的人没有出生的城就记他建的那座；同乡 = 出生的城相同（`XWEntry::AreTownsfolk`，现算） */
	FCityHandle BirthCity;

	/** 角色词条：写入型的 Id（`PersonaTags.csv`），出身、随机 12 岁那年抽，后天到了就加；现算型（恩赐、熟手、异化）不存这里 */
	TArray<FName> PersonaTags;
	/** 抽过出身和随机了没有（开局就成年的人第一个年头抽） */
	bool bPersonaRolled = false;

	/** 跨回合目的地（「前往」令）：每回合开头接着走，到了 / 走不了 / 看见敌人 / 进了交战就清掉；INDEX_NONE = 没有 */
	int32 MoveGoal = INDEX_NONE;

	/** 待命（「待命」令）：原地待着、不算「有人没命令」；回合开头看见敌人 / 进了交战 / 倒下 / 不在地图上就解除，下了别的个人指令也解除 */
	bool bStandby = false;

	/** 主角：犹格·索托斯析出的一份特质活化而成；`XWYogStart` 生成时打上。占犹格途径的准神名额，能力见 `World/ProtagonistAbilities.h` */
	bool bProtagonist = false;
	/** 神授：主角神授了他，玩家直接操控（个人指令照主角那样下，一个人的事不花精力、不判听令）；他不再跑自己的 AI，交战轮到他等玩家 */
	bool bGranted = false;
	/** 锁岗（神授的一种）：城里自动排岗不动他，一直在现在这块地或这个专家岗上 */
	bool bPostLocked = false;
	/** 术式被封（主角的禁制）：装不上术式、不选神赐；主角开局打上，解封时清掉 */
	bool bSkillsSealed = false;

	/** 折寿（年）：永久减掉的寿命，`XWAging::GetLifespan` 减它 */
	float LifespanLost = 0.0f;

	/** 经历账本，见 `Entity/ExperienceTypes.h`、`World/Experience.h` */
	FExperienceLog Experiences;

	// 这个人身上的东西归全局道具表管（`XWItems::GetContainedBy(World, Who, Out)`）：东西归世界所有、人只是它的位置，所以他死了东西掉得下来。

	/**
	 * 每一段晋升走的是哪条途径，下标即序列层级。
	 * 跨途径晋升（只许相邻途径）要靠它判；这段历史事后补不回来，所以从出生就存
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

	/** 术式槽 1 ~ 4，存术式 Id，None = 空。规则在 `World/SkillSlots.h` */
	static constexpr int32 SkillSlotCount = 4;
	FName SkillSlots[SkillSlotCount];

	/** 天使绑的构筑神迹（一名天使对应一座；晋升时绑，死了或掉阶就没了；空 = 没绑） */
	FName BoundWonder;

	/** 天使的异化：按哪条途径长的（`Mutations.csv` 的一行；四维走效果骨架）；空 = 没有 */
	FName Mutation;
	/** 异化的二级、三级词条（`Affix.*`），战斗里和装备词条一样当被动读 */
	TArray<FName> MutationAffixes;

	/**
	 * 恩赐：身上常驻的效果 Id（`SkillEffects.json` 里的 `Boon.*`），读法与被动术式相同（四维、伤害、进战）。
	 * 只是缓存：数据在关系网络（被注视、注视度），由 `XWGaze::RefreshBoons` 算出来；不进存档，读档后重算
	 */
	TArray<FName> Boons;

	/** 装备槽：武器 / 防具，下标同 `EEquipSlot`。道具本身的位置是「穿在他身上」。规则在 `World/Equipping.h` */
	static constexpr int32 EquipSlotCount = 2;
	FItemHandle EquipSlots[EquipSlotCount];

	/** 身上装备的四维加值合计（最终值、不乘成长），穿脱时由 `XWEquip` 重算；按 EAttribute 下标 */
	float EquipBonus[(int32)EAttribute::Num] = {};

	/** 身上装备的词条（`SkillEffects.json` 的 `Affix.*`），穿脱时由 `XWEquip` 重算；战斗里当被动读 */
	TArray<FName> GearAffixes;

	/** 效果骨架给的四维加值（`Attr.*`，人的效果）。缓存，不存档：`XWModifiers::RefreshAttributeBonuses` 每回合开头、换体制、读档后重算 */
	float ModifierAttrBonus[(int32)EAttribute::Num] = {};

	/** 有效四维 = 底值 + 装备 + 效果骨架 + 被动术式 + 恩赐。所有读四维的地方都走这里，底值 `Attributes` 只在晋升 / 成长时改 */
	float GetEffectiveAttribute(EAttribute A) const
	{
		return Attributes.Get(A) + EquipBonus[(int32)A] + ModifierAttrBonus[(int32)A] + XWSkillEffects::GetPassiveAttributeBonus(SkillSlots, SkillSlotCount, A)
			+ XWSkillEffects::GetPassiveAttributeBonus(Boons.GetData(), Boons.Num(), A);
	}

	/**
	 * 单独指派给这个人的途径（亚当一脉由 `World/Adam` 写）；空 = 跟着他信的神走，那是常态。
	 * 要问一个人实际走哪条途径用 `XWSequence::GetPathwayOf()`，别直接读这个字段——直接读会把绝大多数人读成没有途径
	 */
	FName AssignedPathway;

	/**
	 * 他自己信的那位神（主信）。
	 *
	 * 信仰挂在人身上，是因为还没建城、城被打光的人也要问得出途径（否则修炼不了、也重建不了文明）。
	 * 途径的来源按优先级（`XWSequence::GetPathwayOf`）：① `AssignedPathway` ② 主信 ③ 他的文明主神（他自己谁也不信时兜底）。
	 * 个人在前、文明在后：一国可以信几位神，人各走各的途径，组队才不会全员同一套术式。
	 *
	 * 这里是信仰度的缓存：对每位神的信仰度存在关系网络里（立场模块），这里只记「信仰度最高且 ≥ 50 的那位」；空 = 谁也不信。
	 * 只许 `XWStances::SetBelief` 写（`Scripts/check_maingod.py` 守着，提交前检查），读的地方照常读。
	 */
	FGodHandle MainGod;

	/** 他是开国者的话，选好的城址（`XWCivBirth::ChooseFounderSite`）：先走过去、到了才建城；INDEX_NONE = 不是开国者（绝大多数人） */
	int32 FounderSite = INDEX_NONE;

	/** 开国者等外人让出城址已等了几回合 */
	int32 FounderWaitTurns = 0;

	/** 准神的神话生物形态展开着：战斗面板整体乘 `MythicFormMultiplier`（`XWCombatStats`）；每回合烧掉他自己的理性（回犹格池），烧光自动收起（`XWSequence::TickMythicForms`） */
	bool bMythicFormActive = false;

	// --- 伤兵与重伤 ---
	//
	// 血就是当前神性 `BoundReason`，血上限是 `GetDivinityCeiling`（`XWCombatStats::GetStatsFor`）。
	// 血 ≤ 0 是重伤不是死：会自愈站起来，也可以被处置（`XWCombat::Execute`），那才是死。

	/**
	 * 伤兵池：掉下去的兵力里还捞得回来的那份。
	 * 掉血的 `Combat.WoundedRatio` 进这里，其余直接阵亡、只能靠征兵补；交战中每个世界回合乘 `Combat.WoundedDecayPerTurn`，拖久了伤兵也变阵亡。
	 * 恢复只能从这里捞：恢复 = min(理论量, 伤兵池, 血上限 − 当前血)，所以早救有用
	 */
	float WoundedTroops = 0.0f;

	/** 本回合还能攻击几次（每回合开始重置成 `Combat.AttacksPerTurn`，术式可以再加） */
	int32 AttacksLeft = 0;

	/** 最后一次交手（打人或被打）的世界回合；从没交过手是 INDEX_NONE */
	int32 LastEngagedTurn = INDEX_NONE;

	/** 倒下（重伤）的世界回合；没倒下是 INDEX_NONE。满 `Combat.DownedDeathTurns` 回合直接死 */
	int32 DownedTurn = INDEX_NONE;

	/**
	 * 重伤：倒下了，但还活着。
	 * 不能移动、不能上岗、不能攻击；可以被喂神性；不占格，敌人走得进来；还能被打（处置）。
	 * 「不占格」和「打赢占格」配套：赢家正因此走得进来，「走到倒下的人身上」就是补刀的动作
	 */
	bool bIncapacitated = false;

	/** 他倒下了吗——倒下 ≠ 死 */
	bool IsIncapacitated() const { return bIncapacitated; }

	/**
	 * 他此刻站得起来吗（能移动、能攻击、能上岗、占格）。
	 * 问「这个人还算不算一个活动单位」就用这个，别到处写 `!bIncapacitated`，漏一处就是个静默的洞
	 */
	bool IsStanding() const { return !bIncapacitated; }

	/** 每回合的移动力上限（造人时按参数给） */
	float MaxMovement = 2.0f;

	/** 本回合剩余移动力 */
	float MovementLeft = 0.0f;

	bool IsOnMap() const { return State == EPersonState::OnMap && TileIndex != INDEX_NONE; }

	/**
	 * 这是不是神格的人（`Rank == God`，序列刻度的顶端，战斗按序列差算时要用到）。
	 * 遍历的排除条件请走 `Entity/UnitQuery.h` 的 `XWUnits::FUnitFilter`，别各处手写 `Rank == ESequenceRank::God`
	 */
	bool IsAvatar() const { return Rank == ESequenceRank::God; }

	/** 存档（`Private/Entity/PersonTypes.cpp`）：字段顺序就是存档格式，加字段只往末尾加、升存档版本 */
	friend XWCORE_API FArchive& operator<<(FArchive& Ar, FPerson& Person);
};
