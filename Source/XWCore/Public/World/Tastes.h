// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/AppeasementTypes.h"
#include "World/EquipmentTypes.h"
#include "World/Interests.h"

class FXWWorld;

/**
 * 爱好与需求（补完 C3a，2026-10-23 用户定）。
 *
 * 好恶存在关系网络里（`XWInterests::GetTaste` / `AddTaste`，人 → 兴趣的喜爱与嫌恶）；这里定出生时的初值、现算需求。
 * 初值：性格（`TasteSeeds.csv` 的 Function.* 按功能栈排位乘系数）+ 父母好恶的平均 × ParentShare + 主信的神所爱 × GodLove
 *       + 国教教义（`TasteSeeds.csv` 的 Doctrine.*）+ 随机（几种奇珍喜爱 / 嫌恶、活动与事情的浮动）。随机按世界种子与人现算，不占随机流。
 * 需求不存、现算：喜爱的奇珍本国没有的、晋升缺的安抚物、做装备缺的安抚物、想被主信的神注视。安抚物只分品级与属性，不进好恶。
 */

/** 缺几件安抚物：品级在 MinTier ~ MaxTier，每件的首项属性（Num = 不限） */
struct FAppeasementNeed
{
	int32 Missing = 0;
	EAppeasementTier MinTier = EAppeasementTier::Common;
	EAppeasementTier MaxTier = EAppeasementTier::Common;
	TArray<EAttribute> Attributes;
};

/** 一个人现在缺什么（现算，不存） */
struct FPersonNeeds
{
	/** 喜欢、最爱的奇珍里本国没有的（兴趣 Id，按好恶从高到低，最多 `Tastes.NeedLuxuryMax` 种） */
	TArray<FName> Luxuries;
	/** 下一阶晋升缺的安抚物（首都库里够格、种类不同的不够数）；Missing = 0 是不缺或现在升不了 */
	FAppeasementNeed Promotion;
	/** 做装备缺的：武器、防具里档位低的那一件（空着算最低）升到下一档要的两件；都是神话就不要 */
	EEquipSlot GearSlot = EEquipSlot::Num;
	EGearTier GearTarget = EGearTier::Num;
	FAppeasementNeed Gear;
	/** 有主信的神、还没被那位神注视过 */
	bool bWantsGaze = false;
};

/** 赠礼的检查结果（补完 C3b-1） */
enum class EGiftResult : uint8
{
	Ok = 0,
	NoGiver,          // 送礼的人不在、倒下了、是怪物，或没有文明
	NoRecipient,      // 收礼的人不在或是怪物
	SamePerson,       // 送给自己
	NotMet,           // 收礼的人所在的文明，送礼的文明还不认识
	NoLuxury,         // 国库里这种奇珍不到 1 份
	NotInVault,       // 这件东西不在送礼的文明的首都库里
	NotGiftable,      // 不是安抚物、装备
	NotRuler,         // 国库的东西（奇珍、首都国库里的）只有王（或领头人）能送
	Nothing,          // 没说送什么

	Num
};

XWCORE_API const TCHAR* GetGiftResultName(EGiftResult Result);

/** 一样可送的东西与送出去的效果预览（界面、规则 AI 用） */
struct FGiftOption
{
	/** 奇珍 Id（送奇珍时）或安抚物、装备（送物品时），二选一 */
	FName Luxury;
	FItemHandle Item;
	/** 收礼的人对送礼的人好感加多少（已算递减） */
	float Affection = 0.0f;
	/** 补上了他的需求（另加感恩） */
	bool bFillsNeed = false;
	/** 好恶的档（奇珍才有；物品按需求算，是 Love 或 Neutral） */
	ETasteTier Tier = ETasteTier::Neutral;
};

namespace XWTastes
{
	/** 给新出生的人定好恶初值（「出生」信号时调；已有好恶的不重复定） */
	XWCORE_API void SeedTastes(FXWWorld& World, FPersonHandle Person);

	/** 这个人现在缺什么 */
	XWCORE_API void GetNeeds(const FXWWorld& World, FPersonHandle Person, FPersonNeeds& Out);

	// ---- 赠礼（补完 C3b-1，2026-10-23 用户定）----

	/** 能不能送：Luxury（奇珍 Id，从国库扣一份，只有王）或 Item（自己身上带的；首都国库里的只有王），二选一 */
	XWCORE_API EGiftResult CanGive(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FName Luxury, FItemHandle Item);
	/** 送：奇珍送出即用掉；安抚物、装备进收礼的人身上（个人持有），装备那一格空着就穿上；按好恶加好感，补上需求另加感恩；送外国的头另加关系值 */
	XWCORE_API EGiftResult Give(FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FName Luxury, FItemHandle Item);
	/** 送这一样的效果（不改世界） */
	XWCORE_API FGiftOption PreviewGift(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FName Luxury, FItemHandle Item);
	/** 送礼的人现在能送给这个人的全部东西（国库有的奇珍、首都库里的安抚物与装备），按效果从高到低 */
	XWCORE_API void GetGiftOptions(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, TArray<FGiftOption>& Out);

	/** 这件安抚物、装备能不能补上这个人现在的需求（晋升、装备；装备看他那一格是不是比它差） */
	XWCORE_API bool FillsNeed(const FXWWorld& World, FPersonHandle Person, FItemHandle Item);

	/** 这个文明里有没有人用得上它（有一个人 `FillsNeed` 就算；交易估价用，补完 C3e） */
	XWCORE_API bool IsNeededInCiv(const FXWWorld& World, FCivilizationHandle Civ, FItemHandle Item);
	/**
	 * 在这个作用域里 IsNeededInCiv 每（国, 件）只算一次（性能，L9c 货物流通收拢：集市估价每次都要扫全世界的人查需求，交易、装备、打造每回合估价几千次）。
	 * 任何一条令执行完（XWCommand::Issue）就作废，所以结果和不缓存一样；只在只靠下令改世界的地方开
	 */
	struct XWCORE_API FNeedCacheScope
	{
		FNeedCacheScope();
		~FNeedCacheScope();
		FNeedCacheScope(const FNeedCacheScope&) = delete;
		FNeedCacheScope& operator=(const FNeedCacheScope&) = delete;
	private:
		TMap<TPair<FCivilizationHandle, FItemHandle>, bool> Cache;
		bool bOwner = false;
	};
	XWCORE_API void InvalidateNeedCache();
}
