// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/PersonTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 文明
 * ============================================================================
 *
 * 【文明本身没有任何差异】（设计文档架构原则 2）
 *
 *     文明 = 通用容器（无任何独特性）
 *       ├── 信奉的神        ← 全部差异化来源
 *       ├── 非凡单位们      ← 行为与性格差异
 *       └── LLM 人格向量
 *
 *   所以这里**没有"文明特性"字段** —— 那一整块被删掉了。
 *   需要的是神明特性系统，而神是会转变的（旧日 → 古神），
 *   所以文明的特性也是会变的。
 *
 * 【神与文明的关系】（设计文档 L1-0；⭐⭐ XY-1 于 2026-09-21 放开）
 *   神是持久实体，独立于文明存在。
 *
 * ```
 * 主信仰   PrimaryGod  ↔  FGod::PrimaryBeliever      ⭐ 1:1，**排他**
 * ⚠️ 2026-09-23：次信仰整个删除 —— ⭐ `Gods` 现在**至多一个元素**。
 * ```
 *
 *   ⚠️ 排他的是**建文明的那个位置**（用户 2026-09-21：「主信仰建立文明
 *      具有排他……其他人只能主信仰其他神建立城市和文明」），
 *      ⭐ 而不是"一位神只能被一个文明信"。
 *   ⭐ 主信仰位可以「无主」一段时间，之后被新诞生的文明重新信奉 ——
 *      ⚠️ 2026-09-23：次信仰已删，所以「无主」只看主信仰那一个位置。
 * ============================================================================
 */

// ⚠️ FXWGodTag / FGodHandle 已挪到 Entity/EntityHandles.h（M6.1）——
//    神是一等实体，会被多个头文件引用，留在这里会长出循环。


/** 一张术式图纸（ER-6-11a）。规则见 `World/SkillResearch.h` */
struct FSkillBlueprint
{
	/** 中立构筑池的术式 Id（`NeutralSkills.csv`） */
	FName Skill;
	bool bUnlocked = false;

	friend FArchive& operator<<(FArchive& Ar, FSkillBlueprint& Blueprint)
	{
		Ar << Blueprint.Skill;
		Ar << Blueprint.bUnlocked;
		return Ar;
	}
};


/**
 * 和另一个文明之间的一条外交关系（外交 w1 / w2，`World/Diplomacy.h`）。
 * 双方各存一份：State、SinceTurn、TruceUntil、bSurprise 两边一致；bDeclaredByUs、PeaceOfferTurn 各看各的。
 * 和平就是不记——所以这里永远不会出现 State = 和平。
 */
struct FDiplomaticTie
{
	/** `EDiplomaticState` */
	uint8 State = 0;

	/** 进入这一档的回合（正式宣战看戒备满没满几回合） */
	int32 SinceTurn = 0;

	/** 停战期（议和后的戒备）到这一回合为止：期间不能宣战，到了自动回和平；INDEX_NONE = 不是停战 */
	int32 TruceUntil = INDEX_NONE;

	/** 交战时：这场仗是不是我方宣的（厌战只算宣战的一方） */
	bool bDeclaredByUs = false;

	/** 交战时：是不是突袭宣战 */
	bool bSurprise = false;

	/** 交战时：是不是圣战（厌战减半；外交 w2b） */
	bool bHolyWar = false;

	/** 我方向对方提议议和的回合；INDEX_NONE = 没提 */
	int32 PeaceOfferTurn = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FDiplomaticTie& T)
	{
		Ar << T.State;
		Ar << T.SinceTurn;
		Ar << T.TruceUntil;
		Ar << T.bDeclaredByUs;
		Ar << T.bSurprise;
		Ar << T.PeaceOfferTurn;
		Ar << T.bHolyWar;   // 外交 w2b —— 61 → 62
		return Ar;
	}
};

/**
 * 关系值的记账部分（外交 w3，`World/Diplomacy.h` 的 `EOpinionSource` 前 4 项）：发生一次记一笔，和平 / 戒备时每回合回落、交战时不回落。
 * 按类分开存，所以「他为什么讨厌我」能逐条看到。
 */
