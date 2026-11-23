// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"

// ---------------------------------------------------------------------------
// 性别
// ---------------------------------------------------------------------------
/**
 * **比例 1 : 1**；影响身高与体重的分布、外观（女性不滚胡子）、生育（谁当母亲）与性吸引。
 * 不影响四维、不影响途径。
 *
 * 放在这里而不是 `PersonTypes.h`：外观也要读它，
 *    而 `AppearanceTypes.h` 不该为了一个枚举去拖进整个 `FPerson`。
 *    `PersonTypes.h` 本来就 include 了本文件。
 */
enum class EGender : uint8
{
	Male = 0,       // 男
	Female,         // 女

	Num
};

XWCORE_API const TCHAR* GetGenderName(EGender Gender);
XWCORE_API const TCHAR* GetGenderId(EGender Gender);   // 英文 Id



/**
 * ============================================================================
 * 四维：力量、耐力、智力、敏捷
 * ============================================================================
 *
 * 本文件只负责**存与算**；谁去读它们见各系统。
 *
 * 【成长与初始值是绑定的：成长高的，初始值也高】
 *
 *   ```
 *   初始值   = 基准 × 成长                 一个随机数出两个值
 *   实际增加 = 加值 × 成长                 成长是**乘数**，不是加数
 *   当前值   = 初始值 + Σ(加值 × 成长)
 *   ```
 *
 *   「成长高则初始也高」是**结构保证**的，不靠调参去凑 ——
 *      如果初始值单独滚一次，就必然出现「成长 3.4 但初始只有 2」这种人，
 *         而那要么得加一条相关性约束，要么就只能装作没看见。
 *
 * 【为什么成长和当前值放在同一个结构里】
 *   它们永远一起用：每次加值都要乘成长。
 *   分开放就必然出现"只传了当前值、忘了带成长"的调用，
 *      而那种错误的症状是**加值算少了**，不报错。
 * ============================================================================
 */

enum class EAttribute : uint8
{
	Strength = 0,   // 力量
	Endurance,      // 耐力
	Intelligence,   // 智力
	Agility,        // 敏捷

	Num
};

XWCORE_API const TCHAR* GetAttributeName(EAttribute Attribute);
XWCORE_API const TCHAR* GetAttributeId(EAttribute Attribute);   // 英文 Id


/**
 * 这条术式的数值随**哪一项属性**放大。
 *
 * **不能从效果类型推**（「增伤吃力量、减伤吃耐力」那种规则是错的）：
 *    率土战法库里同一句「使自身进行攻击的伤害提高 X%」，
 *       有的吃速度、有的吃防御、有的吃攻击。
 *    它挂的是**这条术式的持有者靠哪一项吃饭** —— 所以**逐条声明**。
 *
 * 为什么不直接用 `EAttribute`：它没有 `None`，
 *    而只转发、不产生数值的术式就是 `None`。
 */
enum class EScalingAttribute : uint8
{
	None = 0,      // 不产生数值
	Strength,      // 力量
	Endurance,     // 耐力
	Intelligence,  // 智力
	Agility,       // 敏捷

	Num
};

XWCORE_API const TCHAR* GetScalingAttributeId(EScalingAttribute Attribute);   // 英文 Id

/** 转成 `EAttribute`。`None` 返回 `EAttribute::Num` */
inline constexpr EAttribute ToAttribute(EScalingAttribute Scaling)
{
	return Scaling == EScalingAttribute::None
		? EAttribute::Num
		: static_cast<EAttribute>(static_cast<int32>(Scaling) - 1);
}


/**
 * 一个人的四维。
 *
 * 用定长数组而不是八个具名字段：四维会被整组遍历、整组显示、整组序列化，
 *    具名字段会让每个操作都写四遍（与 `FYields` 同一个理由）。
 */
struct XWCORE_API FAttributes
{
	/** 当前值 —— 出生时 = 基准 × 成长，之后由加值累加（衰老按比例往下掉） */
	float Values[static_cast<int32>(EAttribute::Num)] = {};

	/**
	 * 成长。它是**乘数**：加 +2 力量，力量成长 1.5 的人实际 +3。
	 *
	 * 出生时定；神谕奖励会往上加（`Oracles.cpp` 的 `GrowthGift`）。
	 */
	float Growth[static_cast<int32>(EAttribute::Num)] = {};

	float Get(EAttribute Attribute) const { return Values[static_cast<int32>(Attribute)]; }
	float GetGrowth(EAttribute Attribute) const { return Growth[static_cast<int32>(Attribute)]; }

	/**
	 * 加一笔加值（晋升、敕令、剧情等）—— **实际增加 = 加值 × 成长**。
	 *
	 * ⚠️ 所有给四维加点的路径都必须走这里，别在外面手写 `Values[i] += X`：
	 *    那样成长就被绕过去了，而症状是"这个人的天赋好像不起作用"。
	 *
	 * @return 实际增加了多少（面板与日志要显示它，不是显示原始加值）
	 */
	float AddBonus(EAttribute Attribute, float RawBonus)
	{
		const float Actual = RawBonus * Growth[static_cast<int32>(Attribute)];
		Values[static_cast<int32>(Attribute)] += Actual;
		return Actual;
	}

	/** 按成长把初始值铺好 —— 出生时调一次 */
	void InitFromGrowth(float Base)
	{
		for (int32 Index = 0; Index < static_cast<int32>(EAttribute::Num); ++Index)
		{
			Values[Index] = Base * Growth[Index];
		}
	}

	FString ToString() const;

	friend FArchive& operator<<(FArchive& Ar, FAttributes& A)
	{
		for (float& Value : A.Values)  { Ar << Value; }
		for (float& Value : A.Growth)  { Ar << Value; }
		return Ar;
	}
};
