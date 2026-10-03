// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * ⭐⭐⭐ 编年史（M8.5）—— **一份可读的历史**
 * ============================================================================
 *
 * 【⚠️⚠️ 这是 M8 目标的另一半】
 *
 *   > 「8 个 AI 自己跑完 300 回合，⭐⭐ **产出一份可读的历史**」
 *
 *   ⭐ 前一半在跑了。⚠️ 而在 M8.5 之前，后一半**完全没有** ——
 *      有的只是观测层的六十多栏数字 + 散落的 `UE_LOG`。
 *   ⭐⭐ 那是**给开发看的**，不是玩家最后带走的东西。
 *
 * 【⭐⭐⭐ 存**结构化参数**，不存拼好的句子】（2026-09-08 用户定：② 乙）
 *
 *   ⚠️ 存成品中文句子的话，⭐ 面板能用，
 *      ⚠️⚠️ 而 M10 的 LLM 拿到的是一句**写死的话** —— 它只能转述。
 *
 *   ⭐ 存参数之后，同一条记录有两个出口：
 *
 *     ⭐ 面板  →  「第 312 回合  克图格亚陨落 —— 弑神者：无面者」
 *     🔗 M10   →  ⭐⭐ 让那位神**用它自己的语气**讲这件事
 *                 ⚠️ 一个疯到 0 档的旧日和一位古神，说法完全不同（M6.2 语言五阶）
 *
 * 【⚠️⚠️ 名字要**当场快照**】
 *
 *   ⭐ 神会陨落、文明会解散、人会死 —— ⚠️ 句柄迟早指向空。
 *   ⭐⭐ 而历史里那句「克图格亚陨落」**不能因为它死了就显示不出来**。
 *      ⚠️ 所以名字在**记录的那一刻**就存下来，不靠事后回查。
 *
 * 【⭐ 记什么 / 不记什么】（2026-09-07 用户定）
 *
 *   ✅ 神的状态变化 / 文明生灭 / 城市易主 / 神死 / 准神诞生 /
 *      屏障 / 大规模失控
 *   ❌ 每回合的产出、每一次采集 —— ⚠️ **那是流水账，不是历史**
 * ============================================================================
 */


/** ⭐ 一条记录属于哪一类 */
enum class EChronicleKind : uint8
{
	/** ⭐ 建城 */
	CityFounded = 0,

	/** ⭐⭐ 城易主 —— ⚠️ 人跟着城走 */
	CityCaptured,

	/** ⭐ 新文明诞生（无主之城信奉 / 无主之地建国） */
	CivilizationBorn,

	/** ⚠️ 文明覆灭 —— ⭐ 人死完了 */
	CivilizationFell,

	/** ⭐⭐ 旧日晋升古神 */
	GodAscended,

	/** ⭐⭐⭐ 神死 —— ⚠️ 带弑神者 */
	GodFell,

	/** ⭐⭐ 犹格撤去屏障 */
	BarrierLifted,

	/** ⭐⭐ 准神诞生 */
	QuasiGodRose,

	/** ⭐ 准神登临神位 —— ⚠️ 成为旧日 */
	QuasiGodAscended,

	/** ⭐ 一个文明改了主意（M8.2 的战略层） */
	StrategyChanged,

	/** 宣战（外交 w2）：Civ 宣战方、OtherCiv 被宣战方；Count：0 正式宣战、1 突袭宣战、2 圣战。w3 的关系值会读它 */
	WarDeclared,

	/** 议和（外交 w2）：Civ 提议方、OtherCiv 同意方 */
	PeaceMade,

	Num
};

XWCORE_API const TCHAR* GetChronicleKindName(EChronicleKind Kind);


/**
 * ⭐⭐ 一条编年史 —— ⚠️ **参数**，不是句子。
 *
 * ⭐ 各字段按类别取用：⚠️ 不是每一类都用得上每一个。
 */
struct FChronicleEntry
{
	int32 Turn = 0;

	EChronicleKind Kind = EChronicleKind::CityFounded;

	/** ⭐ 主角（文明 / 神 / 城 / 人）—— ⚠️ 可能已经不存在了 */
	FCivilizationHandle Civ;
	FCivilizationHandle OtherCiv;
	FGodHandle God;
	FCityHandle City;
	FPersonHandle Person;

	/**
	 * ⚠️⚠️ **当场快照的名字** —— ⭐ 句柄会失效，名字不会。
	 *
	 * ⭐⭐ 「克图格亚陨落」这句话不能因为它死了就显示不出来。
	 */
	FString SubjectName;
	FString OtherName;

	/** ⭐ 数量（神性 / 人数 / 特质份数…）—— ⚠️ 按类别解释 */
	float Amount = 0.0f;
	int32 Count = 0;

	friend FArchive& operator<<(FArchive& Ar, FChronicleEntry& E)
	{
		Ar << E.Turn;
		Ar << E.Kind;
		Ar << E.Civ;
		Ar << E.OtherCiv;
		Ar << E.God;
		Ar << E.City;
		Ar << E.Person;
		Ar << E.SubjectName;
		Ar << E.OtherName;
		Ar << E.Amount;
		Ar << E.Count;
		return Ar;
	}
};


/**
 * ⭐⭐ 一局的编年史。
 *
 * ⭐ 2026-09-08 用户定（① 甲）：**全留 + 进存档** ——
 *    ⚠️ 它与决策记录不同：⭐ 决策记录是**过程**（留 20 回合、不进存档），
 *    ⭐⭐ 编年史是**产出物**，玩家最后带走的就是它。
 *
 * ⏳ 量级：600 回合的大事约几百条 —— ⭐ 很小。
 * 🔗 ⚠️ 整世界的存档入口还没接，⭐ 这里先把字段级序列化写好。
 */
class XWCORE_API FChronicle
{
public:
	void Record(FChronicleEntry&& Entry) { Entries.Add(MoveTemp(Entry)); }

	int32 Num() const { return Entries.Num(); }
	void Reset() { Entries.Reset(); }

	const TArray<FChronicleEntry>& GetEntries() const { return Entries; }

	/** ⭐ 某一类有几条 —— ⚠️ 观测层用 */
	int32 CountOf(EChronicleKind Kind) const;

	friend FArchive& operator<<(FArchive& Ar, FChronicle& C)
	{
		Ar << C.Entries;
		return Ar;
	}

private:
	// ⚠️ 按记录顺序（回合升序）—— ⭐ 遍历确定性靠的就是它
	TArray<FChronicleEntry> Entries;
};


namespace XWChronicle
{
	// ⚠️⚠️ `Describe()` 已删（2026-09-21 NB.3，用户定）——
	//    ⭐ 那 11 条句子**作废**，不是换个地方放：用户原话是
	//    「NB.3 删掉编年史的句子就行了，不用搬进去，我之后会重做」。
	//
	// ⚠️⚠️ ⭐⭐ **编年史现在没有任何显示出口** —— 记还在记、进存档，
	//    但没有任何一处把它画给人看。⭐ 已挂起（见重构日志挂起总表）。
	// ⭐ `GetChronicleKindName()` 保留 —— ⚠️ 它是**枚举的名字**，不是句子。

	/** ⭐ 记一条 —— ⚠️ 名字在这一刻快照 */
	XWCORE_API void Note(FXWWorld& World, FChronicleEntry&& Entry);

}
