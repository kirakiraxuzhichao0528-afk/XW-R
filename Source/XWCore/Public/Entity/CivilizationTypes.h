// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/EntityHandles.h"
#include "Progress/CivilizationProgress.h"
#include "World/RegimeTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 文明
 * ============================================================================
 *
 * 【文明本身没有任何差异】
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
 * 【神与文明的关系】
 *   神是持久实体，独立于文明存在。
 *
 * ```
 * 主信仰   PrimaryGod  ↔  FGod::PrimaryBeliever 1:1，**排他**
 * 没有次信仰 —— `Gods` **至多一个元素**。
 * ```
 *
 *   ⚠️ 排他的是**建文明的那个位置**（「主信仰建立文明具有排他……
 *      其他人只能主信仰其他神建立城市和文明」），
 * 而不是"一位神只能被一个文明信"。
 * 主信仰位可以「无主」一段时间，之后被新诞生的文明重新信奉。
 * ============================================================================
 */

// FXWGodTag / FGodHandle 在 Entity/EntityHandles.h ——
//    神是一等实体，会被多个头文件引用，放在这里会长出循环。


/** 本国会的一条构筑术式（名字沿用「图纸」；拿到就会）。规则见 `World/SkillResearch.h` */
struct FSkillBlueprint
{
	/** 中立构筑池的术式 Id（`NeutralSkills.csv`） */
	FName Skill;
	/** 用抄本得来的：不能再抄 */
	bool bFromCopy = false;

	friend FArchive& operator<<(FArchive& Ar, FSkillBlueprint& Blueprint)
	{
		Ar << Blueprint.Skill;
		Ar << Blueprint.bFromCopy;
		return Ar;
	}
};


/**
 * 和另一个文明之间的一条外交关系（`World/Diplomacy.h`）。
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

	/** 交战时：是不是圣战（厌战减半） */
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
		Ar << T.bHolyWar;
		return Ar;
	}
};

/** 交易清单里的一项（`World/Diplomacy.h` 的 `EDealItemKind`） */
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

/** 一份挂着的交易提议：记在提议方身上，按对方文明索引；每两国每个方向同时只挂一份 */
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