struct FOpinionMemory
{
	static constexpr int32 Num = 10;   // + 剧情里的事（玩家介入 A-3g）   // 对我宣战 · 对别国宣战 · 占了我的城 · 和我议和 · 和我做过交易 · 对我违约 · 向我索要 · 拒绝我的索要（后 4 类 w4）

	float Values[Num] = {};

	friend FArchive& operator<<(FArchive& Ar, FOpinionMemory& M)
	{
		for (float& V : M.Values) { Ar << V; }
		return Ar;
	}
};

/** 交易清单里的一项（外交 w4，`World/Diplomacy.h` 的 `EDealItemKind`） */
struct FDealItem
{
	/** `EDealItemKind` */
	uint8 Kind = 0;
	/** 金币 / 每回合金币 / 资源份数 */
	float Amount = 0.0f;
	/** 资源 Id / 图纸的术式 Id */
	FName Id;
	/** 物品（安抚物、装备、宝图、特质） */
	FItemHandle Item;
	/** 城市 */
	FCityHandle City;
	/** 城市：跟着城走的人（其余当场迁到给出方最近的城） */
	TArray<FPersonHandle> Stay;

	friend FArchive& operator<<(FArchive& Ar, FDealItem& D)
	{
		Ar << D.Kind;
		Ar << D.Amount;
		Ar << D.Id;
		Ar << D.Item;
		Ar << D.City;
		Ar << D.Stay;
		return Ar;
	}
};

/** 一份挂着的交易提议（外交 w4）：记在提议方身上，按对方文明索引；每两国每个方向同时只挂一份 */
struct FDealOffer
{
	/** 提议方给对方的 */
	TArray<FDealItem> Gives;
	/** 提议方要对方给的 */
	TArray<FDealItem> Wants;
	/** 提议的回合（过期看它） */
	int32 Turn = 0;
	/** 是索要（只有 Wants） */
	bool bDemand = false;

	friend FArchive& operator<<(FArchive& Ar, FDealOffer& O)
	{
		Ar << O.Gives;
		Ar << O.Wants;
		Ar << O.Turn;
		Ar << O.bDemand;
		return Ar;
	}
};

/** 一条 30 回合协议（外交 w4）：记在给出方身上 */
struct FDealAgreement
{
	FCivilizationHandle Receiver;
	/** `EDealItemKind`：只有每回合金币、承诺不对我传教 */
	uint8 Kind = 0;
	float Amount = 0.0f;
	/** 到这一回合为止（不含） */
	int32 UntilTurn = 0;

	friend FArchive& operator<<(FArchive& Ar, FDealAgreement& A)
	{
		Ar << A.Receiver;
		Ar << A.Kind;
		Ar << A.Amount;
		Ar << A.UntilTurn;
		return Ar;
	}
};

struct FCivilization
{
	/** 文明名。⚠️ 当前是占位生成器产出的 */
	FString Name;

	/**
	 * ⭐⭐⭐ **主信仰**（XY-1，2026-09-21 改名；原名 `God`）。
	 *
	 * ⭐ 它是文明**诞生时**信的那位，决定：
	 *    文明的身份 · 文明的名字（XY-8 古文明名表） · `Pathway` 那一条。
	 *
	 * ⚠️⚠️ 改名是**故意让编译器报错**的 —— 多信仰上线后
	 *    「这个文明信的神」不再是一个答案，⭐ 每一处读它的代码都得重看一眼
	 *    自己要的到底是「主神」还是「全部所信」。
	 *
	 * ⚠️ 它**排他**：一位神至多被一个文明当主信仰（`FGod::PrimaryBeliever`）。
	 *    ⭐ 用户 2026-09-21：「主信仰建立文明具有排他，例如信仰 1 的人首先
	 *       建立文明，那其他人只能主信仰其他神建立城市和文明」。
	 */
	FGodHandle PrimaryGod;

