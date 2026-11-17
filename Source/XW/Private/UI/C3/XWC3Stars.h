// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 18 步：星位图（规格-18，样张 c3-flow/25-星位图 第五版）。
 *   只读面板框（left 112、top 134、1366 × 740），不分页签：左 780 宽一张二维星图（两条树干从下往上长、按时代分段、
 *   中间一列五颗果实、底下图例），右边是选中那一样的详情（选中星：研究进度 · 点亮后 · 前置与之后；选中果实：需要的树枝 ·
 *   晋升还需 · 本国各阶人数）。临世里（FCourtSession 开着，18-2 甲）可研究的星多一行「设为研究」，下 SetResearch。
 *   星图滚轮缩放（1 ~ 2 倍，以鼠标处为中心），放大后按住右键拖平移（18-3 甲）；星的位置代码现算（18-4 甲）。
 */
namespace XWC3Stars
{
	/** 打开（压在面板层上）：Star 选中那颗星，FruitRank 选中那颗果实（阶的英文 Id，如 Bishop）；都空 = 科技在研的那颗（空着选文化的，都空选第一颗可研究的） */
	void Open(FName Star = NAME_None, FName FruitRank = NAME_None);
	/** 开发命令：XW.UI.Show Stars [星 Id 或 阶] · StarsCourt [星 Id]（先开一次临世，带「设为研究」）；认得返回 true */
	bool DevShow(const TArray<FString>& Args);
}
