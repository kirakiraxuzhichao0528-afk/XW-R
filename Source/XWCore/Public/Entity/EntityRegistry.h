// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/PersonTypes.h"

/**
 * ============================================================================
 * FEntityRegistry —— 人与文明的所有权中心
 * ============================================================================
 *
 * 【为什么由它统一管，而不是各存各的】
 *   人与文明是**双向引用**的：人知道自己属于谁，文明知道自己有谁。
 *   若两边各自维护，迟早会不同步（人死了但文明的名单里还留着）。
 *
 *   所以增删一律走这里的接口，由它保证两侧一致。
 *
 * 【序列名额是硬约束】（设计文档 L5-1）
 *   名额写在序列表 `Sequences.csv` 的 Quota 列（司祭 27 / 主教 9 / 天使 3 / 准神 1，本阶及以上合计），
 *   按文明数：一神一国（2.0，11-11 定），所以一国一位准神。
 *
 *   晋升接口会拒绝超额，并且有测试守着 —— 这不是"应该遵守"，是**不可能突破**。
 *   因为「全球准神的数量上限 = 当前存在的神的数量」这条推论，
 *   正是核心战略循环的硬天花板，破了整个玩法就塌了。
 * ============================================================================
 */
class XWCORE_API FEntityRegistry
{
public:
	void Reset();

	// --- 文明 ---------------------------------------------------------

	/** 所有文明都从这一个口子生成；放进表之前按登记顺序叫「文明加入时」的听众 */
	FCivilizationHandle AddCivilization(FCivilization&& Civilization);

	/**
	 * 文明加入时（解耦 J4）：上层要给新文明补的东西（星位图点亮根）在自己的 cpp 里用
	 * `FXWCivilizationInitRegistrar` 登记，实体表不回头调它们。跨 cpp 的登记顺序不保证，要求先后的别靠它。
	 */
	using FCivilizationInit = void (*)(FCivilization& Civilization);
	static void AddCivilizationInit(FCivilizationInit Init);
	bool RemoveCivilization(FCivilizationHandle Handle);

	FCivilization* FindCivilization(FCivilizationHandle Handle);
	const FCivilization* FindCivilization(FCivilizationHandle Handle) const;

	int32 GetCivilizationCount() const { return Civilizations.Num(); }
	void GetAllCivilizations(TArray<FCivilizationHandle>& OutHandles) const
	{
		Civilizations.GetAllHandles(OutHandles);
	}

	/** 遍历所有文明（顺序确定，保证模拟可复现） */
	template <typename TFunc>
	void ForEachCivilization(TFunc&& Func) const
	{
		Civilizations.ForEach(Forward<TFunc>(Func));
	}

	// --- 人 -----------------------------------------------------------

	/**
	 * 造一个人并挂到指定文明名下。
	 * 会同时更新文明的名单 —— 双向引用由这里保证一致。
	 */
	FPersonHandle AddPerson(FCivilizationHandle Civilization, FPerson&& Person);

	/**
	 * ⭐⭐ 造一个**不属于任何文明**的人（M6.6）。
	 *
	 * ⚠️⚠️ 直到 M6.6 之前，「人」与「文明」是硬绑定的：`AddPerson` 查不到
	 *    文明就直接返回空句柄。⭐ 而**谈崩的外神落地时没有信徒** ——
	 *    它是一个站在地图上、谁也不属于的实体。
	 *
	 * ⭐ 这不是给外神开的后门：⏳ M7 的蛮族、被驱逐者、无主之城的守军
	 *    都是同一种东西。⚠️ 与其在外神那里塞一个特例，不如现在就
	 *    把「无归属的人」变成注册表**认得**的一种人。
	 *
	 * ⚠️ 名额约束**不适用** —— 名额是按文明算的（序列表 Quota 列），
	 *    ⭐ 一个没有文明的人不占任何文明的名额。
	 *
	 * ⚠️ `RemovePerson` 本来就容得下它：那里查不到文明会跳过摘名单这一步。
	 */
	FPersonHandle AddUnaffiliatedPerson(FPerson&& Person);

	/**
	 * ⭐⭐ 把一个人**改挂到另一个文明名下**（M6.6-R）。
	 *
	 * ⚠️ 传无效句柄 = 让他变成**无归属的人**。
	 *
	 * ⭐ 两个方向都要：
	 *    神死了 → 文明覆灭 → 人**变成无归属**（用户定：人不死）
	 *    新神来了 → 无归属的人**被收编**成新文明
	 *
	 * ⚠️ 双向名单由这里维护 —— ⭐ 调用方自己改 `FPerson::Civilization`
	 *    会留下一份对不上的名单，而那**不会报错**。
	 */
	bool ReassignPerson(FPersonHandle Handle, FCivilizationHandle NewCivilization);

	/** 一个人死了。会从其文明的名单里摘掉，且所有指向他的旧句柄立刻失效。 */
	bool RemovePerson(FPersonHandle Handle);

	FPerson* FindPerson(FPersonHandle Handle);
	const FPerson* FindPerson(FPersonHandle Handle) const;

	int32 GetPersonCount() const { return People.Num(); }
	void GetAllPeople(TArray<FPersonHandle>& OutHandles) const
	{
		People.GetAllHandles(OutHandles);
	}

	/** 遍历所有人（顺序确定，保证模拟可复现） */
	template <typename TFunc>
	void ForEachPerson(TFunc&& Func) const { People.ForEach(Forward<TFunc>(Func)); }

	template <typename TFunc>
	void ForEachPersonMutable(TFunc&& Func) { People.ForEachMutable(Forward<TFunc>(Func)); }

	// --- 序列与名额 ---------------------------------------------------

	/** 某文明当前有几个该序列的人 */
	int32 CountRankInCivilization(FCivilizationHandle Civilization, ESequenceRank Rank) const;

	/** 该文明还能不能再多一个这个序列的人 */
	bool CanPromoteTo(FCivilizationHandle Civilization, ESequenceRank Rank) const;

	/**
	 * 晋升。**名额不足时会失败并返回 false**，不会悄悄超额。
	 *
	 * ⚠️ 这是硬约束的执行点。绕过它直接改 FPerson::Rank 就能破坏名额，
	 *    所以改序列**必须**走这个接口。
	 */
	bool PromotePerson(FPersonHandle Handle, ESequenceRank NewRank);

	// --- 序列化 -------------------------------------------------------

	friend FArchive& operator<<(FArchive& Ar, FEntityRegistry& Registry)
	{
		Ar << Registry.Civilizations;
		Ar << Registry.People;
		return Ar;
	}

private:
	TXWRegistry<FCivilization, FXWCivilizationTag> Civilizations;
	TXWRegistry<FPerson, FXWPersonTag> People;
};

/** 在 .cpp 里用：`static FXWCivilizationInitRegistrar GInit(&OnCivilizationAdded);` */
struct XWCORE_API FXWCivilizationInitRegistrar
{
	explicit FXWCivilizationInitRegistrar(FEntityRegistry::FCivilizationInit Init) { FEntityRegistry::AddCivilizationInit(Init); }
};
