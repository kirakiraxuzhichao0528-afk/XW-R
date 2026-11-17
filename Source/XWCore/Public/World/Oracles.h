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

/** Active = 还没做（界面写「未完成」）· Done = 完成 · Failed = 下一次临世结算时还没做（未完成） */
enum class EOracleCardStatus : uint8 { Active = 0, Done, Failed, Num };

/** 主角手上的一张神谕牌（2.0 落地 C1-8；用户 11-12 改：同时只开一张、期限一次临世） */
struct FOracleCard
{
	/** 大阿卡纳（`OracleArcana.csv`） */
	FName Arcana;
	/** 亮着的花色（1 ~ 4 个）：这张牌允许的做法，抽的时候每个都办得到；没亮的照样画、暗着 */
	TArray<FName> Suits;
	/** 第几次临世抽的（下一次临世进神谕那一段时结算）；换过没有（一张换一次） */
	int32 Court = 0;
	bool bSwapped = false;
	EOracleCardStatus Status = EOracleCardStatus::Active;
	/** 完成：做的是哪一项、哪回合 */
	FName DoneItem;
	int32 DoneTurn = INDEX_NONE;
	/** 结算过没有；完成时当场发的恩赐（奖池抽到的那一件，没给出就空；结算时展示） */
	bool bSettled = false;
	FName Gift;
	/** 完成时实际发了什么（只记不改结算，C3 第 7 步 7-3 甲）：进国库的神性实数、奖池那一件的句柄（没给出、不是道具就空） */
	float GivenDivinity = 0.0f;
	FItemHandle GiftItem;

	friend FArchive& operator<<(FArchive& Ar, FOracleCard& C)
	{
		uint8 Status = (uint8)C.Status;
		Ar << C.Arcana << C.Suits << C.Court << C.bSwapped << Status << C.DoneItem << C.DoneTurn << C.bSettled << C.Gift << C.GivenDivinity << C.GiftItem;
		C.Status = (EOracleCardStatus)Status;
		return Ar;
	}
};

/** 牌面上的一个花色（四个都给，亮 = 这张牌允许的做法） */
struct FOracleCardFace
{
	FName Suit;
	const FOracleItemDef* Item = nullptr;
	bool bLit = false;
};

/** 上一张牌的结算（只读，C3 第 2 步神谕页用）：完成发了什么、没完成罚了什么、犹格的不满涨了多少 */
struct FOracleSettlement
{
	const FOracleCard* Card = nullptr;
	bool bDone = false;
	/** 完成：进国库的神性（牌上记的实数）、尊敬 +、奖池那一件（种类，没给出就空；句柄，不是道具或没给出就空） */
	float Divinity = 0.0f;
	float Respect = 0.0f;
	FName Gift;
	FItemHandle GiftItem;
	/** 没完成：尊敬 −（Respect 是负数）、犹格的不满这次涨了多少 */
	float DispleasureAdded = 0.0f;
	/** 没完成且不满已满：年末会反噬（首都减产一年） */
	bool bBacklash = false;
};

