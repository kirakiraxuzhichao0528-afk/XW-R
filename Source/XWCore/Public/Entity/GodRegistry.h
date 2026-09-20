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

	/** ⭐ 某个文明信的是哪位神 */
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
	 * ⭐⭐ 把一位神绑给一个文明。
	 *
	 * ⚠️ 双向：神记住信徒，文明记住神。
	 *    ⭐ 传入无效的文明句柄 = **解绑**，那位神进入「无主」。
	 *
	 * @return 绑定成功了吗（那位神已经有信徒时会失败）
	 */
	bool BindToCivilization(FGodHandle God, FCivilizationHandle Civ,
		class FEntityRegistry& Entities);

	/** ⭐ 文明灭亡 → 它的神进入无主状态，⚠️ **神本身不删** */
	void OnCivilizationLost(FCivilizationHandle Civ);

	friend FArchive& operator<<(FArchive& Ar, FGodRegistry& Registry)
	{
		Ar << Registry.Gods;
		return Ar;
	}

private:
	TXWRegistry<FGod, FXWGodTag> Gods;
};
