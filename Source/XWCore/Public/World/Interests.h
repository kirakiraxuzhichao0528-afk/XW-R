// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/** 兴趣的类别（重做落地 3c-2a；神和人共用一张清单，用户 2026-10-19 定） */
enum class EInterestCategory : uint8
{
	Luxury = 0,     // 奇珍种类
	Appeasement,    // 安抚物种类
	Activity,       // 活动（狩猎、读书、祈祷……）
	Matter,         // 事情与状态（远行、名声……）
	PrimalDesire,   // 原始欲望（色欲、杀戮、痛苦……；神的兴趣在这一类）
	Craft,          // 技艺（守卫、学问、祭祀……；人在建筑岗位上攒熟练，3d-2）
	Attraction,     // 性向的对象（男性、女性；人 → 它的「吸引」，第一版落地 L6）

	Num
};

XWCORE_API const TCHAR* GetInterestCategoryId(EInterestCategory Category);

/** 兴趣清单 `Interests.csv` 的一行：关系网络里「兴趣」节点的目录（节点编号 = 行号，表只能往后加，`C0-10`） */
struct FInterestDef
{
	FName Id;
	EInterestCategory Category = EInterestCategory::Matter;
	/** 怎么从人身上读出「发生了多少」（原始欲望用；读法在 `World/Gaze` 里登记） */
	FName Reading;
	/** 显示名（文字表 `Interests.<Id>.Name`） */
	FString Name;
};

/** 好恶的分档（补完 C3a）：好恶 = 喜爱 − 嫌恶，−100 ~ 100；线在 `Params.csv` 的 Tastes 段 */
enum class ETasteTier : uint8 { Hate = 0, Dislike, Neutral, Like, Love, Num };

XWCORE_API const TCHAR* GetTasteTierId(ETasteTier Tier);

/** 爱好的可调参数（`Params.csv` 的 Tastes 段；补完 C3a，数值占位） */
struct FTasteParams
{
	/** 性格映射按功能栈排位乘的系数：主导 / 辅助 / 第三 / 劣势 */
	float DominantWeight = 1.0f;
	float AuxiliaryWeight = 0.6f;
	float TertiaryWeight = 0.3f;
	float InferiorWeight = 0.0f;
	/** 每一项加父母好恶平均值的这么多倍 */
	float ParentShare = 0.5f;
	/** 主信的神所爱的原始欲望各加 这个 × 神的权重 */
	float GodLove = 20.0f;
	/** 随机喜爱的奇珍：几种、各加多少 */
	int32 LuxuryLikeCount = 2;
	float LuxuryLike = 40.0f;
	/** 随机嫌恶的奇珍：几种、各加多少 */
	int32 LuxuryDislikeCount = 1;
	float LuxuryDislike = 30.0f;
	/** 活动与事情各加 −Noise ~ +Noise 的随机 */
	float Noise = 10.0f;
	/** ≥ LoveLine 最爱、≥ LikeLine 喜欢；负的对称是憎恶、讨厌 */
	float LoveLine = 60.0f;
	float LikeLine = 25.0f;
	/** 需求里最多列几种「喜爱的奇珍本国没有」 */
	int32 NeedLuxuryMax = 3;
	/** 赠礼（C3b-1）：按收礼的人的好恶加好感 —— 最爱 / 喜欢 / 无所谓 / 讨厌 / 憎恶 */
	float GiftLove = 10.0f;
	float GiftLike = 5.0f;
	float GiftNeutral = 2.0f;
	float GiftDislike = -5.0f;
	float GiftHate = -10.0f;
	/** 补上需求另加的感恩 */
	float GiftNeedGratitude = 5.0f;
	/** 同一对在这么多回合里每多送一次，效果减半 */
	int32 GiftDecayTurns = 10;
	/** 收到一份奇珍，对它的喜爱加多少 */
	float GiftTasteGain = 5.0f;
	/** 送外国的头：那国对送礼的文明关系值加 好感 × 这个 */
	float GiftOpinionScale = 1.0f;
	/** 规则 AI：每年王给忠诚低于这个的城主、官员里最低的那个送一件 */
	float AiGiftLoyaltyBelow = 40.0f;
	/** 规则 AI 只送国库里至少有这么多份的奇珍 */
	int32 AiGiftLuxuryKeep = 2;
	/** 民心（C3b-2）：每年本国有一种他喜欢 / 最爱的奇珍加多少喜悦，这一项最多加多少 */
	float LuxuryJoyLike = 2.0f;
	float LuxuryJoyLove = 4.0f;
	float LuxuryJoyMax = 10.0f;
	/** 外交估价（C3b-2）：奇珍价值 ×（1 + 王的好恶 / 100 × 这个） */
	float DealTasteSpan = 0.5f;
	/** 神注视（C3b-2）：注视度每次加 ×（1 + 他对那种欲望的好恶 / 100 × 这个） */
	float GazeTasteSpan = 0.5f;
};

/** 兴趣清单（卡片 BASE.Network：兴趣节点的目录） */
namespace XWInterests
{
	XWCORE_API const TArray<FInterestDef>& GetAll();
	/** 按行号取；不在表里返回 nullptr */
	XWCORE_API const FInterestDef* Get(int32 Index);
	/** 按 Id 找行号；没有返回 INDEX_NONE */
	XWCORE_API int32 Find(FName Id);

	// ---- 技艺熟练（3d-2）：关系网络「人 → 技艺」这条关系上的计数「熟练」，跟着人走 ----

	/** 给这个人这门技艺加熟练（在岗一回合 +1）；Craft 不是技艺类返回 false */
	// 保留：3d-4（建筑岗位每回合记熟练）
	XWCORE_API bool AddProficiency(FXWWorld& World, FPersonHandle Person, FName Craft, int32 Delta = 1);
	/** 这个人这门技艺的熟练 */
	// 保留：3d-4
	XWCORE_API int32 GetProficiency(const FXWWorld& World, FPersonHandle Person, FName Craft);
	/** 熟练到 `Network.AdeptTurns` 算熟手 */
	// 保留：3d-4（岗位的特色功能看熟手）
	XWCORE_API bool IsAdept(const FXWWorld& World, FPersonHandle Person, FName Craft);

	// ---- 人的好恶（补完 C3a）：关系网络「人 → 兴趣」的喜爱 `Fondness` 与嫌恶 `Aversion`，各 0 ~ 100 ----

	/** 好恶 = 喜爱 − 嫌恶（−100 ~ 100）；Index 是兴趣行号 */
	XWCORE_API float GetTaste(const FXWWorld& World, FPersonHandle Person, int32 Index);
	/** 改好恶：正数加喜爱、负数加嫌恶（经历用，照常记来源） */
	XWCORE_API void AddTaste(FXWWorld& World, FPersonHandle Person, int32 Index, float Delta, FName Reason);
	/** 定好恶（出生初值）：正数记成喜爱、负数记成嫌恶，另一边清零 */
	XWCORE_API void SetTaste(FXWWorld& World, FPersonHandle Person, int32 Index, float Value, FName Reason);
	/** 这个好恶落在哪一档 */
	XWCORE_API ETasteTier GetTasteTier(float Taste);
	/** 这个人不在「无所谓」那一档的好恶（行号、好恶），按好恶从高到低 */
	XWCORE_API void GetTastes(const FXWWorld& World, FPersonHandle Person, TArray<TPair<int32, float>>& Out);
}
