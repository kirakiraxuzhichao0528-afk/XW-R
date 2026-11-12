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

/** 神谕项表的一行（`OracleItems.csv`，88 项 = 22 张 × 4 花色；2.0 落地 C1-8） */
struct FOracleItemDef
{
	FName Id;
	FName Card;
	/** Wands 权杖 · Cups 圣杯 · Swords 宝剑 · Pentacles 星币 */
	FName Suit;
	/** 做了什么算数（任一个）：Edict:<手法>[@限定] · Case:<事由或 Any>@<处理> · Segment:<段> · Power:<权能> · World:<事> · Event:<事> */
	TArray<FString> Done;
	/** W = 花色和内容对不上（内容审核再换）· L = 后期才办得到 */
	FString Flag;
	FString DisplayName;
};

enum class EOracleCardStatus : uint8 { Active = 0, Done, Expired, Num };

/** 主角手上的一张神谕牌（2.0 落地 C1-8） */
struct FOracleCard
{
	/** 大阿卡纳（`OracleArcana.csv`） */
	FName Arcana;
	/** 带的花色（1 ~ 4 个），只发办得到的项 */
	TArray<FName> Suits;
	/** 第几次临世抽的、到第几次临世为止（期限两次临世）；这次临世换过没有 */
	int32 Court = 0;
	int32 Deadline = 0;
	bool bSwapped = false;
	EOracleCardStatus Status = EOracleCardStatus::Active;
	/** 消卡：做的是哪一项、哪回合 */
	FName DoneItem;
	int32 DoneTurn = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FOracleCard& C)
	{
		uint8 Status = (uint8)C.Status;
		Ar << C.Arcana << C.Suits << C.Court << C.Deadline << C.bSwapped << Status << C.DoneItem << C.DoneTurn;
		C.Status = (EOracleCardStatus)Status;
		return Ar;
	}
};

/** 神谕的世界状态（进存档） */
struct FXWOracleState
{
	TMap<FCityHandle, FOracleBlight> Blights;
	/** 主角的神谕牌（抽过的都在，开着的是 Active；2.0 落地 C1-8） */
	TArray<FOracleCard> Cards;
};

/** 神谕的可调参数（`Params.csv` 的 Oracle 段） */
struct FOracleParams
{
	/** 神谕的新道具「四维成长」（内容审核第 3 批）：赏赐给人时那一维的成长加多少（占位） */
	float GrowthGift = 0.1f;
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
	/** 神谕牌（2.0 落地 C1-8）：期限几次临世；带 1 ~ 4 个花色的权重；消卡、到期本国人对王尊敬 ±；到期犹格不满 +；消卡的神性 = 这个 × 时代档 */
	int32 DeadlineCourts = 2;
	float SuitWeight1 = 4.0f;
	float SuitWeight2 = 3.0f;
	float SuitWeight3 = 2.0f;
	float SuitWeight4 = 1.0f;
	float RespectDone = 3.0f;
	float RespectExpired = 4.0f;
	float DispleasureExpired = 25.0f;
	float DivinityPerTier = 40.0f;
	/** 托管临世挑敕令时，牌上对得上的那几道权重乘这个（C1-10） */
	float AutopilotEdictBoost = 3.0f;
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

	// --- 神谕牌（2.0 落地 C1-8） ---

	XWCORE_API const TArray<FOracleItemDef>& GetItems();
	XWCORE_API const FOracleItemDef* FindItem(FName Id);
	/** 这一项现在办不办得到（敕令解锁了、是临世里的敕令；处理案的都办得到；段、权能、世界的事、事件先都算办不到） */
	XWCORE_API bool IsDoable(const FXWWorld& World, FCivilizationHandle Civ, const FOracleItemDef& Item);
	/** 开着的牌（抽的先后） */
	XWCORE_API void GetActiveCards(const FXWWorld& World, TArray<const FOracleCard*>& Out);
	/** 一张牌现在算数的项（带的花色里办得到的） */
	XWCORE_API void GetCardItems(const FXWWorld& World, const FOracleCard& Card, TArray<const FOracleItemDef*>& Out);
	/** 临世开时（临世那边调）：过了期限的牌到期，再抽一张 */
	XWCORE_API void OnCourtOpened(FXWWorld& World);
	/** 换牌（一次临世一次）：这次抽的牌放回去重抽，期限不变 */
	XWCORE_API bool CanSwap(const FXWWorld& World, FString* OutWhy = nullptr);
	XWCORE_API void Swap(FXWWorld& World);
	/** 开着的牌里有没有「下这道敕令」算数的项（托管临世照牌挑敕令，C1-10） */
	XWCORE_API bool WantsEdict(const FXWWorld& World, FName EdictId);
	/** 主角用了一种权能（权能那边调，C2）：对得上「Power:」的项就消卡 */
	XWCORE_API void OnPowerUsed(FXWWorld& World, FName Power);
	/** 一卷案处理了（呈报结案时调）：对得上「Case:」的项就消卡 */
	XWCORE_API void OnCaseHandled(FXWWorld& World, FName Cause, FName Action);
	/** 在临世的这一段做了决定（内容审核第 3 批）：临世里下了敕令、群聊工作台定下来或问过大家时由临世、工作台往下调 */
	XWCORE_API void OnSegmentDone(FXWWorld& World, FName Segment);
	/** 「段」那几项办不办得到：这一国有没有这一段（临世登记；神谕不往上调临世） */
	using FSegmentChecker = bool (*)(const FXWWorld& World, FCivilizationHandle Civ, FName Segment);
	XWCORE_API void SetSegmentChecker(FSegmentChecker Checker);
}
