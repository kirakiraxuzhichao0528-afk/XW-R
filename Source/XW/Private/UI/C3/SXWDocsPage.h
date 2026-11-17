// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"

class SWidget;
class SXWCourtShell;
struct FKeyEvent;

/**
 * C3 第 4 步：批阅文书（规格-04 案卷册，样张 c3-flow/07-批阅文书）。可选段「批阅文书」放在外壳中间：
 *   书案上一份奏章（盖印处）、左下没批的一叠、右边木印架（批准 · 驳回 · 搁置 · 委派神官 · 调查核实；其他处理：修改后批准 · 律典庭拟案 · 不予处理）、
 *   印架下「会怎样」（XWCases::Preview）；拿起「委派神官」/「调查核实」右边换成选人。盖印 = 指令 HandleCase（调查核实 = IssueEdict 巡察一事）。
 */
namespace XWC3Docs
{
	TSharedRef<SWidget> MakePage(const TWeakPtr<SXWCourtShell>& Shell);
	/** 年里的突发（两次临世之间）：同一页简化版，只列突发、只有两次临世之间能用的印；没有外壳与切换条，「返回」关这一页（入口第 8、10 步接） */
	void OpenYear();
	/** 在批阅文书段（外壳收起自己的键位、栏里点一份 = 换到那份） */
	bool IsActive();
	/** 正在批的那一份（栏里亮金圈）；换到某份 */
	int32 CurrentThread();
	void SetThread(int32 Thread);
	/** 进来时带的那一份（入口页拖进来、开发命令带线号） */
	void Carry(int32 Thread);
	/** 外壳转来的键：Esc 拿着印时放回 */
	FReply OnKey(const FKeyEvent& E);
	/** 开发命令：停在一枚印上（截图用）、拿起一枚印、展开其他处理 */
	void DevHover(FName Action);
	void DevPick(FName Action);
	void DevOthers();
	void DevStamp();   // 照拿着的印盖下（核对盖印的那一路）
}
