// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;
struct FDocCase;

/**
 * 临世外壳读世界、发指令的几个小函数：外壳读的是真实的临世状态（`FXWWorld::Court`），按钮发指令层的动词
 * （玩家下令，进指令日志、能存档重放；规格-01 第一节）。不改游戏流程：游戏照旧托管，这一套只在开发命令打开时出现。
 */
namespace XWC3Court
{
	/** 正在跑的一局的世界（没有返回 nullptr） */
	const FXWWorld* World();
	FXWWorld* WorldMutable();
	/** 犹格之国 */
	FCivilizationHandle YogCiv();
	/** 以主角的名义下一条玩家指令（下令的人是主角，来源玩家） */
	FCommandResult Issue(FXWCommand Command);
	/** 不在临世里就开一次（该开临世的回合照日历开，不是也开，同开发命令 XW.Court open）；返回现在在不在临世里 */
	bool EnsureCourt();

	/** 「第 N 次临世」悬停的「第 5 年与第 6 年之间」/「第 1 年之前」 */
	FText BetweenYears();
	/** 一卷祈愿：谁递的 · 要什么 */
	FText WhoAsks(const FDocCase& Case);
	/** 一卷祈愿的类（军务、人事……）的显示名 */
	FText KindName(const FDocCase& Case);
	/** 一份祈愿的短名（第一本奏章事由的 `MemorialCauses.<事由>.Short`）：祈愿牌、栏、奏章纸标题、结束确认都用它；没有就退回案类名 */
	FText ShortName(const FDocCase& Case);
	/** 主题叫什么（人、城、国名；机构、圣职主题照机构名、圣职名）；没有主题返回空 */
	FText SubjectName(const FDocCase& Case);
	/** 议题名「短名 · 当事人」：当事人照主题，没有主题（交差之类）写递的人；都没有只写短名（议事会的祈愿钮、议题行） */
	FText TopicName(const FDocCase& Case);
	/** 呈册、建议署谁的官名：内殿执事院里这人担的官（执事长空缺、书记代行时写书记）；没人写「犹格代拟」那一套由调用方管 */
	FText ChamberlainTitle(FPersonHandle Person);
	/** 卷上的建议一行：「<官名>建议：<处理>」；内殿执事院没人时「犹格代拟：<处理>」 */
	FText SuggestLine(const FText& Act);
	/** 一卷祈愿在祈愿栏与结束确认里的图标（Content/XW/UI/C3/icon/ 下的名字） */
	FString KindIcon(const FDocCase& Case);
	/** 一卷祈愿不处理会怎样（照诉求的默认走向）；bBad = 对吾神不好（红） */
	FText IgnoreLine(const FDocCase& Case, bool& bBad);
	/** 这次临世的祈愿：开着、没压下的（数与列表） */
	void Book(TArray<const FDocCase*>& Out);

	/** 星位图：两条树干各在研哪颗、还要几年（空着写「未选」）；bAnyEmpty = 有树干空着 */
	FText NextStars(bool& bAnyEmpty);
	/** 打开星位图（XWC3Stars） */
	void OpenStarChart();
	/** 镜头移到一格（年报一行左键） */
	void FocusTile(int32 Tile);
	/** 结束这一年（调结束回合入口 StepTurns(1)）；按下后到下一回合前算「结算中」 */
	void EndYear();
	bool IsEndingYear();
	/** 这一回合该开临世、还没开；OutCourtNo = 第几次 */
	bool IsCourtDue(int32* OutCourtNo = nullptr);
}
