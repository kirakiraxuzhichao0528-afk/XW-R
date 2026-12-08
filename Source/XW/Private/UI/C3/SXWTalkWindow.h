// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"
#include "Input/DragAndDrop.h"
#include "Entity/EntityHandles.h"

class SWidget;
class SXWCourtShell;
struct FKeyEvent;
struct FXWCommand;

/**
 * 群聊工作台（规格-05，样张 c3-flow/04、05、06）。议事会、召见、密室小议共用一个群聊窗（T1 ~ T15）：
 *   群头、一句一句放出的发言（神仆左、吾神右、系统居中）、输入区（引用 · 对象 · 五种说法 · 附言 · 发言）、
 *   侧栏（在场 · 传人上殿 · 公告 · 文件 · 征询众人 · 裁决 · 下一议题 / 散会 / 结束）；右键一句话或一个人出菜单（脸色、引用、存进文件、听心声……），
 *   把一份文件拖到一句话上 = 出示。全部发指令层的 Talk / Speak / YogLook。
 */
namespace XWC3Talk
{
	/** 群聊窗：读现在开着的那一场（`XWDialogue::FindOpenOf` 主角）；Height 是窗高（议事会 760、召见与密室小议 640） */
	TSharedRef<SWidget> MakeWindow(float Height, FSimpleDelegate OnEnded);
	/** 现在开着的那一场的 Id（没有 INDEX_NONE） */
	int32 OpenDialogue();
	/** 正在议的那一份（栏里亮金圈） */
	int32 CurrentThread();
	/** 外壳转来的键：空格暂停 */
	FReply OnKey(const FKeyEvent& E);
	/** 发一条群聊动作（Talk，Id = 动作；Slot = 场） */
	bool Act(FName Action, TFunctionRef<void(FXWCommand&)> Fill);

	/** 拖一份群文件（出示） */
	class FTalkFileDragOp : public FDragDropOperation
	{
	public:
		DRAG_DROP_OPERATOR_TYPE(FTalkFileDragOp, FDragDropOperation)
		int32 Document = INDEX_NONE;
		FText Label;
		static TSharedRef<FTalkFileDragOp> New(int32 InDocument, const FText& InLabel);
		virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
	};

	/** 议事会页（临世第三段）：没开议时一句「从右侧祈愿栏拖一份进来开议」，拖进来就开 */
	TSharedRef<SWidget> MakeCouncilPage(const TWeakPtr<SXWCourtShell>& Shell);
	/** 议事会页在：外壳把「继续」与键位让出来（散会在页里） */
	bool CouncilOwnsMain();
	/** 召见 / 密室小议的三步页（Kind = Summons / SmallCouncil） */
	TSharedRef<SWidget> MakeSummonsPage(const TWeakPtr<SXWCourtShell>& Shell, FName Kind);
	/** 外壳转来的键（召见 / 密室小议的选人、选议题页）：Enter = 下一步 / 上殿 */
	FReply OnPickKey(const FKeyEvent& E);
	/**
	 * 临世之间召见（每年 SummonsPerYear 位，只召见和突发案有关的人）：下敕令「召见」（议题是他那一卷突发案），在弹卡层开一扇群聊窗，谈完或 Esc 关掉；
	 * 不开临世。CanSummonInYear 照规则检查，不行时 OutWhy 写原因
	 */
	bool CanSummonInYear(FPersonHandle Person, FText& OutWhy);
	/** 本国眼下有没有一份没结的突发祈愿（没有时年里的「召见」不列） */
	bool AnySuddenCase();
	void SummonInYear(FPersonHandle Person);
	/** 入口页拖一份进「召见 / 密室小议」时先选上递的人 */
	void CarryInto(int32 Thread);
	/** 开发命令（截图用）：右键菜单出在第 Line 句上；召见先选上递祈愿的前 N 位并定第一份为议题；跳到第几步；议事会拿第一份开议 */
	void DevMenuOnLine(int32 Line);
	void DevPick(int32 N);
	void DevStep(int32 Step);
	void DevOpenCouncil();
}
