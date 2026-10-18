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
	/** 点了下哪条指令；bHasCommand = false 的只出提示 */
	bool bHasCommand = false;
	FXWCommand Command;
	FString Hint;
	/** 「移动」「攻击」：点了进选目标，下一次左键点格下令（右键点格直接下令照旧） */
	bool bAimMove = false;
	bool bAimAttack = false;
	/** 主角的主动能力（C-1d）：点了进选目标模式 */
	FName Ability;
	/** 有问必答问哪一问（C-1e） */
	FName Question;
	/** 城里的人「出城」（E-6a）：点了照城市面板的出城走（选格模式） */
	bool bLeaveCity = false;
	/** 「晋升…」（E-6b）：点了打开晋升弹窗 */
	bool bPromote = false;
	/** 「传教：城名…」（E-6c1）：点了先弹确认卡（预计转几个人），确认了才下 `Command` */
	bool bPreach = false;
	/** 「闯关：神迹名…」（E-6c2）：点了打开闯关弹窗（`Command.Id` = 神迹） */
	bool bTrial = false;
};

/** 装备槽 / 术式槽的一行（玩家介入 E-6a）：「主手：青铜剑」+ 脱 / 卸 + 换… */
struct FXWPanelSlotRow
{
	/** 「主手」「槽 1」 */
	FString Slot;
	/** 现在装着的；空写「空」 */
	FString Content;
	/** 脱 / 卸：没装东西或不能卸时 bHasCommand = false；Reason 写为什么不能（「神赐术式，不能换」「还没开放」） */
	FXWPanelAction Remove;
	/** 能不能展开「换…」列表（槽没开放、神赐术式不给） */
	bool bCanChoose = false;
	FString Note;
};

/** 关系页的一个人（重做落地 1f-1）：一行字 + 点开看的「为什么」（关系网络的最近几笔来源，新的在前） */
struct FXWRelationRow
{
	FPersonHandle Person;
	FString Line;
	TArray<FString> Why;
};

/** 家族页的一个人（重做落地 2f）：一行字；活着的本国人能点（选中他） */
struct FXWFamilyRow
{
	FPersonHandle Person;
	FString Line;
	bool bCanSelect = false;
};

/** 家族页的一组：父母、配偶、子女、兄弟姐妹、祖父母、孙辈；Rows 空时显示 Empty */
struct FXWFamilyGroup
{
	FString Title;
	TArray<FXWFamilyRow> Rows;
	FString Empty;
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
	/** 一行状态：倒下还剩几回合 › 交战中 › 传教中 / 传教暂停 › 前往哪格 › 托管中 › 待命中；没有就空 */
	FString Status;
	float Health = 0.0f;
	float Wounded = 0.0f;
	float MoveLeft = 0.0f;
	float MoveMax = 0.0f;
	int32 AttacksLeft = 0;
	int32 Range = 1;
	FString Attributes;
	/** 性格一行（重做落地 0d）：「性格 INTJ 型 · 主导 内倾直觉」；还没定类型时为空 */
	FString Personality;
	/** 悬停在性格那一行上看的：功能栈、平时、压力大时、八维分数 */
	FString PersonalityTip;
	FString Gear;
	FString Skills;
	TArray<FXWPanelAction> Actions;
	/** 在城里（E-6a）：不在地图上，地图上的按钮换成「出城」 */
	bool bInCity = false;
	/** 装备三槽、术式四槽（E-6a） */
	TArray<FXWPanelSlotRow> GearRows;
	TArray<FXWPanelSlotRow> SkillRows;
	/** 展开着的「换…」列表：1 装备 · 2 术式（0 没展开）、哪一槽、列表标题与选项（每项一条指令） */
	int32 ChooserKind = 0;
	int32 ChooserSlot = INDEX_NONE;
	FString ChooserTitle;
	TArray<FXWPanelAction> ChooserOptions;

	/** 关系页（重做落地 1f-1）：只给本国的人（用户定甲）；心气、心境、立场、最在乎的人、仇人、其余 */
	bool bHasRelations = false;
	FString MoraleLine;
	FString MoodLine;
	TArray<FString> StanceLines;
	TArray<FXWRelationRow> Cared;
	TArray<FXWRelationRow> Grudges;
	TArray<FXWRelationRow> Others;

