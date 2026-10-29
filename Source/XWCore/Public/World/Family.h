// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Network.h"

class FXWWorld;
struct FPerson;
struct FAppearance;
struct FRandomStream;

/**
 * ============================================================================
 * 家族：婚配（2b）、生孩子（2c）、家族组织（2d）（重做落地第 2 步；卡片 LAND.Family）
 * ============================================================================
 *
 * 血缘、婚姻的数据与读写口在亲属（`World/Kin.h`）；这里是「谁和谁结婚、什么时候离婚」的规则：
 *   每年年头（人际、立场、淡忘之后）：每座城里成年、未婚、不是近亲的市民配对 —— 恋人先配（双方爱慕取小的高的先），
 *   没有恋人的、双方好感都到 MarryAffectionLine 也配（搭伙过日子）；同性可婚（不生孩子，2c）。主角不参加自动配对。
 *   再看已婚的：任一方对另一方好感低于 DivorceAffectionBelow，并且厌恶到 DivorceDislikeLine 或仇恨到 DivorceHatredLine，就离婚。
 *   赐婚（指令 `ArrangeMarriage`）：王指定本国两人结婚，走听令（按被赐婚的第一个人判），算政治联姻。
 * 结婚、离婚发世界事件（Married / Divorced），喜悦、好感走人际的事件表。大模型定婚事见大模型卡「新设计」（没排进第一版）。
 * ============================================================================
 */

/** 家族的数值（`Params.csv` 的 Family 段；成年年龄在 `Entity/LifeStage.h`） */
struct FFamilyParams
{
	/** 生孩子（2c）：母亲、父亲各到多少岁为止还能生（下限是成年） */
	int32 FertileMotherMax = 45;
	int32 FertileFatherMax = 60;
	/** 孩子的四维：父母平均 × [1 − 这个, 1 + 这个] 的随机 */
	float ChildAttributeSpread = 0.1f;
	/** 孩子对每位神的信仰度：父母平均 × 这个 */
	float ChildFaithShare = 0.5f;
	/** 没有恋人时，双方好感都到这里也配（搭伙过日子，用户定甲） */
	float MarryAffectionLine = 20.0f;
	/** 恋人结婚还要彼此信任到这里（2026-10-19 用户定）；每个人的线 = 它 ÷ 自己的「顺从」（重传统的人更早肯结婚），搭伙配对的好感线同样除 */
	float LoverMarryTrust = 50.0f;
	/** 离婚：任一方好感低于这个，并且厌恶到 / 仇恨到下面的线（用户定甲） */
	float DivorceAffectionBelow = 10.0f;
	float DivorceDislikeLine = 50.0f;
	float DivorceHatredLine = 30.0f;
	/** 聘礼与嫁妆（第一版落地 L6，用户定 5 乙：只有王族、二级职位以上）：两人里身份高的那一档，两家族长各给自家的新人这么多金币；赐婚由国库出 */
	float DowryOfficial = 50.0f;
	float DowryRoyal = 200.0f;
	/** 孩子从父母那里继承的信仰度不到这么多就不记（第一版落地 L9c-E1 从代码挪来） */
	float ChildFaithMin = 0.5f;
};

namespace XWFamily
{
	/** 成年了吗 */
	XWCORE_API bool IsAdult(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 两人能不能结婚：都活着、不是怪物、成年、都没有现任配偶、不是同一个人、不是近亲（三代以内）、婚俗允许（L6：同性婚姻、信的神、王的禁婚）。
	 * 不能时 OutWhy 写原因 Id：Gone / NotAdult / Married / SamePerson / CloseKin / Forbidden / Faith / Banned；bIgnoreCustom = 不看婚俗（敕令「准婚」）
	 */
	XWCORE_API bool CanMarry(const FXWWorld& World, FPersonHandle A, FPersonHandle B, FName* OutWhy = nullptr, bool bIgnoreCustom = false);

	/** 结婚并发世界事件「结婚」（bArranged = 赐婚，算政治联姻）；王族、二级职位以上的给聘礼嫁妆（L6） */
	XWCORE_API bool Wed(FXWWorld& World, FPersonHandle A, FPersonHandle B, bool bArranged, FName Reason);

	/** 每年年头：各城配对，再看要不要离婚 */
	XWCORE_API void TickYear(FXWWorld& World);

	/**
	 * 生孩子（2c）：这座城里能生的夫妻 —— 已婚、异性、都是这城的市民、母亲成年 ~ FertileMotherMax 岁、父亲成年 ~ FertileFatherMax 岁；
	 * 孩子最少的那对先，一样多按母亲的句柄。没有返回 false
	 */
	XWCORE_API bool PickParents(const FXWWorld& World, FCityHandle City, FPersonHandle& OutFather, FPersonHandle& OutMother);

	/** 照父母生成孩子（还没进世界）：0 岁；性别、名字、性格随机（性格不遗传，用户定甲）；四维 = 父母平均 × 随机浮动 */
	XWCORE_API void MakeChild(const FXWWorld& World, FPersonHandle Father, FPersonHandle Mother, FRandomStream& Stream, FPerson& OutChild);

	/**
	 * 孩子落地以后（进了世界、编进城里）：记父母；对每位神的信仰度 = 父母平均 × ChildFaithShare（到 50 由立场改信）；
	 * 外观先随机，肤色、发色、眼色逐项随机取父或母（血统）
	 */
	XWCORE_API void OnChildBorn(FXWWorld& World, FPersonHandle Child, FPersonHandle Father, FPersonHandle Mother, FRandomStream& Stream);

	// --- 家族组织（2d）：有了孙辈才开家族（用户定），以始祖的名字叫「某某家」，族长死后由最年长的成年子女接（不分男女） ---

	/** 孩子随哪一方：序列高的父或母，一样高随父；只有一方就是那一方（第 5 步按政体改） */
	XWCORE_API FPersonHandle GetLineParent(const FXWWorld& World, FPersonHandle Person);

	/** 他在哪个家族（没有 → 空点） */
	XWCORE_API FNetNode GetFamily(const FXWWorld& World, FPersonHandle Person);

	/** 家族现在的族长（没有 → 空） */
	XWCORE_API FPersonHandle GetFamilyHead(const FXWWorld& World, FNetNode Family);

	/** 家族成员（活的死的都算），按句柄排序 */
	XWCORE_API void GetFamilyMembers(const FXWWorld& World, FNetNode Family, TArray<FPersonHandle>& Out);

	/**
	 * 每年年头（配对之前）：① 入族 —— 没有家族的人，随的那一方有家族就入；② 开家族 —— 没有家族的人，
	 * 随的那一方（父辈）和父辈随的那一方（祖辈）都没有家族、祖辈存在，就以祖辈为始祖开「祖辈名家」，
	 * 把始祖和沿「随的那一方」往下的子孙都编进去；③ 补族长 —— 没有活着的族长就由最年长的成年成员当，一个活人都没有就断绝
	 */
	XWCORE_API void TickFamilies(FXWWorld& World);

	/**
	 * 显示用的名字（重做落地 2f）：只有另一个活人同名时才加括号 ——
	 * 有家族「名（某家）」；没家族但记了父亲「名（父亲名之子 / 之女）」；再没有「名（所在城）」，不在城里写所属文明；都没有就不加。
	 * 死了的人（实体没了）照关系网络记下的名字原样返回
	 */
	XWCORE_API FString GetDisplayName(const FXWWorld& World, FPersonHandle Person);
}
