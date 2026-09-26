// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonTemplate.h"

#include "Entity/NameTable.h"
#include "Entity/PersonFactory.h"
#include "Entity/PersonTypes.h"

bool FPersonTemplate::Validate(FString& OutWhy) const
{
	FString Why;

	if (!ReasonCapacity.Validate(Why))
	{
		OutWhy = FString::Printf(TEXT("模板「%s」的理性容量分布有问题：%s"),
			*Id.ToString(), *Why);
		return false;
	}

	if (!AttributeGrowth.Validate(Why))
	{
		OutWhy = FString::Printf(TEXT("模板「%s」的四维成长分布有问题：%s"),
			*Id.ToString(), *Why);
		return false;
	}

	if (AttributeBase <= 0.0f)
	{
		OutWhy = FString::Printf(
			TEXT("模板「%s」的四维基准值是 %.2f —— ⚠️ 必须为正，否则所有人初始四维为 0"),
			*Id.ToString(), AttributeBase);
		return false;
	}

	for (int32 G = 0; G < (int32)EGender::Num; ++G)
	{
		if (!Height[G].Validate(Why))
		{
			OutWhy = FString::Printf(TEXT("模板「%s」的%s性身高分布有问题：%s"),
				*Id.ToString(), GetGenderName((EGender)G), *Why);
			return false;
		}
		if (!Weight[G].Validate(Why))
		{
			OutWhy = FString::Printf(TEXT("模板「%s」的%s性体重分布有问题：%s"),
				*Id.ToString(), GetGenderName((EGender)G), *Why);
			return false;
		}
	}

	if (FemaleRatio < 0.0f || FemaleRatio > 1.0f)
	{
		OutWhy = FString::Printf(
			TEXT("模板「%s」的女性占比是 %.2f —— ⚠️ 必须在 [0, 1]"),
			*Id.ToString(), FemaleRatio);
		return false;
	}

	if (MortalMovement <= 0.0f)
	{
		OutWhy = FString::Printf(
			TEXT("模板「%s」的凡人移动力是 %.2f —— ⚠️ 必须为正，否则所有人都动不了"),
			*Id.ToString(), MortalMovement);
		return false;
	}

	OutWhy.Reset();
	return true;
}


