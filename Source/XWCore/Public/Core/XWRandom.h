// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

/**
 * ============================================================================
 * 随机数：按用途分流 + 子流（2026-10-17 用户定，取代原来全世界共用的一条随机流）
 * ============================================================================
 *
 * 【原来的毛病】全世界共用一条流，谁要随机数就按顺序往下取。只要哪个系统多掷或少掷一次，
 *   排在它后面的所有随机数都整体挪位：场景测试里滚出来的人属性全变、长跑分叉，和那个系统毫无关系。
 *
 * 【现在】
 *   ① 按用途分流：战斗、效果、怪物、出生……各一条（`EXWRandom`）。每回合开始，每条都用
 *      「世界种子 + 用途 + 回合」的散列重新播种。一个系统多掷少掷，只影响它自己这一回合。
 *   ② 子流：一段要连续掷好几次的过程（比如造一个人的性格），只从上一级流取 1 个数当种子，
 *      自己开一条子流来掷（`XWRandom::Child`）。它里面掷多少次，都不影响外面。
 *
 * 【参照】计数器式随机数（Random123 / Philox）与 Squirrel Eiserloh 的 noise-based RNG（GDC 2017）的思路：
 *   随机数由「种子 + 位置」算出，不靠顺序。散列用 SplitMix64 的混合函数（Sebastiano Vigna，公有领域）。
 *
 * 【规矩】新代码要随机数：先想清楚属于哪个用途（没有合适的就加一个），要连续掷多次的封成子流。
 *   不要另起一条长期共用的流，也不要把世界的流传给会改变掷数的下游而不开子流。
 * ============================================================================
 */

/** 随机数的用途。⚠️ 存档按这个顺序存每条流的当前状态；加用途只往后加（存档版本 +1） */
enum class EXWRandom : uint8
{
	/** 开局：神谱布局、神的初始神性等 */
	Setup = 0,
	/** 出生：亚当投放、城市长人、造人 */
	Birth,
	/** 战斗：出手顺序、命中、目标 */
	Combat,
	/** 术式效果：发动几率、挑目标 */
	Effects,
	/** 怪物：巢穴、刷怪、游走 */
	Monsters,
	/** 探索：挖宝、神迹闯关 */
	Exploration,
	// 保留：已退役（原「无归属的人游荡」，第一版落地 L5c 换成族群与营地）。理由同 RetiredSerenity
	RetiredWandering,
	// 保留：已退役（原「安宁度：失控者」，失控者在补完 C0c 删了）。随机流按下标播种（`XWRandom::Seed`），删掉这一格会让后面的流全部换种子
	RetiredSerenity,
	/** 商路 */
	Trade,
	/** 术式研究抽图纸 */
	Research,
	/** 打造 */
	Crafting,
	/** 晋升 */
	Promotion,
	/** 信仰：被动传播 */
	Faith,
	/** 规则兜底（AI）的决策 */
	Rules,
	/** 外神：落点、再来一批的星空谱坐标、绿焰烧哪栋楼与死谁、刷怪的格（2.0 落地 B9-4；原来给交涉用，交涉 2026-11-07 删） */
	OuterGods,
	// 保留：已退役（原「人格对抗」，第一版落地 L0 删了）。理由同 RetiredSerenity
	RetiredPersona,
	/** 倒戈：抵抗者变反抗者（重做落地 1e-2c） */
	Loyalty,
	/** 差事：败露判定、奖池抽奖（第一版落地 L1b） */
	Errands,
	/** 星位图抽这一手（第一版落地 L2a-4） */
	StarDraw,
	/** 灾害：洪水、旱灾、瘟疫的判定与传（第一版落地 L7c） */
	Disaster,
	/** 神谕：支线间隔、三条的抽取、反噬挑人、欺瞒的败露（第一版落地 L5b） */
	Oracle,
	/** 奈亚自己的随机流（2.0 落地 B1-10，`C0-04`；附身、挑战争 B8 才用） */
	Nyarlathotep,
	/** 角色词条：12 岁那年抽出身与随机（2.0 落地 B3-9，`C0-04`：加在最后） */
	PersonaTags,
	Num
};


namespace XWRandom
{
	/** SplitMix64 的混合函数（公有领域）：把一个 64 位数打散 */
	inline uint64 Mix(uint64 X)
	{
		X += 0x9E3779B97F4A7C15ull;
		X = (X ^ (X >> 30)) * 0xBF58476D1CE4E5B9ull;
		X = (X ^ (X >> 27)) * 0x94D049BB133111EBull;
		return X ^ (X >> 31);
	}

	/** 由世界种子和若干个键算出一个 32 位种子；键的先后有意义 */
	inline int32 Seed(int32 WorldSeed, uint32 A, uint32 B = 0, uint32 C = 0)
	{
		uint64 H = Mix((uint64)(uint32)WorldSeed);
		H = Mix(H ^ A);
		H = Mix(H ^ ((uint64)B << 32 | C));
		return (int32)(uint32)(H >> 32);
	}

	/** 子流：从父流只取 1 个数当种子 */
	inline FRandomStream Child(const FRandomStream& Parent)
	{
		return FRandomStream((int32)Parent.GetUnsignedInt());
	}
}
