// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/** 神注视的参数（`Params.csv` 的 Gaze 段；重做落地 3c-2a，初值，长跑后再调） */
struct FGazeParams
{
	/** 状态类欲望：每回合注视度 += 读数（0~100）× 神的权重 × 它 */
	float Rate = 0.08f;
	/** 注视度到这里就注视 */
	float Line = 80.0f;
	/** 事件类欲望一次加多少（再乘神的权重） */
	float Kill = 10.0f;
	float KinKill = 40.0f;
	float Divorce = 15.0f;
	float Marry = 10.0f;
	float Child = 15.0f;
	float Pillage = 10.0f;
	float CityAttack = 5.0f;
	/** 疯狂：心气低于这里开始算（心气越低读数越高），失控直接满 */
	float MadnessMoraleBelow = 30.0f;
	/** 越界：身在别国领土上这一回合的读数 */
	float Transgression = 50.0f;
	/** 恐惧、被膜拜：别人对他的合计 ÷ 它（封顶 100） */
	float CrowdDivisor = 5.0f;
	/** 状态类一回合加得比这少就不写（免得每个人身上都挂一堆零碎） */
	float MinStep = 0.1f;
	/** 色欲、被膜拜分内外（3c-2b，用户定）：对配偶的爱慕、婚内生子、结婚，本国人的敬重与怀念，按这个比例算；婚外、外国人算满 */
	float LustInside = 0.5f;
	float WorshipInside = 0.5f;
	/** 加成（3c-2b）：被注视过、且现在的注视度 ≥ 它，四维恩赐生效；≥ Line 再加特色 */
	float BoonLine = 40.0f;
	/** 代价（3c-2b）：被注视那一刻，对这位神的信仰度加这么多 */
	float FaithOnGaze = 20.0f;
};

/**
 * 神注视（重做落地 3c-2a；卡片 YOG.Gaze，数据都在关系网络）：每位神爱 2~3 种原始欲望（神 → 兴趣「Desire」，权重 × 100），
 * 人身上发生了多少就积累神对他的注视度（神 → 人「Gaze」，每年回落）；到线打上「被注视」（神 → 人「Gazed」，永久，事由 = 哪种欲望），
 * 发世界事件、记编年史。只看结果，不发任务。加成与代价在 3c-2b，主教晋升在 3c-2c
 */
namespace XWGaze
{
	/** 每回合：神爱什么没写进关系网络的先按 `GodInterests.csv` 写；再给每个活人积累注视度、到线就注视 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 这个人这一回合在某种欲望上的读数（0~100；事件类欲望返回 0；没有这种读法返回 0） */
	XWCORE_API float GetReading(const FXWWorld& World, FPersonHandle Person, FName Reading);

	/** 这位神有没有注视过他 */
	XWCORE_API bool IsGazedBy(const FXWWorld& World, FGodHandle God, FPersonHandle Person);

	/** 重算每个人的恩赐（`FPerson::Boons`，只是缓存）：被这位神注视过、注视度 ≥ BoonLine 给四维恩赐，≥ Line 再给特色；读档后、每回合积累后调 */
	XWCORE_API void RefreshBoons(FXWWorld& World);

	/**
	 * 每年：神的恩赐（第一版落地 L5a-3）。被这位神注视过、注视度 ≥ 恩赐线的人，神从自己身上给他神性上限 `GazeGiftPerYear`
	 * （不超过他的凝聚上限；神的神性不够就给剩下的，留 1 点不让它因此陨落）
	 */
	XWCORE_API void TickGifts(FXWWorld& World);

	/**
	 * 某位神因为某种原始欲望（读法 Id，如 `Slaughter`）对他加一笔注视度（神的特色，L9b）：照常乘本国主神、好恶的倍率，到线就注视；
	 * 这位神不爱这种欲望也照加（特色楼写明了是哪位神）
	 */
	XWCORE_API void AddFor(FXWWorld& World, FGodHandle God, FPersonHandle Person, FName Reading, float Amount);

	/** 开发命令用：把这位神对他的注视度拉到线上并注视（照常付代价、发事件、记编年史）；已注视过返回 false */
	XWCORE_API bool ForceGaze(FXWWorld& World, FGodHandle God, FPersonHandle Person);

	/** 长跑统计：每位神一行（身上有注视度的人数、最高注视度、注视过几人） */
	XWCORE_API void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines);
}