	/** 家族页（重做落地 2f）：和关系页同样只给本国的人；第一行家族与族长，下面各组 */
	bool bHasFamily = false;
	FString FamilyLine;
	TArray<FXWFamilyGroup> FamilyGroups;

	/** 槽与列表这一块变没变 */
	FString SlotSignature() const;

	/** 关系页变没变 */
	FString RelationSignature() const;

	/** 家族页变没变 */
	FString FamilySignature() const;

	/** 按钮这一排变没变（变了才重建按钮） */
	FString ActionSignature() const;
};

namespace XWPersonPanel
{
	/** 按世界现算一个人的面板（精英看他所在文明的精英名单）；ChooserKind / ChooserSlot = 展开着的「换…」列表（E-6a） */
	XW_API void Build(const FXWWorld& World, FPersonHandle Person, FXWPersonPanelData& Out, int32 ChooserKind = 0, int32 ChooserSlot = INDEX_NONE);

	/** 关系页（重做落地 1f-1，`UI/XWPersonRelations.cpp`）：不是本国的人不填 */
	XW_API void BuildRelations(const FXWWorld& World, FPersonHandle Person, FXWPersonPanelData& Out);

	/** 家族页（重做落地 2f，`UI/XWPersonFamily.cpp`）：不是本国的人不填 */
	XW_API void BuildFamily(const FXWWorld& World, FPersonHandle Person, FXWPersonPanelData& Out);

	/** 传教确认卡的正文（E-6c1）：布道、几回合、预计转几个人（不信的共几人）、再多转一个还差多少、打断条件 */
	XW_API FString DescribePreach(const FXWWorld& World, FPersonHandle Person, FCityHandle City);

	/** 打成几行字（开发命令 `XW.Unit.Panel` 用） */
	XW_API FString Describe(const FXWPersonPanelData& Data);
}

DECLARE_DELEGATE_OneParam(FOnXWPanelAction, int32 /*ActionIndex*/);
/** 槽的操作（E-6a）：0 脱装备 · 1 换装备（展开 / 收起）· 2 卸术式 · 3 换术式 · 4 选列表里第 Index 项 */
DECLARE_DELEGATE_TwoParams(FOnXWPanelSlot, int32 /*Code*/, int32 /*Index*/);
/** 家族页点了一个人（2f）：选中他 */
DECLARE_DELEGATE_OneParam(FOnXWPanelSelectPerson, FPersonHandle);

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
 * | 关系页（1f-1） | 页签「概况 · 关系 · 家族」：心气、心境、立场、最在乎的人、仇人（点一行看为什么）、其余 |
 * | 家族页（2f） | 家族与族长；父母、配偶、子女、兄弟姐妹、祖父母、孙辈（点活着的本国人选中他） |
 */
class XW_API SXWPersonPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPersonPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWPersonPanelData*()>, DataGetter)
		SLATE_EVENT(FOnXWPanelAction, OnAction)
		SLATE_EVENT(FOnXWPanelSlot, OnSlot)
		SLATE_EVENT(FOnXWPanelSelectPerson, OnSelectPerson)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** 切页签：0 概况、1 关系、2 家族（开发命令 `XW.Unit.Tab` 截图用） */
	void SetTab(int32 InTab) { Tab = InTab; }

private:
	TFunction<const FXWPersonPanelData*()> DataGetter;
	FOnXWPanelAction OnAction;
	FOnXWPanelSlot OnSlot;
	FOnXWPanelSelectPerson OnSelectPerson;
	TSharedPtr<SWrapBox> ActionBox;
	TSharedPtr<class SVerticalBox> SlotBox;
	TSharedPtr<class SVerticalBox> RelationBox;
	TSharedPtr<class SVerticalBox> FamilyBox;
	FString BuiltFamilySignature;
	FString BuiltSignature;
	FString BuiltSlotSignature;
	FString BuiltRelationSignature;
	/** 0 = 概况，1 = 关系（1f-1），2 = 家族（2f） */
	int32 Tab = 0;
	/** 关系页展开着「为什么」的人、其余名单开没开；换了人就清掉 */
	TSet<FPersonHandle> Expanded;
	bool bOthersOpen = false;
	FPersonHandle BuiltRelationPerson;

	void RebuildActions();
	void RebuildSlots();
	void RebuildRelations();
	void RebuildFamily();
};
