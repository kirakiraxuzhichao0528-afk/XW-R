// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 亲属：血缘与婚姻（重做落地第 2 步 2a；卡片 BASE.Kin）
 * ============================================================================
 *
 * 数据在关系网络（`World/Network.h`）的两个模块里，这里只放读写的规矩：
 *   血缘：孩子 → 父亲、母亲（标签，只存这两条）；兄弟姐妹、祖父母、子女、孙辈都现推（子女靠反查，第一版人少，现扫）。
 *   婚姻：配偶（对称、排他，一夫一妻）；离婚两边改前配偶；丧偶时活着的一方把配偶改成亡配偶（听死亡事件）；
 *         政治联姻是这段婚姻上的一个标记（第 7 步大模型用）。
 * 婚配规则（谁和谁结婚）在 2b，生孩子在 2c，家族组织在 2d。
 * ============================================================================
 */
namespace XWKin
{
	// --- 读 ---

	XWCORE_API FPersonHandle GetFather(const FXWWorld& World, FPersonHandle Person);
	// 保留：L9a 人物面板写「亚当之子」、L8b 大模型读人设
	/** 亚当之子（第一版落地 L5c）：亚当记成他的父亲与母亲；上面这些读接口都把亚当当成没有，只有这里单独问 */
	XWCORE_API bool IsAdamChild(const FXWWorld& World, FPersonHandle Person);
	/** 记亚当为父母（开局投放的人、每个时代孕育的亚当之子） */
	XWCORE_API void SetAdamAsParent(FXWWorld& World, FPersonHandle Child);
	XWCORE_API FPersonHandle GetMother(const FXWWorld& World, FPersonHandle Person);

	/** 子女（谁把他记成父或母，或养父母），按句柄排序 */
	XWCORE_API void GetChildren(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out);

	/** 兄弟姐妹：同父或同母（不含自己），按句柄排序；bFullOnly = 只要同父同母的 */
	XWCORE_API void GetSiblings(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out, bool bFullOnly = false);

	/** 祖父母（父母的父母），按句柄排序 */
	XWCORE_API void GetGrandparents(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out);

	/** 孙辈（子女的子女），按句柄排序 */
	XWCORE_API void GetGrandchildren(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out);

	/** 养父母（第一版落地 L6）：追加进 InOut（不重复）；推算照亲生（子女、近亲、在乎的人都算） */
	XWCORE_API void GetAdoptiveParents(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& InOut);

	/** 现任配偶（没有 → 空句柄） */
	XWCORE_API FPersonHandle GetSpouse(const FXWWorld& World, FPersonHandle Person);

	/** 前配偶 / 亡配偶，按句柄排序 */
	XWCORE_API void GetExSpouses(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out);
	XWCORE_API void GetLateSpouses(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out);

	/** 这段婚姻是不是政治联姻 */
	XWCORE_API bool IsPoliticalMarriage(const FXWWorld& World, FPersonHandle A, FPersonHandle B);

	/**
	 * 近亲（三代以内）：两人往上各取自己、父母、祖父母，有交集就是（同一人、父母子女、祖孙、兄弟姐妹、叔伯姑舅与侄甥、堂表亲）。
	 * 2b 配对时不让近亲结婚
	 */
	XWCORE_API bool IsCloseKin(const FXWWorld& World, FPersonHandle A, FPersonHandle B);

	// --- 写 ---

	// 保留：2c 生孩子时记父母
	/** 记父或母（bFather = 父亲）；亲生的，一个人只有一个父亲、一个母亲（排他） */
	XWCORE_API bool SetParent(FXWWorld& World, FPersonHandle Child, FPersonHandle Parent, bool bFather, FName Reason);

	/** 收养（L6）：孩子 → 养父母一方的「养父母」；亲生父母的记录照旧留着 */
	XWCORE_API bool Adopt(FXWWorld& World, FPersonHandle Child, FPersonHandle Parent, FName Reason);

	// 保留：2b 婚配、赐婚
	/** 结婚：两人都没有现任配偶才行（不重婚）；bPolitical = 政治联姻。成功返回 true */
	XWCORE_API bool Marry(FXWWorld& World, FPersonHandle A, FPersonHandle B, bool bPolitical, FName Reason);

	// 保留：2b 婚配（感情破裂离婚）
	/** 离婚：两边的配偶改成前配偶，政治联姻的标记撤掉。没有配偶返回 false */
	XWCORE_API bool Divorce(FXWWorld& World, FPersonHandle Person, FName Reason);
}
