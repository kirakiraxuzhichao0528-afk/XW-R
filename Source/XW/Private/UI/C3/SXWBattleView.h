// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * 观战（规格-19 三之二 B1 ~ B10，样张 c3-flow/28）。整页层，压暗地图；回放这一年打过的一场仗（观战记录 `XWBattleLog`），
 * 不是实时、没有改世界的钮。页头哪场仗 · 第几年第几轮；神战、远征多一条大血条；中间战场（本方左、敌方右两列，不画真实格子）；
 * 左本方 · 敌方，右战况；底下出手顺序条；播放控制。放完或「跳到本年结果」出本年战果卡（卡片层）。
 */
namespace XWC3Battle
{
	/** 这一年本国看得到的第 Index 场（从 0 数）；没有返回 false */
	bool Open(int32 Index = 0);
	/** 两国之间这一年的那一场（外交 · 战事、编年史「战事」一条用）；Turn = INDEX_NONE 取最近一年 */
	bool OpenPair(FCivilizationHandle A, FCivilizationHandle B, int32 Turn = INDEX_NONE);
	/** 有没有这两国这一年的记录（入口灰不灰） */
	bool HasPair(FCivilizationHandle A, FCivilizationHandle B, int32 Turn = INDEX_NONE);
	/** 直接出第 Index 场的本年战果卡 */
	bool OpenResult(int32 Index = 0);
	/** 观战页开着吗（贴着地图、不压暗：常驻层底行靠它收起） */
	bool IsOpen();
}
