// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 领袖说话的通用句（玩家介入 E-4d）：`Content/XW/Data/LeaderLines.csv`。
 * 时机：问候 · 初识 · 它宣战 · 我宣战 · 交易.同意 / 拒绝 / 还价 / 凑不出 · 应答.同意 / 拒绝（我方答应 / 拒绝它的提议）。
 * 心情按说话的王对我方的关系值（友好 / 中立 / 敌视），表里写「任意」的哪种心情都能用。
 * 同一时机、同一心情里按（回合 + 文明 + 时机）挑一句：确定，不动世界的随机流。大模型按人设生成的挪后（E-4b）。
 */
namespace XWLeaderLines
{
	/** Speaker 的王对 Listener 说的一句（已替换 {王}{文明}{我方}）；表里没有这一时机返回空 */
	XW_API FString Pick(const FXWWorld& World, const FString& Moment, FCivilizationHandle Speaker, FCivilizationHandle Listener);
}