/** 神谕的世界状态（进存档） */
struct FXWOracleState
{
	TMap<FCityHandle, FOracleBlight> Blights;
	/** 主角的神谕牌（抽过的都在，最后一张没结算的是这一次的；2.0 落地 C1-8） */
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
	/** 神谕牌（2.0 落地 C1-8；期限一律一次临世，用户 11-12）：带 1 ~ 4 个花色的权重；完成（当场）、结算时未完成本国人对王尊敬 ±；未完成犹格不满 +；恩赐的神性 = 这个 × 时代档 */
	float SuitWeight1 = 4.0f;
	float SuitWeight2 = 3.0f;
	float SuitWeight3 = 2.0f;
	float SuitWeight4 = 1.0f;
	float RespectDone = 3.0f;
	float RespectExpired = 4.0f;
	float DispleasureExpired = 75.0f;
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
	/** 大阿卡纳的号（`OracleArcana.csv` 的 Number，Waite 序：愚者 0 ~ 世界 21）；不认识返回 INDEX_NONE */
	XWCORE_API int32 GetArcanaNumber(FName Arcana);
	/** 这一项现在办不办得到（抽牌、换牌时判：亮着的花色每个都要办得到；能不能办成另说） */
	XWCORE_API bool IsDoable(const FXWWorld& World, FCivilizationHandle Civ, const FOracleItemDef& Item);
	/** 还没做的牌（同时最多一张） */
	XWCORE_API void GetActiveCards(const FXWWorld& World, TArray<const FOracleCard*>& Out);
	/** 这一次的牌（还没结算的那张，完成的也算；没有就空） */
	XWCORE_API const FOracleCard* GetCurrentCard(const FXWWorld& World);
	/** 一张牌算数的项（亮着的花色那几项；抽的时候已判过办得到，这里不再判） */
	XWCORE_API void GetCardItems(const FXWWorld& World, const FOracleCard& Card, TArray<const FOracleItemDef*>& Out);
	/** 一张牌的四个花色（亮 = 允许、暗 = 不允许），界面画牌面用 */
	XWCORE_API void GetCardFaces(const FOracleCard& Card, TArray<FOracleCardFace>& Out);
	/** 进神谕那一段时（临世开时临世那边调）：先结算上一张（没完成给惩罚；完成的当场已发恩赐），再抽一张 */
	XWCORE_API void OnCourtOpened(FXWWorld& World);
	/** 换牌（一张换一次，还没做的才能换）：这次抽的牌放回去重抽，还是下一次临世结算 */
	XWCORE_API bool CanSwap(const FXWWorld& World, FString* OutWhy = nullptr);
	XWCORE_API void Swap(FXWWorld& World);
	/** 开着的牌里有没有「下这道敕令」算数的项（托管临世照牌挑敕令，C1-10） */
	XWCORE_API bool WantsEdict(const FXWWorld& World, FName EdictId);
	/** 主角用了一种权能（权能那边调，C2）：对得上「Power:」的项就消卡 */
	XWCORE_API void OnPowerUsed(FXWWorld& World, FName Power);
	/** 一卷案处理了（呈报结案时调）：对得上「Case:」的项就消卡 */
	XWCORE_API void OnCaseHandled(FXWWorld& World, FName Cause, FName Action);
	/** 这样处理一卷（事由 Cause，处理 Action）会不会完成手上的牌（只读，界面「会怎样」的神谕一行；C3 第 4 步） */
	XWCORE_API bool WouldCompleteCase(const FXWWorld& World, FName Cause, FName Action);
	/** 这道敕令会完成手上牌的哪一项（只读，谕令单「神谕」一块；照记完成的同一判法，含「@细目」；不会返回空） */
	XWCORE_API const FOracleItemDef* WouldCompleteEdict(const FXWWorld& World, FName EdictId, FName Detail);
	/** 在临世的这一段做了决定（内容审核第 3 批）：临世里下了敕令、群聊工作台定下来或问过大家时由临世、工作台往下调 */
	XWCORE_API void OnSegmentDone(FXWWorld& World, FName Segment);
	/** 上一张结算了的牌（这一次临世开时结算的那张）；没有返回 false（C3 第 2 步） */
	XWCORE_API bool GetLastSettlement(const FXWWorld& World, FOracleSettlement& Out);
	/** 一张完成的牌的恩赐（只读，C3 第 7 步揭晓卡与第 2 步结算屏共用）：尊敬、神性实数、奖池那一件；没完成返回 false */
	XWCORE_API bool GetGrace(const FXWWorld& World, const FOracleCard& Card, FOracleSettlement& Out);
	/** 犹格对主角的不满：现在多少、满值 */
	XWCORE_API float GetDispleasure(const FXWWorld& World);
	XWCORE_API float GetDispleasureFull();
	/** 今年末的年头结算（`TickYear`）会不会反噬：先看满没满（满了就反噬、清零，不回落），没满才回落；TickYear 与神谕页的预告共用这一个判断 */
	XWCORE_API bool WillBacklash(const FXWWorld& World);
	/** 「段」那几项办不办得到：这一国有没有这一段（临世登记；神谕不往上调临世） */
	using FSegmentChecker = bool (*)(const FXWWorld& World, FCivilizationHandle Civ, FName Segment);
	XWCORE_API void SetSegmentChecker(FSegmentChecker Checker);
}
