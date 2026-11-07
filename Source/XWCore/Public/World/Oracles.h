// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Network.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 神谕（卡 `DevDocs/2-Systems/GODS/神谕.md`）
 * ============================================================================
 *
 * 2026-11-07（2.0 落地 D1-6、D1-7）：旧的模板神谕整个删了——别国的神谕与神选、注视座、模板表、阶梯、三选一、
 * 欺瞒、保底、小阿卡纳点数、规则兜底「办神谕」都没了（D7-5：神谕只给主角，改成牌，C1 做）。这里只留 C1 要接着用的：
 *   · 献上（`Offer`，指令「献祭」）：献人或东西给一位神；只在一张牌要献上时才能献，牌 C1 才来，所以现在献不了
 *   · 犹格对主角的不满（关系 `Displeasure`，犹格 → 主角）：每年回落，满了落一次反噬（首都减产一年、凶兆）
 *   · 反噬的首都减产（效果骨架提供方）
 * ============================================================================
 */

/** 反噬落下的减产（城 → 到哪回合、几成） */
struct FOracleBlight
{
	int32 Until = 0;
	float Percent = 0.0f;

	friend FArchive& operator<<(FArchive& Ar, FOracleBlight& B) { Ar << B.Until << B.Percent; return Ar; }
};

/** 神谕的世界状态（进存档） */
struct FXWOracleState
{
	TMap<FCityHandle, FOracleBlight> Blights;
};

/** 神谕的可调参数（`Params.csv` 的 Oracle 段） */
struct FOracleParams
{
	/** 反噬：首都减产几成（一年） */
	float BlightPercentPerLevel = 15.0f;
	/** 犹格对主角的不满：每年降；满了反噬一次、清零 */
	float DispleasureDecayPerYear = 10.0f;
	float DispleasureFull = 100.0f;
	/** 献上：被献的人信这位神至少这么多就心甘情愿（不求情，在乎他的人怨恨减半） */
	float WillingFaith = 80.0f;
	/** 献上一个人：同城的人对主持者畏惧 +、信这位神的本国人尊敬 +、信别的神的本国人怨恨 +；心甘情愿时在乎他的人怨恨 + */
	float OfferCityFear = 5.0f;
	float OfferBelieverRespect = 3.0f;
	float OfferOtherResentment = 5.0f;
	float OfferWillingResentment = 10.0f;
	/** 在乎到这么多才算在乎的人（献上心甘情愿的人时读） */
	float CareLine = 40.0f;
};

namespace XWOracles
{
	/** 年头：犹格对主角的不满回落，满了反噬 */
	XWCORE_API void TickYear(FXWWorld& World);

	/**
	 * 献上（指令「献祭」）：Target = 人（本国有圣堂区的城里的人；或倒下的敌人、怪物，本国的人站在旁边）或 Item（首都库里的安抚物、装备）；
	 * Id = 献给哪位神（途径 Id，空 = 本国的神）；bFlag = 求情驳回了，不再求情。人不心甘情愿、又是玩家下的：先递一本「求情」奏章。
	 * 只有手上的神谕牌要献上时才能献（C1 的牌还没来，现在一律「没有要献上的神谕」）
	 */
	XWCORE_API FCommandResult CheckOffer(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Offer(FXWWorld& World, const FXWCommand& C);

	/** 首都减产（反噬）：这座城现在被压几成 */
	XWCORE_API float GetBlightPercent(const FXWWorld& World, FCityHandle City);

	XWCORE_API void Serialize(FArchive& Ar, FXWOracleState& State);
}
