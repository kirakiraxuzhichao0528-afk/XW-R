// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/** 神注视的参数（`Params.csv` 的 Gaze 段；初值，长跑后再调） */
struct FGazeParams
{
	/** 注视度到这里就注视（积累读神所爱的关系变化） */
	float Line = 80.0f;
	/** 加成：被注视过、且现在的注视度 ≥ 它，四维恩赐生效；≥ Line 再加特色 */
	float BoonLine = 40.0f;
	/** 代价：被注视那一刻，对这位神的信仰度加这么多 */
	float FaithOnGaze = 20.0f;
};

/**
 * 神注视（卡片 YOG.Gaze，数据都在关系网络）：每位神爱几种「关系变化」（神 → 兴趣「Desire」，值 = 权重；
 * 原始欲望不进注视）。关系网络写一笔变化、知道是谁造成的，爱这种变化的神就对造成者积累注视度（神 → 人「Gaze」，
 * 每年回落）；到线打上「被注视」（神 → 人「Gazed」，永久，事由 = 哪种变化），发世界事件（不记编年史、不弹布告）。加成、代价与主教晋升听这个事件
 */
namespace XWGaze
{
	/** 每回合：神爱什么没写进关系网络的先按 `GodInterests.csv` 写（旧存档里爱的原始欲望清掉），按淡忘后的注视度重算恩赐；积累在关系变化的当场 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 这位神有没有注视过他 */
	XWCORE_API bool IsGazedBy(const FXWWorld& World, FGodHandle God, FPersonHandle Person);

	/** 重算每个人的恩赐（`FPerson::Boons`，只是缓存）：被这位神注视过、注视度 ≥ BoonLine 给四维恩赐，≥ Line 再给特色；读档后、每回合积累后调 */
	XWCORE_API void RefreshBoons(FXWWorld& World);

	/**
	 * 每年：神的恩赐。被这位神注视过、注视度 ≥ 恩赐线的人，神从自己身上给他神性上限 `GazeGiftPerYear`
	 * （不超过他的凝聚上限；神的神性不够就给剩下的，留 1 点不让它因此陨落）
	 */
	XWCORE_API void TickGifts(FXWWorld& World);


	/** 开发命令用：把这位神对他的注视度拉到线上并注视（照常付代价、发世界事件）；已注视过返回 false */
	XWCORE_API bool ForceGaze(FXWWorld& World, FGodHandle God, FPersonHandle Person);

	/** 长跑统计：每位神一行（身上有注视度的人数、最高注视度、注视过几人） */
	XWCORE_API void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines);
}
