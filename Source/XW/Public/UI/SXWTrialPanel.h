// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;

/** 闯关弹窗的状态（玩家介入 E-6c2，存在 PlayerController 上）：谁打开的、闯哪个神迹、勾了哪几个同伴 */
struct FXWTrialState
{
	FPersonHandle Person;
	FName Landmark;
	/** 勾上的同伴（不含打开的人；最多 2 个） */
	TArray<FPersonHandle> Companions;
};

/** 队伍候选的一行 */
struct FXWTrialMember
{
	FPersonHandle Person;
	/** 「名字 · 力量 32 · 神性 80」 */
	FString Label;
	/** 打开弹窗的人：固定在队里，不能取消 */
	bool bLeader = false;
	bool bSelected = false;
	/** 能不能勾（这回合行动过的不能）；灰着的原因 */
	bool bCanPick = true;
	FString Why;
};

/** 闯关弹窗的内容（玩家介入 E-6c2）：由 `XWTrialPanel::Build` 按世界与状态现算 */
struct FXWTrialData
{
	bool bValid = false;
	/** 「闯关：神迹名 · 2 档 · 第 2 / 3 关」 */
	FString Title;
	/** 「这一关判敏捷：队里敏捷最高的人减门槛 4」 */
	FString Stage;
	TArray<FXWTrialMember> Members;
	float Chance = 0.0f;
	FString ChanceText;
	FString Fail;
	FString Reward;
	bool bCanTry = false;
	FString Why;

	FString Signature() const;
};

namespace XWTrialPanel
{
	/** 这个人脚下或周围一格的神迹（按神迹表序，不重复） */
	XW_API void ListNear(const FXWWorld& World, FPersonHandle Person, TArray<FName>& Out);
	/** 打开时默认的同伴：站在神迹格上或挨着的本国人，按这一关判定的四维从高到低挑满（用户定） */
	XW_API void AutoPick(const FXWWorld& World, FXWTrialState& State);
	XW_API void Build(const FXWWorld& World, const FXWTrialState& State, FXWTrialData& Out);
	/** 闯关指令（下令人是打开的人，同伴放 `People`） */
	XW_API FXWCommand MakeCommand(const FXWTrialState& State);
	XW_API FString Describe(const FXWTrialData& Data);
}

/** 闯关弹窗上的操作：0 勾 / 取消第 n 个候选 · 10 闯这一关 */
DECLARE_DELEGATE_TwoParams(FOnXWTrialAction, int32 /*Code*/, int32 /*Index*/);