	/**
	 * ⭐⭐ 这个文明信的**全部**神（XY-1，2026-09-21 新增）。
	 *
	 * ```
	 * Gods[0]      ⭐ 恒等于 PrimaryGod —— 由 FGodRegistry 维护，别手写
	 * ⚠️ 2026-09-23：次信仰已删 —— `Gods` 至多一个元素，恒等于 `PrimaryGod`。
	 * ```
	 *
	 * 【⭐⭐ 它存在的全部理由：**BD**】
	 *
	 *   > 用户 2026-09-21：「一个文明应该可以有多信仰，因为**单信仰会造成
	 *   >   单途径**，单途径的话是**没法进行 BD** 的，组队会有那种
	 *   >   **三个人都是同样的主技能领域**的情况出现」
	 *
	 *   ⭐ 每多一位神 → `UnlockedPathways` 多一条 → 城里能建那条途径的
	 *      特色区域 → ⭐⭐ 能养出**主技能与领域都不同**的人。
	 *
	 * ⚠️⚠️ 但光有这个数组**解决不了任何问题** —— 人走哪条途径由
	 *    `FXWWorld::GetPathwayOf` 决定，⭐ 而那一处要 XY-2 把优先级反转成
	 *    「**个人信仰 > 文明主神**」之后，同文明的人才会真的分叉。
	 *
	 * ⏳ **谁往里加**：用户明说在**建筑体系**线做，本线只备好结构与进出口。
	 */
	TArray<FGodHandle> Gods;

	/** ⭐ 这个文明信这位神吗（主信或次信都算） */
	bool BelievesIn(FGodHandle InGod) const
	{
		return InGod.IsSet() && Gods.Contains(InGod);
	}

	/** 起始格（M2 有城市之后，这里会变成首都引用） */
	int32 StartTile = INDEX_NONE;

	/**
	 * ⭐⭐⭐ **它曾经有过城吗**（M8.6-5，2026-09-09）。
	 *
	 * 【⚠️ 为什么需要这一位】
	 *
	 *   ⭐ 用户定：「有了城才称得上文明」—— 反面是「**丢光城就不再是文明**」。
	 *   ⚠️⚠️ 而「城数 == 0」有**两种含义**，两种长得一模一样：
	 *
	 *     ⭐ **战败**    —— 曾经有城，被打没了   → 解散，人变回个人信徒
	 *     ⏳ **还没建**  —— 直开局造出来的过渡态 → ⚠️ 不该解散
	 *
	 *   ⭐⭐ 「战败」的定义本来就是「**曾经有、现在没了**」。
	 *
	 * ⚠️ 一旦置 true 就**不再变回 false** —— 它记的是历史，不是状态。
	 */
	bool bEverHadCity = false;

	/**
	 * ⏳ 它现在欠着债吗（M8.7-R）—— ⚠️ 只为**日志去重**，不参与任何判定。
	 *
	 * ⭐ 强拆关掉之后国库会一直往负数走，⚠️ 每回合都喊一遍就成了刷屏。
	 */
	bool bInGoldDebt = false;

	/** 这个文明的所有人 */
	TArray<FPersonHandle> People;

	/** 万神殿信条：每层选定的那一条（空 = 还没选；选定不能换；ER-6-11f，`World/Creeds.h`） */
	FName Creeds[7];

	/** 本文明到过的最高序列（只升不降；信条层 2~7 的解锁看它；ER-6-11g d） */
	ESequenceRank PeakRank = ESequenceRank::Mortal;

	/** 神迹闯关进度：神迹 Id → 过了几关（关数 = 档 + 1 就是通关；远古收尾盘点 R2） */
	TMap<FName, int32> LandmarkTrials;

	/** 神迹术式：先通关神迹拿到的 S / A（武将自带池，`SignatureSkills.csv`）。效果只是文字，中阶往上的槽才用得上（旧 H-96；玩家介入 B-c） */
	TArray<FName> LandmarkSkills;

	/** 玩家点了「先不管」的事件（`FPlayerEvent::PutOffKey`）：从挡回合降成提醒，情况变了 key 就跟着变（玩家介入 B-d） */
	TArray<FString> PutOffEvents;

	/** 外交关系：对方文明 → 这条关系（没记 = 和平；双方各记一份；外交 w1 / w2，`World/Diplomacy.h`） */
	TMap<FCivilizationHandle, FDiplomaticTie> Relations;

	/** 厌战：宣战时一次性涨、自己宣的仗每打一回合涨、没有自己宣的仗时回落；本国每座城每回合忠诚度扣这么多（外交 w2） */
	float WarWeariness = 0.0f;

