// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 性格的类型：荣格八维、十六型、四根轴。规则（抽型、读法、显示）在 `Entity/Personality.h`。
 * 单独成头，让只要性格的读者（造人、捏人、剧情条件）不必拖进整个 `FPerson`。
 */

/** 荣格八个认知功能。数据表、存档、剧情条件里写英文 Id（Ni …），显示名在文字表 Enum.ECognitiveFunction.* */
enum class ECognitiveFunction : uint8
{
	Ni = 0,   // 内倾直觉
	Ne,       // 外倾直觉
	Si,       // 内倾实感
	Se,       // 外倾实感
	Ti,       // 内倾思考
	Te,       // 外倾思考
	Fi,       // 内倾情感
	Fe,       // 外倾情感
	Num
};

XWCORE_API const TCHAR* GetCognitiveFunctionName(ECognitiveFunction Function);
XWCORE_API const TCHAR* GetCognitiveFunctionId(ECognitiveFunction Function);

/** 四根轴（E/I、S/N、T/F、J/P），由十六型的四个字母推出；剧情条件 `Personality.*` 与大模型人设读它 */
enum class EPersonalityAxis : uint8
{
	/** 外向 E ↔ 内向 I。正为外向 */
	ExtraversionIntroversion = 0,

	/** 实感 S ↔ 直觉 N。正为直觉 */
	SensingIntuition,

	/** 思考 T ↔ 情感 F。正为情感 */
	ThinkingFeeling,

	/** 判断 J ↔ 知觉 P。正为知觉 */
	JudgingPerceiving,

	Num
};

/**
 * 一个人的性格：八个功能分 + 十六型之一。
 * 玩家捏人时作答（选一档题库），程序造人时按人群比例抽型、再按标准分加浮动，两种填法同一套标准。
 * 读的人：大模型人设、剧情条件。
 */
struct FPersonality
{
	/** 八个功能分，0~100，下标是 `ECognitiveFunction` */
	float Functions[(int32)ECognitiveFunction::Num] = {};

	/** 十六型之一（`PersonalityTypes.csv` 的 Id，如 INTJ）；还没定 = NAME_None */
	FName Type;

	/** 四个字母，比如 INTJ；还没定是「????」 */
	XWCORE_API FString GetLetters() const;

	/** 四根轴的读法：由类型字母推出，偏哪端就是 +1 / -1；还没定是 0 */
	XWCORE_API float Get(EPersonalityAxis Axis) const;

	friend XWCORE_API FArchive& operator<<(FArchive& Ar, FPersonality& P);
};
