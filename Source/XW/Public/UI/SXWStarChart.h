// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;
class SXWStarCanvas;

/** 一个解锁项：名字 + 悬停时的说明（玩家介入 E-2） */
struct FXWStarUnlock
{
	FString Name;
	FString Text;
};

/** 星位图上的一个节点（玩家介入 A-9b；E-2 改成放射状） */
struct FXWStarNode
{
	FName Id;
	int32 Tree = 0;
	/** 第几圈：最长前置链的长度（根 = 0） */
	int32 Depth = 0;
	/** 远古 0 / 古典 1（由层换算） */
	int32 Era = 0;
	/** 星座名（第一颗星没有） */
	FString Constellation;
	FString Title;
	/** 研完 / 在研 / 排着 / 能研 / 锁着 */
	FString State;
	TArray<FString> Lines;
	bool bEnabled = false;
	FString Button;
	/** 0 研完 · 1 在研 · 2 排着 · 3 能研 · 4 锁着（上色用） */
	int32 Look = 4;

	// --- E-2：放射状 ---
	TArray<FName> Prereqs;
	/** 同树里的主前置（画直线、定扇区位置）；没有 = 根 */
	FName Parent;
	float Cost = 0.0f;
	float Invested = 0.0f;
	FString Turns;
	/** 尤里卡：有条件、条件写法、进度、达成没有 */
	bool bBoost = false;
	FString BoostText;
	int32 BoostCur = 0;
	int32 BoostReq = 0;
	bool bBoostDone = false;
	TArray<FString> Missing;
	TArray<FXWStarUnlock> Unlocks;
	/** 在研或排着（路线高亮） */
	bool bOnPath = false;
	/** 极坐标：角度（弧度，屏幕坐标 y 向下）、半径（圈数） */
	float Angle = 0.0f;
	float Radius = 0.0f;
};

struct FXWStarChartData
{
	bool bValid = false;
	FString Header;
	TArray<FXWStarNode> Nodes;
	int32 MaxDepth = 0;
	/** 时代分界圈：半径（圈数）与那一圈里面是哪个时代 */
	TArray<float> EraRadii;
	TArray<FString> EraNames;

	FString Signature() const;
	const FXWStarNode* Find(FName Id) const { return Nodes.FindByPredicate([Id](const FXWStarNode& N) { return N.Id == Id; }); }
};

namespace XWStarChart
{
	/** 按世界现算这个文明的星位图（放射状：根在中心，三棵树三个扇区往外发散） */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, FXWStarChartData& Out);
	/** 一个节点解锁了什么（中文名，用「、」连起来；研究完成的布告也用） */
	XW_API FString DescribeUnlocks(const FXWWorld& World, FName NodeId);
	/** 一个节点解锁了什么：每项名字 + 说明（星位图详情卡的解锁小卡） */
	XW_API void GetUnlocks(const FXWWorld& World, FName NodeId, TArray<FXWStarUnlock>& Out);
}

DECLARE_DELEGATE_OneParam(FOnXWStarPick, FName /*NodeId*/);