	/**
	 * 信仰摩擦：对方文明 → 本国对它攒下的摩擦（外交 w2b）。对方的神在本国城里的信众、对方在本国城传教的人、
	 * 本国因对方的神动荡的城，每回合往上加，再按比例回落。过第一道线自动戒备、在线上解不了戒备；过第二道线本国的王能宣圣战。
	 */
	TMap<FCivilizationHandle, float> FaithFriction;

	/** 关系值的记账部分：对方文明 → 本国对它记下的几笔（外交 w3）。现状部分每次现算，不存 */
	TMap<FCivilizationHandle, FOpinionMemory> OpinionMemory;

	/** 本国派了代表团的文明（外交 w3）。两国开战就撤回 */
	TSet<FCivilizationHandle> DelegationsSent;

	/** 本国挂着的交易提议：对方文明 → 提议（外交 w4） */
	TMap<FCivilizationHandle, FDealOffer> DealOffers;

	/** 本国作为给出方的 30 回合协议（外交 w4）。两国开战就作废 */
	TArray<FDealAgreement> Agreements;

	/** 王定的方针（AI g5d，`AI/Directions.csv` 的 Id，最多「方针最多几条」条）：本国规则兜底的权重、阈值按它调；空 = 不调 */
	TArray<FName> Directions;
	/** 方针定下的回合 */
	int32 DirectionTurn = 0;

	// --- ⭐ 途径（设计文档 L5-1）------------------------------------------
	//
	// ⚠️⚠️ 原先这里写的是「神 : 途径 : 文明 = 1 : 1 : 1」。
	//    ⭐ XY-1 之后只剩前两项还成立：**神 : 途径 仍是 1:1**，
	//       ⚠️ 而「文明」那一项放开了 —— 一个文明可以信多位神。
	//
	// ⚠️ 用 FName 而不是枚举：神与途径的内容要到 M6 才定。
	//    用枚举的话每加一个神都得改 XWCore 的头文件，
	//    而且存档里存的是数值，中间插一个就全错位。
	//    FName 让"有哪些途径"成为纯数据。

	/** 本文明那位神的途径。⏳ M4 才会真正填上内容 */
	FName Pathway;

	/**
	 * ⭐⭐ 已解锁的途径 —— 决定这个文明能建哪些**特色区域**。
	 *
	 * ⭐⭐ **每信一位神就多一条**（XY-1，2026-09-21）——
	 *    由 `FGodRegistry` 在绑主信仰时维护，⚠️ 别手写。
	 *
	 * ⚠️⚠️ 原先这里写着「AI 文明**永远只有自己那一条**（单途径角色）」，
	 *    ⭐ 那条已随多信仰**作废**：用户 2026-09-21 指出它正是
	 *    「组队三人同主技能同领域」的成因，多信仰就是来解它的。
	 *
	 * ⏳ 玩家还可以用犹格的权柄学会别神的途径 —— ⭐ 造哪几个特色区域 =
	 *    能培养出什么角色。
	 *
	 * ⚠️ 而单城的区域名额极紧，每多要一条途径就要挤掉一个产出区域。
	 *    这正是 BD 玩法的取舍所在。
	 */
	TArray<FName> UnlockedPathways;

	/** ⭐ 三棵树的进度（M4） */
	FCivilizationProgress Progress;

	/** ⭐ 政体与插着的政策卡（M4.5） */
	FCivilizationPolicies Policies;

	/**
	 * ⭐ 资源存量（L0-4 定的**存量积累制**，M5.1）：资源 Id → 份数。
	 *
	 * 本城领土内、已改良、看得见的资源格，每回合按 `Resources.csv` 的 `StockpilePerTurn` 往这里加。
	 * 战略资源与奇珍都存在这里（2026-09-27 ER-6-11c b：奇珍也按份存，原名 `StrategicStockpile`）。
	 * 花在装备打造上（ER-6-11c）。
	 */
	TMap<FName, float> ResourceStockpile;

	float GetStockpile(FName ResourceId) const
	{
		const float* Found = ResourceStockpile.Find(ResourceId);
		return Found ? *Found : 0.0f;
	}

	// --- ⭐ 国库（照文明6：金币/信仰/科技/文化跨城通用）------------------
	//
	// ⚠️ 食物与生产力**不在这里** —— 它们是城市级的
	//    （存粮推增长、生产力推队列），跨城不通用。
	//    把它们也塞进国库会得到"一座城的粮食喂另一座城"这种错误行为。