namespace XWPersonTemplates
{

const FPersonTemplate& GetDefault()
{
	static const FPersonTemplate Template = []()
	{
		FPersonTemplate T;
		T.Id = FName(TEXT("Default"));

		// --- ⭐⭐ 理性容量（用户 2026-09-19 定）---
		//
		//   > 「普通人那档要拉到 1000 但是要集中在 300 到 600」
		//   > 「1000 ~ 2000 只有百分之 4，2000 ~ 2800 百分之 1」
		//
		//   ⚠️⚠️ 普通人那档用**截断正态**而不是幂偏斜：
		//      ⭐ 「集中在 300~600」要的是"中间厚两头薄"，
		//      ⚠️ 而幂偏斜只会把人堆到区间的下端 —— 它做不出"集中"，只能做"塌陷"。
		//
		//   ⭐ 中心 450 / 标准差 120 算出来的实际分布：
		//   ```
		//   300 ~  600   约 84% 的人     ← 用户说的"集中"
		//   600 ~ 1000   约 11%
		//   1000 ~ 2000  4%
		//   2000 ~ 2800  1%
		//   中位数 ≈ 450
		//   ```
		//   ⭐ 想更集中就调小标准差，⚠️ 两个旋钮互不干扰。
		T.ReasonCapacity.Bands = {
			FRollBand::MakeNormal(300.0f, 1000.0f, 95.0f, 450.0f, 120.0f),
			FRollBand(1000.0f, 2000.0f,  4.0f),
			FRollBand(2000.0f, 2800.0f,  1.0f),   // ⭐ 极稀有
		};

		// --- ⭐⭐ 四维成长（用户 2026-09-19 定）---
		//
		//   > 「基准值 10，成长区间是 0.1 到 3.5」
		//   > 「中位在 1.0 左右，3.0 以上很罕见」
		//   > 「其实 2 以上的就只有百分之三十」
		//   > 「2 以上 30% 最硬」
		//
		//   ⚠️ 「中位 1.0」与「2 以上 30%」放在一起会让 1~2 这段比 2~3 还稀
		//      —— 密度在中间凹一个坑。⭐ 用户定**以「2 以上 30%」为准**，
		//      于是中位随之落到约 **1.2**，而 1~2 与 2~3 两段的密度基本持平。
		//
		//   ```
		//   0.1 ~ 1.0   45%
		//   1.0 ~ 2.0   25%
		//   2.0 ~ 3.0   27%   ⭐ 合起来正好 30%
		//   3.0 ~ 3.5    3%   ⭐ 罕见
		//   ```
		T.AttributeGrowth.Bands = {
			FRollBand(0.1f, 1.0f, 45.0f),
			FRollBand(1.0f, 2.0f, 25.0f),
			FRollBand(2.0f, 3.0f, 27.0f),
			FRollBand(3.0f, 3.5f,  3.0f),   // ⭐ 罕见
		};

		// ⭐ 初始值 = 10 × 成长 → 落在 1 ~ 35
		T.AttributeBase = 10.0f;

		// ⭐ 凡人的地图移动力（用户 2026-09-19 定）
		T.MortalMovement = 2.0f;

		// --- ⭐⭐ 身体（用户 2026-09-19 定）---
		//
		//   > 「性别比例 1 比 1」「身高 150~200cm、集中在 165~180」
		//   > 「体重同理」「性别比例影响体重分布和身高分布」
		//
		//   ⚠️ “150~200、集中 165~180”是**全体人口**的描述，
		//      ⭐ 而分布是按性别各一套 —— 所以两套合起来才要落在那个区间。
		//   ⭐ 男 176±7（158~200）・女 166±6（150~188），1:1 合成之后：
		//      中位约 171，約 **68%** 落在 165~180。⏳ 想更集中就调小标准差。
		T.Height[(int32)EGender::Male].Bands = {
			FRollBand::MakeNormal(158.0f, 200.0f, 100.0f, 176.0f, 7.0f),
		};
		T.Height[(int32)EGender::Female].Bands = {
			FRollBand::MakeNormal(150.0f, 188.0f, 100.0f, 166.0f, 6.0f),
		};

		// ⚠️⚠️ 体重**与身高不相关** —— ⭐ 两个数各滚各的，
		//    所以会出现 195cm / 48kg 这种人。
		//    ⏳ 要排掉得让体重从身高推（比如 BMI × 身高²）——
		//    ⭐ 那是个设计决定，用户说的是“体重同理”，所以本轮照同一个做法。
		T.Weight[(int32)EGender::Male].Bands = {
			FRollBand::MakeNormal(48.0f, 120.0f, 100.0f, 70.0f, 10.0f),
		};
		T.Weight[(int32)EGender::Female].Bands = {
			FRollBand::MakeNormal(40.0f, 105.0f, 100.0f, 57.0f, 9.0f),
		};

		T.FemaleRatio = 0.5f;
		T.BirthAge = 16;

		return T;
	}();

	return Template;
}


FPerson Roll(const FPersonTemplate& Template, FRandomStream& Stream)
{
	FPerson Person;

	// --- 身份 ---
	Person.Name = XWNames::Roll(Stream);

	// ⚠️ 出生必须是凡人（用户 2026-09-19 定）—— ⭐ 没有第二种可能，所以不查模板
	Person.Rank = ESequenceRank::Mortal;
	Person.State = EPersonState::InCity;

	// ⭐ 移动力显式铺上 —— ⚠️ 别靠 `FPerson` 的结构体默认值
	Person.MaxMovement = Template.MortalMovement;
	Person.MovementLeft = Person.MaxMovement;

	// --- ⭐ 身体（2026-09-19）---
	//
	//   ⚠️ 顺序要紧：**先定性别**，身高体重才知道该查哪一套分布。
	Person.Gender = (Stream.FRand() < Template.FemaleRatio)
		? EGender::Female : EGender::Male;

	// ⚠️ 年龄是**固定值不是抽样**（用户定：开局的都是 16 岁），
	//    ⏳ 且本轮**不增长**。
	Person.Age = Template.BirthAge;

	const int32 G = (int32)Person.Gender;
	Person.Height = Template.Height[G].Roll(Stream);
	Person.Weight = Template.Weight[G].Roll(Stream);

	// --- 人格 ---
	//
	// ⭐ 仍然走**问卷那条路径**（随机生成答案再套用），不是直接给各轴随机数 ——
	//    ⚠️ 这样程序生成的人与玩家捏的人分布一致。
	// ⏳ 题库还是占位的，真实维度待设计。
	Person.Personality = XWPersonFactory::RollPersonality(Stream);

	// --- ⭐⭐ 理性容量：盒子大小 ---
	//
	// ⚠️⚠️ 2026-09-19 语义反转：它**不是燃料上限，是容纳神性的盒子**。
	//    ⭐ 出生时一次性定死，人死了整份还给犹格。
	Person.ReasonCapacity = Template.ReasonCapacity.Roll(Stream);

	// ⭐ 当前神性出生为 0（用户定）
	// ⭐⭐⭐ **出生带神性**（2026-09-20 定 10 点，2026-09-26 改 1~99 随机）。
	//
	//   ⚠️⚠️ 这一个数解掉了一串东西：
	//     ① 🔗 H-49「没人拿得到神性」不再让战斗空转 —— ⭐ 人人有兵
	//     ② 🔗 H-52 可以做了 —— ⭐ 兵力终于能真的读神性，`CurrentHealth` 删掉
	//     ③ 「属性基础伤害」那块补丁可以删 —— ⭐ 回到闭式版原文
	//     ④ `XW.Core.DivinityWithinCapacity` 不再空转（它原来恒等于「0 人有神性」）
	//
	//   ⭐ 它不破守恒：**神性来自阿撒托斯，整个不守恒**（决策记录 CB-2 / CB-3）；
	//      ⚠️ 守恒的是理性，而这里一点理性都不动。
	//
	//   ⭐⭐ 用户原话：「神性就等同于率土的兵力」—— 凡人上限 100（神性阶梯的第一档）。
	//   ⭐ 2026-09-26：改成 1~99 随机（`RollMortalDivinity`），在四维之后滚，四维的随机序不变。

	// --- ⭐⭐ 四维：成长先滚，初始值由成长算出来 ---
	//
	//   ⚠️ 顺序要紧：`InitFromGrowth` 读的是成长，先算初始值就全是 0。
	//   ⭐ 四维各滚一次，但共用同一个分布。
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		Person.Attributes.Growth[Index] = Template.AttributeGrowth.Roll(Stream);
	}
	Person.Attributes.InitFromGrowth(Template.AttributeBase);

	Person.BoundReason = RollMortalDivinity(Stream);

	return Person;
}


float RollMortalDivinity(FRandomStream& Stream)
{
	return (float)Stream.RandRange(1, 99);
}


FPerson RollDefault(FRandomStream& Stream)
{
	return Roll(GetDefault(), Stream);
}

} // namespace XWPersonTemplates
