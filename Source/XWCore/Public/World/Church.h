// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 教会与教派（系统卡 YOG.Religion「教会」；第 5 步 5e 立入口，5j 落地）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 教会 | 一位神一个教会，跨国；文明立的教会是它的国教 |
 * | 教派 | 教会里倾向同一种教义的人够多就成派；最强那一派的首领是教会首领 |
 */
namespace XWChurch
{
	/** 这个文明的国教（关系网络的组织 Id）；还没立返回 INDEX_NONE。保留：5j 立教会后返回真值（现在一律没有） */
	XWCORE_API int32 GetStateChurch(const FXWWorld& World, FCivilizationHandle Civ);
}