/** 一条 30 回合协议：记在给出方身上 */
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
	/** 文明名。当前是占位生成器产出的 */
	FString Name;

	/**
	 * **主信仰**。
	 *
	 * 它是文明**诞生时**信的那位，决定：
	 *    文明的身份 · 文明的名字（古文明名表） · `Pathway` 那一条。
	 *
	 * ⚠️ 它**排他**：一位神至多被一个文明当主信仰（`FGod::PrimaryBeliever`）。
	 * 「主信仰建立文明具有排他，例如信仰 1 的人首先
	 *       建立文明，那其他人只能主信仰其他神建立城市和文明」。
	 */
	FGodHandle PrimaryGod;

	/**
	 * 这个文明信的**全部**神。
	 *
	 * ```
	 * Gods[0] 恒等于 PrimaryGod —— 由 FGodRegistry 维护，别手写
	 * 没有次信仰 —— `Gods` 至多一个元素，恒等于 `PrimaryGod`。
	 * ```
	 *
	 * 人走哪条途径由 `XWSequence::GetPathwayOf` 决定。
	 */
	TArray<FGodHandle> Gods;

	/** 这个文明信这位神吗（主信或次信都算） */
	bool BelievesIn(FGodHandle InGod) const
	{
		return InGod.IsSet() && Gods.Contains(InGod);
	}

	/** 起始格（有城市之后，这里会变成首都引用） */
	int32 StartTile = INDEX_NONE;

	/**
	 * **它曾经有过城吗**。
	 *
	 * 【为什么需要这一位】
	 *
	 * 规则：「有了城才称得上文明」—— 反面是「**丢光城就不再是文明**」。
	 *   ⚠️ 而「城数 == 0」有**两种含义**，两种长得一模一样：
	 *
	 * **战败**    —— 曾经有城，被打没了   → 解散，人变回个人信徒
	 * **还没建**  —— 直开局造出来的过渡态 → ⚠️ 不该解散
	 *
	 * 「战败」的定义本来就是「**曾经有、现在没了**」。
	 *
	 * ⚠️ 一旦置 true 就**不再变回 false** —— 它记的是历史，不是状态。
	 */
	bool bEverHadCity = false;

	/**
	 * 它现在欠着债吗 —— 只为**日志去重**，不参与任何判定。
	 *
	 * 国库会一直往负数走，每回合都喊一遍就成了刷屏。
	 */
	bool bInGoldDebt = false;

	/** 这个文明的所有人 */
	TArray<FPersonHandle> People;

	// 神迹闯关进度记在探索点上（`FExploreSite::Progress`），神迹给的 A 级构筑术式直接进术式图纸

	/** 玩家点了「先不管」的事件（`FPlayerEvent::PutOffKey`）：从挡回合降成提醒，情况变了 key 就跟着变 */
	TArray<FString> PutOffEvents;

	/** 外交关系：对方文明 → 这条关系（没记 = 和平；双方各记一份，`World/Diplomacy.h`） */
	TMap<FCivilizationHandle, FDiplomaticTie> Relations;

	// 代表团、30 回合协议在关系网络里，交易提议是文书（`XWDiplomacy::HasDelegation / GetAgreements / FindDealOffer`）


	// --- 途径 ------------------------------------------
	//
	// **神 : 途径 是 1:1**。
	//
	// 用 FName 而不是枚举：
	//    用枚举的话每加一个神都得改 XWCore 的头文件，
	//    而且存档里存的是数值，中间插一个就全错位。
	//    FName 让"有哪些途径"成为纯数据。

	/** 本文明那位神的途径 */
	FName Pathway;


	/** 三棵树的进度 */
	FCivilizationProgress Progress;

	/** 现在的政体、宗教体制与选了的方略、教义（取代政体与政令） */
	FCivilizationRegimes Regimes;

	/**
	 * 资源存量（定的**存量积累制**）：资源 Id → 份数。
	 *
	 * 本城领土内、已改良、看得见的资源格，每回合按 `Resources.csv` 的 `StockpilePerTurn` 往这里加。
	 * 战略资源与奇珍都存在这里（奇珍也按份存，原名 `StrategicStockpile`）。
	 * 花在装备打造上。
	 */
	TMap<FName, float> ResourceStockpile;

	float GetStockpile(FName ResourceId) const
	{
		const float* Found = ResourceStockpile.Find(ResourceId);
		return Found ? *Found : 0.0f;
	}

	// --- 国库（照文明6：金币/信仰/科技/文化跨城通用）------------------
	//
	// ⚠️ 食物与生产力**不在这里** —— 它们是城市级的
	//    （存粮推增长、生产力推队列），跨城不通用。
	//    把它们也塞进国库会得到"一座城的粮食喂另一座城"这种错误行为。

	// 国库的余额与流水在持有的账里（`XWHoldings`，持有者 `FHolder::Treasury`）

	/**
	 * 通用点数库：点数 Id → 存量。各城建筑的每回合点数（`Buildings.csv` 的 Points 栏）进这里。
	 * 现在只有 SkillResearch 有人花（`World/SkillResearch.h`）；别的点数先攒着。
	 */
	TMap<FName, float> Points;

	/** 术式图纸，按抽到先后排。解开后图纸还在 */
	TArray<FSkillBlueprint> SkillBlueprints;

	/** 本国活人到过亚当停生的人数（`Adam.StopAtPeople`），亚当不再给这一国生人；灭国重建是新的一国，从头再算 */
	bool bAdamDone = false;

	friend FArchive& operator<<(FArchive& Ar, FCivilization& Civ)
	{
		Ar << Civ.Name;
		Ar << Civ.PrimaryGod;
		Ar << Civ.Gods;
		Ar << Civ.StartTile;
		Ar << Civ.bEverHadCity;   // 记的是历史，不是状态
		Ar << Civ.People;
		Ar << Civ.Pathway;
		Ar << Civ.Progress;
		Ar << Civ.Regimes;
		XWArchive::SerializeSorted(Ar, Civ.ResourceStockpile);
		XWArchive::SerializeSorted(Ar, Civ.Points);
		Ar << Civ.SkillBlueprints;
		XWArchive::SerializeSorted(Ar, Civ.Relations);
		Ar << Civ.PutOffEvents;
		Ar << Civ.bAdamDone;
		return Ar;
	}
};