	/**
	 * 累积的国库/进度。只有 金币/科技/文化/信仰/神性 这几轴会累积。
	 *
	 * ⭐ 神性在这里 —— 但它是**拿来造人的**，不是拿来堆产出的（L2-6）。
	 */
	FYields Treasury;

	float GetTreasury(EYieldType Yield) const { return Treasury.Get(Yield); }

	/**
	 * 通用点数库（ER-6-11a）：点数 Id → 存量。各城建筑的每回合点数（`Buildings.csv` 的 Points 栏）进这里。
	 * 现在只有 SkillResearch 有人花（`World/SkillResearch.h`）；别的点数先攒着。
	 */
	TMap<FName, float> Points;

	/** 术式图纸，按抽到先后排（ER-6-11a）。解开后图纸还在 */
	TArray<FSkillBlueprint> SkillBlueprints;

	bool HasPathway(FName InPathway) const
	{
		return !InPathway.IsNone() && UnlockedPathways.Contains(InPathway);
	}

	friend FArchive& operator<<(FArchive& Ar, FCivilization& Civ)
	{
		Ar << Civ.Name;
		// ⚠️⚠️ XY-1（2026-09-21）：`God` 改名 `PrimaryGod` 并新增 `Gods` ——
		//    ⭐ **存档布局变了**，SaveStateVersion 7 → 8。
		Ar << Civ.PrimaryGod;
		Ar << Civ.Gods;
		Ar << Civ.StartTile;
		Ar << Civ.bEverHadCity;   // ⭐ M8.6-5 —— ⚠️ 记的是历史，不是状态
		Ar << Civ.People;
		Ar << Civ.Treasury;
		Ar << Civ.Pathway;
		Ar << Civ.UnlockedPathways;
		Ar << Civ.Progress;
		Ar << Civ.Policies;
		XWArchive::SerializeSorted(Ar, Civ.ResourceStockpile);
		XWArchive::SerializeSorted(Ar, Civ.Points);   // ⭐ 2026-09-27（ER-6-11a）
		Ar << Civ.SkillBlueprints;
		for (FName& Creed : Civ.Creeds) { Ar << Creed; }   // ⭐ 2026-10-01（ER-6-11f a）—— 47 → 48
		{
			uint8 Peak = (uint8)Civ.PeakRank;   // ⭐ 同日（ER-6-11g d）—— 55 → 56
			Ar << Peak;
			Civ.PeakRank = (ESequenceRank)Peak;
		}
		XWArchive::SerializeSorted(Ar, Civ.LandmarkTrials);   // ⭐ 2026-10-02（R2）—— 57 → 58
		XWArchive::SerializeSorted(Ar, Civ.Relations);        // ⭐ 同日（外交 w1）—— 59 → 60；w2 换成 FDiplomaticTie —— 60 → 61
		Ar << Civ.WarWeariness;                               // ⭐ 同日（外交 w2）—— 60 → 61
		XWArchive::SerializeSorted(Ar, Civ.FaithFriction);    // ⭐ 2026-10-03（外交 w2b）—— 61 → 62
		XWArchive::SerializeSorted(Ar, Civ.OpinionMemory);    // ⭐ 同日（外交 w3）—— 62 → 63
		XWArchive::SerializeSorted(Ar, Civ.DelegationsSent);  // ⭐ 同日（外交 w3）—— 62 → 63
		XWArchive::SerializeSorted(Ar, Civ.DealOffers);       // ⭐ 同日（外交 w4）—— 63 → 64（FOpinionMemory 也从 4 类变 8 类）
		Ar << Civ.Agreements;                                 // ⭐ 同日（外交 w4）—— 63 → 64
		Ar << Civ.Directions;                                 // ⭐ 2026-10-06（AI g5d）—— 66 → 67
		Ar << Civ.DirectionTurn;
		Ar << Civ.LandmarkSkills;                             // ⭐ 2026-10-10（玩家介入 B-c）—— 81 → 82
		Ar << Civ.PutOffEvents;                               // ⭐ 同日（玩家介入 B-d）—— 82 → 83
		return Ar;
	}
};
