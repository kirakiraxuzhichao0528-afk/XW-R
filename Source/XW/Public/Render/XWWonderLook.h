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
 * | Piece | Whole：整组中心放一件，缩到不超出神迹自己的范围（各格中心离整组中心最远的距离 + 0.92 × 格子内切半径；1 格的就是格子以内） · PerTile：每格一件，第一个模型给离中心最近的那格、其余格轮流用后面的 · Scatter：每格撒 Count 件、可以跨过格线，按格散列挑模型、位置、大小，几件互相压着连成一片 · Edge：贴在朝水的格边上（竖向按崖高拉伸，模型高 100 厘米、顶在 z = 0） · Ground：高台——全组陆地格抬到组里最高那格的高度铺一层（第一个模型），往组外的格边补侧壁一直接到邻格（第二个模型，模型高 100、顶在 z = 0、朝 +X），组内的断崖和河都盖住，人站在高台上；有 Ground 的神迹其余件都放在高台高度 |
 * | Models | `;` 隔开，相对 `/Game/XW/` |
 * | Scale | 缩放 |
 * | Count | 只 Scatter 用：每格几件；空 = 1 |
 * | Yaw | Fixed：不转（Ground 必须用它，六边形才对齐）· Random：按格散列 · Axis：顺整组的主方向（Scatter 再散开 ±20°）· Out：朝向临水的那一侧 |
 * | 河 | 神迹上看不到组内的河（用户 2026-10-18 定）；以后若有「只能在河边」的神迹，再给它露出来 |
 * | 没有行的神迹 | 照旧画色块 |
 * | 改完 | `XW.Data.Reload`，下一次建图生效 |
 */
enum class EXWWonderPiece : uint8 { Whole, PerTile, Scatter, Edge, Ground };
enum class EXWWonderYaw : uint8 { Fixed, Random, Axis, Out };

struct FXWWonderLookRow
{
	FName Id;
	EXWWonderPiece Piece = EXWWonderPiece::Whole;
	TArray<FString> Models;
	float Scale = 1.0f;
	int32 Count = 1;
	EXWWonderYaw Yaw = EXWWonderYaw::Fixed;
};

namespace XWWonderLook
{
	/** 这个神迹的全部外观行（表里的顺序）；没有就是空 */
	void Find(FName Id, TArray<const FXWWonderLookRow*>& Out);
}
