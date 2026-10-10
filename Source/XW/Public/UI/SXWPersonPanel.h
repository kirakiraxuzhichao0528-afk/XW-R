// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SWrapBox;

/** 人物面板上的一个动作按钮（玩家介入 A-7a） */
struct FXWPanelAction
{
	FString Label;
	bool bEnabled = false;
	/** 灰着时鼠标停上去写的原因（`XWCommand::Check` 给的） */
	FString Reason;
	/** 点了下哪条指令；bHasCommand = false 的只出提示（移动、攻击：目标靠右键点） */
	bool bHasCommand = false;
	FXWCommand Command;
	FString Hint;
	/** 主角的主动能力（C-1d）：点了进选目标模式 */
	FName Ability;
	/** 有问必答问哪一问（C-1e） */
	FName Question;
};

/** 人物面板要显示的东西：由 `XWPersonPanel::Build` 按世界现算，界面只照着画 */
struct FXWPersonPanelData
{
	bool bValid = false;
	FPersonHandle Person;
	FString Name;
	FString Rank;
	bool bElite = false;
	/** 亚当孕育的第一人（A-8f） */
	bool bAdamChild = false;
	/** 主角（门之钥，C-1a） */
	bool bProtagonist = false;
	/** 能力（只有主角有）：一行一个，「类·名字 · 主动 / 被动 · 代价 · 状态」 */
	FString Abilities;
	/** 一行状态：倒下还剩几回合 › 交战中 › 前往哪格 › 托管中 › 待命中；没有就空 */
	FString Status;
	float Health = 0.0f;
	float Wounded = 0.0f;
	float MoveLeft = 0.0f;
	float MoveMax = 0.0f;
	int32 AttacksLeft = 0;
	int32 Range = 1;
	FString Attributes;
	FString Gear;
	FString Skills;
	TArray<FXWPanelAction> Actions;

	/** 按钮这一排变没变（变了才重建按钮） */
	FString ActionSignature() const;
};

namespace XWPersonPanel
{
	/** 按世界现算一个人的面板（精英看他所在文明的精英名单） */
	XW_API void Build(const FXWWorld& World, FPersonHandle Person, FXWPersonPanelData& Out);

	/** 打成几行字（开发命令 `XW.Unit.Panel` 用） */
	XW_API FString Describe(const FXWPersonPanelData& Data);
}

DECLARE_DELEGATE_OneParam(FOnXWPanelAction, int32 /*ActionIndex*/);

/**
 * 人物面板（玩家介入 A-7a）：左下角，选中犹格文明的人时出现。
 *
 * | 区 | 内容 |
 * | --- | --- |
 * | 头部 | 名字、序列、「精英（自己行动）」 |
 * | 状态 | 一行：倒下 / 交战中 / 前往 |
 * | 条 | 神性与伤兵池、移动力、攻击次数 |
 * | 属性 | 四维（有效值）、射程、装备三槽、术式槽（只显示） |
 * | 按钮 | `Actions`：亮的点了交给宿主，灰的悬停写原因 |
 */
class XW_API SXWPersonPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPersonPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWPersonPanelData*()>, DataGetter)
		SLATE_EVENT(FOnXWPanelAction, OnAction)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TFunction<const FXWPersonPanelData*()> DataGetter;
	FOnXWPanelAction OnAction;
	TSharedPtr<SWrapBox> ActionBox;
	FString BuiltSignature;

	void RebuildActions();
};
