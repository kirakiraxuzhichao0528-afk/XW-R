// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"

class SWidget;
class SXWCourtShell;
struct FKeyEvent;
struct FXWCommand;

/**
 * C3 第 6 步：谕令单（规格-06，样张 c3-flow/08-谕令单）。下敕令的两条路：
 *   简版 = 一卷小卷轴浮在原页上（背后压暗），只写这一道最要紧的三四栏（6-2 甲：对象、差事类的承办人、带钱的金额、预计结果），就地修改，「下达」就成；「展开」跳到完整版第四步；
 *   完整版 = 四步（选择门类 → 选择种类 → 对象与承办人 → 下达）；第二步的卡直接列手法、按种分组（6-1 甲）。
 *   密令 = 入口页「密令」段：同一套四步，黑底银字，只列 bSecret 的手法（6-4 甲），不经圣印院。
 * 下达 = 指令 IssueEdict（包旧指令的手法照规则下原指令）；承办人开条件时第四屏先写出条件与「答应条件 / 不答应」，下达返回 Bargain 就照选的发 AnswerBargain（6-3 甲）。
 * 施压与许诺、一道几个目标、谋划不在这一步（6-5 甲，挂进敕令卡「呈现需求」）。
 */
namespace XWC3Edict
{
	/** 事由：吾神亲定 · 祈愿 · 议事会裁决 · 神谕 */
	enum class EReason : uint8 { Self, Case, Council, Oracle };

	/** 完整版第一步（外壳左下「敕令」钮、开发命令 XW.UI.Show Edict）：卡片层，背后压暗 */
	void OpenFull();
	/** 简版：一道手法、带进来的草稿（改：Amends = 那一本、Case = 线号；调查核实：Slot = 线号）；Thread 是事由那一份（没有 INDEX_NONE） */
	void OpenBrief(FName EdictId, const FXWCommand& Draft, EReason Reason, int32 Thread = INDEX_NONE);
	/** 这道令刚下、承办人开了条件（批阅文书「调查核实」，第 110 问甲）：简版停在第四步，「下达」只发 AnswerBargain 答那条记着的条件——这一回合已经判过听令，不再重下、不重判 */
	void OpenBargainAnswer(FName EdictId, const FXWCommand& Draft, int32 Thread);
	/** 改一份祈愿里带敕令提议的那一本：找到就开简版（返回 true）；没有可改的返回 false 并写原因 */
	bool OpenAmend(int32 Thread, EReason Reason, FText* OutWhy = nullptr);
	/** 这一份有没有能改的提议（批阅文书「修改后批准」、裁决菜单灰不灰） */
	bool CanAmend(int32 Thread, FText* OutWhy = nullptr);
	/** 密令段的页（外壳中间；同完整版四步，黑底银字） */
	TSharedRef<SWidget> MakeSecretPage(const TWeakPtr<SXWCourtShell>& Shell);
	/** 谕令单开着（外壳把 Enter / Esc 让给它） */
	bool IsOpen();
	/** 谕令单是卡片层弹层（不是密令段的页）：外壳把自己的键位行收起，键位由谕令单画在压暗层之上 */
	bool IsOverlayOpen();
	/** 外壳转来的键：Enter 下达（第四步与简版）、Esc 上一步 / 关 */
	FReply OnKey(const FKeyEvent& E);
	/** 神谕一项的做法里第一道敕令（「Edict:<手法>[@细目]」；没有返回空）：神谕浮层「去办」 */
	FName EdictOfOracleItem(const TArray<FString>& Done);

	/** 开发命令（截图用）：跳到第几步；选一门；选一道手法（到第三步）；第四步 */
	void DevStep(int32 Step);
	void DevGate(FName Gate);
	void DevPick(FName EdictId);
	/** C3 第 19 步：神战停在第三步并选中这位神（空 = 第一位）；bSend = 照规则兜底的挑法凑好编队、停在第四步 */
	void DevGodWar(const FString& God, bool bSend);
}
