// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/GodTypes.h"
#include "Entity/XWHandle.h"

/**
 * ============================================================================
 * FGodRegistry —— 神的所有权中心（M6.1）
 * ============================================================================
 *
 * ⭐⭐ 神是**一等实体**（L1-0），所以它有自己的注册表，
 *    与 FCityRegistry / FDistrictRegistry 同构。
 *
 * ⚠️ 它保证的那条一致性是：**神 ↔ 文明的双向绑定**。
 *    神知道谁在信它，文明知道自己信谁 —— 让调用方自己维护必然会漏，
 *    而漏了的症状是"这个文明的神不见了"或"一位神有两个信徒"，
 *    两者都不报错。
 *
 * 【⭐⭐ XY-1（2026-09-21）：要维护的从两个字段变成了**五个**】
 *
 * ```
 * 主信仰  FCivilization::PrimaryGod  ↔  FGod::PrimaryBeliever      ⭐ 排他
 * 次信仰  FCivilization::Gods[1..]   ↔  FGod::SecondaryBelievers   ⭐ 不排他
 * 附带    FCivilization::UnlockedPathways                          ⭐ 每信一位 +1 条
 * ```
 *
 *   ⚠️⚠️ **五个字段手写一定会漏**，所以进出口只有三个函数：
 *      `BindPrimaryFaith` / `AddSecondaryFaith` / `RemoveFaith`。
 *   ⭐ `UnlockedPathways` 由它们顺带维护 —— ⚠️ 别在别处 `Add` 途径名，
 *      那会造出「解锁了一条途径，却没有任何神对应」的孤儿条目。
 * ============================================================================
 */
class XWCORE_API FGodRegistry
{
public:
	void Reset();

	// --- 查询 ---------------------------------------------------------

	FGod* Find(FGodHandle Handle);
	const FGod* Find(FGodHandle Handle) const;

	int32 Num() const { return Gods.Num(); }
	void GetAllGods(TArray<FGodHandle>& OutHandles) const
	{
		Gods.GetAllHandles(OutHandles);
	}

	template <typename TFunc>
	void ForEachGod(TFunc&& Func) const { Gods.ForEach(Forward<TFunc>(Func)); }

	template <typename TFunc>
	void ForEachGodMutable(TFunc&& Func) { Gods.ForEachMutable(Forward<TFunc>(Func)); }

	/**
	 * ⭐ 某个文明的**主神**是哪位。
	 *
	 * ⚠️⚠️ XY-1 之后这个函数**只回答主神** —— ⭐ 文明可能还信着别的。
	 *    要「全部所信」读 `FCivilization::Gods`；
	 *    要「他走哪条途径」用 `FXWWorld::GetPathwayOf`（⚠️ 那是按**人**问的）。
	 */
	FGodHandle FindGodOf(FCivilizationHandle Civ) const;

	/** ⭐ 玩家自己那位（犹格） */
	FGodHandle FindPlayerGod() const;

	/**
	 * ⭐ 现在有几位**活着**的神。
	 *
	 * ⚠️⚠️ 这个数是全球天使之王的**理论上限**（L5-1）——
	 *    「放一个外神进来 = +1 个天使之王的席位」的全部依据。
	 *
	 * ⚠️⚠️ **但实际上不会有这么多**（2026-09-01 用户指出）：
	 *    ⭐ 真正的约束是**响动** —— 天使之王和神一多，
	 *       响动很容易越过阈值，而越过阈值意味着阿撒托斯可能苏醒。
	 *    ⭐ 所以这是**天花板，不是预期值**。⏳ 响动在 M6.4。
	 */
	int32 CountLivingGods() const;

	/** ⭐ 无主的神 —— 等着被新诞生的文明重新信奉 */
	void GetUnclaimedGods(TArray<FGodHandle>& OutHandles) const;

	// --- 修改 ---------------------------------------------------------

	FGodHandle AddGod(FGod&& God);

	/**
	 * ⭐⭐ 把一位神绑给一个文明当**主信仰**（XY-1，原名 `BindToCivilization`）。
	 *
	 * ⚠️ 双向 + 附带：神记住主信徒、文明记住主神、`Pathway` 跟着走、
	 *    ⭐ 并把那条途径加进 `UnlockedPathways`。
	 *
	 * ⭐ 传入无效的文明句柄 = **解绑主信仰**，那位神的主信仰位进入「无主」。
	 *    ⚠️ 解绑**不动**它的次信徒 —— 别的文明照样次信着它。
	 *
	 * ⚠️⚠️ 改名是故意的：⭐ 旧名字读起来像"绑定这个文明的信仰"，
	 *    而它现在只管**主信仰**那一个排他位置。
	 *
	 * @return 绑定成功了吗（⚠️ 那位神的**主信仰位**已被别人占住时会失败）
	 */
	bool BindPrimaryFaith(FGodHandle God, FCivilizationHandle Civ,
		class FEntityRegistry& Entities);

	/**
	 * ⭐⭐ 让一个文明**次信**一位神（XY-1 新增）。
	 *
	 * ⚠️ **不排他** —— 用户 2026-09-21：「一位神能不能同时被多个文明
	 *    当次要信仰来信 **可以**」。⭐ 也不影响 `IsUnclaimed()`：
	 *    ⚠️ 次信着的神照样可以被别人拿去建新文明。
	 *
	 * ⭐ 成功时文明的 `Gods` 与 `UnlockedPathways` 各多一条 ——
	 *    ⭐⭐ **那一条就是 BD 多出来的那格空间**。
	 *
	 * ⏳ **现在没有任何生产代码在调它** —— 用户明说获取第二信仰的逻辑
	 *    在**建筑体系**线做。⚠️ 这不是死代码，是**等着被接的进出口**。
	 *
	 * @return 加上了吗（⚠️ 已经主信 / 已经次信 / 神或文明不存在 都返回 false）
	 */
	bool AddSecondaryFaith(FGodHandle God, FCivilizationHandle Civ,
		class FEntityRegistry& Entities);

	/**
	 * ⭐ 让一个文明**不再信**某位神（主信次信都能撤）。
	 *
	 * ⚠️ 撤主信仰会让那位神进入无主；⭐ 撤次信仰只是少一条途径。
	 */
	bool RemoveFaith(FGodHandle God, FCivilizationHandle Civ,
		class FEntityRegistry& Entities);

	/**
	 * ⭐ 文明灭亡 → 它的神进入无主状态，⚠️ **神本身不删**。
	 *
	 * ⚠️⚠️ XY-1：要清的不只是主信仰 —— ⭐ 它次信的那几位神身上
	 *    也留着指向这个文明的条目，**不清就是悬挂引用**，
	 *    而症状是「一位神的次信徒列表里有个已经不存在的文明」，
	 *    ⚠️ 不报错，直到有人按那个句柄去查文明为止。
	 */
	void OnCivilizationLost(FCivilizationHandle Civ);

	friend FArchive& operator<<(FArchive& Ar, FGodRegistry& Registry)
	{
		Ar << Registry.Gods;
		return Ar;
	}

private:
	TXWRegistry<FGod, FXWGodTag> Gods;
};
