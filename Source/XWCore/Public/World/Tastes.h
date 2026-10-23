// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/AppeasementTypes.h"
#include "World/EquipmentTypes.h"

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

namespace XWTastes
{
	/** 给新出生的人定好恶初值（「出生」信号时调；已有好恶的不重复定） */
	XWCORE_API void SeedTastes(FXWWorld& World, FPersonHandle Person);

	/** 这个人现在缺什么 */
	XWCORE_API void GetNeeds(const FXWWorld& World, FPersonHandle Person, FPersonNeeds& Out);
}
