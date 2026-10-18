// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/DistrictTypes.h"
#include "World/Commands.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;

/** 城市面板上的一项（可建列表的一个按钮，或「撤下」）（玩家介入 A-8a） */
struct FXWCityPanelEntry
{
	/** 分组：在建 / 区域 / 建筑 / 构筑神迹 / 修复 */
	FString Group;
	/** 分组 Id（英文）：代码比较与开发转储用；Group 是给人看的标题（日语版 T-4b） */
	FString GroupId;
	FString Label;
	bool bEnabled = false;
	FString Reason;
	/** 点了下哪条指令；bHasCommand = false 的只出提示 */
	bool bHasCommand = false;
	FXWCommand Command;
	FString Hint;
	/** 区域、构筑神迹（A-8b）：点了进入放置模式；Command 填好动词、城、下令人、Id，格到时候再填 */
	bool bPlace = false;
	EDistrictType PlaceDistrict = EDistrictType::CityCenter;
	FName PlaceWonder;
	/** 能放的格（观察层算好的） */
	TArray<int32> PlaceTiles;
	/** 在哪一页：0 产出 · 1 购买（A-8c，Group 是货币名）· 2 人（A-8d）· 3 城防（A-8e）· 4 区域（E-7a）· 5 库（E-7c）· 6 民心（重做落地 1f-2） */
	int32 Page = 0;
	/** 只是一行字，不是按钮（区域页的相邻加成、已建、专家位等，E-7a） */
	bool bInfo = false;
	/** 点了镜头对到这一格（区域页「看位置」，E-7a） */
	int32 FocusTile = INDEX_NONE;
	/** 产出页「挂：打造…」（E-7f）：点了打开打造弹窗 */
	bool bCraft = false;
	/** 人页「耕…」（E-7e）：点了进选格模式，PlaceTiles 是他能耕的格，Command 是这个人的「耕这一格」 */
	bool bWork = false;
	/** 库页「给…穿上」「交给…」（E-7c）：点了展开 / 收起这一件下面的人 */
	FItemHandle LibraryToggle;
	/** 人页「出城」（A-8d）：点了进选格模式，PlaceTiles 是城周围能出去的格，Command 是这个人的「出城」 */
	bool bLeave = false;
	/** 城防页「出手」（A-8e）：点了进瞄准模式，PlaceTiles 是能打的敌人站的格，Command 是「城出手」 */
	bool bAim = false;
	/** 不空 = 点了先弹确认框，这是框里的话（杀光 / 迁徙，A-8e） */
	FString Confirm;
	/** 主角能力选目标（C-1d，借用选格模式）：Command 是「用能力」；bAnyTile = 全图任意一格都能点 */
	FName Ability;
	bool bAnyTile = false;
	/** 请亚当孕育（C-4）：点了弹选人卡 */
	bool bAdamPicker = false;
	/** 点了选中这个人、打开人物面板（城里的人，玩家介入 E-6a） */
	FPersonHandle ViewPerson;
	/** 主角在城里时的能力（Ability 填了、bPlace 没开）：有问必答问哪一问（阶段三验收补） */
	FName Question;
};

/** 城市面板要显示的东西：由 `XWCityPanel::Build` 按城主观察层现算，界面只照着画 */
struct FXWCityPanelData
{
	bool bValid = false;
	FCityHandle City;
	FString Name;
	int32 Population = 0;
	bool bCapital = false;
	/** 七种产出一行 */
	FString Yields;
	/** 食物存量、长人要多少、约几回合长一人 */
	FString Growth;
	FString Housing;
	/** 在建那一项：名字、进度、还要几回合；没有就写「没有在建的」 */
	FString Current;
	/** 在建进度 0~1；没有在建为负 */
	float CurrentProgress = -1.0f;
	TArray<FXWCityPanelEntry> Entries;
	/** 一项都排不了的那几类写原因（取观察层「做不了的事」） */
	TArray<FString> Notes;
	/** 国库：金币、信仰（购买页头上，A-8c） */
	FString Treasury;
	/** 城防页的几行状态（A-8e） */
	TArray<FString> Defense;
	/** 民心页的几行（重做落地 1f-2）：民心与档的效果、设施来源、本国的照料、倒戈、驻军与抵抗；心气最低的人是 Page 6 的按钮 */
	TArray<FString> Morale;
	/** 宿主要求打开哪一页（事件跳过来时，A-8e）：序号变了才换页 */
	int32 OpenTab = -1;
	int32 OpenTabSerial = 0;

	/** 按钮这一排变没变（变了才重建） */
	FString EntrySignature() const;
};

namespace XWCityPanel
{
	/** 按世界现算一座城的面板；不是这个文明能管的城（别国城）bValid = false。LibraryOpen = 库页展开着的那一件（E-7c） */
	XW_API void Build(const FXWWorld& World, FCityHandle City, FCivilizationHandle Viewer, FXWCityPanelData& Out, FItemHandle LibraryOpen = FItemHandle());

	/** 打成几行字（开发命令 `XW.City.Panel` 用） */
	XW_API FString Describe(const FXWCityPanelData& Data);
}

DECLARE_DELEGATE_OneParam(FOnXWCityPanelEntry, int32 /*EntryIndex*/);

/**
 * 城市面板（玩家介入 A-8a）：右侧、回合条上方，选中本国城时出现。
 *
 * | 区 | 内容 |
 * | --- | --- |
 * | 头部 | 城名、人口、首都 |
 * | 页签 | 产出 · 区域（E-7a）· 购买（A-8c）· 人（A-8d）· 城防（A-8e） |
 * | 区域 | 每个区域一块：格与「看位置」、相邻加成与明细、已建 / 在建 / 能排的建筑、专家位；本城的构筑神迹 |
 * | 库（E-7c） | 城库按类分组：装备「给…穿上」、安抚物、宝图「看位置」「交给…」、特质 |
 * | 购买 | 国库；金币 / 信仰两组，买得起的亮、买不起的灰着写差多少 |
 * | 项目（产出页） | 正在挂的（停）、可以挂的（挂），打造灰着；术式研究挂着时列图纸队列，可「提前」 |
 * | 人 | 城里每人一行：名字、序列、神性、在做什么；「出城」选一格出去 |
 * | 城防 | 城墙、守军、能不能出手；出手（瞄准）、空过；信仰动荡时杀光 / 迁徙（先确认） |
 * | 产出 | 七种产出、食物与长人、住房；在建一项与进度、撤下；可建列表按类分组 |
 * | 民心（1f-2） | 民心与档的效果、设施来源、本国的照料、倒戈、驻军与抵抗；心气最低的 5 人（点名字打开人物面板） |
 */
class XW_API SXWCityPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWCityPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWCityPanelData*()>, DataGetter)
		SLATE_EVENT(FOnXWCityPanelEntry, OnEntry)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TFunction<const FXWCityPanelData*()> DataGetter;
	FOnXWCityPanelEntry OnEntry;
	TSharedPtr<SVerticalBox> EntryBox;
	FString BuiltSignature;
	/** 0 = 产出，1 = 购买（A-8c），2 = 人（A-8d），3 = 城防（A-8e），4 = 区域（E-7a），5 = 库（E-7c），6 = 民心（1f-2） */
	int32 Tab = 0;
	int32 SeenTabSerial = 0;

	void RebuildEntries();
};
