// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 天然神迹的外观（像素化 3D 落地 L-4e，2026-10-18；美术总纲 A1-07：神迹与建筑一样可以大个）
 *
 * 一个神迹横跨它的全部格子画成一组地标（用户 2026-10-18 定），不当单格建筑。
 *
 * | 项 | 说明 |
 * | --- | --- |
 * | 数据 | `Content/XW/Data/WonderLook.csv`，一个神迹可以有几行，每行一种摆法 |
 * | Id | 神迹 Id（`NaturalWonders.csv` 的 `NW.*`） |
 * | Piece | Whole：整组中心放一件 · PerTile：每格一件，第一个模型给离中心最近的那格、其余格轮流用后面的 · Edge：贴在朝水的格边上（竖向按崖高拉伸，模型高 100 厘米、顶在 z = 0） · Ground：每格地面一层薄片（坡格不放） |
 * | Models | `;` 隔开，相对 `/Game/XW/` |
 * | Scale | 缩放 |
 * | Yaw | Fixed：不转（Ground 必须用它，六边形才对齐）· Random：按格散列 · Axis：顺整组的主方向 · Out：朝向临水的那一侧 |
 * | 没有行的神迹 | 照旧画色块 |
 * | 改完 | `XW.Data.Reload`，下一次建图生效 |
 */
enum class EXWWonderPiece : uint8 { Whole, PerTile, Edge, Ground };
enum class EXWWonderYaw : uint8 { Fixed, Random, Axis, Out };

struct FXWWonderLookRow
{
	FName Id;
	EXWWonderPiece Piece = EXWWonderPiece::Whole;
	TArray<FString> Models;
	float Scale = 1.0f;
	EXWWonderYaw Yaw = EXWWonderYaw::Fixed;
};

namespace XWWonderLook
{
	/** 这个神迹的全部外观行（表里的顺序）；没有就是空 */
	void Find(FName Id, TArray<const FXWWonderLookRow*>& Out);
}
